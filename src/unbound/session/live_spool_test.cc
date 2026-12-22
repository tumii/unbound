/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/live_spool.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/recording_session.hpp"
#include "src/unbound/session/local_death.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// publishLiveOrSpooled over a server-role RecordingSession's live buffer: the live publish, the
// watching PlaybackView, entering and leaving the spooled state, request dedup and the kill-cam
// requests that find no kill-cam.
namespace unbound {
namespace {

namespace fs = std::filesystem;
using namespace mp_units::si::unit_symbols;

constexpr std::int64_t k_now_unix_s = 1'700'000'000;
constexpr std::uint64_t k_agent_id = 7;
// A stamp no publisher computes, so the scene queue tells the live scene apart.
constexpr std::int64_t k_live_scene_stamp_ns = 123'456'789;

fs::path scratch() {
    ::testing::TestInfo const* info = ::testing::UnitTest::GetInstance()->current_test_info();
    fs::path const dir = fs::path(::testing::TempDir()) / "live_spool_test" / info->name();
    fs::remove_all(dir);
    return dir;
}

WorldState worldAt(std::int64_t n) {
    WorldState w;
    w.agents = {makeAgent(static_cast<double>(n % 1000), 5000.0, k_agent_id)};
    return w;
}

SoundScene liveScene() {
    SoundScene scene;
    scene.stamp_ns = k_live_scene_stamp_ns;
    scene.tape = TapeState{0.25, 42};
    return scene;
}

// One thread's pieces: a recording session (live buffer on or off) with a begun map, the spool,
// the live view and the queues.
struct Rig {
    explicit Rig(bool live_buffer)
        : replay(replay::Role::k_server, [&] {
              replay::Settings s;
              s.directory = scratch();
              s.live_buffer = live_buffer;
              return s;
          }()) {
        replay.beginMap("cave", k_now_unix_s);
        tick(40);
    }

    void tick(std::int64_t count) {
        for (std::int64_t i = 0; i < count; ++i) replay.serverTick(worldAt(m_ticks++), nullptr, {});
    }

    void watch() {
        live_view.setWorld(worldAt(m_ticks), k_unspawned_agent_id, {}, ui::BodilessKind::k_watching,
                           k_spectator_team);
    }
    void play() {
        live_view.setWorld(worldAt(m_ticks), k_agent_id, {}, ui::BodilessKind::k_owed, 1);
    }

    void step(SnapshotBuffer<PlaybackCommand> const* cmds = nullptr,
              SnapshotBuffer<KillCamRequest> const* kc = nullptr, bool release = false) {
        publishLiveOrSpooled(&spool, replay, cmds, kc, release, &live_view, liveScene(), &views,
                             &sounds, &scene_queue);
    }

    SessionView published() const { return views.read(); }

    replay::RecordingSession replay;
    LiveSpool spool;
    SessionViewBuilder live_view;
    SnapshotBuffer<SessionView> views;
    SoundQueue sounds;
    SoundSceneQueue scene_queue;

   private:
    std::int64_t m_ticks = 0;
};

void expectAtLive(Rig const& rig) {
    PlaybackView const p = rig.published().replay_playback;
    EXPECT_TRUE(p.active);
    EXPECT_TRUE(p.live);
    EXPECT_TRUE(p.at_live);
}

TEST(PublishLiveOrSpooledTest, WithoutALiveReaderTheLiveViewIsPublishedInactiveWithTheLiveScene) {
    Rig rig(/*live_buffer=*/false);
    ASSERT_EQ(rig.replay.liveReader(), nullptr);
    rig.watch();
    rig.live_view.setForcedTeamMoves(3);
    rig.spool.pending_killcam =
        app::PendingKillCam{k_agent_id, NanosecondI64{1000 * ns}, NanosecondI64{1000 * ns},
                            app::DeathCause::k_killed, 0};

    rig.step();

    SessionView const view = rig.published();
    EXPECT_FALSE(view.replay_playback.active);
    EXPECT_EQ(view.local.forced_team_moves, 3U);
    EXPECT_EQ(view.round_epoch, rig.live_view.current().round_epoch);
    SoundScene const scene = rig.scene_queue.read();
    EXPECT_EQ(scene.stamp_ns, k_live_scene_stamp_ns);
    EXPECT_EQ(scene.tape.rate, 1.0);
    EXPECT_EQ(scene.tape.epoch_ns, rig.spool.live_epoch_ns);
    EXPECT_FALSE(rig.spool.pending_killcam.has_value());
}

TEST(PublishLiveOrSpooledTest, LiveNotWatchingWithAReaderPublishesTheLiveViewInactive) {
    Rig rig(/*live_buffer=*/true);
    ASSERT_NE(rig.replay.liveReader(), nullptr);
    rig.play();

    rig.step();

    SessionView const view = rig.published();
    EXPECT_FALSE(view.replay_playback.active);
    ASSERT_TRUE(view.local.agent_id.has_value());
    EXPECT_EQ(*view.local.agent_id, k_agent_id);
    EXPECT_EQ(rig.scene_queue.read().stamp_ns, k_live_scene_stamp_ns);
}

TEST(PublishLiveOrSpooledTest, LiveWatchingWithAReaderPublishesAnAtLivePlaybackViewAtTheHead) {
    Rig rig(/*live_buffer=*/true);
    ASSERT_NE(rig.replay.liveReader(), nullptr);
    rig.watch();

    rig.step();

    PlaybackView const p = rig.published().replay_playback;
    EXPECT_TRUE(p.active);
    EXPECT_TRUE(p.live);
    EXPECT_TRUE(p.at_live);
    EXPECT_QUANTITY_EQ(NanosecondI64{p.start_ns * ns}, rig.replay.liveReader()->start());
    EXPECT_QUANTITY_EQ(NanosecondI64{p.end_ns * ns}, rig.replay.liveHead());
    EXPECT_QUANTITY_EQ(NanosecondI64{p.position_ns * ns}, rig.replay.liveHead());
}

// k_toggle_pause from live: spooled at the head, paused (nextSpoolState step 4).
TEST(PublishLiveOrSpooledTest, EnteringSpooledPublishesTheSpooledCopyWithTheLiveSessionData) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    rig.live_view.setForcedTeamMoves(4);
    rig.live_view.setModeChanges(2);
    rig.live_view.setRespawnRefusals(3);
    SessionInfo info;
    info.map_name = "cave";
    info.respawn_delay_s = 3.5;
    rig.live_view.setSession(info, 2);
    SnapshotBuffer<PlaybackCommand> cmds;
    cmds.publish(PlaybackCommand{1, PlaybackCommandKind::k_toggle_pause, 0, 100});

    rig.step(&cmds);

    SessionView const view = rig.published();
    EXPECT_TRUE(view.replay_playback.active);
    EXPECT_TRUE(view.replay_playback.live);
    EXPECT_FALSE(view.replay_playback.at_live);
    EXPECT_EQ(view.local.forced_team_moves, 4U);
    EXPECT_EQ(view.local.mode_changes, 2U);
    EXPECT_EQ(view.local.respawn_refusals, 3U);
    EXPECT_EQ(view.session.map_name, "cave");
    EXPECT_EQ(view.session.respawn_delay_s, 3.5);
    EXPECT_EQ(view.team_count, 2);
    EXPECT_NE(rig.scene_queue.read().stamp_ns, k_live_scene_stamp_ns)
        << "the live scene is dropped while spooled";
}

TEST(PublishLiveOrSpooledTest, AKillCamShowsTheLiveChatNotTheRecordedOne) {
    Rig rig(/*live_buffer=*/true);
    ASSERT_NE(rig.replay.liveReader(), nullptr);
    rig.play();
    ChatLineTag live_line;
    live_line.from_agent = 3;
    live_line.text = "said during the kill-cam";
    rig.live_view.setChat({live_line});
    NanosecondI64 const head = rig.replay.liveHead();
    rig.spool.pending_killcam = app::PendingKillCam{k_agent_id, head, NanosecondI64{200 * ms},
                                                    app::DeathCause::k_crater, 0};

    rig.step();

    SessionView const view = rig.published();
    ASSERT_TRUE(view.killcam.active) << "test setup: the kill-cam must start";
    ASSERT_EQ(view.chat->size(), 1U);
    EXPECT_EQ(view.chat->front().text, live_line.text);
}

TEST(PublishLiveOrSpooledTest, ARequestIdOfZeroIsNoCommand) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    SnapshotBuffer<PlaybackCommand> cmds;
    cmds.publish(PlaybackCommand{0, PlaybackCommandKind::k_toggle_pause, 0, 100});

    rig.step(&cmds);

    expectAtLive(rig);
}

TEST(PublishLiveOrSpooledTest, ACommandWhoseRequestIdWasAlreadyTakenIsNoCommand) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    SnapshotBuffer<PlaybackCommand> cmds;
    cmds.publish(PlaybackCommand{1, PlaybackCommandKind::k_toggle_pause, 0, 100});
    rig.step(&cmds);
    ASSERT_FALSE(rig.published().replay_playback.at_live);

    // Acted on again, a toggle while paused at the head would return to live.
    rig.step(&cmds);

    PlaybackView const p = rig.published().replay_playback;
    EXPECT_TRUE(p.active);
    EXPECT_FALSE(p.at_live);
    EXPECT_TRUE(p.paused);
}

TEST(PublishLiveOrSpooledTest,
     ReturningToLivePublishesARoundEpochAboveTheSpooledOneAndRenewsTheEpoch) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    SnapshotBuffer<PlaybackCommand> cmds;
    cmds.publish(PlaybackCommand{1, PlaybackCommandKind::k_toggle_pause, 0, 100});
    rig.step(&cmds);
    SessionView const spooled = rig.published();
    ASSERT_FALSE(spooled.replay_playback.at_live);
    std::int64_t const epoch_before = rig.spool.live_epoch_ns;

    // k_jump_to at or past the head returns to live from spooled.
    cmds.publish(PlaybackCommand{2, PlaybackCommandKind::k_jump_to,
                                 rig.replay.liveHead().numerical_value_in(ns) + 1, 100});
    rig.step(&cmds);

    SessionView const live = rig.published();
    expectAtLive(rig);
    EXPECT_GT(live.round_epoch, spooled.round_epoch);
    EXPECT_GT(rig.spool.live_epoch_ns, epoch_before);
    SoundScene const scene = rig.scene_queue.read();
    EXPECT_EQ(scene.stamp_ns, k_live_scene_stamp_ns);
    EXPECT_EQ(scene.tape.epoch_ns, rig.spool.live_epoch_ns);
}

TEST(PublishLiveOrSpooledTest, AKillCamChangesTheRoundEpochAtBothEndsAndNeverTheWorldEpoch) {
    Rig rig(/*live_buffer=*/true);
    rig.live_view.resetWorld();
    rig.play();
    rig.step();
    SessionView const before = rig.published();
    ASSERT_FALSE(before.killcam.active);

    rig.spool.pending_killcam = app::PendingKillCam{
        k_agent_id, rig.replay.liveHead(), NanosecondI64{200 * ms}, app::DeathCause::k_crater, 0};
    rig.step();
    SessionView const during = rig.published();
    ASSERT_TRUE(during.killcam.active) << "test setup: the kill-cam must start";
    EXPECT_NE(during.round_epoch, before.round_epoch);
    EXPECT_EQ(during.world_epoch, before.world_epoch);

    SnapshotBuffer<KillCamRequest> kc;
    kc.publish(KillCamRequest{1, KillCamRequestKind::k_skip, 0, tickFromNanos(0)});
    rig.step(nullptr, &kc);
    SessionView const after = rig.published();
    ASSERT_FALSE(after.killcam.active) << "test setup: the skip must end it";
    EXPECT_NE(after.round_epoch, during.round_epoch);
    EXPECT_EQ(after.world_epoch, before.world_epoch);
}

TEST(PublishLiveOrSpooledTest, ASkipWhileNoKillCamRunsChangesNothing) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    std::uint32_t const ends = rig.spool.killcam_ends;
    SnapshotBuffer<KillCamRequest> kc;
    kc.publish(KillCamRequest{1, KillCamRequestKind::k_skip, 0, tickFromNanos(0)});

    rig.step(nullptr, &kc);

    expectAtLive(rig);
    EXPECT_FALSE(rig.published().killcam.active);
    EXPECT_EQ(rig.spool.killcam_ends, ends);
    EXPECT_FALSE(rig.spool.state.clock.has_value());
}

TEST(PublishLiveOrSpooledTest, AReleaseWhileNoKillCamRunsChangesNothing) {
    Rig rig(/*live_buffer=*/true);
    rig.watch();
    std::uint32_t const ends = rig.spool.killcam_ends;

    rig.step(nullptr, nullptr, /*release=*/true);

    expectAtLive(rig);
    EXPECT_FALSE(rig.published().killcam.active);
    EXPECT_EQ(rig.spool.killcam_ends, ends);
    EXPECT_FALSE(rig.spool.state.clock.has_value());
}

// A live clear whose refill starts where the old buffer started still re-reads the first tick.
TEST(PublishLiveOrSpooledTest, ALiveClearWithAnUnchangedStartRereadsTheRewindFirstTick) {
    Rig rig(/*live_buffer=*/true);
    rig.play();
    rig.step();
    ASSERT_NE(rig.replay.liveReader(), nullptr);
    NanosecondI64 const old_start = rig.replay.liveReader()->start();
    TickPoint const old_first = rig.replay.liveReader()->worldAt(old_start).tick;
    ASSERT_EQ(rig.published().rewind_first_tick, std::optional<TickPoint>(old_first));

    rig.replay.clearLive();
    TickPoint const new_first = old_first + NanosecondI64{1'000'000'000 * ns};
    for (std::int64_t n = 0; n < 40; ++n) {
        WorldState w = worldAt(n);
        w.tick = new_first + NanosecondI64{n * 1'000'000 * ns};
        rig.replay.serverTick(w, nullptr, {});
    }
    ASSERT_NE(rig.replay.liveReader(), nullptr);
    EXPECT_QUANTITY_EQ(old_start, rig.replay.liveReader()->start())
        << "the case needs a refill that starts where the old buffer did";
    ASSERT_EQ(rig.replay.liveReader()->worldAt(old_start).tick, new_first);

    rig.step();

    EXPECT_EQ(rig.published().rewind_first_tick, std::optional<TickPoint>(new_first));
}

}  // namespace
}  // namespace unbound
