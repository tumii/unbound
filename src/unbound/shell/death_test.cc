#include "src/unbound/shell/death.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "unbound/common/units.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr std::int64_t k_second_ns = 1'000'000'000;

using Kind = CameraRequest::Kind;

class DeathTest : public ::testing::Test {
   protected:
    DeathTest() {
        m_session.local_play = true;
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_in.backend_3d = true;
        m_in.supports_mouselook = true;
        m_in.now_ns = k_second_ns;
        m_context.has_remembered_spawn = true;
        m_publish = [this] {
            ++m_publish_calls;
            return m_publish_result;
        };
        setLiveBody();
    }

    std::shared_ptr<SessionView> freshView() {
        auto view = std::make_shared<SessionView>();
        view->local_death = m_death_view;
        view->killcam = m_killcam;
        m_in.view = view;
        return view;
    }

    void setLiveBody() {
        auto view = freshView();
        view->local.has_body = true;
        view->local.state.live.vitals.armor = 500;
    }

    void setNoBody() { (void)freshView(); }

    // A body that waits for SPAWN NOW; `ready` says whether its hold has run out.
    void setHeldBody(bool ready) {
        auto view = freshView();
        view->local.has_body = true;
        view->local.state.live.vitals.armor = 500;
        view->local.state.spawn.hold_until_release = true;
        view->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
        view->local.spawn_hold_left = 1'000'000 * ns;
        view->local.spawn_release_ready = ready;
    }

    // One whole death frame as the app runs it: begin, then the death update.
    DeathOutput frame() {
        beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, m_context.respawn_hold, m_ids,
                        m_requests);
        DeathOutput const out =
            updateDeath(m_state, m_screen, m_in, m_context, m_publish, m_ids, m_requests);
        m_in.now_ns += k_frame_ns;
        return out;
    }

    // A frame with a live body (a real spawn), then the body gone with the death count risen.
    DeathOutput die(app::DeathCause cause = app::DeathCause::k_killed) {
        setLiveBody();
        (void)frame();
        m_requests = {};
        ++m_death_view.count;
        m_death_view.cause = cause;
        setNoBody();
        return frame();
    }

    void killcamOn(std::uint64_t viewer, std::int64_t death_time_ns) {
        m_killcam.active = true;
        m_killcam.viewer_id = viewer;
        m_killcam.death_time_ns = death_time_ns;
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->killcam = m_killcam;
        m_in.view = view;
    }

    void killcamEndsOnItsOwn() {
        m_killcam.active = false;
        ++m_killcam.ends;
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->killcam = m_killcam;
        m_in.view = view;
    }

    DeathEffects command(ShellCommand const& cmd) {
        return applyDeathCommand(m_state, m_screen, cmd, *m_in.view, m_ids, m_requests);
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    FrameInputs m_in;
    DeathContext m_context;
    DeathState m_state;
    ScreenState m_screen;
    RequestState m_ids;
    ShellRequests m_requests;
    LocalDeathView m_death_view;
    KillCamView m_killcam;
    HeldRespawnPublisher m_publish;
    int m_publish_calls = 0;
    bool m_publish_result = true;
};

// --- heldForRelease ---

TEST_F(DeathTest, HeldForReleaseNeedsABodyTheFlagAndAHoldLeft) {
    setHeldBody(false);
    EXPECT_TRUE(heldForRelease(m_in.view->local));

    LocalPlayerView no_flag = m_in.view->local;
    no_flag.state.spawn.hold_until_release = false;
    EXPECT_FALSE(heldForRelease(no_flag));

    LocalPlayerView no_body = m_in.view->local;
    no_body.has_body = false;
    EXPECT_FALSE(heldForRelease(no_body));

    LocalPlayerView run_out = m_in.view->local;
    run_out.state.live.vitals.spawn_hold_remaining_ns = 0 * ns;
    run_out.spawn_hold_left = 0 * ns;
    EXPECT_FALSE(heldForRelease(run_out));
}

// --- the death edge and the held re-spawn ---

TEST_F(DeathTest, NoDeathEdgeIssuesNothing) {
    (void)frame();
    DeathOutput const out = frame();
    EXPECT_EQ(m_publish_calls, 0);
    EXPECT_EQ(out.camera.kind, Kind::k_none);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, DeathEdgeAfterARealSpawnPublishesTheHeldRespawnOnce) {
    DeathOutput const out = die();
    EXPECT_EQ(m_publish_calls, 1);
    EXPECT_TRUE(out.effects.leave_map_edit);
    EXPECT_TRUE(m_state.awaiting_respawn);
    EXPECT_TRUE(m_state.automatic_respawn_in_flight);
    EXPECT_TRUE(m_state.death_respawn_published);

    (void)frame();  // still no body: not a second edge
    EXPECT_EQ(m_publish_calls, 1);
}

TEST_F(DeathTest, DeathEdgeWithoutARememberedSpotDoesNotPublish) {
    m_context.has_remembered_spawn = false;
    (void)die();
    EXPECT_EQ(m_publish_calls, 0);
    EXPECT_FALSE(m_state.death_respawn_published);
}

TEST_F(DeathTest, DeathEdgeWithoutARealSpawnDoesNotPublish) {
    (void)frame();
    m_state.had_real_spawn = false;  // the funnel restarted while the body lived
    setNoBody();
    (void)frame();
    EXPECT_EQ(m_publish_calls, 0);
}

TEST_F(DeathTest, DeathEdgeWhileWatchingDoesNotPublish) {
    m_context.funnel_watching = true;
    (void)die();
    EXPECT_EQ(m_publish_calls, 0);
}

TEST_F(DeathTest, RespawnTheAppDidNotPublishIsNotNoted) {
    m_publish_result = false;
    (void)die();
    EXPECT_EQ(m_publish_calls, 1);
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.death_respawn_published);
}

TEST_F(DeathTest, DeathWithAHeldRespawnAndNoKillCamLandsInPlay) {
    DeathOutput const out = die();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(out.effects.leave_picks);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

TEST_F(DeathTest, DeathWithNoHeldRespawnOpensTheSpawnScreen) {
    m_context.has_remembered_spawn = false;
    DeathOutput const out = die();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(out.effects.spawn_screen_opened);
    EXPECT_TRUE(out.effects.leave_picks);
}

// --- the start grace ---

TEST_F(DeathTest, KillCamSessionWaitsOutTheGraceThenLands) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    ASSERT_GT(app::killCamLead(m_context.respawn_hold), 0 * ns);
    (void)die();
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);

    m_in.now_ns = *m_state.killcam_grace_until_ns + k_frame_ns;
    (void)frame();
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, KillCamSessionWithNoLeadLandsAtOnce) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 0 * ns;
    ASSERT_EQ(app::killCamLead(m_context.respawn_hold), 0 * ns);
    (void)die();
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

// --- the kill-cam's enter and leave ---

TEST_F(DeathTest, KillCamStartEntersWithTheKillerThenAsksNothingMore) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    (void)die();
    killcamOn(7, 123);
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, m_context.respawn_hold, m_ids,
                    m_requests);
    EXPECT_TRUE(m_state.killcam_on);
    CameraRequest const enter = killcamCameraRequest(m_state, *m_in.view);
    EXPECT_EQ(enter.kind, Kind::k_enter_killcam);
    EXPECT_EQ(enter.killcam_viewer, 7U);

    DeathOutput const out =
        updateDeath(m_state, m_screen, m_in, m_context, m_publish, m_ids, m_requests);
    EXPECT_EQ(m_state.shown_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_TRUE(m_state.killcam_shown_at_ns.has_value());
    EXPECT_TRUE(out.effects.leave_picks);
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_none);
}

TEST_F(DeathTest, KillCamEndingOnItsOwnLeavesAndLands) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    m_context.has_remembered_spawn = false;  // nothing held: the death lands on the spawn screen
    (void)die();
    killcamOn(7, 123);
    (void)frame();

    killcamEndsOnItsOwn();
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, m_context.respawn_hold, m_ids,
                    m_requests);
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_leave_killcam);
    (void)updateDeath(m_state, m_screen, m_in, m_context, m_publish, m_ids, m_requests);
    EXPECT_FALSE(m_state.shown_killcam_death_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathTest, NoKillCamNoShownGivesNoCameraRequest) {
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_none);
}

// --- beginDeathFrame ---

TEST_F(DeathTest, DismissedKillCamIsNotOn) {
    killcamOn(7, 123);
    m_state.dismissed_killcam_death_ns = 123;
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, 0 * ns, m_ids, m_requests);
    EXPECT_FALSE(m_state.killcam_on);
}

TEST_F(DeathTest, KillCamArrivingOverTheMapKeysSpawnScreenIsSkipped) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_screen.spawn_screen_by_map_key = true;
    killcamOn(7, 123);
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, 0 * ns, m_ids, m_requests);
    EXPECT_FALSE(m_state.killcam_on);
    ASSERT_TRUE(m_requests.killcam.has_value());
    EXPECT_EQ(m_requests.killcam->kind, KillCamRequestKind::k_skip);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_none);
}

TEST_F(DeathTest, MapKeyFlagClearsOffTheSpawnScreen) {
    m_screen.app_mode = AppMode::k_playing;
    m_screen.spawn_screen_by_map_key = true;
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, 0 * ns, m_ids, m_requests);
    EXPECT_FALSE(m_screen.spawn_screen_by_map_key);
}

TEST_F(DeathTest, SkipIsAllowedOnceTheAfterDeathViewWasUpForTheSkipDelay) {
    NanosecondI64 const hold = 5 * k_second_ns * ns;
    std::int64_t const delay = app::killCamSkipDelay(hold).numerical_value_in(ns);
    ASSERT_GT(delay, 0);

    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, hold, m_ids, m_requests);
    EXPECT_FALSE(m_state.killcam_skip_allowed);  // nothing on screen yet

    m_state.killcam_shown_at_ns = m_in.now_ns;
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns + delay - 1, hold, m_ids,
                    m_requests);
    EXPECT_FALSE(m_state.killcam_skip_allowed);
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns + delay, hold, m_ids, m_requests);
    EXPECT_TRUE(m_state.killcam_skip_allowed);
}

TEST_F(DeathTest, SkipIsAllowedAtOnceWithNoSkipDelay) {
    ASSERT_EQ(app::killCamSkipDelay(0 * ns), 0 * ns);
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, 0 * ns, m_ids, m_requests);
    EXPECT_TRUE(m_state.killcam_skip_allowed);
}

// --- the death commands ---

TEST_F(DeathTest, KillCamSkipDismissesAndLandsOnTheSpawnScreenWithNothingHeld) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    DeathEffects const effects = command(KillCamSkip{});
    ASSERT_TRUE(m_requests.killcam.has_value());
    EXPECT_EQ(m_requests.killcam->kind, KillCamRequestKind::k_skip);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(effects.spawn_screen_opened);
}

TEST_F(DeathTest, KillCamSkipLandsInPlayWithAHeldRespawn) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    m_state.death_respawn_published = true;
    DeathEffects const effects = command(KillCamSkip{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(effects.leave_picks);
    EXPECT_FALSE(effects.spawn_screen_opened);
}

TEST_F(DeathTest, KillCamMapKeyDismissesAndOpensTheSpawnScreenByMap) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    DeathEffects const effects = command(KillCamMapKey{});
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_screen.spawn_screen_by_map_key);
    EXPECT_TRUE(effects.spawn_screen_opened);
}

TEST_F(DeathTest, SpawnNowIssuesAReleaseAndGoesToPlay) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_state.killcam_grace_until_ns = m_in.now_ns + k_second_ns;
    DeathEffects const effects = command(SpawnNow{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(effects.leave_picks);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

TEST_F(DeathTest, KillCamSpawnNowReleasesAndDismissesTheKillCam) {
    setHeldBody(true);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    (void)command(KillCamSpawnNow{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, KillCamSkipAndReleaseReleasesAReadyBody) {
    setHeldBody(true);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    (void)command(KillCamSkipAndRelease{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, KillCamSkipAndReleaseLatchesForABodyNotYetReady) {
    setHeldBody(false);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    DeathEffects const effects = command(KillCamSkipAndRelease{});
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(effects.leave_picks);
}

TEST_F(DeathTest, KillCamInteractAsksTheKillCamToStay) {
    (void)command(KillCamInteract{});
    ASSERT_TRUE(m_requests.killcam.has_value());
    EXPECT_EQ(m_requests.killcam->kind, KillCamRequestKind::k_interact);
}

TEST_F(DeathTest, OtherCommandsAreIgnored) {
    DeathState const before = m_state;
    DeathEffects const effects = command(Screenshot{});
    EXPECT_FALSE(effects.leave_picks);
    EXPECT_FALSE(effects.leave_map_edit);
    EXPECT_FALSE(effects.spawn_screen_opened);
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_state.spawn_release_latched, before.spawn_release_latched);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

// --- the release latch ---

TEST_F(DeathTest, LatchedReleaseFiresWhenTheHeldBodyIsReady) {
    setHeldBody(false);
    (void)command(LatchSpawnRelease{});
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_requests.spawn_release.has_value());

    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value());  // not ready yet

    setHeldBody(true);
    (void)frame();
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, LatchedReleaseLapsesWhenNothingWaits) {
    (void)command(LatchSpawnRelease{});
    (void)frame();  // a live body, nothing held or in flight
    EXPECT_FALSE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_requests.spawn_release.has_value());
}

// --- the loadout re-pick ---

TEST_F(DeathTest, LoadoutRepickOnTheSpawnScreenRepublishesTheHeldBody) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(m_publish_calls, 1);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickWithoutAHeldBodyOnlyClears) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(m_publish_calls, 0);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickInMapEditDoesNotPublish) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_edit_mode = true;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(m_publish_calls, 0);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

// --- the body's arrival ---

TEST_F(DeathTest, LiveBodyEndsTheWaitAndLeavesTheSpawnScreen) {
    noteRespawnPublished(m_state);
    m_state.automatic_respawn_in_flight = true;
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    (void)frame();
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.automatic_respawn_in_flight);
    EXPECT_TRUE(m_state.had_real_spawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, HeldBodyStaysOnTheSpawnScreen) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// --- the death zoom-out ---

TEST_F(DeathTest, SuicideStartsTheZoomAtOnce) {
    DeathOutput const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.camera.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_zoom.has_value());
}

TEST_F(DeathTest, KilledByAnotherStartsNoZoom) {
    DeathOutput const out = die(app::DeathCause::k_killed);
    EXPECT_EQ(out.camera.kind, Kind::k_none);
    EXPECT_FALSE(m_state.death_zoom.has_value());
}

TEST_F(DeathTest, SuicideWithKillCamOffStartsNoZoom) {
    m_config.kill_cam = false;
    DeathOutput const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.camera.kind, Kind::k_none);
}

TEST_F(DeathTest, SuicideOnABackendWithoutMouselookStartsNoZoom) {
    m_in.backend_3d = false;
    m_in.supports_mouselook = false;
    DeathOutput const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.camera.kind, Kind::k_none);
}

TEST_F(DeathTest, CraterZoomWaitsForTheGrace) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    DeathOutput const first = die(app::DeathCause::k_crater);
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(first.camera.kind, Kind::k_none);
    EXPECT_TRUE(m_state.pending_crater_zoom.has_value());

    m_in.now_ns = *m_state.killcam_grace_until_ns + k_frame_ns;
    DeathOutput const later = frame();
    EXPECT_EQ(later.camera.kind, Kind::k_start_death_zoom);
    EXPECT_FALSE(m_state.pending_crater_zoom.has_value());
}

// --- direct helpers ---

TEST_F(DeathTest, NoteRespawnPublishedAwaitsAndClearsTheAutomaticOne) {
    m_state.automatic_respawn_in_flight = true;
    noteRespawnPublished(m_state);
    EXPECT_TRUE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.automatic_respawn_in_flight);
}

TEST_F(DeathTest, OpenSpawnScreenEndsGraceAndZoom) {
    m_state.killcam_grace_until_ns = m_in.now_ns;
    m_state.death_zoom = DeathZoom{};
    m_state.pending_crater_zoom = CameraPose{};
    DeathEffects const effects = openSpawnScreen(m_state, m_screen);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(effects.leave_picks);
    EXPECT_TRUE(effects.spawn_screen_opened);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_FALSE(m_state.death_zoom.has_value());
    EXPECT_FALSE(m_state.pending_crater_zoom.has_value());
}

TEST_F(DeathTest, ReleaseSpawnConsumesOneIdPerRelease) {
    (void)releaseSpawn(m_state, m_screen, std::nullopt, m_ids, m_requests);
    ASSERT_TRUE(m_requests.spawn_release.has_value());
    std::uint64_t const first = m_requests.spawn_release->request_id;
    (void)releaseSpawn(m_state, m_screen, std::nullopt, m_ids, m_requests);
    EXPECT_GT(m_requests.spawn_release->request_id, first);
    EXPECT_FALSE(m_state.dismissed_killcam_death_ns.has_value());
}

}  // namespace
}  // namespace unbound::shell
