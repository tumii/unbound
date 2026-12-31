/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/cameras.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/spectate.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/ui/tutorial_view.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_phase.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/rules.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;

PlayerState makeAgent(std::uint64_t id) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = 1;
    agent.live.vitals.armor = 500;
    return agent;
}

class CamerasTest : public ::testing::Test {
   protected:
    CamerasTest() {
        m_session.net_mode = ShellNetMode::k_local;
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_in.backend_3d = true;
        m_in.supports_mouselook = true;
        m_context.supports_mouselook = true;
        m_context.can_hot_swap = true;
        setView(true);
        m_state = makeCameraState(m_session, m_config, Vec3d{});
    }

    void setView(bool has_body, ui::BodilessKind kind = ui::BodilessKind::k_owed,
                 std::vector<PlayerState> others = {}) {
        auto view = std::make_shared<SessionView>();
        view->local.has_body = has_body;
        view->local.bodiless_kind = kind;
        view->local.state = makeAgent(42);
        view->others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
        m_in.view = view;
    }

    // No body as `kind`, team 1 in shootout live with teammate 5 at its line's front; agents 9 and
    // 5 on the field.
    void setShootoutBodiless(ui::BodilessKind kind) {
        auto view = std::make_shared<SessionView>();
        view->local.has_body = false;
        view->local.bodiless_kind = kind;
        view->match.phase = MatchPhase::k_live;
        view->match.local_team = 1;
        view->match.shootout_lines[1] = {5, 42};
        view->others = std::make_shared<std::vector<PlayerState> const>(
            std::vector<PlayerState>{makeAgent(9), makeAgent(5)});
        m_in.view = view;
    }

    CameraCommandOutput run(std::vector<ShellCommand> const& commands) {
        return applyCameraCommands(m_state, m_in, commands, m_context, m_ids, m_requests);
    }

    WatchOutput watch(CameraRequest const& request = {}, WatchContext context = {}) {
        context.supports_mouselook = true;
        WatchOutput const out = updateWatching(m_state, m_in, request, context);
        m_in.now_ns += k_frame_ns;
        return out;
    }

    // Puts the cameras into a watching spectator with agents 5 and 9 on the field.
    void startWatching() {
        setView(false, ui::BodilessKind::k_watching, {makeAgent(5), makeAgent(9)});
        WatchContext context;
        context.funnel_watching = true;
        (void)watch({}, context);
        ASSERT_TRUE(m_state.spectating);
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    FrameInputs m_in;
    CameraContext m_context;
    RequestState m_ids;
    ShellRequests m_requests;
    CameraState m_state;
};

// --- initial state ---

TEST_F(CamerasTest, InitialStateIsSideViewWithNothingToggled) {
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.spectating);
    EXPECT_FALSE(m_state.debug_spectate);
    EXPECT_FALSE(m_state.debug_overlay_visible);
    EXPECT_FALSE(m_state.pending_backend_swap);
    EXPECT_EQ(activeViewMode(m_state), ViewMode::k_side);
}

TEST_F(CamerasTest, InitialMouselookViewFollowsConfigViewMode) {
    m_config.view_mode = "first";
    EXPECT_EQ(makeCameraState(m_session, m_config, Vec3d{}).last_mouselook_view, 0);

    m_config.view_mode = "third";
    m_config.third_1_enabled = false;
    CameraState const third = makeCameraState(m_session, m_config, Vec3d{});
    EXPECT_EQ(third.last_mouselook_view, 2);
    EXPECT_EQ(third.spectate_port, 2);
}

// --- view cycling and the policy gates ---

TEST_F(CamerasTest, ToggleViewFromSideEntersTheRememberedView) {
    m_state.last_mouselook_view = 0;
    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_EQ(m_state.mouselook_view, 0);
}

TEST_F(CamerasTest, ToggleViewCyclesFirstThroughEnabledPortsBackToFirst) {
    m_config.third_2_enabled = false;
    (void)run({SelectView{0}});
    ASSERT_EQ(m_state.mouselook_view, 0);

    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.mouselook_view, 1);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_third);
    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.mouselook_view, 3);
    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.mouselook_view, 0);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
}

TEST_F(CamerasTest, LastViewAskedForInAStepWins) {
    (void)run({SelectView{2}, SelectView{0}});
    EXPECT_EQ(m_state.mouselook_view, 0);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
}

TEST_F(CamerasTest, SwitchingMouselookViewsKeepsTheHeading) {
    (void)run({SelectView{0}});
    m_state.look_heading_yaw = 1.25;
    (void)run({SelectView{1}});
    EXPECT_EQ(m_state.view_mode, ViewMode::k_third);
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, 1.25);
}

TEST_F(CamerasTest, ClampedSessionRefusesToEnterMouselook) {
    m_session.net_mode = ShellNetMode::k_none;  // a client whose announced session is clamped
    m_state.client_session_unclamped = false;
    ASSERT_FALSE(sessionFreeHeading(m_state, m_session));
    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
}

TEST_F(CamerasTest, ToggleViewOnTheTwoDBackendRequestsTheSwap) {
    m_context.supports_mouselook = false;
    m_in.supports_mouselook = false;
    m_in.backend_3d = false;
    (void)run({ToggleView{}});
    EXPECT_TRUE(m_state.pending_backend_swap);
}

TEST_F(CamerasTest, ToggleViewWithNoThreeDBackendStaysInSide) {
    m_context.supports_mouselook = false;
    m_context.can_hot_swap = false;
    m_in.supports_mouselook = false;
    m_in.backend_3d = false;
    (void)run({ToggleView{}});
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.pending_backend_swap);
}

TEST_F(CamerasTest, SideViewLeavesMouselookThenRequestsTheSwap) {
    (void)run({SelectView{0}});
    ASSERT_NE(m_state.view_mode, ViewMode::k_side);
    (void)run({SideView{}});
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.pending_backend_swap);
    (void)run({SideView{}});
    EXPECT_TRUE(m_state.pending_backend_swap);
}

TEST_F(CamerasTest, ToggleDebugSpectateAndDebugOverlayFlipTheirFlags) {
    (void)run({ToggleDebugSpectate{}, ToggleDebugOverlay{}});
    EXPECT_TRUE(m_state.debug_spectate);
    EXPECT_TRUE(m_state.debug_overlay_visible);
    (void)run({ToggleDebugSpectate{}, ToggleDebugOverlay{}});
    EXPECT_FALSE(m_state.debug_spectate);
    EXPECT_FALSE(m_state.debug_overlay_visible);
}

TEST_F(CamerasTest, DebugSpectateFreeFlyTakesAWheelNotch) {
    (void)run({ToggleDebugSpectate{}});
    m_state.spectator_camera.freeFly();
    CameraCommandOutput const out = run({Wheel{1.0F}});
    EXPECT_TRUE(out.wheel_notches_taken.up);
    EXPECT_FALSE(out.wheel_notches.up);
    EXPECT_GT(m_state.spectator_wheel_notches, 0.0);
}

// An unbound wheel notch in the side view goes to the renderer for the side view (the 2D zoom),
// on a mouselook backend and on one without.
TEST_F(CamerasTest, AnUnboundWheelNotchInTheSideViewGoesToTheRendererForTheSideView) {
    ASSERT_EQ(activeViewMode(m_state), ViewMode::k_side);
    for (bool const mouselook : {true, false}) {
        m_context.supports_mouselook = mouselook;
        m_in.supports_mouselook = mouselook;
        for (float const notch : {1.0F, -1.0F}) {
            CameraCommandOutput const out = run({Wheel{notch}});
            ASSERT_TRUE(out.renderer_wheel.has_value()) << mouselook << notch;
            EXPECT_EQ(out.renderer_wheel->notches, notch) << mouselook;
            EXPECT_EQ(out.renderer_wheel->view_mode, ViewMode::k_side) << mouselook;
            EXPECT_FALSE(out.wheel_fov_step_in) << mouselook;
            EXPECT_FALSE(out.wheel_fov_step_out) << mouselook;
        }
    }
}

// --- mouselook enter/leave and the free heading ---

TEST_F(CamerasTest, SessionFreeHeadingPerSessionKind) {
    EXPECT_TRUE(sessionFreeHeading(m_state, m_session));

    ShellSession host;
    host.net_mode = ShellNetMode::k_listen_host;
    host.host_session_unclamped = true;
    EXPECT_TRUE(sessionFreeHeading(m_state, host));
    host.host_session_unclamped = false;
    EXPECT_FALSE(sessionFreeHeading(m_state, host));

    ShellSession client;
    m_state.client_session_unclamped = true;
    EXPECT_TRUE(sessionFreeHeading(m_state, client));
    m_state.client_session_unclamped = false;
    EXPECT_FALSE(sessionFreeHeading(m_state, client));
}

TEST_F(CamerasTest, EnterMouselookSeedsHeadingAndIssuesFreeHeadingInLocalPlay) {
    m_state.look_view_pitch = 0.4;
    m_context.active_slice = Slice{Vec3d{}, Vec3d{0.0, 1.0, 0.0}};
    CameraEffects const effects =
        enterMouselook(m_state, 1, m_context, m_session, m_ids, m_requests);
    EXPECT_FALSE(effects.slice.has_value());
    EXPECT_EQ(m_state.view_mode, ViewMode::k_third);
    EXPECT_EQ(m_state.last_mouselook_view, 1);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.0);
    ASSERT_TRUE(m_requests.constraint.has_value());
    EXPECT_FALSE(m_requests.constraint->constraint.plane.has_value());

    // reseedLook toward the same direction gives the same heading.
    double const seeded = m_state.look_heading_yaw;
    m_state.look_heading_yaw += 1.0;
    reseedLook(m_state, Vec3d{0.0, 1.0, 0.0});
    EXPECT_NEAR(m_state.look_heading_yaw, seeded, 1e-9);
}

TEST_F(CamerasTest, EnterMouselookOnAClientIssuesNoConstraint) {
    ShellSession client;
    m_state.client_session_unclamped = true;
    (void)enterMouselook(m_state, 0, m_context, client, m_ids, m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_requests.constraint.has_value());
}

TEST_F(CamerasTest, ReseedLookInSideChangesNothing) {
    m_state.look_heading_yaw = 0.7;
    m_state.look_view_pitch = 0.2;
    reseedLook(m_state, Vec3d{0.0, -1.0, 0.0});
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, 0.7);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.2);
}

// --- followTutorialRespawn ---

ui::TutorialView respawnView(std::uint32_t generation, std::optional<double> yaw) {
    ui::TutorialView view;
    view.respawn_generation = generation;
    view.respawn_yaw_rad = yaw;
    return view;
}

TEST_F(CamerasTest, ANewTutorialRespawnReseedsTheMouselookTowardItsYaw) {
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    double const yaw = 2.0;
    CameraState expected = m_state;
    reseedLook(expected, Vec3d{std::cos(yaw), std::sin(yaw), 0.0});
    m_state.look_heading_yaw = expected.look_heading_yaw - 1.0;
    m_state.look_view_pitch = 0.3;
    followTutorialRespawn(m_state, respawnView(1, yaw));
    EXPECT_NEAR(m_state.look_heading_yaw, expected.look_heading_yaw, 1e-9);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.0);
    EXPECT_EQ(m_state.tutorial_respawns_seen, 1u);
}

TEST_F(CamerasTest, TheSameTutorialRespawnGenerationAgainChangesNothing) {
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    followTutorialRespawn(m_state, respawnView(1, 2.0));
    m_state.look_heading_yaw = 0.25;
    m_state.look_view_pitch = 0.3;
    followTutorialRespawn(m_state, respawnView(1, 2.0));
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, 0.25);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.3);
    EXPECT_EQ(m_state.tutorial_respawns_seen, 1u);
}

TEST_F(CamerasTest, ATutorialRespawnInSideViewLeavesTheLookButIsRecorded) {
    ASSERT_EQ(m_state.view_mode, ViewMode::k_side);
    m_state.look_heading_yaw = 0.7;
    m_state.look_view_pitch = 0.2;
    followTutorialRespawn(m_state, respawnView(1, 2.0));
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, 0.7);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.2);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_EQ(m_state.tutorial_respawns_seen, 1u);
}

TEST_F(CamerasTest, ATutorialRespawnWithoutAYawOnlyRecordsTheGeneration) {
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    m_state.look_heading_yaw = 0.25;
    m_state.look_view_pitch = 0.3;
    followTutorialRespawn(m_state, respawnView(2, std::nullopt));
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, 0.25);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, 0.3);
    EXPECT_EQ(m_state.tutorial_respawns_seen, 2u);
}

TEST_F(CamerasTest, LeaveMouselookInPlayReclampsThroughTheEgo) {
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    m_state.last_ego_pos_mm = Vec3d{1000.0, 2000.0, 300.0};
    m_requests = {};
    CameraEffects const effects = leaveMouselook(m_state, m_context, m_session, m_ids, m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    ASSERT_TRUE(effects.slice.has_value());
    // The ego lies in the new vertical plane: its offset from the origin has no component
    // across the slice direction in the horizontal plane.
    Vec3d const d = effects.slice->direction;
    Vec3d const off = m_state.last_ego_pos_mm - effects.slice->origin;
    EXPECT_NEAR(off.x * d.y - off.y * d.x, 0.0, 1e-6);
    ASSERT_TRUE(m_requests.constraint.has_value());
    ASSERT_TRUE(m_requests.constraint->constraint.plane.has_value());
}

TEST_F(CamerasTest, LeaveMouselookAwaitingRespawnKeepsTheSlice) {
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    m_context.awaiting_respawn = true;
    CameraEffects const effects = leaveMouselook(m_state, m_context, m_session, m_ids, m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(effects.slice.has_value());
}

// --- backend swap and the view policy ---

TEST_F(CamerasTest, SuccessfulSwapToTwoDEndsDebugSpectateAndMouselook) {
    (void)run({SelectView{0}});
    (void)run({ToggleDebugSpectate{}});
    (void)applyBackendSwap(m_state, BackendSwap{true, false}, true, m_context, m_session, m_ids,
                           m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.debug_spectate);
}

TEST_F(CamerasTest, SuccessfulSwapToThreeDChangesNothing) {
    (void)run({SelectView{0}});
    (void)run({ToggleDebugSpectate{}});
    (void)applyBackendSwap(m_state, BackendSwap{true, true}, true, m_context, m_session, m_ids,
                           m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_TRUE(m_state.debug_spectate);
    EXPECT_FALSE(m_state.mouselook_swap_failed);
}

TEST_F(CamerasTest, FailedSwapToThreeDMarksTheFailureAndLeavesMouselook) {
    (void)run({SelectView{0}});
    (void)run({ToggleDebugSpectate{}});
    (void)applyBackendSwap(m_state, BackendSwap{false, true}, true, m_context, m_session, m_ids,
                           m_requests);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.debug_spectate);
    EXPECT_TRUE(m_state.mouselook_swap_failed);
}

TEST_F(CamerasTest, BeginFrameTracksTheAnnouncedSession) {
    SessionView view;
    view.session.unclamped = true;
    (void)beginCameraFrame(m_state, view, m_session, m_context, m_ids, m_requests);
    EXPECT_TRUE(m_state.client_session_unclamped);
    view.session.unclamped = false;
    (void)beginCameraFrame(m_state, view, m_session, m_context, m_ids, m_requests);
    EXPECT_FALSE(m_state.client_session_unclamped);
}

// --- watching, kill-cam and follow ---

TEST_F(CamerasTest, WatchingEdgeStartsTheSpectatorCamerasOnce) {
    setView(false, ui::BodilessKind::k_watching, {makeAgent(5)});
    WatchContext context;
    context.funnel_watching = true;
    EXPECT_TRUE(watch({}, context).watch_started);
    EXPECT_TRUE(m_state.spectating);
    EXPECT_TRUE(m_state.watching_cameras);
    EXPECT_FALSE(watch({}, context).watch_started);
}

// --- the shootout auto-follow ---

TEST_F(CamerasTest, WaitingInLiveFliesToTheTeamsFighter) {
    (void)watch();  // a body last frame
    setShootoutBodiless(ui::BodilessKind::k_waiting_turn);
    (void)watch();
    EXPECT_TRUE(m_state.spectating);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
}

TEST_F(CamerasTest, AnOwedBodilessPlayerIsNotFlownToTheLineFront) {
    (void)watch();
    setShootoutBodiless(ui::BodilessKind::k_owed);
    (void)watch();
    EXPECT_NE(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
}

TEST_F(CamerasTest, AKillCamOnAsWaitingBeginsHoldsTheFlightUntilItIsOff) {
    (void)watch();
    setShootoutBodiless(ui::BodilessKind::k_waiting_turn);

    WatchContext on;
    on.killcam_on = true;
    (void)watch(CameraRequest{CameraRequest::Kind::k_enter_killcam, 9}, on);
    EXPECT_NE(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
    (void)watch({}, on);
    EXPECT_NE(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});

    (void)watch(CameraRequest{CameraRequest::Kind::k_leave_killcam, 0}, WatchContext{});
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
}

TEST_F(CamerasTest, KillCamEnterFollowsTheKillerAndLeaveRestoresTheCameraExactly) {
    startWatching();
    m_state.spectator_camera.topView();
    ui::SpectatorCamera const before = m_state.spectator_camera;

    WatchContext on;
    on.killcam_on = true;
    on.funnel_watching = true;
    (void)watch(CameraRequest{CameraRequest::Kind::k_enter_killcam, 9}, on);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{9});
    EXPECT_EQ(m_state.spectator_camera.followView(), ui::FollowView::k_first);

    WatchContext off;
    off.funnel_watching = true;
    (void)watch(CameraRequest{CameraRequest::Kind::k_leave_killcam, 0}, off);
    EXPECT_EQ(m_state.spectator_camera.mode(), before.mode());
    EXPECT_EQ(m_state.spectator_camera.target(), before.target());
    EXPECT_EQ(m_state.spectator_camera.followView(), before.followView());
    EXPECT_DOUBLE_EQ(m_state.spectator_camera.pose().position_mm.x, before.pose().position_mm.x);
    EXPECT_DOUBLE_EQ(m_state.spectator_camera.pose().position_mm.y, before.pose().position_mm.y);
    EXPECT_DOUBLE_EQ(m_state.spectator_camera.pose().position_mm.z, before.pose().position_mm.z);
    EXPECT_DOUBLE_EQ(m_state.spectator_camera.pose().yaw_rad, before.pose().yaw_rad);
    EXPECT_FALSE(m_state.spectate.following);
}

TEST_F(CamerasTest, SpectatorKeysApplyInPressedOrderAndTheQueueClears) {
    startWatching();
    WatchContext context;
    context.funnel_watching = true;

    (void)run({SpectatorKey{{SpectatorCommandKind::k_next}},
               SpectatorKey{{SpectatorCommandKind::k_top}}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_top);
    EXPECT_TRUE(m_state.pending_spectator_commands.empty());

    (void)run({SpectatorKey{{SpectatorCommandKind::k_top}},
               SpectatorKey{{SpectatorCommandKind::k_next}}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_TRUE(m_state.spectator_camera.target().has_value());
}

TEST_F(CamerasTest, FollowFromHudFliesToTheAgentInFirstPersonFromFree) {
    followFromHud(m_state, 9);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{9});
    EXPECT_EQ(m_state.spectator_camera.followView(), ui::FollowView::k_first);
}

TEST_F(CamerasTest, FollowFromHudKeepsTheFollowView) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_third);
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{};
    (void)stepSpectatorCamera(m_state, m_in, context);
    followFromHud(m_state, 9);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{9});
    EXPECT_EQ(m_state.spectator_camera.followView(), ui::FollowView::k_third);
}

TEST_F(CamerasTest, DeathZoomFliesFreeWithNoFollow) {
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    CameraRequest zoom;
    zoom.kind = CameraRequest::Kind::k_start_death_zoom;
    (void)updateListener(m_state, m_in, zoom, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(m_state.spectator_camera.target().has_value());
}

TEST_F(CamerasTest, AHighlightCountsAsSpectating) {
    setView(true, ui::BodilessKind::k_owed, {makeAgent(5)});
    WatchContext context;
    (void)watch({}, context);
    ASSERT_FALSE(m_state.spectating);
    context.highlight_active = true;
    (void)watch({}, context);
    EXPECT_TRUE(m_state.spectating);
    context.highlight_active = false;
    (void)watch({}, context);
    EXPECT_FALSE(m_state.spectating);
}

// --- relative mouse motion and the look ---

TEST_F(CamerasTest, MouselookConsumesMotionAndTurnsTheView) {
    (void)run({SelectView{0}});
    LookContext look;
    look.supports_mouselook = true;
    look.relative_mouse = true;
    look.mouse_dx = 10.0F;
    look.mouse_dy = -5.0F;
    look.radians_per_pixel = 0.002;
    double const yaw = m_state.look_heading_yaw;
    double const pitch = m_state.look_view_pitch;
    MouseDelta const left = updateCameraLook(m_state, look);
    EXPECT_EQ(left.dx, 0.0F);
    EXPECT_EQ(left.dy, 0.0F);
    EXPECT_NE(m_state.look_heading_yaw, yaw);
    EXPECT_NE(m_state.look_view_pitch, pitch);
}

TEST_F(CamerasTest, OpposedMotionTurnsTheHeadingOppositeWays) {
    (void)run({SelectView{0}});
    LookContext look;
    look.supports_mouselook = true;
    look.relative_mouse = true;
    look.radians_per_pixel = 0.002;
    double const start = m_state.look_heading_yaw;
    look.mouse_dx = 10.0F;
    (void)updateCameraLook(m_state, look);
    double const right = m_state.look_heading_yaw - start;
    m_state.look_heading_yaw = start;
    look.mouse_dx = -10.0F;
    (void)updateCameraLook(m_state, look);
    double const left = m_state.look_heading_yaw - start;
    EXPECT_LT(right * left, 0.0);
}

TEST_F(CamerasTest, OpenSettingsLeaveTheMotionAndTheHeading) {
    (void)run({SelectView{0}});
    LookContext look;
    look.supports_mouselook = true;
    look.relative_mouse = true;
    look.panels.settings_open = true;
    look.mouse_dx = 10.0F;
    look.radians_per_pixel = 0.002;
    double const yaw = m_state.look_heading_yaw;
    MouseDelta const left = updateCameraLook(m_state, look);
    EXPECT_EQ(left.dx, 10.0F);
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, yaw);
}

TEST_F(CamerasTest, TheOpenLargeScoreboardHoldsTheViewAndReturnsTheMotion) {
    for (int const view : {0, 1}) {  // first person, then a third-person port
        (void)run({SelectView{view}});
        ASSERT_NE(m_state.view_mode, ViewMode::k_side);
        LookContext look;
        look.supports_mouselook = true;
        look.panels.large_scoreboard_open = true;
        look.mouse_dx = 10.0F;
        look.mouse_dy = -5.0F;
        look.radians_per_pixel = 0.002;
        double const yaw = m_state.look_heading_yaw;
        double const pitch = m_state.look_view_pitch;
        MouseDelta const held = updateCameraLook(m_state, look);
        EXPECT_EQ(held.dx, look.mouse_dx) << view;
        EXPECT_EQ(held.dy, look.mouse_dy) << view;
        EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, yaw) << view;
        EXPECT_DOUBLE_EQ(m_state.look_view_pitch, pitch) << view;

        look.panels.large_scoreboard_open = false;
        (void)updateCameraLook(m_state, look);
        EXPECT_NE(m_state.look_heading_yaw, yaw) << view;
        EXPECT_NE(m_state.look_view_pitch, pitch) << view;
    }
}

TEST_F(CamerasTest, SideViewLeavesTheMotionForTheSpectator) {
    LookContext look;
    look.supports_mouselook = true;
    look.relative_mouse = true;
    look.mouse_dx = 4.0F;
    look.mouse_dy = 3.0F;
    MouseDelta const left = updateCameraLook(m_state, look);
    EXPECT_EQ(left.dx, 4.0F);
    EXPECT_EQ(left.dy, 3.0F);
}

TEST_F(CamerasTest, DebugSpectateFreeFlyLeavesTheMotionAndHoldsTheHeading) {
    (void)run({SelectView{0}});
    (void)run({ToggleDebugSpectate{}});
    m_state.spectator_camera.freeFly();
    LookContext look;
    look.supports_mouselook = true;
    look.relative_mouse = true;
    look.mouse_dx = 6.0F;
    look.radians_per_pixel = 0.002;
    double const yaw = m_state.look_heading_yaw;
    MouseDelta const left = updateCameraLook(m_state, look);
    EXPECT_EQ(left.dx, 6.0F);
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, yaw);
}

// --- debug spectate ---

TEST_F(CamerasTest, SpectatorCamerasAreOnWhileSpectatingOrInDebugSpectate) {
    EXPECT_FALSE(spectatorCamerasOn(m_state));
    m_state.debug_spectate = true;
    EXPECT_TRUE(spectatorCamerasOn(m_state));
    m_state.debug_spectate = false;
    m_state.spectating = true;
    EXPECT_TRUE(spectatorCamerasOn(m_state));
}

TEST_F(CamerasTest, DebugSpectateRouteIsUnsetOutsideDebugSpectate) {
    m_state.spectator_camera.followInstant(42, ui::FollowView::k_first);
    EXPECT_FALSE(debugSpectateRoute(m_state).has_value());
}

TEST_F(CamerasTest, DebugSpectateRouteFollowsTheSpectatorModeAndView) {
    m_state.debug_spectate = true;
    m_state.spectator_camera.followInstant(42, ui::FollowView::k_third);
    EXPECT_EQ(debugSpectateRoute(m_state), std::optional{app::BodyInputRoute::k_full});
    m_state.spectator_camera.setFollowView(ui::FollowView::k_freelook);
    EXPECT_EQ(debugSpectateRoute(m_state), std::optional{app::BodyInputRoute::k_keys});
    m_state.spectator_camera.freeFly();
    EXPECT_EQ(debugSpectateRoute(m_state), std::optional{app::BodyInputRoute::k_none});
}

TEST_F(CamerasTest, AWatchersTargetsAreTheOthersOutsideDebugSpectate) {
    setView(false, ui::BodilessKind::k_watching, {makeAgent(5), makeAgent(9)});
    std::vector<PlayerState> const targets = spectatorTargets(m_state, *m_in.view);
    ASSERT_EQ(targets.size(), 2u);
    EXPECT_EQ(targets[0].spawn.agent_id, 5u);
    EXPECT_EQ(targets[1].spawn.agent_id, 9u);
}

TEST_F(CamerasTest, SpectatorTargetsAppendTheEgoLastInDebugSpectateWithABody) {
    setView(true, ui::BodilessKind::k_owed, {makeAgent(5), makeAgent(9)});
    m_state.debug_spectate = true;
    std::vector<PlayerState> const targets = spectatorTargets(m_state, *m_in.view);
    ASSERT_EQ(targets.size(), 3u);
    EXPECT_EQ(targets[0].spawn.agent_id, 5u);
    EXPECT_EQ(targets[1].spawn.agent_id, 9u);
    EXPECT_EQ(targets[2].spawn.agent_id, 42u);
}

TEST_F(CamerasTest, SpectatorTargetsLeaveOutABodilessEgo) {
    setView(false, ui::BodilessKind::k_owed, {makeAgent(5)});
    m_state.debug_spectate = true;
    std::vector<PlayerState> const targets = spectatorTargets(m_state, *m_in.view);
    ASSERT_EQ(targets.size(), 1u);
    EXPECT_EQ(targets[0].spawn.agent_id, 5u);
}

// The local player on `server_team` with agents 5 (team 1), 9 (team 2), 6 (team 1), 7 (team 0) and
// 8 (k_max_teams) on the field.
class OwnTeamTargetsTest : public CamerasTest {
   protected:
    using Ids = std::vector<std::uint64_t>;

    void setTeamView(std::uint8_t server_team, bool playback = false, bool has_body = false) {
        auto agent = [](std::uint64_t id, std::uint8_t team) {
            PlayerState a = makeAgent(id);
            a.spawn.team_id = team;
            return a;
        };
        auto view = std::make_shared<SessionView>();
        view->local.has_body = has_body;
        view->local.bodiless_kind = ui::BodilessKind::k_waiting_turn;
        view->local.server_team = server_team;
        view->local.agent_id = 42;
        view->local.state = makeAgent(42);
        view->replay_playback.active = playback;
        view->replay_playback.live = playback;
        view->others = std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{
            agent(5, 1), agent(9, 2), agent(6, 1), agent(7, 0), agent(8, k_max_teams)});
        m_in.view = view;
    }

    // Replaces the view's flags by one per entry of `holders`, held by it in `phase`.
    void setFlags(Ids const& holders, FlagPhase phase = FlagPhase::k_carried) {
        std::vector<FlagState> flags;
        for (std::uint64_t const holder : holders) {
            FlagState flag;
            flag.live.phase = phase;
            flag.live.holder = holder;
            flags.push_back(flag);
        }
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->flags = std::make_shared<std::vector<FlagState> const>(std::move(flags));
        m_in.view = view;
    }

    Ids targetIds() const {
        Ids ids;
        for (PlayerState const& a : spectatorTargets(m_state, *m_in.view)) {
            ids.push_back(a.spawn.agent_id);
        }
        return ids;
    }

    Ids const m_everyone{5, 9, 6, 7, 8};
};

TEST_F(OwnTeamTargetsTest, ANumberedTeamsViewerFollowsOnlyItsTeamInTheViewsOrder) {
    for (bool const has_body : {false, true}) {
        setTeamView(1, false, has_body);
        EXPECT_EQ(targetIds(), (Ids{5, 6})) << has_body;
        setTeamView(2, false, has_body);
        EXPECT_EQ(targetIds(), (Ids{9})) << has_body;
        setTeamView(k_max_teams, false, has_body);
        EXPECT_EQ(targetIds(), (Ids{8})) << has_body;
    }
}

TEST_F(OwnTeamTargetsTest, APlaybackKeepsEveryAgent) {
    setTeamView(1, true);
    EXPECT_EQ(targetIds(), m_everyone);
}

TEST_F(OwnTeamTargetsTest, ASpectatorKeepsEveryAgent) {
    setTeamView(k_spectator_team);
    EXPECT_EQ(targetIds(), m_everyone);
}

TEST_F(OwnTeamTargetsTest, ATeamlessPlayerFollowsNobodyWithOrWithoutABody) {
    for (bool const has_body : {false, true}) {
        setTeamView(0, false, has_body);
        EXPECT_TRUE(targetIds().empty()) << has_body;
    }
}

TEST_F(OwnTeamTargetsTest, ATeamlessPlayerFollowsExactlyTheFlagCarriersInTheViewsOrder) {
    for (bool const has_body : {false, true}) {
        SCOPED_TRACE(has_body ? "with a body" : "without a body");
        setTeamView(0, false, has_body);
        setFlags({6});
        EXPECT_EQ(targetIds(), (Ids{6}));
        setFlags({7, 9});
        EXPECT_EQ(targetIds(), (Ids{9, 7}));
        setFlags({42});
        EXPECT_TRUE(targetIds().empty()) << "the player itself carries it";
    }
}

TEST_F(OwnTeamTargetsTest, AFlagNobodyCarriesGivesATeamlessPlayerNoTarget) {
    for (FlagPhase const phase : {FlagPhase::k_home, FlagPhase::k_flying, FlagPhase::k_dropped}) {
        setTeamView(0);
        setFlags({9}, phase);
        EXPECT_TRUE(targetIds().empty()) << static_cast<int>(phase);
    }
}

TEST_F(OwnTeamTargetsTest, ANumberedTeamsTargetsAreItsTeamWhoeverCarriesAFlag) {
    setTeamView(1);
    for (std::uint64_t const holder : {std::uint64_t{9}, std::uint64_t{6}}) {
        setFlags({holder});
        EXPECT_EQ(targetIds(), (Ids{5, 6})) << holder;
    }
}

TEST_F(OwnTeamTargetsTest, ACarrierChangesNothingWhereEveryAgentIsATarget) {
    setTeamView(0, /*playback=*/true);
    setFlags({9});
    EXPECT_EQ(targetIds(), m_everyone) << "a playback";
    setTeamView(k_spectator_team);
    setFlags({9});
    EXPECT_EQ(targetIds(), m_everyone) << "a spectator";
    setTeamView(0, false, /*has_body=*/true);
    setFlags({9});
    m_state.debug_spectate = true;
    EXPECT_EQ(targetIds(), (Ids{5, 9, 6, 7, 8, 42})) << "debug spectate";
}

// The followed carrier throws its flag: the camera waits for it as for a dead target.
TEST_F(OwnTeamTargetsTest, TheCameraAwaitsAFollowedCarrierThatLostTheFlag) {
    setTeamView(0);
    setFlags({9});
    (void)watch();
    (void)run({SpectatorKey{{SpectatorCommandKind::k_next}}});
    (void)watch();
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{};
    (void)stepSpectatorCamera(m_state, m_in, context);
    ASSERT_TRUE(m_state.spectate.following);
    ASSERT_EQ(m_state.spectate.target_id, std::optional<std::uint64_t>{9});

    setFlags({9}, FlagPhase::k_flying);
    (void)watch();
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_FALSE(m_state.spectate.following);
    EXPECT_TRUE(m_state.spectator_camera.awaiting());
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{9});
}

// Neither a body nor, in a teamless mode, an agent id: no side yet, so nothing is left out.
TEST_F(OwnTeamTargetsTest, ATeamZeroPlayerWithoutASideKeepsEveryAgent) {
    struct Case {
        std::uint8_t team_count;
        std::optional<std::uint64_t> agent_id;
    };
    for (Case const& c : {Case{0, std::nullopt}, Case{2, 42}}) {
        setTeamView(0);
        auto view = std::make_shared<SessionView>(*m_in.view);
        view->team_count = c.team_count;
        view->local.agent_id = c.agent_id;
        m_in.view = view;
        EXPECT_EQ(targetIds(), m_everyone) << int{c.team_count};
    }
}

TEST_F(OwnTeamTargetsTest, ATeamlessPlayerSeesEveryAgentInAPlaybackAndInDebugSpectate) {
    setTeamView(0, /*playback=*/true);
    EXPECT_EQ(targetIds(), m_everyone);
    setTeamView(0);
    m_state.debug_spectate = true;
    EXPECT_EQ(targetIds(), m_everyone);
}

TEST_F(OwnTeamTargetsTest, DebugSpectateKeepsEveryAgentAndAppendsTheEgo) {
    m_state.debug_spectate = true;
    setTeamView(1, false, true);
    EXPECT_EQ(targetIds(), (Ids{5, 9, 6, 7, 8, 42}));
}

// A row click on an enemy never becomes the follow; the same click on a team-mate does.
TEST_F(OwnTeamTargetsTest, AHudFollowOfAnEnemyNeverBecomesTheFollow) {
    for (std::uint64_t const clicked : {std::uint64_t{9}, std::uint64_t{6}}) {
        m_state = makeCameraState(m_session, m_config, Vec3d{});
        setTeamView(1);
        (void)watch();
        ASSERT_TRUE(m_state.spectating);
        followFromHud(m_state, clicked);
        SpectatorStepContext context;
        context.supports_mouselook = true;
        context.destination = CameraPose{};
        bool followed = false;
        for (int frame = 0; frame < 300; ++frame) {
            (void)watch();
            (void)stepSpectatorCamera(m_state, m_in, context);
            followed =
                followed || (m_state.spectate.following && m_state.spectate.target_id == clicked);
        }
        EXPECT_EQ(followed, clicked == 6) << clicked;
    }
}

TEST_F(OwnTeamTargetsTest, CyclingNeverLeavesTheOwnTeam) {
    setTeamView(1);
    (void)watch();
    Ids seen;
    for (int press = 0; press < 4; ++press) {
        (void)run({SpectatorKey{{SpectatorCommandKind::k_next}}});
        (void)watch();
        ASSERT_TRUE(m_state.spectator_camera.target().has_value());
        seen.push_back(*m_state.spectator_camera.target());
    }
    for (std::uint64_t const id : seen) EXPECT_TRUE(id == 5 || id == 6) << id;
}

TEST_F(CamerasTest, RefillSpectatorTargetsReplacesWhatTheVectorHeld) {
    setView(true, ui::BodilessKind::k_owed, {makeAgent(5), makeAgent(9)});
    m_state.debug_spectate = true;
    std::vector<PlayerState> targets{makeAgent(1), makeAgent(2), makeAgent(3), makeAgent(4)};
    refillSpectatorTargets(m_state, *m_in.view, &targets);
    std::vector<PlayerState> const expected = spectatorTargets(m_state, *m_in.view);
    ASSERT_EQ(targets.size(), expected.size());
    for (std::size_t i = 0; i < targets.size(); ++i) {
        EXPECT_EQ(targets[i].spawn.agent_id, expected[i].spawn.agent_id);
    }
}

TEST_F(CamerasTest, ToggleDebugSpectateOnFollowsTheEgoInThirdPerson) {
    (void)run({ToggleDebugSpectate{}});
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{42});
    EXPECT_EQ(m_state.spectator_camera.followView(), ui::FollowView::k_third);
}

TEST_F(CamerasTest, ToggleDebugSpectateOnWithoutABodyFliesFree) {
    setView(false);
    (void)run({ToggleDebugSpectate{}});
    EXPECT_TRUE(m_state.debug_spectate);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
}

TEST_F(CamerasTest, ToggleDebugSpectateOffFliesFreeAndRestoresThePlayersView) {
    (void)run({SelectView{0}});
    ViewMode const view = m_state.view_mode;
    double const yaw = m_state.look_heading_yaw;
    double const pitch = m_state.look_view_pitch;
    (void)run({ToggleDebugSpectate{}});
    (void)run({ToggleDebugSpectate{}});
    EXPECT_FALSE(m_state.debug_spectate);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(m_state.spectator_camera.target().has_value());
    EXPECT_EQ(m_state.view_mode, view);
    EXPECT_EQ(activeViewMode(m_state), view);
    EXPECT_DOUBLE_EQ(m_state.look_heading_yaw, yaw);
    EXPECT_DOUBLE_EQ(m_state.look_view_pitch, pitch);
}

// --- spectator stepping ---

TEST_F(CamerasTest, StepWithoutSpectatingReturnsNothingAndClearsNotches) {
    m_state.spectator_wheel_notches = 2.0;
    SpectatorStepContext context;
    context.supports_mouselook = true;
    EXPECT_FALSE(stepSpectatorCamera(m_state, m_in, context).has_value());
    EXPECT_FALSE(m_state.spectate.following);
    EXPECT_EQ(m_state.spectator_wheel_notches, 0.0);
}

TEST_F(CamerasTest, StepWhileFollowingReturnsAFollowFrameAndAnnounces) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{};
    std::optional<ui::SpectatorFrame> const frame = stepSpectatorCamera(m_state, m_in, context);
    ASSERT_TRUE(frame.has_value());
    EXPECT_TRUE(m_state.spectate.following);
    EXPECT_EQ(m_state.last_followed_id, std::optional<std::uint64_t>{5});
    EXPECT_TRUE(m_state.follow_announcement.has_value());
    EXPECT_EQ(activeViewMode(m_state), ViewMode::k_first);

    m_state.spectator_camera.freeFly();
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_FALSE(m_state.follow_announcement.has_value());
}

// The shell's spectator path over a flat map: free fly diving with the down key held for 2 s of
// 60 Hz frames never takes the camera within the free-fly clearance of the ground.
TEST_F(CamerasTest, SmokeFreeFlyDiveOverAFlatMapStaysAboveTheGround) {
    startWatching();
    GameMap const map = flatFloor();
    m_state.spectator_camera = ui::SpectatorCamera(CameraPose{{0.0, 0.0, 2000.0}, 0.0, 0.0});
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.map = &map;
    context.fly_keys.up = -1;
    context.fly_keys.boost = true;
    constexpr std::int64_t k_60hz_ns = 16'666'667;
    for (int frame = 0; frame < 120; ++frame) {
        std::optional<ui::SpectatorFrame> const out = stepSpectatorCamera(m_state, m_in, context);
        ASSERT_TRUE(out.has_value());
        ASSERT_TRUE(out->camera_override.has_value());
        EXPECT_GE(out->camera_override->position_mm.z, ui::k_free_fly_clearance_mm)
            << "frame " << frame;
        m_in.now_ns += k_60hz_ns;
    }
    EXPECT_LT(m_state.spectator_camera.pose().position_mm.z, 2000.0);
}

// --- a fly move leaves the follow ---

// A spectator step context that lets a forward move leave the follow, with a destination pose for
// the follow camera.
SpectatorStepContext moveContext(int forward = 1) {
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{{1000.0, -2000.0, 3000.0}, 0.5, -0.2};
    context.top_view_pose = CameraPose{{0.0, -500.0, 90000.0}, 1.5, -1.2};
    context.fly_keys.forward = forward;
    context.move_leaves_follow = true;
    return context;
}

double distanceMm(Vec3d const& a, Vec3d const& b) {
    return std::sqrt(((a.x - b.x) * (a.x - b.x)) + ((a.y - b.y) * (a.y - b.y)) +
                     ((a.z - b.z) * (a.z - b.z)));
}

class MoveLeavesFollowTest : public CamerasTest {
   protected:
    // Watching, steps once without input so the camera holds the pose of its current mode, then
    // advances the clock by one frame.
    void settle() {
        SpectatorStepContext idle = moveContext(0);
        (void)stepSpectatorCamera(m_state, m_in, idle);
        m_in.now_ns += k_frame_ns;
    }

    // Steps with `context` and checks the switch: free fly, moved_to_free_fly, and a frame whose
    // override is where a camera already free flying from the pre-call pose lands.
    void expectSwitchFromThePose(SpectatorStepContext const& context) {
        CameraState reference = m_state;
        reference.spectator_camera.freeFly();
        std::optional<ui::SpectatorFrame> const expected =
            stepSpectatorCamera(reference, m_in, context);

        std::optional<ui::SpectatorFrame> const frame = stepSpectatorCamera(m_state, m_in, context);
        EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
        EXPECT_TRUE(m_state.moved_to_free_fly);
        ASSERT_TRUE(frame.has_value());
        ASSERT_TRUE(frame->camera_override.has_value());
        ASSERT_TRUE(expected.has_value());
        ASSERT_TRUE(expected->camera_override.has_value());
        EXPECT_NEAR(
            distanceMm(frame->camera_override->position_mm, expected->camera_override->position_mm),
            0.0, 1e-6);
    }
};

TEST_F(MoveLeavesFollowTest, AMoveSwitchesAFollowToFreeFlyFromItsPose) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_third);
    settle();
    ASSERT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    expectSwitchFromThePose(moveContext());
}

TEST_F(MoveLeavesFollowTest, AMoveSwitchesTheTopViewToFreeFlyFromItsPose) {
    startWatching();
    m_state.spectator_camera.topView();
    settle();
    ASSERT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_top);
    expectSwitchFromThePose(moveContext());
}

TEST_F(MoveLeavesFollowTest, AMoveSwitchesAFlightToAnAgentToFreeFlyFromItsPose) {
    startWatching();
    m_state.spectator_camera = ui::SpectatorCamera(CameraPose{{0.0, 0.0, 50000.0}, 0.0, 0.0});
    m_state.spectator_camera.flyToAgent(9, ui::FollowView::k_first);
    settle();
    ASSERT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_flying_to);
    expectSwitchFromThePose(moveContext());
}

TEST_F(MoveLeavesFollowTest, EachMoveAxisSwitches) {
    for (int axis = 0; axis < 3; ++axis) {
        for (int sign : {-1, 1}) {
            startWatching();
            m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
            settle();
            SpectatorStepContext context = moveContext(0);
            (axis == 0   ? context.fly_keys.forward
             : axis == 1 ? context.fly_keys.right
                         : context.fly_keys.up) = sign;
            (void)stepSpectatorCamera(m_state, m_in, context);
            EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly)
                << "axis " << axis << " sign " << sign;
            EXPECT_TRUE(m_state.moved_to_free_fly);
        }
    }
}

TEST_F(MoveLeavesFollowTest, WithoutMoveLeavesFollowTheFollowStays) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    settle();
    SpectatorStepContext context = moveContext();
    context.move_leaves_follow = false;
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

TEST_F(MoveLeavesFollowTest, BoostAloneDoesNotSwitch) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    settle();
    SpectatorStepContext context = moveContext(0);
    context.fly_keys.boost = true;
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

TEST_F(MoveLeavesFollowTest, LookAndWheelAloneDoNotSwitch) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_freelook);
    settle();
    SpectatorStepContext context = moveContext(0);
    context.look_held = true;
    context.relative_mouse = true;
    context.mouse = MouseDelta{40.0F, -25.0F};
    context.radians_per_pixel = 0.002;
    context.fly_keys.look_yaw_rad = 0.3;
    context.fly_keys.look_pitch_rad = 0.1;
    context.fly_keys.wheel_notches = 1.0;
    m_state.spectator_wheel_notches = 1.0;
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

TEST_F(MoveLeavesFollowTest, AlreadyInFreeFlyAMoveIsNoSwitch) {
    startWatching();
    m_state.spectator_camera.freeFly();
    settle();
    m_state.moved_to_free_fly = true;  // a stale flag from an earlier frame
    (void)stepSpectatorCamera(m_state, m_in, moveContext());
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

TEST_F(MoveLeavesFollowTest, TheFlagLastsOneStep) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    settle();
    (void)stepSpectatorCamera(m_state, m_in, moveContext());
    ASSERT_TRUE(m_state.moved_to_free_fly);
    m_in.now_ns += k_frame_ns;
    (void)stepSpectatorCamera(m_state, m_in, moveContext());
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

TEST_F(MoveLeavesFollowTest, OpenChatClosesTheInputAndDoesNotSwitch) {
    startWatching();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    settle();
    SpectatorStepContext context = moveContext();
    context.chat_input_open = true;
    (void)stepSpectatorCamera(m_state, m_in, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.moved_to_free_fly);
}

// --- ToggleView in free fly ---

TEST_F(CamerasTest, ToggleViewInFreeFlyGoesBackToTheLastFollowedInItsView) {
    startWatching();
    WatchContext context;
    context.funnel_watching = true;
    m_state.spectator_camera.followInstant(9, ui::FollowView::k_third);
    (void)stepSpectatorCamera(m_state, m_in, moveContext(0));
    ASSERT_EQ(m_state.last_followed_id, std::optional<std::uint64_t>{9});
    m_state.spectator_camera.freeFly();
    m_in.now_ns += k_frame_ns;
    (void)stepSpectatorCamera(m_state, m_in, moveContext(0));
    ASSERT_FALSE(m_state.spectate.following);

    (void)run({ToggleView{}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{9});
    EXPECT_EQ(m_state.spectator_camera.followView(), ui::FollowView::k_third);
}

TEST_F(CamerasTest, ToggleViewInFreeFlyWithTheLastFollowedGoneFollowsTheFirstSpectatable) {
    startWatching();
    WatchContext context;
    context.funnel_watching = true;
    m_state.last_followed_id = 77;  // not on the field
    m_state.spectator_camera.freeFly();

    (void)run({ToggleView{}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(m_state.spectator_camera.target(),
              ui::nextSpectateTarget(*m_in.view->others, std::nullopt));
}

TEST_F(CamerasTest, ToggleViewInDebugSpectateFreeFlyChangesNoFollow) {
    m_state.debug_spectate = true;
    m_state.last_followed_id = 42;
    m_state.spectator_camera.freeFly();
    ASSERT_TRUE(spectatorCamerasOn(m_state));

    (void)run({ToggleView{}});
    (void)watch();
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(m_state.spectator_camera.target().has_value());
}

TEST_F(CamerasTest, ToggleViewWhileFollowingStillCyclesTheView) {
    startWatching();
    WatchContext context;
    context.funnel_watching = true;
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    (void)stepSpectatorCamera(m_state, m_in, moveContext(0));

    (void)run({ToggleView{}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(m_state.spectator_camera.target(), std::optional<std::uint64_t>{5});
    EXPECT_NE(m_state.spectator_camera.followView(), ui::FollowView::k_first);
}

TEST_F(CamerasTest, ToggleViewInTheTopViewStillDoesNothing) {
    startWatching();
    WatchContext context;
    context.funnel_watching = true;
    m_state.spectator_camera.topView();

    (void)run({ToggleView{}});
    (void)watch({}, context);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_top);
    EXPECT_FALSE(m_state.spectator_camera.target().has_value());
}

// --- listener ---

TEST_F(CamerasTest, ListenerIsTheEgoWhenPlaying) {
    ListenerPose const pose =
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_EQ(pose.agent_id, std::optional<std::uint64_t>{42});
}

TEST_F(CamerasTest, ListenerIsTheFollowedAgentWhenSpectating) {
    startWatching();
    m_state.spectator_camera.followInstant(9, ui::FollowView::k_first);
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{};
    (void)stepSpectatorCamera(m_state, m_in, context);
    ListenerPose const pose =
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_EQ(pose.agent_id, std::optional<std::uint64_t>{9});
}

TEST_F(CamerasTest, ListenerIsTheCameraWhenSpectatingFree) {
    startWatching();
    m_state.spectator_camera.freeFly();
    ListenerPose const pose =
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_FALSE(pose.agent_id.has_value());
}

void expectListenerIsTheZoomCamera(ListenerPose const& pose, CameraPose const& zoom) {
    EXPECT_DOUBLE_EQ(pose.position.x, zoom.position_mm.x);
    EXPECT_DOUBLE_EQ(pose.position.y, zoom.position_mm.y);
    EXPECT_DOUBLE_EQ(pose.position.z, zoom.position_mm.z);
    EXPECT_DOUBLE_EQ(pose.velocity.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.velocity.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.velocity.z, 0.0);
    EXPECT_DOUBLE_EQ(pose.facing_yaw, zoom.yaw_rad);
    EXPECT_FALSE(pose.agent_id.has_value());
}

CameraPose zoomCamera() {
    CameraPose zoom;
    zoom.position_mm = Vec3d{1'234.0, -5'678.0, 40'000.0};
    zoom.yaw_rad = 0.7;
    zoom.pitch_rad = -1.2;
    return zoom;
}

TEST_F(CamerasTest, AZoomCameraIsTheListenerInEveryViewWhilePlaying) {
    CameraPose const zoom = zoomCamera();
    for (int view : {0, 1, 2}) {
        (void)run({SelectView{view}});
        expectListenerIsTheZoomCamera(updateListener(m_state, m_in, CameraRequest{}, Slice{},
                                                     SoundVec3{100.0, 200.0, 300.0}, zoom),
                                      zoom);
    }
}

TEST_F(CamerasTest, AZoomCameraIsTheListenerWhileSpectatingFollowingOrFree) {
    CameraPose const zoom = zoomCamera();
    startWatching();
    m_state.spectator_camera.followInstant(9, ui::FollowView::k_first);
    SpectatorStepContext context;
    context.supports_mouselook = true;
    context.destination = CameraPose{};
    (void)stepSpectatorCamera(m_state, m_in, context);
    expectListenerIsTheZoomCamera(
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, zoom), zoom);
    m_state.spectator_camera.freeFly();
    expectListenerIsTheZoomCamera(
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, zoom), zoom);
}

TEST_F(CamerasTest, AZoomCameraIsTheListenerInDebugSpectate) {
    CameraPose const zoom = zoomCamera();
    (void)run({ToggleDebugSpectate{}});
    ASSERT_TRUE(m_state.debug_spectate);
    expectListenerIsTheZoomCamera(
        updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, zoom), zoom);
}

TEST_F(CamerasTest, WithAZoomCameraTheZoomRequestAndTheEgoTrackingStillApply) {
    CameraPose const zoom = zoomCamera();
    m_state.spectator_camera.followInstant(5, ui::FollowView::k_first);
    CameraRequest start;
    start.kind = CameraRequest::Kind::k_start_death_zoom;
    ListenerPose const with = updateListener(m_state, m_in, start, Slice{}, SoundVec3{}, zoom);
    expectListenerIsTheZoomCamera(with, zoom);
    EXPECT_EQ(m_state.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(m_state.spectator_camera.target().has_value());

    std::shared_ptr<SessionView> moved = std::make_shared<SessionView>(*m_in.view);
    moved->local.state.live.body.position =
        Vec3Point<ExactLength>{3'000 * mm, -2'000 * mm, 500 * mm};
    m_in.view = moved;
    CameraState tracked_without = makeCameraState(m_session, m_config, Vec3d{});
    CameraState tracked_with = makeCameraState(m_session, m_config, Vec3d{});
    ListenerPose const without =
        updateListener(tracked_without, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    (void)updateListener(tracked_with, m_in, CameraRequest{}, Slice{}, SoundVec3{}, zoom);
    EXPECT_NE(tracked_with.last_ego_pos_mm.x, 0.0) << "the ego pose was not tracked";
    EXPECT_EQ(tracked_with.last_ego_pos_mm.x, tracked_without.last_ego_pos_mm.x);
    EXPECT_EQ(tracked_with.last_ego_pos_mm.y, tracked_without.last_ego_pos_mm.y);
    EXPECT_EQ(tracked_with.last_ego_pos_mm.z, tracked_without.last_ego_pos_mm.z);
    EXPECT_DOUBLE_EQ(tracked_with.last_body_yaw, tracked_without.last_body_yaw);
    EXPECT_EQ(without.agent_id, std::optional<std::uint64_t>{42});
}

// Moves the published ego body to `pos` with the given spawn hold left.
void moveEgo(FrameInputs& in, Vec3Point<ExactLength> pos, std::int64_t hold_ns) {
    auto moved = std::make_shared<SessionView>(*in.view);
    moved->local.has_body = true;
    moved->local.state.live.body.position = pos;
    moved->local.state.live.vitals.spawn_hold_remaining_ns = hold_ns * ns;
    in.view = moved;
}

TEST_F(CamerasTest, LastLiveEgoPoseFollowsALiveBodyAndStaysThroughASpawnHold) {
    moveEgo(m_in, Vec3Point<ExactLength>{3'000 * mm, -2'000 * mm, 500 * mm}, 0);
    (void)updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    Vec3d const live = m_state.last_live_ego_pos_mm;
    EXPECT_NE(live.x, 0.0) << "a live body moves the live pose";
    EXPECT_EQ(live.x, m_state.last_ego_pos_mm.x);
    EXPECT_EQ(live.y, m_state.last_ego_pos_mm.y);
    EXPECT_EQ(live.z, m_state.last_ego_pos_mm.z);
    EXPECT_DOUBLE_EQ(m_state.last_live_body_yaw, m_state.last_body_yaw);
    double const live_yaw = m_state.last_live_body_yaw;

    moveEgo(m_in, Vec3Point<ExactLength>{-7'000 * mm, 4'000 * mm, 900 * mm}, 1'000'000'000);
    (void)updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_NE(m_state.last_ego_pos_mm.x, live.x) << "last_ego_pos_mm follows a held body too";
    EXPECT_EQ(m_state.last_live_ego_pos_mm.x, live.x) << "a spawn-held body leaves the live pose";
    EXPECT_EQ(m_state.last_live_ego_pos_mm.y, live.y);
    EXPECT_EQ(m_state.last_live_ego_pos_mm.z, live.z);
    EXPECT_DOUBLE_EQ(m_state.last_live_body_yaw, live_yaw);

    moveEgo(m_in, Vec3Point<ExactLength>{-7'000 * mm, 4'000 * mm, 900 * mm}, 0);
    (void)updateListener(m_state, m_in, CameraRequest{}, Slice{}, SoundVec3{}, std::nullopt);
    EXPECT_EQ(m_state.last_live_ego_pos_mm.x, m_state.last_ego_pos_mm.x)
        << "the released body moves the live pose again";
    EXPECT_EQ(m_state.last_live_ego_pos_mm.y, m_state.last_ego_pos_mm.y);
}

TEST(FirstPersonFollowTargetTest, AFreeFlyingCameraFollowsNoOne) {
    CameraState state;
    state.spectator_camera.freeFly();
    EXPECT_EQ(firstPersonFollowTarget(state), std::nullopt);
}

TEST(FirstPersonFollowTargetTest, AFirstPersonFollowNamesItsTarget) {
    CameraState state;
    state.spectator_camera.followInstant(7, ui::FollowView::k_first);
    EXPECT_EQ(firstPersonFollowTarget(state), std::optional<std::uint64_t>{7});
}

TEST(FirstPersonFollowTargetTest, AThirdPersonOrFreelookFollowNamesNoOne) {
    CameraState state;
    state.spectator_camera.followInstant(7, ui::FollowView::k_third);
    EXPECT_EQ(firstPersonFollowTarget(state), std::nullopt);
    state.spectator_camera.followInstant(7, ui::FollowView::k_freelook);
    EXPECT_EQ(firstPersonFollowTarget(state), std::nullopt);
}

TEST(FirstPersonFollowTargetTest, TheTopViewNamesNoOne) {
    CameraState state;
    state.spectator_camera.followInstant(7, ui::FollowView::k_first);
    state.spectator_camera.topView();
    EXPECT_EQ(firstPersonFollowTarget(state), std::nullopt);
}

TEST(FirstPersonFollowTargetTest, AFirstPersonFlightBeforeArrivalNamesNoOne) {
    CameraState state;
    state.spectator_camera.flyToAgent(7, ui::FollowView::k_first);
    ASSERT_NE(state.spectator_camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(firstPersonFollowTarget(state), std::nullopt);
}

// --- the launch view ---

class LaunchViewTest : public CamerasTest {
   protected:
    // A joined client launched with `view_mode`, fresh cameras.
    void launchJoined(char const* view_mode) {
        m_session.net_mode = ShellNetMode::k_joined_client;
        m_config.view_mode = view_mode;
        m_state = makeCameraState(m_session, m_config, Vec3d{});
    }

    CameraEffects begin(bool unclamped, bool slice_view_allowed = true) {
        SessionView view;
        view.session.unclamped = unclamped;
        view.session.slice_view_allowed = slice_view_allowed;
        return beginCameraFrame(m_state, view, m_session, m_context, m_ids, m_requests);
    }
};

TEST_F(LaunchViewTest, LaunchViewIsPendingForFirstAndThirdOnly) {
    for (char const* mode : {"first", "third"}) {
        m_config.view_mode = mode;
        EXPECT_TRUE(makeCameraState(m_session, m_config, Vec3d{}).launch_view_pending) << mode;
    }
    m_config.view_mode = "side";
    EXPECT_FALSE(makeCameraState(m_session, m_config, Vec3d{}).launch_view_pending);
}

TEST_F(LaunchViewTest, FirstEntersFirstPersonOnTheFirstUnclampedFrame) {
    launchJoined("first");
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_EQ(m_state.mouselook_view, 0);
    EXPECT_FALSE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, ThirdEntersTheFirstEnabledPort) {
    m_config.third_1_enabled = false;
    launchJoined("third");
    int const port = m_state.last_mouselook_view;
    ASSERT_GE(port, 1);
    ASSERT_TRUE(thirdPortsEnabled(m_config)[static_cast<std::size_t>(port - 1)]);
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_third);
    EXPECT_EQ(m_state.mouselook_view, port);
    EXPECT_FALSE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, SideStaysInSide) {
    launchJoined("side");
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
}

TEST_F(LaunchViewTest, AClampedSessionWaitsThenTheLaunchViewAppliesOnUnclamp) {
    launchJoined("first");
    (void)begin(false);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_TRUE(m_state.launch_view_pending);
    (void)begin(false);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, SpectatingHoldsTheLaunchViewUntilItEnds) {
    launchJoined("first");
    m_state.spectating = true;
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_TRUE(m_state.launch_view_pending);
    m_state.spectating = false;
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, APendingBackendSwapHoldsTheLaunchView) {
    launchJoined("first");
    m_state.pending_backend_swap = true;
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_TRUE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, WithoutAMouselookBackendTheViewStaysSideAndNothingSwaps) {
    m_context.supports_mouselook = false;
    m_in.supports_mouselook = false;
    m_in.backend_3d = false;
    launchJoined("first");
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.pending_backend_swap);
    EXPECT_FALSE(m_state.launch_view_pending);
    (void)begin(true);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    EXPECT_FALSE(m_state.pending_backend_swap);
}

TEST_F(LaunchViewTest, AViewKeyBeforeTheUnclampCancelsTheLaunchView) {
    std::vector<std::vector<ShellCommand>> const keys = {
        {ToggleView{}}, {SelectView{0}}, {SideView{}}};
    for (std::vector<ShellCommand> const& key : keys) {
        launchJoined("first");
        (void)begin(false);
        (void)run(key);
        EXPECT_FALSE(m_state.launch_view_pending);
        (void)begin(true);
        EXPECT_EQ(m_state.view_mode, ViewMode::k_side);
    }
}

TEST_F(LaunchViewTest, AViewOtherThanSideClearsThePendingLaunchView) {
    launchJoined("third");
    m_state.client_session_unclamped = true;
    (void)enterMouselook(m_state, 0, m_context, m_session, m_ids, m_requests);
    ASSERT_TRUE(m_state.launch_view_pending);
    (void)begin(true);
    EXPECT_FALSE(m_state.launch_view_pending);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
}

TEST_F(LaunchViewTest, AForcedSessionEndsInFirstPersonWithNothingPending) {
    launchJoined("first");
    (void)begin(true, false);
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_state.launch_view_pending);
}

TEST_F(LaunchViewTest, AJoinedClientEntersTheLaunchViewWithoutAConstraint) {
    launchJoined("first");
    (void)begin(true);
    ASSERT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_requests.constraint.has_value());
}

TEST_F(LaunchViewTest, LocalPlayEntersFirstPersonOnTheFirstFrameWithTheFreeHeading) {
    m_config.view_mode = "first";
    m_state = makeCameraState(m_session, m_config, Vec3d{});
    ASSERT_EQ(m_state.view_mode, ViewMode::k_side);
    (void)begin(false);  // local play ignores the announced clamp
    EXPECT_EQ(m_state.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_state.launch_view_pending);
    ASSERT_TRUE(m_requests.constraint.has_value());
    EXPECT_FALSE(m_requests.constraint->constraint.plane.has_value());
}

}  // namespace
}  // namespace unbound::shell
