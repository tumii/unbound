/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/death.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <ostream>
#include <tuple>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/funnel_state.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/funnel_panels.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr std::int64_t k_second_ns = 1'000'000'000;

using Kind = CameraRequest::Kind;

class DeathTest : public ::testing::Test {
   protected:
    DeathTest() {
        m_session.net_mode = ShellNetMode::k_local;
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_in.backend_3d = true;
        m_in.supports_mouselook = true;
        m_in.now_ns = k_second_ns;
        m_funnel.join_funnel.team = 0;
        m_funnel.join_funnel.loadout_confirmed = true;
        m_funnel.remembered_spawn = Slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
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

    // No body, published as `kind` (k_waiting_turn: a shootout player waiting for its turn).
    void setBodiless(ui::BodilessKind kind) {
        auto view = freshView();
        view->local.bodiless_kind = kind;
    }

    // die() with the bodiless frame published as `kind`.
    CameraRequest dieAs(ui::BodilessKind kind) {
        setLiveBody();
        (void)frame();
        m_requests = {};
        ++m_death_view.count;
        setBodiless(kind);
        return frame();
    }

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
    CameraRequest frame() {
        beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, m_context.respawn_hold, m_ids,
                        m_requests);
        CameraRequest const out = update();
        m_in.now_ns += k_frame_ns;
        return out;
    }

    CameraRequest update() {
        return updateDeath(m_state, m_screen, m_funnel, m_in, m_cameras, m_panels, m_context, m_ids,
                           m_requests);
    }

    // A frame with a live body (a real spawn), then the body gone with the death count risen.
    CameraRequest die(app::DeathCause cause = app::DeathCause::k_killed) {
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

    void command(ShellCommand const& cmd) {
        applyDeathCommand(m_state, m_screen, m_funnel, cmd, *m_in.view, m_ids, m_requests);
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    FrameInputs m_in;
    GameMap m_map = flatFloor();
    FunnelContext m_context{.map = m_map};
    FunnelState m_funnel;
    CameraState m_cameras;
    PanelFlags m_panels;
    DeathState m_state;
    ScreenState m_screen;
    RequestState m_ids;
    ShellRequests m_requests;
    LocalDeathView m_death_view;
    KillCamView m_killcam;

    // How many respawn requests (each carrying the body it publishes) were issued so far.
    [[nodiscard]] std::uint64_t respawnsIssued() const { return m_ids.next_respawn - 1; }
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

// --- spawnHeld ---

TEST_F(DeathTest, SpawnHeldNeedsABodyWithAHoldLeftWhateverTheReleaseFlag) {
    LocalPlayerView none;
    EXPECT_FALSE(spawnHeld(none));

    LocalPlayerView body;
    body.has_body = true;
    body.state.live.vitals.spawn_hold_remaining_ns = 0 * ns;
    EXPECT_FALSE(spawnHeld(body)) << "a hold of 0 is a live body";
    body.state.spawn.hold_until_release = true;
    EXPECT_FALSE(spawnHeld(body)) << "a hold of 0 is a live body whatever the flag says";

    body.state.live.vitals.spawn_hold_remaining_ns = 1 * ns;
    body.state.spawn.hold_until_release = false;
    EXPECT_TRUE(spawnHeld(body)) << "a timed hold of one nanosecond is held";
    body.state.spawn.hold_until_release = true;
    EXPECT_TRUE(spawnHeld(body));

    LocalPlayerView no_body = body;
    no_body.has_body = false;
    EXPECT_FALSE(spawnHeld(no_body));
}

TEST_F(DeathTest, HeldForReleaseImpliesSpawnHeld) {
    for (bool const has_body : {false, true}) {
        for (bool const flag : {false, true}) {
            for (std::int64_t const hold : {std::int64_t{0}, std::int64_t{1}, k_second_ns}) {
                LocalPlayerView local;
                local.has_body = has_body;
                local.state.spawn.hold_until_release = flag;
                local.state.live.vitals.spawn_hold_remaining_ns = hold * ns;
                if (heldForRelease(local)) {
                    EXPECT_TRUE(spawnHeld(local)) << has_body << flag << hold;
                }
            }
        }
    }
}

// --- liveBody ---

TEST_F(DeathTest, LiveBodyNeedsABodyWithArmorOutsideItsSpawnHold) {
    LocalPlayerView live;
    live.has_body = true;
    live.state.live.vitals.armor = 1;
    live.state.live.vitals.spawn_hold_remaining_ns = 0 * ns;
    EXPECT_TRUE(liveBody(live));

    LocalPlayerView released = live;
    released.state.spawn.hold_until_release = true;
    EXPECT_TRUE(liveBody(released)) << "a hold of 0 is a live body whatever the flag says";

    LocalPlayerView no_body = live;
    no_body.has_body = false;
    EXPECT_FALSE(liveBody(no_body));

    LocalPlayerView dead = live;
    dead.state.live.vitals.armor = 0;
    EXPECT_FALSE(liveBody(dead));

    LocalPlayerView held = live;
    held.state.live.vitals.spawn_hold_remaining_ns = 1 * ns;
    EXPECT_FALSE(liveBody(held));
}

// --- the death edge and the held re-spawn ---

TEST_F(DeathTest, NoDeathEdgeIssuesNothing) {
    (void)frame();
    CameraRequest const out = frame();
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_EQ(out.kind, Kind::k_none);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, DeathEdgePublishesNothingAndAwaitsTheServersAnswer) {
    m_funnel.map_edit_mode = true;
    (void)die();
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_TRUE(m_state.after_death);
    EXPECT_TRUE(m_state.death_answer_pending);

    (void)frame();  // still no body: not a second edge
    EXPECT_EQ(respawnsIssued(), 0U);
}

// The death publishes nothing whatever the funnel holds: no spot, no real spawn, no loadout.
TEST_F(DeathTest, DeathEdgePublishesNothingWhateverTheFunnelHolds) {
    for (int c = 0; c < 3; ++c) {
        SCOPED_TRACE(c);
        m_ids = {};
        m_state = {};
        m_funnel.remembered_spawn = Slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
        m_funnel.join_funnel.loadout_confirmed = true;
        if (c == 0) {
            m_funnel.remembered_spawn.reset();
        } else if (c == 2) {
            m_funnel.join_funnel.loadout_confirmed = false;
        }
        setLiveBody();
        (void)frame();
        if (c == 1) {
            m_state.had_real_spawn = false;  // the funnel restarted while the body lived
        }
        m_requests = {};
        ++m_death_view.count;
        setNoBody();
        (void)frame();
        EXPECT_EQ(respawnsIssued(), 0U);
        EXPECT_FALSE(m_requests.respawn.has_value());
        EXPECT_FALSE(m_state.awaiting_respawn);
    }
}

TEST_F(DeathTest, DeathEdgeWhileWatchingDoesNotPublish) {
    m_funnel.join_funnel.watching = true;
    (void)die();
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathTest, DeathWithNoKillCamLandsInPlay) {
    setLiveBody();
    (void)frame();
    m_funnel.have_live_pick = true;
    m_requests = {};
    ++m_death_view.count;
    setNoBody();
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

TEST_F(DeathTest, DeathAnsweredByARefusalOpensTheSpawnScreen) {
    m_funnel.spawn_exit_refused_at_ns = 0;
    (void)die();
    ASSERT_EQ(m_screen.app_mode, AppMode::k_playing);
    auto view = freshView();
    view->local.respawn_refusals = 1;
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
    EXPECT_FALSE(m_funnel.spawn_exit_refused_at_ns.has_value());
}

// --- the start grace ---

TEST_F(DeathTest, KillCamSessionWaitsOutTheGraceThenLands) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    ASSERT_GT(app::killCamLead(m_context.respawn_hold), 0 * ns);
    (void)die();
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    m_funnel.have_live_pick = true;

    ASSERT_LT(m_in.now_ns, *m_state.killcam_grace_until_ns);
    (void)frame();
    EXPECT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_TRUE(m_funnel.have_live_pick) << "no landing inside the grace";

    m_in.now_ns = *m_state.killcam_grace_until_ns + k_frame_ns;
    (void)frame();
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick) << "the landing ends the funnel's picks";
}

TEST_F(DeathTest, SuicideInAKillCamSessionLandsAtOnceWithoutTheGrace) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    ASSERT_GT(app::killCamLead(m_context.respawn_hold), 0 * ns);
    (void)die(app::DeathCause::k_suicide);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, DeathEdgeDuringAKillCamNeitherLandsNorStartsTheGrace) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    setLiveBody();
    (void)frame();
    killcamOn(7, 123);
    (void)frame();
    ASSERT_TRUE(m_state.shown_killcam_death_ns.has_value());
    m_funnel.have_live_pick = true;

    m_requests = {};
    ++m_death_view.count;
    setNoBody();
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_TRUE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(m_funnel.have_live_pick) << "no landing while the kill-cam runs";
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

    m_funnel.have_live_pick = true;
    CameraRequest const out = update();
    static_cast<void>(out);
    EXPECT_EQ(m_state.shown_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_TRUE(m_state.killcam_shown_at_ns.has_value());
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_none);
}

TEST_F(DeathTest, KillCamEndingOnItsOwnLeavesAndLands) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    (void)die();
    killcamOn(7, 123);
    (void)frame();
    m_state.respawn_refused = true;  // the death was refused: it lands on the spawn screen

    killcamEndsOnItsOwn();
    beginDeathFrame(m_state, m_screen, *m_in.view, m_in.now_ns, m_context.respawn_hold, m_ids,
                    m_requests);
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(killcamCameraRequest(m_state, *m_in.view).kind, Kind::k_leave_killcam);
    (void)update();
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

TEST_F(DeathTest, KillCamSkipAfterARefusalDismissesAndLandsOnTheSpawnScreen) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    m_state.respawn_refused = true;
    command(KillCamSkip{});
    ASSERT_TRUE(m_requests.killcam.has_value());
    EXPECT_EQ(m_requests.killcam->kind, KillCamRequestKind::k_skip);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
}

TEST_F(DeathTest, KillCamSkipWithoutARefusalLandsInPlay) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    m_funnel.have_live_pick = true;
    command(KillCamSkip{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_funnel.map_view_reset_pending);
}

TEST_F(DeathTest, KillCamMapKeyDismissesAndOpensTheSpawnScreenByMap) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    command(KillCamMapKey{});
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(m_screen.spawn_screen_by_map_key);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
}

TEST_F(DeathTest, KillCamMapKeyIsAReopenWithSpotLikeTheMapKey) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    command(KillCamMapKey{});
    EXPECT_TRUE(m_funnel.reopen_with_spot);
}

TEST_F(DeathTest, KillCamMapKeyWithoutASpotIsNoReopenWithSpot) {
    setNoBody();
    killcamOn(7, 123);
    m_state.killcam_on = true;
    m_funnel.remembered_spawn.reset();
    m_funnel.reopen_with_spot = true;
    command(KillCamMapKey{});
    EXPECT_FALSE(m_funnel.reopen_with_spot);
}

TEST_F(DeathTest, SpawnNowIssuesAReleaseAndGoesToPlay) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_state.killcam_grace_until_ns = m_in.now_ns + k_second_ns;
    m_funnel.have_live_pick = true;
    command(SpawnNow{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

TEST_F(DeathTest, KillCamSpawnNowReleasesAndDismissesTheKillCam) {
    setHeldBody(true);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    command(KillCamSpawnNow{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_state.dismissed_killcam_death_ns, std::optional<std::int64_t>{123});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, KillCamSkipAndReleaseReleasesAReadyBody) {
    setHeldBody(true);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    command(KillCamSkipAndRelease{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, KillCamSkipAndReleaseLatchesForABodyNotYetReady) {
    setHeldBody(false);
    killcamOn(7, 123);
    m_state.killcam_on = true;
    m_funnel.have_live_pick = true;
    command(KillCamSkipAndRelease{});
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_state.killcam_on);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_funnel.have_live_pick);
}

TEST_F(DeathTest, KillCamInteractAsksTheKillCamToStay) {
    command(KillCamInteract{});
    ASSERT_TRUE(m_requests.killcam.has_value());
    EXPECT_EQ(m_requests.killcam->kind, KillCamRequestKind::k_interact);
}

TEST_F(DeathTest, OtherCommandsAreIgnored) {
    DeathState const before = m_state;
    m_funnel.have_live_pick = true;
    m_funnel.map_edit_mode = true;
    command(Screenshot{});
    EXPECT_TRUE(m_funnel.have_live_pick);
    EXPECT_TRUE(m_funnel.map_edit_mode);
    EXPECT_FALSE(m_funnel.map_view_reset_pending);
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_state.spawn_release_latched, before.spawn_release_latched);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

// --- the release latch ---

TEST_F(DeathTest, LatchedReleaseFiresWhenTheHeldBodyIsReady) {
    setHeldBody(false);
    command(LatchSpawnRelease{});
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_requests.spawn_release.has_value());

    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value());  // not ready yet

    setHeldBody(true);
    (void)frame();
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, ReleaseClearsTheLatchSoAReadyNextViewFiresNoSecondRelease) {
    setHeldBody(false);
    command(LatchSpawnRelease{});
    command(SpawnNow{});
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.spawn_release_latched);

    m_requests = {};
    setHeldBody(true);
    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value());
}

TEST_F(DeathTest, LatchedReleaseWaitsWhileTheSettingsOrLoadoutScreenIsOpen) {
    setHeldBody(false);
    command(LatchSpawnRelease{});
    setHeldBody(true);

    m_panels.settings_open = true;
    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_state.spawn_release_latched);

    m_panels.settings_open = false;
    m_panels.loadout_screen_open = true;
    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_state.spawn_release_latched);

    m_panels.loadout_screen_open = false;
    (void)frame();
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.spawn_release_latched);
}

TEST_F(DeathTest, LatchedReleaseLapsesWhenNothingWaits) {
    command(LatchSpawnRelease{});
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
    EXPECT_EQ(respawnsIssued(), 1U);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickWithoutAHeldBodyOnlyClears) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickInMapEditRepublishesAndEndsMapEdit) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.map_edit_mode = true;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(respawnsIssued(), 1U);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickInPlayRepublishesTheHeldBody) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_playing;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(respawnsIssued(), 1U);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathTest, LoadoutRepickInPlayWithoutASpotDoesNotPublish) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_playing;
    m_funnel.remembered_spawn.reset();
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathTest, LoadoutRepickInPlayWithALiveReleasedBodyDoesNotPublish) {
    m_screen.app_mode = AppMode::k_playing;
    m_state.loadout_repick_pending = true;
    (void)frame();
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

// --- the loadout reservation ---

TEST_F(DeathTest, LoadoutReservationForALiveBodyIssuesOneReserveOnlyRequest) {
    m_screen.app_mode = AppMode::k_playing;
    m_state.loadout_reservation_pending = true;
    DeathState const before = m_state;
    (void)frame();
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_state.loadout_reservation_pending);
    EXPECT_EQ(m_state.awaiting_respawn, before.awaiting_respawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, LoadoutReservationOnTheSpawnScreenIsIssuedToo) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.map_edit_mode = true;
    m_state.loadout_reservation_pending = true;
    (void)frame();
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_requests.respawn->reserve_only);
    EXPECT_TRUE(m_funnel.map_edit_mode) << "the reservation leaves map-edit mode alone";
    EXPECT_FALSE(m_state.loadout_reservation_pending);
}

enum class ReservationBlock : std::uint8_t {
    k_tutorial,
    k_watching,
    k_no_spot,
    k_held_body,
    k_awaited,
    k_no_body
};

class DeathReservationBlockedTest : public DeathTest,
                                    public ::testing::WithParamInterface<ReservationBlock> {};

TEST_P(DeathReservationBlockedTest, IssuesNoRequestAndStillClearsTheFlag) {
    m_screen.app_mode = AppMode::k_playing;
    switch (GetParam()) {
        case ReservationBlock::k_tutorial:
            m_session.tutorial_active = true;
            break;
        case ReservationBlock::k_watching:
            m_funnel.join_funnel.watching = true;
            break;
        case ReservationBlock::k_no_spot:
            m_funnel.remembered_spawn.reset();
            break;
        case ReservationBlock::k_held_body:
            setHeldBody(false);
            break;
        case ReservationBlock::k_awaited:
            m_state.awaiting_respawn = true;
            break;
        case ReservationBlock::k_no_body:
            setNoBody();
            break;
    }
    m_state.loadout_reservation_pending = true;
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_state.loadout_reservation_pending);
}

INSTANTIATE_TEST_SUITE_P(
    Blocks, DeathReservationBlockedTest,
    ::testing::Values(ReservationBlock::k_tutorial, ReservationBlock::k_watching,
                      ReservationBlock::k_no_spot, ReservationBlock::k_held_body,
                      ReservationBlock::k_awaited, ReservationBlock::k_no_body));

// --- the loadout re-pick over body x screen x spot ---

enum class RepickBody : std::uint8_t { k_timed_hold, k_until_release, k_awaited, k_live_released };

struct RepickCase {
    RepickBody body;
    bool had_real_spawn;  // read only for k_awaited
    AppMode mode;
    bool spot;
};

// gtest finds its printer by this exact name.
void PrintTo(RepickCase const& c, std::ostream* os) {  // NOLINT(readability-identifier-naming)
    *os << "body " << static_cast<int>(c.body) << " real " << c.had_real_spawn << " mode "
        << static_cast<int>(c.mode) << " spot " << c.spot;
}

std::vector<RepickCase> allRepickCases() {
    std::vector<RepickCase> out;
    for (RepickBody const body : {RepickBody::k_timed_hold, RepickBody::k_until_release,
                                  RepickBody::k_awaited, RepickBody::k_live_released}) {
        for (bool const real : {false, true}) {
            if (body != RepickBody::k_awaited && real) {
                continue;
            }
            for (AppMode const mode : {AppMode::k_playing, AppMode::k_birds_eye_select_spawn}) {
                for (bool const spot : {true, false}) {
                    out.push_back({body, real, mode, spot});
                }
            }
        }
    }
    return out;
}

// The hold_until_release updateDeath promises for a re-pick: the held body's own flag, else
// had_real_spawn for an awaited respawn.
bool expectedRepickHold(RepickCase const& c) {
    switch (c.body) {
        case RepickBody::k_timed_hold:
            return false;
        case RepickBody::k_until_release:
            return true;
        case RepickBody::k_awaited:
            return c.had_real_spawn;
        case RepickBody::k_live_released:
            return false;
    }
    return false;
}

Vec3d const k_repick_spot{250.0, 0.0, 0.0};

class DeathRepickTest : public DeathTest {
   protected:
    DeathRepickTest() {
        m_context.respawn_hold = 3 * k_second_ns * ns;
        m_funnel.remembered_spawn = Slice{k_repick_spot, Vec3d{1.0, 0.0, 0.0}};
    }

    void setUp(RepickCase const& c, suit::SuitType suit) {
        m_funnel.pending_loadout = defaultLoadout(suit);
        m_screen.app_mode = c.mode;
        if (!c.spot) {
            m_funnel.remembered_spawn.reset();
        }
        auto view = freshView();
        switch (c.body) {
            case RepickBody::k_timed_hold:
            case RepickBody::k_until_release:
                view->local.has_body = true;
                view->local.state.live.vitals.armor = 500;
                view->local.state.live.vitals.spawn_hold_remaining_ns = k_second_ns * ns;
                view->local.spawn_hold_left = k_second_ns * ns;
                view->local.state.spawn.hold_until_release = c.body == RepickBody::k_until_release;
                break;
            case RepickBody::k_awaited:
                m_state.awaiting_respawn = true;
                m_state.had_real_spawn = c.had_real_spawn;
                break;
            case RepickBody::k_live_released:
                view->local.has_body = true;
                view->local.state.live.vitals.armor = 500;
                break;
        }
        m_state.loadout_repick_pending = true;
    }
};

class DeathRepickMatrixTest
    : public DeathRepickTest,
      public ::testing::WithParamInterface<std::tuple<RepickCase, suit::SuitType>> {};

TEST_P(DeathRepickMatrixTest, PublishesExactlyForAHeldOrAwaitedBodyWithASpotOnEitherScreen) {
    auto const& [c, suit] = GetParam();
    setUp(c, suit);
    (void)frame();
    EXPECT_FALSE(m_state.loadout_repick_pending);
    bool const publishes = c.spot && c.body != RepickBody::k_live_released;
    if (!publishes) {
        EXPECT_FALSE(m_requests.respawn.has_value());
        return;
    }
    ASSERT_TRUE(m_requests.respawn.has_value());
    RespawnRequest const& r = *m_requests.respawn;
    EXPECT_FALSE(r.reserve_only);
    EXPECT_EQ(r.loadout.suit, suit);
    EXPECT_NEAR(r.slice.origin.x, k_repick_spot.x, 1e-6);
    EXPECT_NEAR(r.slice.origin.y, k_repick_spot.y, 1e-6);
    EXPECT_EQ(r.hold_until_release, expectedRepickHold(c));
    // A held body here is alive (armor above 0): the same call's arrival step then clears
    // awaiting_respawn and leaves the spawn screen for a body not held for release, so the
    // re-pick's own noteRespawnPublished and untouched app_mode are only observable for an awaited
    // respawn.
    if (c.body == RepickBody::k_awaited) {
        EXPECT_TRUE(m_state.awaiting_respawn) << "noted as published";
        EXPECT_EQ(m_screen.app_mode, c.mode) << "app_mode untouched";
    }
}

INSTANTIATE_TEST_SUITE_P(BodyScreenSpotSuit, DeathRepickMatrixTest,
                         ::testing::Combine(::testing::ValuesIn(allRepickCases()),
                                            ::testing::Values(suit::SuitType::k_light,
                                                              suit::SuitType::k_medium,
                                                              suit::SuitType::k_heavy)));

TEST_F(DeathRepickTest, RepickInMapEditPublishesAFullRespawnAndEndsMapEdit) {
    setUp({RepickBody::k_timed_hold, false, AppMode::k_birds_eye_select_spawn, true},
          suit::SuitType::k_heavy);
    m_funnel.map_edit_mode = true;
    (void)frame();
    ASSERT_TRUE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_requests.respawn->reserve_only);
    EXPECT_FALSE(m_funnel.map_edit_mode);
}

TEST_F(DeathRepickTest, RepickInATutorialPublishesNoRespawn) {
    m_session.tutorial_active = true;
    setUp({RepickBody::k_until_release, false, AppMode::k_playing, true}, suit::SuitType::k_heavy);
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathRepickTest, RepickWhileWatchingPublishesNoRespawn) {
    m_funnel.join_funnel.watching = true;
    setUp({RepickBody::k_awaited, true, AppMode::k_playing, true}, suit::SuitType::k_heavy);
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_FALSE(m_state.loadout_repick_pending);
}

TEST_F(DeathRepickTest, NoPendingRepickPublishesNothingForAHeldBody) {
    setUp({RepickBody::k_timed_hold, false, AppMode::k_playing, true}, suit::SuitType::k_heavy);
    m_state.loadout_repick_pending = false;
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value());
}

// --- the body's arrival ---

TEST_F(DeathTest, LiveBodyEndsTheWaitAndLeavesTheSpawnScreen) {
    noteRespawnPublished(m_state);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    (void)frame();
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_TRUE(m_state.had_real_spawn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, HeldBodyStaysOnTheSpawnScreen) {
    setHeldBody(false);
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// --- waiting for a shootout turn ---

TEST_F(DeathTest, WaitingDeathEdgePublishesNothingAndAwaitsNoAnswer) {
    (void)dieAs(ui::BodilessKind::k_waiting_turn);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_state.death_answer_pending);
}

TEST_F(DeathTest, OwedDeathEdgeAwaitsTheAnswer) {
    (void)dieAs(ui::BodilessKind::k_owed);
    EXPECT_FALSE(m_requests.respawn.has_value());
    EXPECT_TRUE(m_state.death_answer_pending);
}

TEST_F(DeathTest, WaitingDeathWithoutAKillCamLandsInPlay) {
    m_session.killcam_possible = false;
    (void)dieAs(ui::BodilessKind::k_waiting_turn);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, WaitingInPlayDoesNotOpenTheSpawnScreenOnLaterFrames) {
    (void)dieAs(ui::BodilessKind::k_waiting_turn);
    for (int i = 0; i < 5; ++i) {
        (void)frame();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "frame " << i;
    }
}

TEST_F(DeathTest, OwedInPlayWithNothingAwaitedOpensTheSpawnScreen) {
    setBodiless(ui::BodilessKind::k_owed);
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathTest, WaitingClearsASpotPicksAwaitThePendingAnswerAndTheLatch) {
    setBodiless(ui::BodilessKind::k_waiting_turn);
    (void)frame();
    noteRespawnPublished(m_state);  // a spot pick on the spawn screen
    m_state.death_answer_pending = true;
    m_state.spawn_release_latched = true;
    (void)frame();
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.death_answer_pending);
    EXPECT_FALSE(m_state.spawn_release_latched);
}

TEST_F(DeathTest, WaitingOnTheSpawnScreenALiveBodyReturnsToPlay) {
    (void)dieAs(ui::BodilessKind::k_waiting_turn);
    openSpawnScreen(m_state, m_screen, m_funnel);  // M without a body: no map-edit mode
    (void)frame();
    ASSERT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn) << "the screen stays open";
    setLiveBody();  // its turn came
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

// --- the death cam ---

TEST_F(DeathTest, SuicideStartsTheDeathCamAtOnce) {
    CameraRequest const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, KilledByAnotherStartsTheDeathCamToo) {
    CameraRequest const out = die(app::DeathCause::k_killed);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, SuicideWithKillCamOffStartsTheDeathCamToo) {
    m_config.kill_cam = false;
    CameraRequest const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
}

TEST_F(DeathTest, KilledWithKillCamOffStartsTheDeathCamToo) {
    m_config.kill_cam = false;
    CameraRequest const out = die(app::DeathCause::k_killed);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, CraterWithKillCamOffStartsTheDeathCamToo) {
    m_config.kill_cam = false;
    CameraRequest const out = die(app::DeathCause::k_crater);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

// The shell writes death_cam_posed; the death module never reads it, so a stale value from the
// shell changes nothing about the death edge.
TEST_F(DeathTest, AStaleDeathCamPosedLeavesTheDeathEdgeAlone) {
    m_state.death_cam_posed = true;
    CameraRequest const out = die(app::DeathCause::k_killed);
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, SuicideOnABackendWithoutMouselookStartsNoDeathCam) {
    m_in.backend_3d = false;
    m_in.supports_mouselook = false;
    CameraRequest const out = die(app::DeathCause::k_suicide);
    EXPECT_EQ(out.kind, Kind::k_none);
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, CraterStartsTheDeathCamWithoutWaitingForTheGrace) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    CameraRequest const first = die(app::DeathCause::k_crater);
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(first.kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ADeathOffPlayStartsTheDeathCamFromTheTopOnTheReturnToPlay) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    m_funnel.map_edit_mode = true;  // M with a live body: the screen stays open
    CameraRequest const first = die(app::DeathCause::k_crater);
    ASSERT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(first.kind, Kind::k_none);
    EXPECT_FALSE(m_state.death_cam.has_value());

    m_screen.app_mode = AppMode::k_playing;
    std::int64_t const back_ns = m_in.now_ns;
    EXPECT_EQ(frame().kind, Kind::k_start_death_zoom);
    ASSERT_TRUE(m_state.death_cam.has_value());
    EXPECT_TRUE(m_state.death_cam->from_top);
    EXPECT_EQ(m_state.death_cam->started_ns, back_ns);
}

TEST_F(DeathTest, AKillCamOverTheDeathCamKeepsItsClockAndItsLeaveRestartsTheFreeFly) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    (void)die(app::DeathCause::k_crater);
    ASSERT_TRUE(m_state.death_cam.has_value());
    std::int64_t const started = m_state.death_cam->started_ns;
    killcamOn(7, 123);
    EXPECT_NE(frame().kind, Kind::k_start_death_zoom);
    ASSERT_TRUE(m_state.death_cam.has_value());

    killcamEndsOnItsOwn();
    CameraRequest const out = frame();
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    ASSERT_TRUE(m_state.death_cam.has_value());
    EXPECT_EQ(m_state.death_cam->started_ns, started);
}

TEST_F(DeathTest, DismissingTheKillCamKeepsTheDeathCam) {
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    (void)die(app::DeathCause::k_crater);
    killcamOn(7, 123);
    (void)frame();
    ASSERT_TRUE(m_state.death_cam.has_value());

    command(KillCamSkip{});
    EXPECT_TRUE(m_state.death_cam.has_value());
    EXPECT_EQ(frame().kind, Kind::k_start_death_zoom);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, DeathCamEndsOnALiveBody) {
    (void)die(app::DeathCause::k_suicide);
    ASSERT_TRUE(m_state.death_cam.has_value());
    (void)frame();
    EXPECT_TRUE(m_state.death_cam.has_value()) << "no body yet";

    setLiveBody();
    (void)frame();
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, KillCamSkipAndReleaseWithoutAKillCamLatchesAndCutsOnlyWhenAsked) {
    (void)die(app::DeathCause::k_suicide);
    ASSERT_TRUE(m_state.death_cam.has_value());
    command(KillCamSkipAndRelease{});
    EXPECT_TRUE(m_state.death_cam.has_value());
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    command(KillCamSkipAndRelease{true});
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ADeathInTheTutorialStartsNoDeathCam) {
    m_session.tutorial_active = true;
    (void)die(app::DeathCause::k_suicide);
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ADeathInAReplayStartsNoDeathCam) {
    m_session.replay_mode = true;
    CameraRequest const out = die(app::DeathCause::k_killed);
    EXPECT_NE(out.kind, Kind::k_start_death_zoom);
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ADeathWhileWatchingStartsNoDeathCam) {
    m_funnel.join_funnel.watching = true;
    CameraRequest const out = die(app::DeathCause::k_killed);
    EXPECT_NE(out.kind, Kind::k_start_death_zoom);
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ADeathStartsTheDeathCamFromItsStartPoseAtTheDeathFrame) {
    for (app::DeathCause const cause :
         {app::DeathCause::k_killed, app::DeathCause::k_suicide, app::DeathCause::k_crater}) {
        m_state = DeathState{};
        setLiveBody();
        (void)frame();
        ++m_death_view.count;
        m_death_view.cause = cause;
        setNoBody();
        std::int64_t const death_ns = m_in.now_ns;
        (void)frame();
        ASSERT_TRUE(m_state.death_cam.has_value()) << static_cast<int>(cause);
        EXPECT_FALSE(m_state.death_cam->from_top) << static_cast<int>(cause);
        EXPECT_EQ(m_state.death_cam->started_ns, death_ns) << static_cast<int>(cause);
    }
}

TEST_F(DeathTest, KillCamSkipWithoutAKillCamKeepsTheDeathCamAndPlays) {
    (void)die(app::DeathCause::k_suicide);
    ASSERT_TRUE(m_state.death_cam.has_value());
    command(KillCamSkip{});
    EXPECT_TRUE(m_state.death_cam.has_value());
    EXPECT_FALSE(m_requests.killcam.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
}

TEST_F(DeathTest, LatchSpawnReleaseWithoutCutLatchesAndKeepsTheDeathCam) {
    (void)die(app::DeathCause::k_suicide);
    setHeldBody(false);
    (void)frame();
    ASSERT_TRUE(m_state.death_cam.has_value());
    command(LatchSpawnRelease{false});
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_TRUE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, LatchSpawnReleaseWithCutLatchesAndEndsTheDeathCam) {
    (void)die(app::DeathCause::k_suicide);
    setHeldBody(false);
    (void)frame();
    ASSERT_TRUE(m_state.death_cam.has_value());
    command(LatchSpawnRelease{true});
    EXPECT_TRUE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, KillCamSkipAndReleaseWithAKillCamCutsTheDeathCamOnlyWhenAsked) {
    for (bool const cut : {false, true}) {
        SCOPED_TRACE(cut);
        m_state = DeathState{};
        m_killcam = {};
        m_session.killcam_possible = true;
        m_context.respawn_hold = 5 * k_second_ns * ns;
        (void)die(app::DeathCause::k_killed);
        ASSERT_TRUE(m_state.death_cam.has_value());
        killcamOn(7, 123);
        (void)frame();
        ASSERT_TRUE(m_state.killcam_on);
        m_requests = {};
        command(KillCamSkipAndRelease{cut});
        EXPECT_FALSE(m_state.killcam_on);
        EXPECT_TRUE(m_state.spawn_release_latched);
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
        EXPECT_EQ(m_state.death_cam.has_value(), !cut);
    }
}

TEST_F(DeathTest, AfterDeathClockRunsWithTheKillCamAndClearsAfterIt) {
    // no death cam: the kill-cam alone runs the clock
    m_in.supports_mouselook = false;
    m_session.killcam_possible = true;
    m_context.respawn_hold = 5 * k_second_ns * ns;
    (void)die();
    EXPECT_FALSE(m_state.killcam_shown_at_ns.has_value());
    killcamOn(7, 123);
    (void)frame();
    ASSERT_TRUE(m_state.killcam_shown_at_ns.has_value());

    killcamEndsOnItsOwn();
    (void)frame();
    EXPECT_FALSE(m_state.killcam_shown_at_ns.has_value());
}

// --- the death edge from the server's answer ---

class DeathAnswerTest : public DeathTest {
   protected:
    // A kill-cam session in which a death in play starts the grace.
    void killcamSession() {
        m_session.killcam_possible = true;
        m_context.respawn_hold = 5 * k_second_ns * ns;
        ASSERT_GT(app::killCamLead(m_context.respawn_hold), 0 * ns);
    }

    // The view keeps its body state and takes a refusal count of `refusals`.
    void refuse(std::uint32_t refusals) {
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->local.respawn_refusals = refusals;
        m_in.view = view;
    }

    // A frame at wall time `at_ns`.
    CameraRequest frameAt(std::int64_t at_ns) {
        m_in.now_ns = at_ns;
        return frame();
    }
};

TEST_F(DeathAnswerTest, LiveToHeldIsOneEdgeAndTheLaterCountIsNone) {
    killcamSession();
    setLiveBody();
    (void)frame();
    setHeldBody(false);
    (void)frame();
    EXPECT_TRUE(m_state.after_death) << "the held body alone is the edge";
    EXPECT_FALSE(m_state.death_answer_pending) << "the answer is here";
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_FALSE(m_requests.respawn.has_value());
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value()) << "a kill-cam can follow";
    std::int64_t const grace = *m_state.killcam_grace_until_ns;

    (void)frame();
    m_funnel.map_edit_mode = true;  // an edge would end it
    ++m_death_view.count;
    setHeldBody(false);
    (void)frame();
    EXPECT_TRUE(m_funnel.map_edit_mode) << "the count of the same death is no second edge";
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_EQ(*m_state.killcam_grace_until_ns, grace) << "the grace is not restarted";
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathAnswerTest, CountInTheVanishWaitIsTheEdgeAndAHeldBodyAnswersIt) {
    setLiveBody();
    (void)frame();
    setNoBody();  // the predicted vanish, no count yet
    (void)frame();
    EXPECT_FALSE(m_state.after_death) << "a vanish alone is no edge";
    EXPECT_TRUE(m_state.vanish_wait_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);

    ++m_death_view.count;
    setNoBody();
    (void)frame();
    EXPECT_TRUE(m_state.after_death);
    EXPECT_TRUE(m_state.death_answer_pending);
    EXPECT_FALSE(m_state.vanish_wait_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);

    setHeldBody(false);
    (void)frame();
    EXPECT_FALSE(m_state.death_answer_pending);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    for (int i = 0; i < 3; ++i) {
        (void)frame();
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "frame " << i;
    }
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathAnswerTest, VanishWithNoCountOpensTheSpawnScreenExactlyAtTheBound) {
    setLiveBody();
    (void)frame();
    std::int64_t const vanished = m_in.now_ns;
    setNoBody();
    (void)frameAt(vanished);
    std::int64_t const bound = vanished + app::k_killcam_start_grace_ns;
    (void)frameAt(bound - k_frame_ns);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "inside the vanish wait";
    (void)frameAt(bound - 1);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "the last moment before the bound";
    (void)frameAt(bound);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn) << "a loss without a death";
    EXPECT_FALSE(m_state.after_death);
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathAnswerTest, CountJustBeforeTheVanishBoundIsAnEdgeAndNoSpawnScreen) {
    setLiveBody();
    (void)frame();
    std::int64_t const vanished = m_in.now_ns;
    setNoBody();
    (void)frameAt(vanished);
    std::int64_t const bound = vanished + app::k_killcam_start_grace_ns;
    ++m_death_view.count;
    setNoBody();
    (void)frameAt(bound - k_frame_ns);
    EXPECT_TRUE(m_state.after_death);
    EXPECT_TRUE(m_state.death_answer_pending);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    (void)frameAt(bound);
    (void)frameAt(bound + k_frame_ns);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "the pending answer keeps play";
}

TEST_F(DeathAnswerTest, RefusalWithNoBodyAndNoKillCamOpensTheSpawnScreenAsTheMapKeyWould) {
    (void)die();
    command(LatchSpawnRelease{});
    ASSERT_TRUE(m_state.death_answer_pending);
    m_funnel.reopen_with_spot = !ui::reopenWithSpot(m_funnel.join_funnel, true);
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_EQ(m_funnel.reopen_with_spot, ui::reopenWithSpot(m_funnel.join_funnel, true));
    EXPECT_FALSE(m_state.death_answer_pending);
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.spawn_release_latched);
    EXPECT_EQ(m_state.seen_respawn_refusals, 1U);
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_EQ(respawnsIssued(), 0U);
}

TEST_F(DeathAnswerTest, RefusalDuringAKillCamWaitsForItsEndOnItsOwn) {
    killcamSession();
    (void)die();
    killcamOn(7, 123);
    (void)frame();
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "the kill-cam stays";
    EXPECT_TRUE(m_state.killcam_on);
    EXPECT_TRUE(m_state.respawn_refused);

    killcamEndsOnItsOwn();
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_state.respawn_refused);
}

TEST_F(DeathAnswerTest, RefusalDuringAKillCamLandsOnTheSpawnScreenWhenSkipped) {
    killcamSession();
    (void)die();
    killcamOn(7, 123);
    (void)frame();
    refuse(1);
    (void)frame();
    ASSERT_EQ(m_screen.app_mode, AppMode::k_playing);
    command(KillCamSkip{});
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, RefusalDuringTheGraceLandsOnTheSpawnScreenWhenTheGraceEnds) {
    killcamSession();
    (void)die();
    ASSERT_TRUE(m_state.killcam_grace_until_ns.has_value());
    std::int64_t const grace = *m_state.killcam_grace_until_ns;
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "the grace still runs";
    EXPECT_TRUE(m_state.respawn_refused);
    (void)frameAt(grace + k_frame_ns);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, RefusalWithALiveBodyWaitsForTheFirstFrameWithoutOne) {
    setLiveBody();
    (void)frame();
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_state.seen_respawn_refusals, 0U) << "not consumed while the body lives";
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);

    setNoBody();
    refuse(1);
    (void)frame();
    EXPECT_EQ(m_state.seen_respawn_refusals, 1U);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, LatchWhilePendingFiresOnceTheHeldAnswerIsReady) {
    (void)die();
    ASSERT_TRUE(m_state.death_answer_pending);
    command(LatchSpawnRelease{});
    (void)frame();
    EXPECT_TRUE(m_state.spawn_release_latched) << "a pending answer keeps the latch";
    EXPECT_FALSE(m_requests.spawn_release.has_value());

    setHeldBody(true);
    (void)frame();
    EXPECT_TRUE(m_requests.spawn_release.has_value());
    m_requests = {};
    setHeldBody(true);
    (void)frame();
    EXPECT_FALSE(m_requests.spawn_release.has_value()) << "one release only";
}

TEST_F(DeathAnswerTest, LatchWhilePendingLapsesOnARefusal) {
    (void)die();
    command(LatchSpawnRelease{});
    refuse(1);
    (void)frame();
    EXPECT_FALSE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_requests.spawn_release.has_value());
}

TEST_F(DeathAnswerTest, TutorialTakesNoEdgeAndNoRefusal) {
    m_session.tutorial_active = true;
    (void)die();
    EXPECT_FALSE(m_state.after_death);
    refuse(1);
    (void)frame();
    EXPECT_FALSE(m_state.respawn_refused);
    EXPECT_NE(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, WatchingTakesNoEdgeAndNoRefusal) {
    m_funnel.join_funnel.watching = true;
    (void)die();
    EXPECT_FALSE(m_state.after_death);
    refuse(1);
    (void)frame();
    EXPECT_FALSE(m_state.respawn_refused);
    EXPECT_NE(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, WaitingAfterACountPlaysAndClearsTheLatch) {
    (void)dieAs(ui::BodilessKind::k_waiting_turn);
    command(LatchSpawnRelease{});
    (void)frame();
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    EXPECT_FALSE(m_state.death_answer_pending);
    EXPECT_FALSE(m_state.spawn_release_latched);
}

TEST_F(DeathAnswerTest, RepickWhilePendingRespawnsAtTheSpotHeldAsTheJoinHadARealSpawn) {
    m_context.respawn_hold = 3 * k_second_ns * ns;  // publishRespawn holds only a positive hold
    for (bool const real : {true, false}) {
        SCOPED_TRACE(real);
        m_ids = {};
        m_state = {};
        m_screen = {};
        (void)die();
        ASSERT_TRUE(m_state.death_answer_pending);
        m_state.had_real_spawn = real;
        m_state.loadout_repick_pending = true;
        m_requests = {};
        (void)frame();
        EXPECT_EQ(respawnsIssued(), 1U);
        ASSERT_TRUE(m_requests.respawn.has_value());
        EXPECT_FALSE(m_requests.respawn->reserve_only);
        EXPECT_NEAR(m_requests.respawn->slice.origin.x, m_funnel.remembered_spawn->origin.x, 1e-6);
        EXPECT_NEAR(m_requests.respawn->slice.origin.y, m_funnel.remembered_spawn->origin.y, 1e-6);
        EXPECT_EQ(m_requests.respawn->hold_until_release, real);
        EXPECT_FALSE(m_state.loadout_repick_pending);
    }
}

TEST_F(DeathAnswerTest, RefusalBeforeTheCountLandsTheDeathOnTheSpawnScreenWithNothingPending) {
    m_context.respawn_hold = 3 * k_second_ns * ns;
    setLiveBody();
    (void)frame();
    setNoBody();
    refuse(1);
    (void)frame();
    EXPECT_TRUE(m_state.refused_before_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);

    ++m_death_view.count;
    setNoBody();
    refuse(1);
    m_requests = {};
    (void)frame();
    EXPECT_TRUE(m_state.after_death) << "the count is the edge";
    EXPECT_FALSE(m_state.death_answer_pending) << "its answer already came";
    EXPECT_FALSE(m_state.refused_before_death);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);

    command(LatchSpawnRelease{});
    m_state.loadout_repick_pending = true;
    m_requests = {};
    (void)frame();
    EXPECT_FALSE(m_requests.respawn.has_value()) << "nothing awaited, nothing re-published";
    EXPECT_FALSE(m_requests.spawn_release.has_value());
    EXPECT_FALSE(m_state.spawn_release_latched);
    EXPECT_EQ(respawnsIssued(), 0U);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, RefusalBeforeTheCountWithAKillCamInTheCountFrameLandsWhenItEnds) {
    for (bool const skip : {false, true}) {
        SCOPED_TRACE(skip);
        m_state = {};
        m_screen = {};
        m_killcam = {};
        m_death_view = {};
        killcamSession();
        setLiveBody();
        (void)frame();
        setNoBody();
        refuse(1);
        (void)frame();
        ASSERT_TRUE(m_state.refused_before_death);

        ++m_death_view.count;
        setNoBody();
        refuse(1);
        killcamOn(7, 123);
        (void)frame();
        EXPECT_TRUE(m_state.killcam_on);
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "the kill-cam plays first";
        EXPECT_TRUE(m_state.respawn_refused);

        if (skip) {
            command(KillCamSkip{});
        } else {
            killcamEndsOnItsOwn();
            (void)frame();
        }
        EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    }
}

TEST_F(DeathAnswerTest, RefusalBeforeTheCountClearsWithALiveBodyAndForgetSpawnPicks) {
    m_state.refused_before_death = true;
    setLiveBody();
    (void)frame();
    EXPECT_FALSE(m_state.refused_before_death);
    m_state.refused_before_death = true;
    forgetSpawnPicks(m_funnel, m_state);
    EXPECT_FALSE(m_state.refused_before_death);
}

TEST_F(DeathAnswerTest, HeldBodyAfterAPickEndsTheAwaitAndItsLossWithoutADeathWaitsTheVanish) {
    m_screen.app_mode = AppMode::k_birds_eye_select_spawn;
    noteRespawnPublished(m_state);
    setHeldBody(false);
    (void)frame();
    EXPECT_FALSE(m_state.awaiting_respawn) << "an armored held body ends the await";
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);

    m_screen.app_mode = AppMode::k_playing;  // the screen closed over the held body
    setHeldBody(false);
    (void)frame();
    std::int64_t const vanished = m_in.now_ns;
    setNoBody();  // a forced team move: no count
    (void)frameAt(vanished);
    std::int64_t const bound = vanished + app::k_killcam_start_grace_ns;
    (void)frameAt(bound - 1);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_playing);
    (void)frameAt(bound);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, BodyLostAfterTheDeathEdgeOpensTheSpawnScreenAtOnce) {
    setLiveBody();
    (void)frame();
    setHeldBody(false);
    (void)frame();
    ASSERT_TRUE(m_state.after_death);
    ASSERT_EQ(m_screen.app_mode, AppMode::k_playing);
    setNoBody();
    (void)frame();
    EXPECT_FALSE(m_state.vanish_wait_until_ns.has_value());
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

TEST_F(DeathAnswerTest, VanishThenAHeldBodyWithNoCountOpensNoSpawnScreen) {
    setLiveBody();
    (void)frame();
    std::int64_t const vanished = m_in.now_ns;
    setNoBody();
    (void)frameAt(vanished);
    setHeldBody(false);
    (void)frameAt(vanished + k_frame_ns);
    for (int i = 0; i < 4; ++i) {
        (void)frameAt(vanished + app::k_killcam_start_grace_ns + i * k_frame_ns);
        EXPECT_EQ(m_screen.app_mode, AppMode::k_playing) << "frame " << i;
    }
}

TEST_F(DeathAnswerTest, NoVanishWaitInATutorialOrWhileWatching) {
    for (bool const tutorial : {true, false}) {
        SCOPED_TRACE(tutorial);
        m_state = {};
        m_session.tutorial_active = tutorial;
        m_funnel.join_funnel.watching = !tutorial;
        setLiveBody();
        (void)frame();
        setNoBody();
        (void)frame();
        EXPECT_FALSE(m_state.vanish_wait_until_ns.has_value());
    }
}

TEST_F(DeathAnswerTest, SuicideAnsweredByAHeldBodyZoomsFromTheLastLivePose) {
    m_cameras.last_live_ego_pos_mm = Vec3d{1'000.0, 2'000.0, 300.0};
    m_cameras.last_live_body_yaw = 0.5;
    m_cameras.last_ego_pos_mm = Vec3d{-4'000.0, 500.0, 0.0};  // the held body at the spawn point
    m_cameras.last_body_yaw = -1.0;
    setLiveBody();
    (void)frame();
    ++m_death_view.count;
    m_death_view.cause = app::DeathCause::k_suicide;
    setHeldBody(false);
    CameraRequest const out = frame();
    EXPECT_EQ(out.kind, Kind::k_start_death_zoom);
    ASSERT_TRUE(m_state.death_cam.has_value());
    CameraPose const want = ui::deathZoomStartPose(Vec3d{1'000.0, 2'000.0, 300.0}, 0.5);
    EXPECT_DOUBLE_EQ(m_state.death_cam->start.position_mm.x, want.position_mm.x);
    EXPECT_DOUBLE_EQ(m_state.death_cam->start.position_mm.y, want.position_mm.y);
    EXPECT_DOUBLE_EQ(m_state.death_cam->start.position_mm.z, want.position_mm.z);
    EXPECT_DOUBLE_EQ(m_state.death_cam->start.yaw_rad, want.yaw_rad);
    EXPECT_DOUBLE_EQ(m_state.death_cam->start.pitch_rad, want.pitch_rad);
}

TEST_F(DeathAnswerTest, ForgetSpawnPicksKeepsTheSeenRefusalCount) {
    m_state.seen_respawn_refusals = 3;
    forgetSpawnPicks(m_funnel, m_state);
    EXPECT_EQ(m_state.seen_respawn_refusals, 3U);
}

// --- direct helpers ---

TEST_F(DeathTest, NoteRespawnPublishedAwaits) {
    noteRespawnPublished(m_state);
    EXPECT_TRUE(m_state.awaiting_respawn);
}

TEST_F(DeathTest, OpenSpawnScreenEndsGraceAndDeathCam) {
    m_state.killcam_grace_until_ns = m_in.now_ns;
    m_state.death_cam = DeathCam{};
    m_funnel.have_live_pick = true;
    openSpawnScreen(m_state, m_screen, m_funnel);
    EXPECT_EQ(m_screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_TRUE(m_funnel.map_view_reset_pending);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
    EXPECT_FALSE(m_state.death_cam.has_value());
}

TEST_F(DeathTest, ReleaseSpawnConsumesOneIdPerRelease) {
    releaseSpawn(m_state, m_screen, m_funnel, std::nullopt, m_ids, m_requests);
    ASSERT_TRUE(m_requests.spawn_release.has_value());
    std::uint64_t const first = m_requests.spawn_release->request_id;
    releaseSpawn(m_state, m_screen, m_funnel, std::nullopt, m_ids, m_requests);
    EXPECT_GT(m_requests.spawn_release->request_id, first);
    EXPECT_FALSE(m_state.dismissed_killcam_death_ns.has_value());
}

TEST_F(DeathTest, ForgetSpawnPicksClearsEveryPickAndPendingRespawn) {
    m_funnel.remembered_spawn = Slice{Vec3d{1.0, 2.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    m_funnel.published_spawn = Slice{Vec3d{1.0, 2.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    m_funnel.spawn_veil_at_ns = m_in.now_ns;
    m_funnel.have_live_pick = true;
    m_funnel.reopen_with_spot = true;
    m_funnel.map_edit_mode = true;
    m_funnel.spawn_pick_refused = SpawnPickRefusal::k_reserved_nearby;
    m_state.awaiting_respawn = true;
    m_state.spawn_release_latched = true;
    m_state.loadout_repick_pending = true;
    m_state.loadout_reservation_pending = true;
    m_state.had_real_spawn = true;
    m_state.after_death = true;
    m_state.death_answer_pending = true;
    m_state.respawn_refused = true;
    m_state.killcam_grace_until_ns = m_in.now_ns;

    forgetSpawnPicks(m_funnel, m_state);

    EXPECT_FALSE(m_funnel.remembered_spawn.has_value());
    EXPECT_FALSE(m_funnel.published_spawn.has_value());
    EXPECT_FALSE(m_funnel.spawn_veil_at_ns.has_value());
    EXPECT_FALSE(m_funnel.have_live_pick);
    EXPECT_FALSE(m_funnel.reopen_with_spot);
    EXPECT_FALSE(m_funnel.map_edit_mode);
    EXPECT_EQ(m_funnel.spawn_pick_refused, SpawnPickRefusal::k_none);
    EXPECT_FALSE(m_state.awaiting_respawn);
    EXPECT_FALSE(m_state.spawn_release_latched);
    EXPECT_FALSE(m_state.loadout_repick_pending);
    EXPECT_FALSE(m_state.loadout_reservation_pending);
    EXPECT_FALSE(m_state.had_real_spawn);
    EXPECT_FALSE(m_state.after_death);
    EXPECT_FALSE(m_state.death_answer_pending);
    EXPECT_FALSE(m_state.respawn_refused);
    EXPECT_FALSE(m_state.killcam_grace_until_ns.has_value());
}

TEST_F(DeathTest, ForgetSpawnPicksEndsTheVanishWait) {
    m_state.vanish_wait_until_ns = m_in.now_ns;
    forgetSpawnPicks(m_funnel, m_state);
    EXPECT_FALSE(m_state.vanish_wait_until_ns.has_value());
}

TEST_F(DeathTest, ForgetSpawnPicksKeepsTheLoadout) {
    m_funnel.pending_loadout = defaultLoadout(suit::SuitType::k_heavy);
    m_funnel.pending_loadout_index = 2;
    m_funnel.loadout_picks = 7;
    Loadout const before = m_funnel.pending_loadout;
    forgetSpawnPicks(m_funnel, m_state);
    EXPECT_EQ(m_funnel.pending_loadout.suit, before.suit);
    EXPECT_EQ(m_funnel.pending_loadout.weapons, before.weapons);
    EXPECT_EQ(m_funnel.pending_loadout_index, std::optional<int>{2});
    EXPECT_EQ(m_funnel.loadout_picks, 7U);
}

}  // namespace
}  // namespace unbound::shell
