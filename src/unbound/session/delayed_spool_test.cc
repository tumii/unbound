/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/delayed_spool.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/wire_time.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/replay/status.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/connect_progress.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/world/chat.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// The playout head, the merged chat and DelayedSpool over hand-made delay batches.
namespace unbound {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_now = 1'000'000 * k_ms;
constexpr std::int64_t k_batch_ns = k_delay_batch_max_ticks * k_physics_tick_ns;

NanosecondI64 at(std::int64_t v) { return NanosecondI64{v * ns}; }

// --- nextPlayoutHead -----------------------------------------------------------------------------

constexpr NanosecondI64 k_start = 10'000 * k_ms * ns;
constexpr NanosecondI64 k_end = 20'000 * k_ms * ns;
constexpr NanosecondI64 k_target = k_end - k_delay_playout_ns;
constexpr NanosecondI64 k_wall = 10 * k_ms * ns;

// A head `error` away from the target (behind when negative) that has not jumped for a long time.
PlayoutHead off(NanosecondI64 error) { return {k_target + error, 1'000'000 * k_ms * ns, false}; }

TEST(NextPlayoutHeadTest, AtTheTargetItAdvancesByTheWallTime) {
    PlayoutHead const next = nextPlayoutHead(off(at(0)), k_start, k_end, k_wall);
    EXPECT_QUANTITY_EQ(k_target + k_wall, next.position);
    EXPECT_QUANTITY_EQ(off(at(0)).since_jump + k_wall, next.since_jump);
    EXPECT_FALSE(next.jumped);
}

TEST(NextPlayoutHeadTest, AnErrorUpToTheSteerBoundIsLeftAlone) {
    for (NanosecondI64 const error : {-k_delay_steer_ns, k_delay_steer_ns}) {
        PlayoutHead const next = nextPlayoutHead(off(error), k_start, k_end, k_wall);
        EXPECT_QUANTITY_EQ(k_target + error + k_wall, next.position);
    }
}

TEST(NextPlayoutHeadTest, AboveTheSteerBoundItRunsFivePercentFasterOrSlower) {
    NanosecondI64 const error = k_delay_steer_ns + at(k_ms);
    PlayoutHead const behind = nextPlayoutHead(off(-error), k_start, k_end, k_wall);
    EXPECT_QUANTITY_EQ(k_target - error + at(10'500'000), behind.position);
    PlayoutHead const ahead = nextPlayoutHead(off(error), k_start, k_end, k_wall);
    EXPECT_QUANTITY_EQ(k_target + error + at(9'500'000), ahead.position);
    EXPECT_FALSE(behind.jumped);
    EXPECT_FALSE(ahead.jumped);
}

TEST(NextPlayoutHeadTest, OnlyAnErrorAboveTheResyncBoundJumpsToTheTarget) {
    PlayoutHead const inside = nextPlayoutHead(off(-k_delay_resync_ns), k_start, k_end, k_wall);
    EXPECT_FALSE(inside.jumped);
    EXPECT_QUANTITY_EQ(k_target - k_delay_resync_ns + at(10'500'000), inside.position);

    PlayoutHead const behind =
        nextPlayoutHead(off(-k_delay_resync_ns - at(1)), k_start, k_end, k_wall);
    EXPECT_TRUE(behind.jumped);
    EXPECT_QUANTITY_EQ(k_target, behind.position);
    EXPECT_QUANTITY_EQ(at(0), behind.since_jump);
}

TEST(NextPlayoutHeadTest, ASecondJumpWaitsForTheInterval) {
    PlayoutHead head = off(-2 * k_delay_resync_ns);
    head.jumped = true;
    head.since_jump = k_delay_resync_interval_ns - k_wall - at(1);
    PlayoutHead const early = nextPlayoutHead(head, k_start, k_end, k_wall);
    EXPECT_FALSE(early.jumped);
    EXPECT_QUANTITY_EQ(k_delay_resync_interval_ns - at(1), early.since_jump);
    EXPECT_QUANTITY_EQ(head.position + at(10'500'000), early.position);

    head.since_jump = k_delay_resync_interval_ns - k_wall;
    EXPECT_TRUE(nextPlayoutHead(head, k_start, k_end, k_wall).jumped);
}

TEST(NextPlayoutHeadTest, AStreamThatStopsGrowingHoldsTheHeadAtItsEnd) {
    PlayoutHead head = off(at(0));
    NanosecondI64 last = head.position;
    for (int i = 0; i < 100; ++i) {
        head = nextPlayoutHead(head, k_start, k_end, k_wall);
        EXPECT_GE(head.position, last) << "it never moves backwards";
        EXPECT_FALSE(head.jumped);
        last = head.position;
    }
    EXPECT_QUANTITY_EQ(k_end, head.position);
}

TEST(NextPlayoutHeadTest, AStreamOfOneWorldAndAStepWithoutTimeHoldTheHead) {
    PlayoutHead const one = nextPlayoutHead({k_start, {}, false}, k_start, k_start, k_wall);
    EXPECT_QUANTITY_EQ(k_start, one.position);
    PlayoutHead const still = nextPlayoutHead(off(-2 * k_delay_steer_ns), k_start, k_end, at(0));
    EXPECT_QUANTITY_EQ(off(-2 * k_delay_steer_ns).position, still.position);
}

TEST(NextPlayoutHeadTest, TheTargetOfAShortStreamIsItsStart) {
    NanosecondI64 const end = k_start + (k_delay_playout_ns / 2);
    PlayoutHead const next = nextPlayoutHead({k_start, {}, false}, k_start, end, k_wall);
    EXPECT_QUANTITY_EQ(k_start + k_wall, next.position);
}

// --- mergedChat ----------------------------------------------------------------------------------

ChatLineTag line(std::string text, std::int64_t received_at_ns) {
    ChatLineTag tag;
    tag.text = std::move(text);
    tag.received_at_ns = received_at_ns;
    return tag;
}

std::vector<std::string> texts(std::vector<ChatLineTag> const& lines) {
    std::vector<std::string> out;
    for (ChatLineTag const& l : lines) out.push_back(l.text);
    return out;
}

using Texts = std::vector<std::string>;

TEST(MergedChatTest, WithAnEmptyListTheOtherStays) {
    std::vector<ChatLineTag> const lines = {line("a", 1), line("b", 2)};
    EXPECT_TRUE(mergedChat({}, {}).empty());
    EXPECT_EQ(texts(mergedChat(lines, {})), (Texts{"a", "b"}));
    EXPECT_EQ(texts(mergedChat({}, lines)), (Texts{"a", "b"}));
}

TEST(MergedChatTest, OrdersByReceiveTimeAndPutsStreamedLinesFirstOnATie) {
    EXPECT_EQ(texts(mergedChat({line("s1", 1), line("s2", 5), line("s3", 5), line("s4", 9)},
                               {line("l1", 0), line("l2", 5), line("l3", 5), line("l4", 7)})),
              (Texts{"l1", "s1", "s2", "s3", "l2", "l3", "l4", "s4"}));
}

TEST(MergedChatTest, KeepsTheNewestLinesOfBoth) {
    std::vector<ChatLineTag> streamed;
    std::vector<ChatLineTag> live;
    auto const count = static_cast<std::int64_t>(k_max_chat_backlog);
    for (std::int64_t i = 0; i < count; ++i) {
        streamed.push_back(line("s" + std::to_string(i), 2 * i));
        live.push_back(line("l" + std::to_string(i), (2 * i) + 1));
    }
    std::vector<ChatLineTag> const merged = mergedChat(streamed, live);
    ASSERT_EQ(merged.size(), k_max_chat_backlog);
    EXPECT_EQ(merged.back().text, live.back().text);
    for (std::size_t i = 0; i < merged.size(); ++i) {
        EXPECT_EQ(merged[i].received_at_ns, count + static_cast<std::int64_t>(i));
    }
}

// --- DelayedSpool --------------------------------------------------------------------------------

// World n: two agents and a round, each moving by a known step per batch.
WorldState worldN(std::int64_t n) {
    WorldState w;
    w.tick = tickFromNanos(n * k_batch_ns);
    w.agents = {makeAgent(static_cast<double>(n) * 1000.0, 2000.0, 1),
                makeAgent(-500.0, static_cast<double>(n) * 400.0, 2)};
    ProjectileState p;
    p.spawn.id = 77;
    p.live.position = Vec3Point<ExactLength>{n * 200 * mm, 0 * mm, 1000 * mm};
    p.live.prev_position = p.live.position;
    w.projectiles = {p};
    return w;
}

// Where everything `world` holds is, by id.
std::set<std::vector<std::int64_t>> placesOf(std::vector<PlayerState> const& agents,
                                             std::vector<ProjectileState> const& projectiles) {
    std::set<std::vector<std::int64_t>> out;
    for (PlayerState const& a : agents) {
        out.insert({0, static_cast<std::int64_t>(a.spawn.agent_id),
                    toMillimeters(a.live.body.position.x), toMillimeters(a.live.body.position.z)});
    }
    for (ProjectileState const& p : projectiles) {
        out.insert({1, static_cast<std::int64_t>(p.spawn.id), toMillimeters(p.live.position.x),
                    toMillimeters(p.live.position.z)});
    }
    return out;
}

void expectShows(SessionView const& view, WorldState const& world) {
    EXPECT_EQ(view.world_tick, world.tick);
    EXPECT_EQ(placesOf(*view.others, *view.projectiles), placesOf(world.agents, world.projectiles));
}

// The host's side of a delayed stream: batches of five ticks from tick 0 on.
struct Source {
    std::uint64_t next_tick = 0;
    std::uint32_t generation = 0;
    SnapshotRecords records;

    DelayBatch batch(WorldState const& world, bool key = false,
                     std::vector<DelayMessage> messages = {}) {
        WorldPresentation const presentation;
        SnapshotRecords const target =
            snapshotRecords(world, k_delay_world_sections, &presentation);
        DelayBatch b;
        b.first_tick = next_tick;
        b.tick_count = k_delay_batch_max_ticks;
        b.map_generation = generation;
        b.key = key || next_tick == 0;
        b.world_delta = encodeRecordDelta(b.key ? SnapshotRecords{} : records, target,
                                          AgentEntryCoding::k_fields);
        b.messages = std::move(messages);
        next_tick += b.tick_count;
        records = target;
        return b;
    }
};

std::int64_t timeOf(std::int64_t n) { return n * k_batch_ns; }

DelayMessage message(std::uint8_t offset, std::vector<std::byte> datagram) {
    return DelayMessage{offset, std::move(datagram)};
}
std::vector<std::byte> chat(std::string text, ChatScope scope = ChatScope::k_all) {
    return encodeChatLine(ChatLine{1, scope, std::move(text), std::nullopt});
}
std::vector<std::byte> matchState(std::uint32_t mode_changes, std::uint8_t team_count = 3) {
    MatchStateData state;
    state.mode = ModeKind::k_ctf;
    state.team_count = team_count;
    state.round_index = 9;
    state.mode_changes = mode_changes;
    return encodeMatchState(state);
}
std::vector<std::byte> sessionInfo(std::string map_name) {
    SessionInfoData info;
    info.map_name = std::move(map_name);
    return encodeSessionInfo(info);
}

class DelayedSpoolTest : public ::testing::Test {
   protected:
    DelayedSpoolTest() { watch(); }

    // The client's live local player watches, or owes a team pick.
    void watch() {
        m_live.setWorld(WorldState{}, k_unspawned_agent_id, {}, ui::BodilessKind::k_watching,
                        k_spectator_team);
    }
    void chooseTeam() {
        m_live.setWorld(WorldState{}, k_unspawned_agent_id, {}, ui::BodilessKind::k_owed, 0);
    }

    // World n of the source, for n = the number of batches fed since its first.
    void feedNext(std::vector<DelayMessage> messages = {}, bool key = false) {
        std::int64_t const n =
            static_cast<std::int64_t>(m_source.next_tick) / k_delay_batch_max_ticks;
        m_spool.feed(m_source.batch(worldN(n), key, std::move(messages)));
    }
    void feedCount(int count) {
        for (int i = 0; i < count; ++i) feedNext();
    }

    SessionView publish(std::int64_t wall_ns = 0,
                        std::optional<PlaybackCommand> const& command = std::nullopt,
                        std::int64_t baseline = 0) {
        m_spool.publish(m_live.current(), command, baseline, at(wall_ns), k_now, &m_out, &m_sounds,
                        &m_scenes);
        return m_out.read();
    }
    PlaybackCommand command(PlaybackCommandKind kind, std::int64_t value_ns = 0) {
        return {++m_request, kind, value_ns};
    }
    // Plays until the head has reached the newest world.
    SessionView playToEnd(std::int64_t baseline = 0) {
        SessionView view = publish(k_batch_ns, std::nullopt, baseline);
        for (int i = 0; i < 100; ++i) view = publish(k_batch_ns, std::nullopt, baseline);
        return view;
    }
    // Rewinds to `t`, paused.
    SessionView rewindTo(std::int64_t t) {
        SessionView const view = publish(0, command(PlaybackCommandKind::k_jump_to, t));
        return view.replay_playback.paused
                   ? view
                   : publish(0, command(PlaybackCommandKind::k_toggle_pause));
    }

    Source m_source;
    DelayedSpool m_spool;
    SessionViewBuilder m_live;
    SnapshotBuffer<SessionView> m_out;
    SoundQueue m_sounds;
    SoundSceneQueue m_scenes;
    std::uint64_t m_request = 0;
};

TEST_F(DelayedSpoolTest, AKeyAndItsDeltasShowTheSourcesWorldAtEveryBatchsTime) {
    EXPECT_FALSE(m_spool.hasPicture());
    EXPECT_EQ(m_spool.bytes(), 0u);
    feedNext();
    EXPECT_TRUE(m_spool.hasPicture());
    EXPECT_GT(m_spool.bytes(), 0u);
    expectShows(publish(), worldN(0));
    feedCount(9);
    expectShows(playToEnd(), worldN(9));
    for (std::int64_t const n : {7, 1, 4, 0}) {
        SCOPED_TRACE(n);
        SessionView const view = rewindTo(timeOf(n));
        EXPECT_EQ(view.replay_playback.position_ns, timeOf(n));
        expectShows(view, worldN(n));
        EXPECT_EQ(m_spool.view().world_tick, view.world_tick);
    }
}

TEST_F(DelayedSpoolTest, TheHeadFollowsTheStreamAndNeverRunsPastItsNewestWorld) {
    feedNext();
    std::int64_t last = publish().replay_playback.position_ns;
    for (int batch = 1; batch < 60; ++batch) {
        feedNext();
        for (int step = 0; step < k_delay_batch_max_ticks; ++step) {
            PlaybackView const p = publish(k_physics_tick_ns).replay_playback;
            EXPECT_TRUE(p.at_live);
            EXPECT_EQ(p.end_ns, p.position_ns);
            EXPECT_GT(p.position_ns, last) << "the picture moves in every iteration";
            EXPECT_LE(p.position_ns, timeOf(batch));
            last = p.position_ns;
        }
    }
    std::int64_t const behind = timeOf(59) - last;
    EXPECT_LE(at(behind), k_delay_playout_ns + k_delay_steer_ns);
}

TEST_F(DelayedSpoolTest, AMessageShowsFromItsOwnTickOn) {
    feedNext();
    feedNext({message(0, chat("at its first tick")), message(3, chat("three ticks later"))});
    feedCount(3);
    (void)playToEnd();
    std::int64_t const said = timeOf(1) + (3 * k_physics_tick_ns);
    EXPECT_TRUE(rewindTo(timeOf(1) - 1).chat->empty());
    EXPECT_EQ(texts(*rewindTo(said - 1).chat), Texts{"at its first tick"});
    EXPECT_EQ(texts(*rewindTo(said).chat), (Texts{"at its first tick", "three ticks later"}));
}

TEST_F(DelayedSpoolTest, ABatchThatDoesNotContinueTheStreamIsDroppedWhole) {
    m_source.next_tick = 5;
    m_spool.feed(m_source.batch(worldN(1)));  // no key came before it
    EXPECT_FALSE(m_spool.hasPicture());
    m_source = {};
    feedCount(3);
    std::size_t const bytes = m_spool.bytes();
    (void)m_source.batch(worldN(3));  // lost on the way
    feedNext({message(0, chat("after a gap"))});
    EXPECT_EQ(m_spool.bytes(), bytes);
    expectShows(playToEnd(), worldN(2));

    std::uint64_t const world_epoch = m_spool.view().world_epoch;
    feedNext({}, /*key=*/true);
    feedNext();
    EXPECT_GT(m_spool.bytes(), bytes);
    SessionView const later = playToEnd();
    expectShows(later, worldN(6));
    EXPECT_EQ(later.world_epoch, world_epoch) << "the key continues the stream";
    EXPECT_TRUE(later.chat->empty());
    expectShows(rewindTo(timeOf(5)), worldN(5));
    expectShows(rewindTo(timeOf(1)), worldN(1));
}

TEST_F(DelayedSpoolTest, ABatchOfAnotherMapWithoutAKeyIsDropped) {
    feedCount(3);
    std::size_t const bytes = m_spool.bytes();
    DelayBatch other = m_source.batch(worldN(3));
    other.map_generation = 1;
    m_spool.feed(other);
    EXPECT_EQ(m_spool.bytes(), bytes);
}

TEST_F(DelayedSpoolTest, ATickNoRecordingTimeCanHoldIsDropped) {
    std::uint64_t const last = static_cast<std::uint64_t>(std::numeric_limits<std::int64_t>::max() /
                                                          k_physics_tick_ns / 2);
    for (std::uint64_t const tick : {last + 1, std::numeric_limits<std::uint64_t>::max()}) {
        m_source.next_tick = tick;
        m_spool.feed(m_source.batch(worldN(0), /*key=*/true));
        EXPECT_FALSE(m_spool.hasPicture()) << tick;
    }
    m_source.next_tick = last;
    m_spool.feed(m_source.batch(worldN(0), /*key=*/true));
    EXPECT_TRUE(m_spool.hasPicture());
}

TEST_F(DelayedSpoolTest, ACorruptWorldThrowsAndLeavesTheStreamAsItWas) {
    feedCount(2);
    std::size_t const bytes = m_spool.bytes();
    DelayBatch const good = m_source.batch(worldN(2));
    DelayBatch corrupt = good;
    corrupt.world_delta.resize(corrupt.world_delta.size() / 2);
    corrupt.messages = {message(0, chat("with a corrupt world"))};
    EXPECT_THROW(m_spool.feed(corrupt), std::runtime_error);
    corrupt.key = true;
    corrupt.map_generation = 1;
    EXPECT_THROW(m_spool.feed(corrupt), std::runtime_error);
    EXPECT_EQ(m_spool.bytes(), bytes);

    m_spool.feed(good);
    feedNext();
    expectShows(playToEnd(), worldN(3));
    SessionView const view = rewindTo(timeOf(2));
    expectShows(view, worldN(2));
    EXPECT_TRUE(view.chat->empty());
}

TEST_F(DelayedSpoolTest, AWorldTickOutsideTheWiresRangeThrowsAndLeavesTheStreamAsItWas) {
    for (std::int64_t const tick : {std::int64_t{-1}, k_max_wire_time_ns + 1}) {
        SCOPED_TRACE(tick);
        m_source = {};
        m_spool.reset();
        for (std::int64_t n = 0; n < 4; ++n) {  // a key, then deltas
            SCOPED_TRACE(n);
            WorldState bad = worldN(n);
            bad.tick = tickFromNanos(tick);
            Source forger = m_source;
            bool const picture = m_spool.hasPicture();
            std::size_t const bytes = m_spool.bytes();
            EXPECT_THROW(m_spool.feed(forger.batch(bad)), std::runtime_error);
            EXPECT_EQ(m_spool.hasPicture(), picture);
            EXPECT_EQ(m_spool.bytes(), bytes);
            feedNext();
            EXPECT_TRUE(m_spool.hasPicture());
            EXPECT_GT(m_spool.bytes(), bytes);
        }
        expectShows(playToEnd(), worldN(3));
    }
}

// --- a new stream --------------------------------------------------------------------------------

TEST_F(DelayedSpoolTest, AnotherMapsKeyGoesOnAtItsWorldAlsoFromARewind) {
    for (bool const rewound : {false, true}) {
        SCOPED_TRACE(rewound);
        m_source = {};
        m_spool.reset();
        feedNext({message(0, sessionInfo("old"))});
        feedCount(9);
        (void)playToEnd();
        if (rewound) ASSERT_FALSE(rewindTo(timeOf(2)).replay_playback.at_live);
        SessionView const before = publish();
        EXPECT_EQ(before.session.map_name, "old");

        m_source.generation = 1;
        std::int64_t const start = static_cast<std::int64_t>(m_source.next_tick);
        WorldState fresh = worldN(0);  // the new map's clock starts over
        fresh.agents.pop_back();
        m_spool.feed(m_source.batch(fresh, /*key=*/true, {message(0, sessionInfo("new"))}));
        SessionView const after = publish();
        expectShows(after, fresh);
        EXPECT_EQ(after.session.map_name, "new");
        EXPECT_TRUE(after.replay_playback.at_live) << "a new stream leaves a rewind";
        EXPECT_FALSE(after.replay_playback.paused);
        EXPECT_EQ(after.replay_playback.start_ns, start * k_physics_tick_ns);
        EXPECT_GT(after.world_epoch, before.world_epoch);
        EXPECT_GT(after.round_epoch, before.round_epoch);
    }
}

TEST_F(DelayedSpoolTest, AKeyBeforeTheEndOfTheLastBatchStartsANewStream) {
    feedCount(10);
    SessionView const before = publish();
    m_source.next_tick -= 1;
    m_spool.feed(m_source.batch(worldN(4), /*key=*/true));
    SessionView const after = publish();
    expectShows(after, worldN(4));
    EXPECT_EQ(after.replay_playback.start_ns, timeOf(10) - k_physics_tick_ns);
    EXPECT_GT(after.world_epoch, before.world_epoch);
}

TEST_F(DelayedSpoolTest, AfterAResetAStreamOfEarlierTimesPlays) {
    m_source.next_tick = 5000;
    m_spool.feed(m_source.batch(worldN(3), /*key=*/true));
    m_spool.feed(m_source.batch(worldN(4)));
    (void)playToEnd();
    SessionView const before = rewindTo(5000 * k_physics_tick_ns);
    ASSERT_FALSE(before.replay_playback.at_live);
    m_spool.reset();
    EXPECT_FALSE(m_spool.hasPicture());
    EXPECT_EQ(m_spool.bytes(), 0u);
    m_source = {};
    feedNext();
    SessionView const after = publish();
    expectShows(after, worldN(0));
    EXPECT_TRUE(after.replay_playback.at_live) << "the rewind is forgotten";
    EXPECT_GT(after.round_epoch, before.round_epoch);
    EXPECT_GT(after.world_epoch, before.world_epoch);
}

// --- epochs --------------------------------------------------------------------------------------

TEST_F(DelayedSpoolTest, TheFirstPublishExceedsTheLiveViewsEpochs) {
    for (int i = 0; i < 7; ++i) m_live.resetWorld();
    for (int i = 0; i < 5; ++i) m_live.resetRounds();
    feedNext();
    SessionView const first = publish();
    EXPECT_GT(first.world_epoch, m_live.current().world_epoch);
    EXPECT_GT(first.round_epoch, m_live.current().round_epoch);
    feedNext();
    SessionView const second = publish(k_physics_tick_ns);
    EXPECT_EQ(second.world_epoch, first.world_epoch);
    EXPECT_EQ(second.round_epoch, first.round_epoch) << "ordinary play changes nothing";
}

TEST_F(DelayedSpoolTest, ARewindAndAJumpOfTheHeadRaiseTheRoundEpochAlone) {
    feedCount(20);
    SessionView const start = publish(k_physics_tick_ns);
    std::uint64_t last = start.round_epoch;
    auto const expect_raised = [&](SessionView const& view, char const* what) {
        EXPECT_GT(view.round_epoch, last) << what;
        EXPECT_EQ(view.world_epoch, start.world_epoch) << what;
        last = view.round_epoch;
    };
    feedCount(20);
    SessionView jumped = publish(600 * k_ms);  // far enough from the last jump
    expect_raised(jumped, "the head jumps to the target");
    EXPECT_TRUE(jumped.replay_playback.at_live);

    expect_raised(publish(0, command(PlaybackCommandKind::k_jump_to, timeOf(10))), "entering");
    expect_raised(publish(0, command(PlaybackCommandKind::k_jump_by, -timeOf(3))), "moving in it");
    SessionView const back =
        publish(0, command(PlaybackCommandKind::k_jump_to, std::int64_t{1} << 60));
    EXPECT_TRUE(back.replay_playback.at_live);
    expect_raised(back, "leaving");
}

// --- commands ------------------------------------------------------------------------------------

TEST_F(DelayedSpoolTest, AWatchingViewerRewindsPausesAndReturnsToTheHead) {
    feedCount(40);
    SessionView view = publish(600 * k_ms);
    PlaybackView const head = view.replay_playback;
    EXPECT_TRUE(head.active && head.live && head.at_live);
    EXPECT_EQ(head.start_ns, 0);

    view = publish(0, command(PlaybackCommandKind::k_jump_by, -500 * k_ms));
    EXPECT_TRUE(view.replay_playback.active && view.replay_playback.live);
    EXPECT_FALSE(view.replay_playback.at_live);
    EXPECT_EQ(view.replay_playback.end_ns, head.end_ns) << "the timeline ends at the viewer's now";
    EXPECT_EQ(view.replay_playback.position_ns, head.end_ns - (500 * k_ms));

    view = publish(0, command(PlaybackCommandKind::k_toggle_pause));
    std::int64_t const paused_at = view.replay_playback.position_ns;
    feedCount(2);
    view = publish(100 * k_ms);
    EXPECT_TRUE(view.replay_playback.paused);
    EXPECT_EQ(view.replay_playback.position_ns, paused_at);
    EXPECT_GT(view.replay_playback.end_ns, head.end_ns) << "now runs on";

    view = publish(0, command(PlaybackCommandKind::k_slower));
    EXPECT_LT(view.replay_playback.percent, 100);

    view = publish(0, command(PlaybackCommandKind::k_jump_to, std::int64_t{1} << 60));
    EXPECT_TRUE(view.replay_playback.at_live);
    EXPECT_FALSE(view.replay_playback.paused);
    EXPECT_EQ(view.replay_playback.percent, 100);
    EXPECT_EQ(view.replay_playback.position_ns, view.replay_playback.end_ns);
}

TEST_F(DelayedSpoolTest, AViewerWhoIsNotWatchingStaysAtTheHeadWithItsLiveSelf) {
    feedNext({message(0, matchState(0)), message(0, sessionInfo("delayed map"))});
    feedCount(39);
    chooseTeam();
    MatchViewState match;
    match.mode = ModeKind::k_tdm;
    m_live.setMatch(match);
    m_live.setSession(SessionInfo{.map_name = "live map"}, 4);
    SessionView const head = publish(600 * k_ms);
    SessionView const view = publish(0, command(PlaybackCommandKind::k_jump_by, -500 * k_ms));
    EXPECT_FALSE(view.replay_playback.active);
    EXPECT_EQ(view.world_tick, head.world_tick) << "the command is ignored";
    EXPECT_FALSE(view.others->empty()) << "the delayed match lies under the team screen";
    EXPECT_EQ(view.local.bodiless_kind, ui::BodilessKind::k_owed);
    EXPECT_EQ(view.local.server_team, 0);
    EXPECT_EQ(view.match.mode, ModeKind::k_tdm);
    EXPECT_EQ(view.team_count, 4);
    EXPECT_EQ(view.session.map_name, "delayed map") << "the map is the stream's";
}

TEST_F(DelayedSpoolTest, AWatchingViewerSeesTheStreamedMatch) {
    feedNext({message(0, matchState(0))});
    m_live.setSession(SessionInfo{}, 4);
    SessionView const view = publish();
    EXPECT_EQ(view.local.bodiless_kind, ui::BodilessKind::k_watching);
    EXPECT_EQ(view.local.server_team, k_spectator_team);
    EXPECT_EQ(view.match.mode, ModeKind::k_ctf);
    EXPECT_EQ(view.match.round_index, 9u);
    EXPECT_EQ(view.team_count, 3);
}

TEST_F(DelayedSpoolTest, StoppingToWatchLeavesTheRewind) {
    feedCount(40);
    (void)publish(600 * k_ms);
    TickPoint const now = publish().world_tick;
    ASSERT_FALSE(rewindTo(timeOf(3)).replay_playback.at_live);
    chooseTeam();
    SessionView const view = publish();
    EXPECT_FALSE(view.replay_playback.active);
    EXPECT_EQ(view.world_tick, now);
}

// --- what stays live -----------------------------------------------------------------------------

TEST_F(DelayedSpoolTest, TheLiveFieldsAreTheLiveViewsAndTheRestStaysEmpty) {
    m_live.setPing(NetworkPing{true, 42.0});
    m_live.setConnectProgress(ConnectProgress{.connected = true, .hellos_sent = 5});
    replay::Status status;
    status.saves = 3;
    m_live.setReplayStatus(status);
    m_live.setLocalDeath(LocalDeathView{.count = 2});
    m_live.setForcedTeamMoves(6);
    m_live.setRespawnRefusals(7);
    m_live.setKillCam(KillCamView{.ends = 8});
    m_live.setHighlight(HighlightView{.ends = 9});
    m_live.setDelay(DelayView{.delayed = true, .delay_s = 60, .starts_at_ns = 77});
    m_live.setRewindFirstTick(tickFromNanos(5));
    m_live.setConfirmedHit(5, false);
    PollState poll;
    poll.vote = VotePoll{.question = "restart"};
    m_live.setPoll(poll, 5);
    feedCount(20);
    for (bool const watching : {true, false}) {
        SCOPED_TRACE(watching);
        watching ? watch() : chooseTeam();
        SessionView const view = publish(k_physics_tick_ns);
        EXPECT_TRUE(view.ping.available);
        EXPECT_EQ(view.ping.rtt_ms, 42.0);
        EXPECT_TRUE(view.connect.connected);
        EXPECT_EQ(view.connect.hellos_sent, 5u);
        EXPECT_EQ(view.replay_status.saves, 3u);
        EXPECT_EQ(view.local_death.count, 2u);
        EXPECT_EQ(view.local.forced_team_moves, 6u);
        EXPECT_EQ(view.local.respawn_refusals, 7u);
        EXPECT_FALSE(view.killcam.active);
        EXPECT_EQ(view.killcam.ends, 8u);
        EXPECT_FALSE(view.highlight.active);
        EXPECT_EQ(view.highlight.ends, 9u);
        EXPECT_EQ(view.delay, (DelayView{.delayed = true, .delay_s = 60}));
        EXPECT_FALSE(view.poll.state.vote.has_value());
        EXPECT_FALSE(view.hit.available);
        EXPECT_FALSE(view.rewind_first_tick.has_value());
    }
}

TEST_F(DelayedSpoolTest, TheChatIsTheStreamsAndTheLiveLinesInReceiveOrder) {
    feedNext({message(0, chat("streamed first"))});
    feedNext({message(0, chat("streamed second"))});
    feedCount(8);
    // At world 5 the two streamed lines are 250 and 200 ms old.
    (void)playToEnd();
    m_live.setChat({line("live", k_now - (220 * k_ms))});
    SessionView const view = rewindTo(timeOf(5));
    EXPECT_EQ(texts(*view.chat), (Texts{"streamed first", "live", "streamed second"}));
    chooseTeam();
    EXPECT_EQ(publish().chat->size(), 3u) << "also for a viewer who is not watching";
}

TEST_F(DelayedSpoolTest, TheStreamsTeamLinesShowOnlyToAWatchingViewer) {
    feedNext({message(0, chat("streamed to all")),
              message(1, chat("streamed to a team", ChatScope::k_team))});
    feedCount(9);
    ChatLineTag live_team = line("live to the team", k_now + 1);
    live_team.scope = ChatScope::k_team;
    m_live.setChat({line("live to all", k_now), live_team});
    (void)playToEnd();
    EXPECT_EQ(texts(*publish().chat),
              (Texts{"streamed to all", "streamed to a team", "live to all", "live to the team"}));
    chooseTeam();
    EXPECT_EQ(texts(*publish().chat),
              (Texts{"streamed to all", "live to all", "live to the team"}));
    watch();
    EXPECT_EQ(publish().chat->size(), 4u) << "watching again it has them all";
}

TEST_F(DelayedSpoolTest, ModeChangesFollowTheStreamAndNeverFall) {
    m_live.setModeChanges(4);
    feedNext({message(0, matchState(5))});
    feedCount(9);
    feedNext({message(0, matchState(9))});
    feedCount(9);
    std::int64_t const baseline = 3;
    EXPECT_EQ(publish(0, std::nullopt, baseline).local.mode_changes, 4u)
        << "the live count on the first publish, above the stream's 2";
    m_live.setModeChanges(0);
    EXPECT_EQ(publish(0, std::nullopt, baseline).local.mode_changes, 4u);
    EXPECT_EQ(playToEnd(baseline).local.mode_changes, 6u);
    SessionView const rewound =
        publish(0, command(PlaybackCommandKind::k_jump_to, timeOf(2)), baseline);
    ASSERT_FALSE(rewound.replay_playback.at_live);
    EXPECT_EQ(rewound.local.mode_changes, 6u) << "a rewind before the change takes nothing back";
    EXPECT_EQ(publish(0, std::nullopt, /*baseline=*/50).local.mode_changes, 6u);

    m_spool.reset();
    m_source = {};
    feedNext({message(0, matchState(5))});
    EXPECT_EQ(publish(0, std::nullopt, baseline).local.mode_changes, 2u)
        << "a reset counts from the live view and the stream again";
}

// The stream is a restarted host's, which counts from 0 again.
TEST_F(DelayedSpoolTest, ABaselineBelowZeroAddsTheChangesOfTheHostBefore) {
    std::int64_t const baseline = -2;
    m_live.setModeChanges(2);
    feedNext({message(0, matchState(0))});
    feedCount(9);
    feedNext({message(0, matchState(1))});
    feedCount(9);
    EXPECT_EQ(publish(0, std::nullopt, baseline).local.mode_changes, 2u);
    EXPECT_EQ(playToEnd(baseline).local.mode_changes, 3u);
    SessionView const rewound =
        publish(0, command(PlaybackCommandKind::k_jump_to, timeOf(2)), baseline);
    ASSERT_FALSE(rewound.replay_playback.at_live);
    EXPECT_EQ(rewound.local.mode_changes, 3u) << "a rewind before the change takes nothing back";
    EXPECT_EQ(publish(0, std::nullopt, /*baseline=*/0).local.mode_changes, 3u)
        << "nor does a higher baseline";
}

TEST_F(DelayedSpoolTest, WithoutAMatchStateInTheStreamTheModeChangesStay) {
    m_live.setModeChanges(4);
    feedCount(10);
    EXPECT_EQ(publish(0, std::nullopt, /*baseline=*/-3).local.mode_changes, 4u);
    m_live.setModeChanges(0);
    EXPECT_EQ(publish(0, std::nullopt, /*baseline=*/-9).local.mode_changes, 4u);
    EXPECT_EQ(playToEnd(/*baseline=*/2).local.mode_changes, 4u);
}

// --- the memory bound ----------------------------------------------------------------------------

// Tiny deltas over a big world, never another key: the kept stream stays bounded and plays on.
TEST_F(DelayedSpoolTest, TinyDeltasOverABigWorldStayWithinTheBound) {
    WorldState big = worldN(0);
    for (std::uint64_t id = 1000; id < 6'000; ++id) {
        ProjectileState p = big.projectiles.front();
        p.spawn.id = id;
        big.projectiles.push_back(p);
    }
    m_spool.feed(m_source.batch(big));
    std::size_t const world_bytes = m_spool.bytes();
    ASSERT_GT(world_bytes, k_delay_segment_max_bytes / 32) << "setup: the world is big";
    DelayBatch const delta = m_source.batch(big);
    ASSERT_LT(delta.world_delta.size(), world_bytes / 5) << "setup: the deltas are tiny";
    m_spool.feed(delta);

    std::uint64_t const world_epoch = publish(k_batch_ns).world_epoch;
    ASSERT_FALSE(publish(0, command(PlaybackCommandKind::k_jump_to, 0)).replay_playback.at_live);
    SessionView view = publish(0, command(PlaybackCommandKind::k_toggle_pause));
    ASSERT_EQ(view.replay_playback.position_ns, 0);
    int drops = 0;
    DelayBatch next = delta;
    for (int i = 0; i < 20'000 && drops < 1; ++i) {
        next.first_tick += next.tick_count;
        std::size_t const before = m_spool.bytes();
        m_spool.feed(next);
        ASSERT_LE(m_spool.bytes(), k_delay_spool_max_bytes);
        if (m_spool.bytes() >= before) continue;
        ++drops;
        EXPECT_LE(m_spool.bytes(), k_delay_spool_kept_bytes);
        std::uint64_t const round_epoch = m_spool.view().round_epoch;
        view = publish();
        PlaybackView const p = view.replay_playback;
        EXPECT_GT(p.start_ns, 0);
        EXPECT_EQ(p.position_ns, p.start_ns) << "the rewind goes on at the oldest world kept";
        EXPECT_FALSE(p.at_live);
        EXPECT_EQ(view.others->size(), big.agents.size());
        EXPECT_EQ(view.projectiles->size(), big.projectiles.size());
        EXPECT_GT(view.round_epoch, round_epoch);
        EXPECT_EQ(view.world_epoch, world_epoch);
    }
    EXPECT_EQ(drops, 1) << "the stream never reached the bound";
}

TEST_F(DelayedSpoolTest, EveryKeptRecordCountsItsOverhead) {
    feedNext();
    std::size_t const before = m_spool.bytes();
    EXPECT_GE(before, k_delay_record_overhead_bytes);
    feedNext(std::vector<DelayMessage>(k_max_delay_batch_messages, message(0, {})));
    EXPECT_GE(m_spool.bytes() - before, k_max_delay_batch_messages * k_delay_record_overhead_bytes);
}

// The same bound when messages, not worlds, fill the stream.
TEST_F(DelayedSpoolTest, AFloodOfMessagesStaysWithinTheBound) {
    feedNext();
    std::vector<DelayMessage> const flood(k_max_delay_batch_messages,
                                          message(0, std::vector<std::byte>(2000, std::byte{0})));
    int drops = 0;
    for (int i = 0; i < 1000 && drops < 1; ++i) {
        std::size_t const before = m_spool.bytes();
        feedNext(flood);
        ASSERT_LE(m_spool.bytes(), k_delay_spool_max_bytes);
        if (m_spool.bytes() < before) {
            ++drops;
            EXPECT_LE(m_spool.bytes(), k_delay_spool_kept_bytes);
        }
    }
    EXPECT_EQ(drops, 1) << "the stream never reached the bound";
    std::int64_t const newest =
        static_cast<std::int64_t>(m_source.next_tick) / k_delay_batch_max_ticks - 1;
    expectShows(playToEnd(), worldN(newest));
}

}  // namespace
}  // namespace unbound
