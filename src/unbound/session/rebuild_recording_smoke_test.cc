/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <random>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/channel.hpp"
#include "src/unbound/net/peer.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/game_host.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/session/host_commands.hpp"
#include "src/unbound/session/live_spool.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/match_summary_layout.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// Rebuild smoke: a GameHost feeds a server-role RecordingSession with the live buffer, published
// through publishLiveOrSpooled each tick as a live thread does. A /restart through
// executeHostCommand restarts the live buffer; a highlight of a tick of the rebuilt world then
// starts over it, and an award at that tick is replayable against the published
// rewind_first_tick.
namespace unbound {
namespace {

constexpr std::int64_t k_one_second_ns = 1'000'000'000;

/// A server Channel with no peers: every datagram is dropped, nothing ever arrives.
class NullChannel final : public Channel {
   public:
    void sendTo(PeerId /*peer*/, std::vector<std::byte> /*payload*/) override {}
    void broadcast(std::vector<std::byte> /*payload*/) override {}
    std::vector<Datagram> receive() override { return {}; }
    void disconnect(PeerId /*peer*/) override {}
};

replay::Settings liveSettings() {
    replay::Settings s;
    s.live_buffer = true;
    return s;
}

WorldState withEgo() {
    WorldState w;
    w.agents = {makeAgent(3000.0, 5000.0, k_ego_agent_id)};
    return w;
}

struct RebuildMatch {
    RebuildMatch()
        : host(
              flat_map, withEgo(), &link,
              [](Loadout const&, double x, double /*y*/) { return makeAgent(x, 5000.0, 0); }, 256,
              5),
          replay(replay::Role::k_server, liveSettings()) {
        host.setModeRules(mode_rules);
        replay.beginMap(map_stem, 1'700'000'000);
    }

    HostCommandOutcome run(ServerCommand command) {
        return executeHostCommand(target, PendingCommand{k_ego_agent_id, std::move(command)});
    }

    // One live-thread iteration: the match moves on one tick, is recorded and published.
    void iterate() {
        host.tick();
        replay.serverTick(host.state(), nullptr, {});
        live_view.setWorld(host.state(), k_ego_agent_id, Vec3i{0, 0, 0}, ui::BodilessKind::k_owed,
                           1);
        publishLiveOrSpooled(&spool, replay, nullptr, nullptr, false, &live_view, SoundScene{},
                             &views, &sounds, &scene_queue);
    }

    // Plays `seconds` of iterations; returns the world tick `mark_s` seconds in.
    TickPoint play(std::int64_t seconds, std::int64_t mark_s) {
        TickPoint mark = host.state().tick;
        std::int64_t const ticks = seconds * k_one_second_ns / k_physics_tick_ns;
        std::int64_t const mark_tick = mark_s * k_one_second_ns / k_physics_tick_ns;
        for (std::int64_t i = 0; i < ticks; ++i) {
            iterate();
            if (i == mark_tick) mark = host.state().tick;
        }
        return mark;
    }

    GameMap const flat_map = makeFlatMap();
    NullChannel link;
    GameHost host;
    std::vector<BotEntry> roster;
    std::optional<GameMap> owned_map;
    GameMap const* active_map = &flat_map;
    std::string map_stem = "flat";
    ModeRules const configured_rules = rulesFor(ModeKind::k_roam);
    ModeRules mode_rules = configured_rules;
    RuleOverlay rule_overlay;
    std::string running_preset;
    MovementConstraint constraint{};
    std::mt19937 bot_rng{7};
    replay::RecordingSession replay;
    HostCommandTarget target{
        .host = host,
        .roster = roster,
        .owned_map = owned_map,
        .active_map = active_map,
        .map_stem = map_stem,
        .mode_rules = mode_rules,
        .configured_rules = configured_rules,
        .ctf_overtime_min = 7,
        .rule_overlay = rule_overlay,
        .running_preset = running_preset,
        .constraint = constraint,
        .bot_rng = bot_rng,
        .spawn_hold = NanosecondI64{},
        .log_tag = "smoke",
        .replay = replay,
        .replay_fidelity = replay::Fidelity::k_low,
    };
    LiveSpool spool;
    SessionViewBuilder live_view;
    SnapshotBuffer<SessionView> views;
    SoundQueue sounds;
    SoundSceneQueue scene_queue;
};

TEST(RebuildRecordingSmokeTest, AHighlightOfTheRebuiltWorldStartsAndItsAwardIsReplayable) {
    RebuildMatch match;
    (void)match.run(SpawnBotsCommand{.team = 1, .count = 1, .suit = std::nullopt});
    ASSERT_EQ(match.roster.size(), 1U);
    // The old world plays longer than the mark lies after the restart, so a buffer that kept the
    // old world (or a stale first tick) would cover the mark's tick from before the rebuild.
    (void)match.play(6, 1);
    ASSERT_TRUE(match.views.read().rewind_first_tick.has_value());

    ASSERT_TRUE(match.run(RestartCommand{}).world_rebuilt);
    TickPoint const rebuilt = match.host.state().tick;
    // The bot is placed again in the rebuilt world; its body is the highlight's subject.
    ASSERT_EQ(match.host.state().agents.size(), 1U);
    std::uint64_t const agent = match.host.state().agents[0].spawn.agent_id;

    std::int64_t const played_since_restart_s = 4;
    TickPoint const mark = match.play(played_since_restart_s, 2);
    ASSERT_GT(mark, rebuilt);

    replay::ReplayReader* reader = match.replay.liveReader();
    ASSERT_NE(reader, nullptr);
    EXPECT_GE(reader->worldAt(reader->start()).tick, rebuilt);
    NanosecondI64 const head = match.replay.liveHead();
    EXPECT_LE(toNanos(head) - toNanos(reader->start()),
              (played_since_restart_s * k_one_second_ns) + k_physics_tick_ns)
        << "the buffer holds only the rebuilt world";
    std::optional<SpoolState> const highlight = startHighlight(*reader, head, agent, mark);
    ASSERT_TRUE(highlight.has_value());
    EXPECT_TRUE(highlight->killcam.has_value());

    std::optional<TickPoint> const first = match.views.read().rewind_first_tick;
    ASSERT_TRUE(first.has_value());
    EXPECT_GE(*first, rebuilt);
    EXPECT_LE(*first, match.host.state().tick);
    ui::SummaryAwardLine line;
    line.agent_id = agent;
    line.moment_tick = mark;
    EXPECT_TRUE(ui::awardReplayable(line, first, /*highlights_allowed=*/true));
}

}  // namespace
}  // namespace unbound
