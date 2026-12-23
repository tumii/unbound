/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <thread>
#include <vector>

#include "src/unbound/audio/sound_cues.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/game_events.hpp"
#include "src/unbound/net/loopback_link.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/session/replay_thread.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_identity.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// Replay-playback smoke: a low server file recorded from a GameHost with two bots, played by
// runReplayThread under commands. Wall-time assertions are loose: order and direction only.
namespace unbound {
namespace {

namespace fs = std::filesystem;
using namespace std::chrono_literals;

constexpr std::int64_t k_now = 1'700'000'000;

std::vector<std::byte> readFile(fs::path const& path) {
    std::ifstream in(path, std::ios::binary);
    std::vector<char> const chars{std::istreambuf_iterator<char>(in),
                                  std::istreambuf_iterator<char>()};
    std::vector<std::byte> bytes(chars.size());
    for (std::size_t i = 0; i < chars.size(); ++i) bytes[i] = static_cast<std::byte>(chars[i]);
    return bytes;
}

replay::DecodedReplay recordLowServerFile() {
    fs::path const dir = fs::path(::testing::TempDir()) / "replay_thread_smoke_test";
    fs::remove_all(dir);
    LoopbackLink link;
    GameHost host(
        makeFlatMap(), WorldState{}, &link.server(),
        [](Loadout const&, double x, double y) { return makeAgent(x, y, 0); }, 256, 5);
    (void)host.addBot(makeAgent(-1500.0, 5000.0, 0, suit::SuitType::k_heavy));
    (void)host.addBot(makeAgent(1500.0, 5000.0, 0, suit::SuitType::k_light));

    replay::Settings settings;
    settings.fidelity = replay::Fidelity::k_low;
    settings.record_on_start = true;
    settings.directory = dir;
    replay::RecordingSession session(replay::Role::k_server, settings);
    host.setRecordFeed(true);
    session.beginMap("flat", k_now);
    for (std::int64_t n = 0; n < 3 * replay::k_keyframe_period_ticks; ++n) {
        link.advance();
        host.poll();
        host.tick();
        std::vector<std::vector<std::byte>> const feed = host.takeRecordFeed();
        session.serverTick(host.state(), host.lastAppliedInput(), feed);
    }
    std::optional<std::string> const name = session.stop();
    EXPECT_TRUE(name.has_value());
    return replay::decodeReplay(readFile(dir / name.value_or("")));
}

struct Player {
    SnapshotBuffer<SessionView> views;
    SnapshotBuffer<PlaybackCommand> commands;
    SoundQueue sounds;
    SoundSceneQueue loops;
    std::uint64_t next_request = 1;

    [[nodiscard]] PlaybackView playback() const { return views.readShared()->replay_playback; }

    void send(PlaybackCommandKind kind, std::int64_t ns = 0) {
        commands.publish(PlaybackCommand{next_request++, kind, ns});
    }

    // Polls the published playback until `done` holds (generous timeout for loaded CI).
    [[nodiscard]] bool waitFor(std::function<bool(PlaybackView const&)> const& done) const {
        auto const deadline = std::chrono::steady_clock::now() + 20s;
        while (std::chrono::steady_clock::now() < deadline) {
            PlaybackView const p = playback();
            if (p.active && done(p)) return true;
            std::this_thread::sleep_for(2ms);
        }
        return false;
    }
};

std::vector<std::int64_t> agentPositions(std::vector<PlayerState> const& agents) {
    std::vector<std::int64_t> out;
    for (PlayerState const& a : agents) {
        out.push_back(static_cast<std::int64_t>(a.spawn.agent_id));
        out.push_back(toMillimeters(a.live.body.position.x));
        out.push_back(toMillimeters(a.live.body.position.y));
        out.push_back(toMillimeters(a.live.body.position.z));
    }
    return out;
}

// The published others (a spectator view: every agent) match the reader's world at the published
// position.
void expectWorldMatchesReader(SessionView const& view, replay::ReplayReader* reader) {
    WorldState const world = reader->worldAt(NanosecondI64{view.replay_playback.position_ns * ns});
    std::vector<PlayerState> expected = world.agents;
    EXPECT_EQ(agentPositions(*view.others), agentPositions(expected));
}

TEST(ReplayThreadSmokeTest, PlaysPausesJumpsAndRunsBackward) {
    replay::DecodedReplay const file = recordLowServerFile();
    ASSERT_FALSE(file.records.empty());
    replay::ReplayReader check(file);
    std::int64_t const start = toNanos(check.start());
    std::int64_t const end = toNanos(check.end());
    ASSERT_LT(start, end);

    Player player;
    std::jthread thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), replay::ReplayReader(file), "smoke.replay.ubd",
                        &player.views, &player.commands, &player.sounds, &player.loops);
    });

    // Plays forward from start at 100 %.
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.position_ns > p.start_ns; }));
    {
        PlaybackView const p = player.playback();
        EXPECT_EQ(p.file_name, "smoke.replay.ubd");
        EXPECT_EQ(p.start_ns, start);
        EXPECT_EQ(p.end_ns, end);
        EXPECT_EQ(p.percent, 100);
        EXPECT_FALSE(p.paused);
    }
    expectWorldMatchesReader(*player.views.readShared(), &check);

    // Pause holds the position.
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.paused; }));
    std::int64_t const held = player.playback().position_ns;
    std::this_thread::sleep_for(200ms);
    EXPECT_EQ(player.playback().position_ns, held);
    EXPECT_TRUE(player.playback().paused);

    // Jump to the end keeps the pause.
    player.send(PlaybackCommandKind::k_jump_to, end);
    ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.position_ns == end; }));
    EXPECT_TRUE(player.playback().paused);
    expectWorldMatchesReader(*player.views.readShared(), &check);

    // Slower until the speed is negative: from 100 that is 100 / k_speed_step_percent presses.
    for (int i = 0; i < 100 / replay::k_speed_step_percent; ++i) {
        int const before = player.playback().percent;
        player.send(PlaybackCommandKind::k_slower);
        ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.percent < before; }));
    }
    EXPECT_LT(player.playback().percent, 0);
    EXPECT_EQ(player.playback().position_ns, end);

    // Unpaused at the end with a negative speed, it runs backward.
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(
        player.waitFor([&](PlaybackView const& p) { return !p.paused && p.position_ns < end; }));
    std::int64_t const first = player.playback().position_ns;
    ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.position_ns < first; }));
    expectWorldMatchesReader(*player.views.readShared(), &check);

    thread.request_stop();
}

// A file built record by record (steps 3 to 5 in isolation from GameHost): 61 keys a second apart
// over [k_t0, k_t0 + 60 s] with agent 1 jetting along +x (1 m/s) and agent 2 still, the viewer
// agent 1 in every keyframe group, a fire every 100 ms alternating owners 1 and 2, roster, stats,
// spawn markers and session info first at 20 s, chat lines at 5 s, 35 s and 40 s and a match event
// at 45 s.
constexpr std::int64_t k_s = 1'000'000'000;
constexpr std::int64_t k_t0 = 1 * k_s;
constexpr std::int64_t k_file_s = 60;
constexpr std::int64_t k_fire_period_ns = 100'000'000;
constexpr std::uint64_t k_viewer_id = 1;
constexpr std::uint64_t k_other_id = 2;

replay::Record rec(replay::RecordKind kind, std::int64_t time_ns, std::vector<std::byte> payload) {
    return replay::Record{kind, NanosecondI64{time_ns * ns}, std::move(payload)};
}

WorldState syntheticWorld(std::int64_t second) {
    WorldState w;
    w.tick = tickFromNanos(second * k_s);
    PlayerState mover = makeAgent(static_cast<double>(second) * 1000.0, 5000.0, k_viewer_id);
    mover.live.body.jetting = true;
    w.agents = {mover, makeAgent(-3000.0, 5000.0, k_other_id)};
    return w;
}

std::vector<std::byte> fireAt(std::int64_t time_ns, std::uint64_t owner) {
    NetGameEvent e;
    e.kind = NetEventKind::k_fire;
    e.tick = tickFromNanos(time_ns - k_t0);
    e.owner = owner;
    e.projectile_id = static_cast<std::uint64_t>(time_ns);
    return encodeGameEvents({e});
}

replay::DecodedReplay syntheticFile() {
    constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
    std::vector<replay::Record> records;
    for (std::int64_t n = 0; n <= k_file_s; ++n) {
        std::int64_t const t = k_t0 + (n * k_s);
        records.push_back(rec(replay::RecordKind::k_world_key, t,
                              serializeWorldState(syntheticWorld(n), k_sections)));
        std::vector<std::byte> viewer(8);
        viewer[0] = static_cast<std::byte>(k_viewer_id);
        records.push_back(rec(replay::RecordKind::k_viewer, t, viewer));
        if (n == 20) {
            records.push_back(
                rec(replay::RecordKind::k_message, t,
                    encodeRoster({AgentIdentity{.agent_id = k_viewer_id, .name = "ada"}})));
            records.push_back(
                rec(replay::RecordKind::k_message, t, encodeStats({ScoreEntryData{k_viewer_id}})));
            records.push_back(rec(replay::RecordKind::k_message, t,
                                  encodeSpawnMarkers({SpawnMarkerEntryData{k_viewer_id}})));
            SessionInfoData info;
            info.map_name = "arena";
            records.push_back(rec(replay::RecordKind::k_message, t, encodeSessionInfo(info)));
        }
        if (n == 5 || n == 35 || n == 40) {
            std::string const text = "line " + std::to_string(n);
            records.push_back(rec(replay::RecordKind::k_message, t,
                                  encodeChatLine(ChatLine{k_other_id, ChatScope::k_all, text})));
        }
        if (n == 45) {
            MatchEventData event;
            event.subject_agent = k_other_id;
            records.push_back(rec(replay::RecordKind::k_message, t, encodeMatchEvent(event)));
        }
        if (n == k_file_s) break;
        for (std::int64_t f = 0; f < k_s / k_fire_period_ns; ++f) {
            std::int64_t const ft = t + (f * k_fire_period_ns) + (k_fire_period_ns / 2);
            records.push_back(rec(replay::RecordKind::k_message, ft,
                                  fireAt(ft, f % 2 == 0 ? k_viewer_id : k_other_id)));
        }
    }
    std::vector<std::byte> bytes = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_low, "flat", 0});
    for (replay::Record const& r : records) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return replay::decodeReplay(bytes);
}

// A replay thread over the synthetic file, stopped and joined on destruction.
struct SyntheticPlayer {
    Player player;
    std::jthread thread;

    SyntheticPlayer()
        : thread([this](std::stop_token stop) {
              runReplayThread(std::move(stop), replay::ReplayReader(syntheticFile()),
                              "synthetic.replay.ubd", &player.views, &player.commands,
                              &player.sounds, &player.loops);
          }) {}

    // Toggles pause (from playing) and jumps to `seconds` into the file.
    void pauseAt(std::int64_t seconds) {
        player.send(PlaybackCommandKind::k_toggle_pause);
        EXPECT_TRUE(player.waitFor([](PlaybackView const& p) { return p.paused; }));
        jumpTo(seconds);
    }

    // Jumps to `seconds` into the file; returns once a view at or past it is published.
    void jumpTo(std::int64_t seconds) {
        std::int64_t const target = k_t0 + (seconds * k_s);
        player.send(PlaybackCommandKind::k_jump_to, target);
        EXPECT_TRUE(player.waitFor([&](PlaybackView const& p) {
            return p.paused ? p.position_ns == target
                            : (p.percent > 0 ? p.position_ns >= target : p.position_ns <= target);
        }));
    }

    void setPercent(int percent) {
        while (player.playback().percent != percent) {
            int const before = player.playback().percent;
            player.send(before < percent ? PlaybackCommandKind::k_faster
                                         : PlaybackCommandKind::k_slower);
            EXPECT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.percent != before; }));
        }
    }

    [[nodiscard]] std::shared_ptr<SessionView const> view() const {
        return player.views.readShared();
    }
};

std::vector<std::string> chatTexts(SessionView const& view) {
    std::vector<std::string> out;
    for (ChatLineTag const& line : *view.chat) out.push_back(line.text);
    return out;
}

PlayerState const* agentIn(SessionView const& view, std::uint64_t id) {
    for (PlayerState const& a : *view.others) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

TEST(ReplayThreadSmokeTest, SoundsCarryTheViewersOriginAndTheSceneCarriesTheSpeed) {
    SyntheticPlayer s;
    ASSERT_TRUE(s.player.waitFor([](PlaybackView const& p) { return p.position_ns > k_t0 + k_s; }));
    std::vector<SoundEvent> const forward = s.player.sounds.drain();
    ASSERT_FALSE(forward.empty());
    bool local = false;
    bool remote = false;
    for (SoundEvent const& e : forward) {
        EXPECT_EQ(e.kind, SoundKind::k_fire);
        local = local || e.origin == SoundOrigin::k_local;
        remote = remote || e.origin == SoundOrigin::k_remote;
    }
    EXPECT_TRUE(local);
    EXPECT_TRUE(remote);
    EXPECT_DOUBLE_EQ(s.player.loops.read().tape.rate, 1.0);

    s.jumpTo(40);
    int const backward = -4 * replay::k_speed_step_percent;
    s.setPercent(backward);
    std::this_thread::sleep_for(50ms);
    (void)s.player.sounds.drain();
    std::this_thread::sleep_for(1500ms);
    std::vector<SoundEvent> const reversed = s.player.sounds.drain();
    ASSERT_FALSE(reversed.empty());
    EXPECT_DOUBLE_EQ(s.player.loops.read().tape.rate, backward / 100.0);
}

TEST(ReplayThreadSmokeTest, NoSoundsWhilePausedOrForWhatAJumpSkips) {
    SyntheticPlayer s;
    s.pauseAt(10);
    std::this_thread::sleep_for(50ms);
    (void)s.player.sounds.drain();
    std::this_thread::sleep_for(200ms);
    EXPECT_TRUE(s.player.sounds.drain().empty());

    // A paused jump over 30 s of fires pushes none of them.
    s.jumpTo(40);
    std::this_thread::sleep_for(100ms);
    EXPECT_TRUE(s.player.sounds.drain().empty());

    // A playing jump back over 30 s (300 fires) pushes only what normal play crosses around it.
    s.player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(s.player.waitFor([](PlaybackView const& p) { return !p.paused; }));
    (void)s.player.sounds.drain();
    s.jumpTo(10);
    EXPECT_LT(s.player.sounds.drain().size(), 100u);
}

TEST(ReplayThreadSmokeTest, LoopsCarryTheRateWhilePlayingAndAreEmptyWhilePaused) {
    SyntheticPlayer s;
    int const faster = 100 + replay::k_speed_step_percent;
    s.setPercent(faster);
    std::this_thread::sleep_for(100ms);
    SoundScene const playing = s.player.loops.read();
    ASSERT_FALSE(playing.loops.empty());
    EXPECT_DOUBLE_EQ(playing.tape.rate, faster / 100.0);
    for (LoopSource const& loop : playing.loops) EXPECT_EQ(loop.source_id, k_viewer_id);
    s.pauseAt(10);
    std::this_thread::sleep_for(100ms);
    EXPECT_TRUE(s.player.loops.read().loops.empty());
}

TEST(ReplayThreadSmokeTest, RoundEpochResetsOnAJumpAndAtNegativeSpeedOnly) {
    SyntheticPlayer s;
    ASSERT_TRUE(s.player.waitFor([](PlaybackView const& p) { return p.position_ns > k_t0; }));
    std::this_thread::sleep_for(50ms);
    std::uint64_t const steady = s.view()->round_epoch;
    std::this_thread::sleep_for(200ms);
    EXPECT_EQ(s.view()->round_epoch, steady);

    s.jumpTo(30);
    std::this_thread::sleep_for(50ms);
    std::uint64_t const jumped = s.view()->round_epoch;
    EXPECT_GT(jumped, steady);
    std::this_thread::sleep_for(200ms);
    EXPECT_EQ(s.view()->round_epoch, jumped);

    // Playing backward resets every iteration.
    s.setPercent(-replay::k_speed_step_percent);
    std::uint64_t const backward = s.view()->round_epoch;
    std::this_thread::sleep_for(200ms);
    EXPECT_GT(s.view()->round_epoch, backward);
}

TEST(ReplayThreadSmokeTest, PrevPositionIsThePreviouslyPublishedPositionOrItsOwnAfterAJump) {
    SyntheticPlayer s;
    ASSERT_TRUE(s.player.waitFor([](PlaybackView const& p) { return p.position_ns > k_t0; }));
    // Forward play moves agent 1 along +x, so its prev_position lies at or after the last position
    // this test saw and before the current one.
    std::optional<std::int64_t> seen_x;
    int checked = 0;
    auto const deadline = std::chrono::steady_clock::now() + 500ms;
    while (std::chrono::steady_clock::now() < deadline) {
        std::shared_ptr<SessionView const> const view = s.view();
        PlayerState const* mover = agentIn(*view, k_viewer_id);
        ASSERT_NE(mover, nullptr);
        std::int64_t const x = toMillimeters(mover->live.body.position.x);
        std::int64_t const prev_x = toMillimeters(mover->live.body.prev_position.x);
        if (seen_x.has_value() && x > *seen_x) {
            EXPECT_GE(prev_x, *seen_x);
            EXPECT_LT(prev_x, x);
            ++checked;
        }
        seen_x = x;
        std::this_thread::sleep_for(1ms);
    }
    EXPECT_GT(checked, 0);

    // After a jump, and while paused after it, prev_position is the position itself.
    s.pauseAt(30);
    std::this_thread::sleep_for(50ms);
    for (PlayerState const& a : *s.view()->others) {
        EXPECT_QUANTITY_EQ(a.live.body.position.x, a.live.body.prev_position.x);
        EXPECT_QUANTITY_EQ(a.live.body.position.z, a.live.body.prev_position.z);
    }
}

TEST(ReplayThreadSmokeTest, ChatAndEventLogAreRebuiltFromTheWindowBeforeThePosition) {
    static_assert(k_one_shot_window_ns > 25 * k_s && k_one_shot_window_ns < 52 * k_s,
                  "the fixture's lines straddle the window");
    SyntheticPlayer s;
    s.pauseAt(58);
    std::this_thread::sleep_for(50ms);
    {
        std::shared_ptr<SessionView const> const view = s.view();
        // The 5 s line is outside the window; the 35 s and 40 s lines are inside it, stamped
        // their recording-time distance apart.
        ASSERT_EQ(chatTexts(*view), (std::vector<std::string>{"line 35", "line 40"}));
        EXPECT_EQ((*view->chat)[1].received_at_ns - (*view->chat)[0].received_at_ns, 5 * k_s);
        EXPECT_EQ(view->match.events.size(), 1u);
    }
    // Back before the later lines: only the early line, no match event.
    s.jumpTo(10);
    std::this_thread::sleep_for(50ms);
    std::shared_ptr<SessionView const> const view = s.view();
    EXPECT_EQ(chatTexts(*view), (std::vector<std::string>{"line 5"}));
    EXPECT_TRUE(view->match.events.empty());
}

TEST(ReplayThreadSmokeTest, AJumpBeforeATypesFirstRecordShowsItsDefault) {
    SyntheticPlayer s;
    s.pauseAt(30);
    std::this_thread::sleep_for(50ms);
    {
        std::shared_ptr<SessionView const> const view = s.view();
        EXPECT_EQ(view->roster->size(), 1u);
        EXPECT_EQ(view->stats->size(), 1u);
        EXPECT_EQ(view->spawn_markers->size(), 1u);
        EXPECT_EQ(view->session.map_name, "arena");
    }
    s.jumpTo(10);
    std::this_thread::sleep_for(50ms);
    std::shared_ptr<SessionView const> const view = s.view();
    EXPECT_TRUE(view->roster->empty());
    EXPECT_TRUE(view->stats->empty());
    EXPECT_TRUE(view->spawn_markers->empty());
    SessionInfo const fresh{};
    EXPECT_EQ(view->session.map_name, fresh.map_name);
    EXPECT_EQ(view->session.unclamped, fresh.unclamped);
    EXPECT_EQ(view->session.slice_view_allowed, fresh.slice_view_allowed);
    EXPECT_DOUBLE_EQ(view->session.respawn_delay_s, fresh.respawn_delay_s);
    EXPECT_EQ(view->team_count, 0);
}

// The tape. A 10 s file (keys every second, agent 1 jetting and the
// viewer) with a remote fire, a remote grenade bounce and a remote melee swing at 1.5 s, a remote
// explosion at 2.5 s and a flag capture and a kill of agent 2 (present in every key) by a third
// agent at 3.5 s.
constexpr std::int64_t k_tape_file_s = 10;
constexpr std::int64_t k_blast_ns = k_t0 + 2'500'000'000;
constexpr weapon::WeaponType k_blast_weapon = weapon::WeaponType::k_grenade_impact_explosive;
constexpr std::uint64_t k_killer_id = 3;

NetGameEvent tapeEvent(NetEventKind kind, std::int64_t time_ns, weapon::WeaponType w) {
    NetGameEvent e;
    e.kind = kind;
    e.tick = tickFromNanos(time_ns - k_t0);
    e.owner = k_other_id;
    e.projectile_id = static_cast<std::uint64_t>(time_ns);
    e.weapon = w;
    e.velocity = Vec3<ExactSpeed>{3000 * mm / s, 0 * mm / s, 4000 * mm / s};
    return e;
}

// `other_name` (when not empty) is agent 2's name in a roster at the start of the file.
replay::DecodedReplay tapeFile(std::string const& other_name = "") {
    constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;
    std::vector<replay::Record> records;
    if (!other_name.empty()) {
        records.push_back(
            rec(replay::RecordKind::k_message, k_t0,
                encodeRoster({AgentIdentity{.agent_id = k_other_id, .name = other_name}})));
    }
    for (std::int64_t n = 0; n <= k_tape_file_s; ++n) {
        std::int64_t const t = k_t0 + (n * k_s);
        records.push_back(rec(replay::RecordKind::k_world_key, t,
                              serializeWorldState(syntheticWorld(n), k_sections)));
        std::vector<std::byte> viewer(8);
        viewer[0] = static_cast<std::byte>(k_viewer_id);
        records.push_back(rec(replay::RecordKind::k_viewer, t, viewer));
        if (n == 1) {
            std::int64_t const at = t + 500'000'000;
            records.push_back(rec(
                replay::RecordKind::k_message, at,
                encodeGameEvents({tapeEvent(NetEventKind::k_fire, at, weapon::WeaponType::k_pistol),
                                  tapeEvent(NetEventKind::k_bounce, at,
                                            weapon::WeaponType::k_grenade_bouncy_explosive)})));
            records.push_back(rec(replay::RecordKind::k_message, at,
                                  encodeGameEvents({tapeEvent(NetEventKind::k_melee_swing, at,
                                                              weapon::WeaponType::k_none)})));
        }
        if (n == 2) {
            records.push_back(rec(replay::RecordKind::k_message, k_blast_ns,
                                  encodeGameEvents({tapeEvent(NetEventKind::k_explosion, k_blast_ns,
                                                              k_blast_weapon)})));
        }
        if (n == 3) {
            MatchEventData capture;
            capture.kind = MatchEventKind::k_flag_captured;
            capture.subject_agent = k_other_id;
            records.push_back(
                rec(replay::RecordKind::k_message, t + 500'000'000, encodeMatchEvent(capture)));
            MatchEventData kill;
            kill.kind = MatchEventKind::k_kill;
            kill.subject_agent = k_other_id;
            kill.other_agent = k_killer_id;
            records.push_back(
                rec(replay::RecordKind::k_message, t + 500'000'000, encodeMatchEvent(kill)));
        }
    }
    std::vector<std::byte> bytes = replay::encodeHeader(
        replay::Header{replay::Role::k_server, replay::Fidelity::k_low, "flat", 0});
    for (replay::Record const& r : records) {
        std::vector<std::byte> const one = replay::encodeRecord(r);
        bytes.insert(bytes.end(), one.begin(), one.end());
    }
    return replay::decodeReplay(bytes);
}

TEST(ReplayThreadSmokeTest, TapeForwardPushesFireBounceSwingExplosionFlagAndDeathAtRateOne) {
    Player player;
    std::jthread thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), replay::ReplayReader(tapeFile()), "tape.replay.ubd",
                        &player.views, &player.commands, &player.sounds, &player.loops);
    });
    ASSERT_TRUE(
        player.waitFor([](PlaybackView const& p) { return p.position_ns > k_t0 + 4 * k_s; }));
    std::vector<SoundEvent> const sounds = player.sounds.drain();
    SoundScene const scene = player.loops.read();
    EXPECT_DOUBLE_EQ(scene.tape.rate, 1.0);
    EXPECT_FALSE(scene.loops.empty());
    std::map<SoundKind, int> kinds;
    for (SoundEvent const& e : sounds) {
        ++kinds[e.kind];
        EXPECT_EQ(e.tape_epoch_ns, scene.tape.epoch_ns);
    }
    EXPECT_EQ(kinds[SoundKind::k_fire], 1);
    EXPECT_EQ(kinds[SoundKind::k_bounce], 1);
    EXPECT_EQ(kinds[SoundKind::k_explosion], 1);
    EXPECT_EQ(kinds[SoundKind::k_flag_capture], 1);
    EXPECT_EQ(kinds[SoundKind::k_melee_swing], 1);
    EXPECT_EQ(kinds[SoundKind::k_death], 1);
    EXPECT_EQ(kinds[SoundKind::k_kill], 0) << "the viewer killed nobody";
    for (SoundEvent const& e : sounds) EXPECT_FALSE(e.reversed) << static_cast<int>(e.kind);
    thread.request_stop();
}

// The labels of the timeline markers of a tape whose capper is called `name`.
std::vector<std::string> markerLabelsFor(std::string const& name) {
    Player player;
    std::jthread const thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), replay::ReplayReader(tapeFile(name)), "tape.replay.ubd",
                        &player.views, &player.commands, &player.sounds, &player.loops);
    });
    EXPECT_TRUE(player.waitFor([](PlaybackView const& p) { return p.markers != nullptr; }));
    std::vector<std::string> labels;
    PlaybackView const playback = player.playback();
    if (playback.markers == nullptr) return labels;
    for (auto const& marker : *playback.markers) labels.push_back(marker.label);
    return labels;
}

TEST(ReplayThreadSmokeTest, ARecordedDirtyNameIsCleanInTheTimelineMarkers) {
    std::vector<std::string> const clean = markerLabelsFor("ada");
    ASSERT_FALSE(clean.empty()) << "setup: the capture gives a marker";
    ASSERT_NE(clean.front().find("ada"), std::string::npos) << "setup: it names the capper";
    EXPECT_EQ(markerLabelsFor(std::string("a\n\0d\xC3", 5) + "a"), clean);
}

TEST(ReplayThreadSmokeTest, TapeBackwardEndsAnExplosionAtItsTimeWithANewEpochAllReversed) {
    Player player;
    std::jthread thread([&](std::stop_token stop) {
        runReplayThread(std::move(stop), replay::ReplayReader(tapeFile()), "tape.replay.ubd",
                        &player.views, &player.commands, &player.sounds, &player.loops);
    });
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.position_ns > k_t0; }));
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return p.paused; }));

    std::this_thread::sleep_for(50ms);
    EXPECT_DOUBLE_EQ(player.loops.read().tape.rate, 0.0);
    EXPECT_TRUE(player.loops.read().loops.empty());

    std::int64_t const start = k_t0 + 6 * k_s;
    player.send(PlaybackCommandKind::k_jump_to, start);
    ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.position_ns == start; }));
    std::this_thread::sleep_for(50ms);
    std::int64_t const forward_epoch = player.loops.read().tape.epoch_ns;
    while (player.playback().percent != -100) {
        int const before = player.playback().percent;
        player.send(PlaybackCommandKind::k_slower);
        ASSERT_TRUE(player.waitFor([&](PlaybackView const& p) { return p.percent < before; }));
    }
    (void)player.sounds.drain();
    player.send(PlaybackCommandKind::k_toggle_pause);
    ASSERT_TRUE(player.waitFor([](PlaybackView const& p) { return !p.paused; }));

    std::optional<SoundEvent> blast;
    std::optional<SoundEvent> swing;
    std::optional<SoundEvent> death;
    auto const deadline = std::chrono::steady_clock::now() + 20s;
    while (!(blast.has_value() && swing.has_value() && death.has_value()) &&
           std::chrono::steady_clock::now() < deadline) {
        std::int64_t const seen = player.playback().position_ns;
        bool const had_blast = blast.has_value();
        for (SoundEvent const& e : player.sounds.drain()) {
            EXPECT_TRUE(e.reversed) << static_cast<int>(e.kind);
            if (e.kind == SoundKind::k_explosion) blast = e;
            if (e.kind == SoundKind::k_melee_swing) swing = e;
            if (e.kind == SoundKind::k_death) death = e;
        }
        if (had_blast) {
            std::this_thread::sleep_for(2ms);
            continue;
        }
        if (blast.has_value()) {
            ASSERT_TRUE(
                player.waitFor([&](PlaybackView const& p) { return p.position_ns < seen; }));
            EXPECT_LE(player.playback().position_ns, k_blast_ns + cueDurationNs(*blast));
        }
        std::this_thread::sleep_for(2ms);
    }
    ASSERT_TRUE(blast.has_value()) << "the reversed explosion was never pushed";
    ASSERT_TRUE(swing.has_value()) << "the reversed swing was never pushed";
    ASSERT_TRUE(death.has_value()) << "the reversed death was never pushed";
    EXPECT_TRUE(swing->reversed);
    EXPECT_TRUE(death->reversed);
    SoundScene const scene = player.loops.read();
    EXPECT_DOUBLE_EQ(scene.tape.rate, -1.0);
    EXPECT_GT(scene.tape.epoch_ns, forward_epoch);
    EXPECT_EQ(blast->tape_epoch_ns, scene.tape.epoch_ns);
    thread.request_stop();
}

}  // namespace
}  // namespace unbound
