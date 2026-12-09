/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A replay watched through stepShell: the forward binding leaves the follow for free fly, the view
// key goes back to the player, and a key bound to both a playback command and a strafe seeks only.
// A live session through stepShell: a move key leaves no follow in debug spectate, the kill-cam,
// the death zoom-out or a highlight, and a free-fly key is a kill-cam camera key.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/requests.hpp"
#include "src/unbound/shell/screen_state.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_ms = 1'000'000;
constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr std::uint64_t k_viewer = 0;
constexpr std::uint64_t k_ego = 7;

PlayerState plainBody(GameMap const& /*map*/, double /*x_mm*/, double /*y_mm*/,
                      Loadout const& /*loadout*/, NanosecondI64 spawn_hold) {
    PlayerState body;
    body.live.vitals.spawn_hold_remaining_ns = spawn_hold;
    return body;
}

class ReplayFreeFlySmokeTest : public ::testing::Test {
   protected:
    ReplayFreeFlySmokeTest() {
        m_session.replay_mode = true;
        m_session.config_dir = ::testing::TempDir();
        bind(InputAction::k_move_forward, k_key_w);
        bind(InputAction::k_move_left, k_key_left);
        m_bindings.replay_back.keys[0] = k_key_left;
        m_bindings.toggle_view.keys[0] = k_key_c;
        m_state = makeShellState(m_session, m_config);
    }

    void bind(InputAction action, KeyCode key) {
        m_input_bindings.actions[static_cast<std::size_t>(action)].keys[0] = key;
    }

    // A playing replay with the recorded viewer and one more agent on the field.
    std::shared_ptr<SessionView> view() const {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = m_has_body;
        if (m_has_body) {
            v->local.state.spawn.agent_id = k_ego;
            v->local.state.spawn.team_id = 1;
            v->local.state.live.vitals.armor = 500;
            v->local.agent_id = k_ego;
            v->local.server_team = 1;
        } else {
            v->local.bodiless_kind = ui::BodilessKind::k_watching;
        }
        v->local_death = m_local_death;
        v->replay_playback.active = m_session.replay_mode;
        v->replay_playback.viewer = k_viewer;
        v->replay_playback.start_ns = 0;
        v->replay_playback.end_ns = 60'000 * k_ms;
        v->replay_playback.position_ns = 30'000 * k_ms;
        v->replay_playback.percent = 100;
        std::vector<PlayerState> others;
        for (std::uint64_t const id : {k_viewer, std::uint64_t{1}}) {
            PlayerState agent;
            agent.spawn.agent_id = id;
            agent.spawn.team_id = 1;
            agent.live.vitals.armor = 500;
            others.push_back(agent);
        }
        v->others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
        v->killcam.active = m_killcam;
        v->killcam.viewer_id = 1;
        v->highlight.active = m_highlight;
        v->highlight.viewer_id = 1;
        return v;
    }

    // One frame with `held` actions and keys and the key `events`.
    ShellOutputs frame(std::vector<InputAction> const& held = {},
                       std::vector<ShellEvent> events = {}) {
        m_now_ns += k_frame_ns;
        FrameInputs in;
        in.now_ns = m_now_ns;
        in.epoch_now_ns = m_now_ns;
        in.events = std::move(events);
        in.held_keys.assign(512, false);
        for (InputAction const action : held) {
            in.levels[static_cast<std::size_t>(action)] = true;
            in.held_keys[m_input_bindings.actions[static_cast<std::size_t>(action)].keys[0]] = true;
        }
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.view = view();
        in.config = &m_config;
        in.bindings = &m_bindings;
        in.input_bindings = &m_input_bindings;
        in.session = &m_session;
        in.make_body = &plainBody;
        in.map = ShellMap{&m_map, &m_terrain, &m_structures, &m_flag_stands, 0.0};
        in.backend_3d = true;
        in.supports_mouselook = true;
        return stepShell(m_state, in);
    }

    // Plays idle frames until the replay's camera follows the recorded viewer.
    void followTheViewer() {
        for (int i = 0; i < 3; ++i) (void)frame();
        ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
        ASSERT_EQ(camera().target(), std::optional<std::uint64_t>{k_viewer});
    }

    // Turns the session into a joined live client (no replay, no rewind playback) before any
    // frame.
    void liveWatcher() {
        m_session.replay_mode = false;
        m_state = makeShellState(m_session, m_config);
    }

    // Live watcher frames until the spectator cameras are on.
    void watchLive() {
        liveWatcher();
        (void)frame({}, {keyDown(k_key_8)});  // spectate from the spawn screen
        for (int i = 0; i < 3; ++i) (void)frame();
        ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
        ASSERT_TRUE(m_state.cameras.spectating);
    }

    ui::SpectatorCamera const& camera() const { return m_state.cameras.spectator_camera; }

    static KeyEvent keyDown(KeyCode key) { return KeyEvent{key, true, false, 0}; }
    static KeyEvent keyUp(KeyCode key) { return KeyEvent{key, false, false, 0}; }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    GameMap m_map = flatFloor();
    OverviewTerrain m_terrain;
    OverviewStructures m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    std::int64_t m_now_ns = 0;
    bool m_killcam = false;        ///< the view shows a kill-cam on agent 1
    bool m_highlight = false;      ///< the view shows a highlight on agent 1
    bool m_has_body = false;       ///< the local player has a live body (agent k_ego) on team 1
    LocalDeathView m_local_death;  ///< the view's local death count and cause
};

TEST_F(ReplayFreeFlySmokeTest, TheForwardBindingFliesFreeFromTheFollowAndCGoesBack) {
    followTheViewer();
    CameraPose const follow_pose = camera().pose();
    ui::FollowView const follow_view = camera().followView();

    (void)frame({InputAction::k_move_forward}, {keyDown(k_key_w)});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);
    (void)frame({InputAction::k_move_forward});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);

    CameraPose const flown = camera().pose();
    double const along =
        ((flown.position_mm.x - follow_pose.position_mm.x) * std::cos(follow_pose.yaw_rad)) +
        ((flown.position_mm.y - follow_pose.position_mm.y) * std::sin(follow_pose.yaw_rad));
    EXPECT_GT(along, 0.0) << "the camera flies forward from the follow pose";

    (void)frame({}, {keyUp(k_key_w)});
    (void)frame({}, {keyDown(k_key_c)});
    (void)frame({}, {keyUp(k_key_c)});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(camera().target(), std::optional<std::uint64_t>{k_viewer});
    EXPECT_EQ(camera().followView(), follow_view);
}

TEST_F(ReplayFreeFlySmokeTest, LeftSeeksAndDoesNotStrafeInAReplay) {
    followTheViewer();
    m_state.cameras.spectator_camera.freeFly();
    (void)frame();
    CameraPose const before = camera().pose();

    ShellOutputs const press = frame({InputAction::k_move_left}, {keyDown(k_key_left)});
    ASSERT_TRUE(press.requests.playback.has_value());
    EXPECT_EQ(press.requests.playback->kind, PlaybackCommandKind::k_jump_by);
    for (int i = 0; i < 10; ++i) (void)frame({InputAction::k_move_left});

    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);
    CameraPose const after = camera().pose();
    EXPECT_DOUBLE_EQ(after.position_mm.x, before.position_mm.x);
    EXPECT_DOUBLE_EQ(after.position_mm.y, before.position_mm.y);
    EXPECT_DOUBLE_EQ(after.position_mm.z, before.position_mm.z);
}

TEST_F(ReplayFreeFlySmokeTest, TheLeftBindingStrafesWhenNoPlaybackKeyShares) {
    m_bindings.replay_back.keys[0] = k_key_unknown;
    followTheViewer();
    m_state.cameras.spectator_camera.freeFly();
    (void)frame();
    CameraPose const before = camera().pose();

    for (int i = 0; i < 10; ++i) (void)frame({InputAction::k_move_left});

    CameraPose const after = camera().pose();
    double const right = ((after.position_mm.x - before.position_mm.x) * std::sin(before.yaw_rad)) -
                         ((after.position_mm.y - before.position_mm.y) * std::cos(before.yaw_rad));
    EXPECT_LT(right, 0.0) << "the camera strafes left";
}

TEST_F(ReplayFreeFlySmokeTest, ALiveWatcherWithoutRewindStrafesOnASharedPlaybackKey) {
    watchLive();
    m_state.cameras.spectator_camera.freeFly();
    (void)frame();
    CameraPose const before = camera().pose();

    (void)frame({InputAction::k_move_left}, {keyDown(k_key_left)});
    for (int i = 0; i < 10; ++i) (void)frame({InputAction::k_move_left});

    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);
    CameraPose const after = camera().pose();
    double const right = ((after.position_mm.x - before.position_mm.x) * std::sin(before.yaw_rad)) -
                         ((after.position_mm.y - before.position_mm.y) * std::cos(before.yaw_rad));
    EXPECT_LT(right, 0.0) << "the camera strafes left";
}

TEST_F(ReplayFreeFlySmokeTest, ALiveWatchersMoveKeyLeavesTheFollow) {
    watchLive();
    m_state.cameras.spectator_camera.followInstant(1, ui::FollowView::k_first);
    (void)frame();
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    (void)frame({InputAction::k_move_forward}, {keyDown(k_key_w)});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);
}

TEST_F(ReplayFreeFlySmokeTest, AKillCamFollowIsNotLeftByAMoveKey) {
    watchLive();
    m_killcam = true;
    for (int i = 0; i < 3; ++i) (void)frame();
    ASSERT_TRUE(m_state.death.killcam_on);
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);

    for (int i = 0; i < 3; ++i) (void)frame({InputAction::k_move_forward});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.cameras.moved_to_free_fly);
}

TEST_F(ReplayFreeFlySmokeTest, AHighlightFollowIsNotLeftByAMoveKey) {
    watchLive();
    m_highlight = true;
    for (int i = 0; i < 3; ++i) (void)frame();
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);

    for (int i = 0; i < 3; ++i) (void)frame({InputAction::k_move_forward});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.cameras.moved_to_free_fly);
}

// A live player in play with a body: F5 follows the own body in debug spectate.
TEST_F(ReplayFreeFlySmokeTest, ADebugSpectateFollowIsNotLeftByAMoveKey) {
    liveWatcher();
    m_has_body = true;
    for (int i = 0; i < 3; ++i) (void)frame();
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    (void)frame({}, {keyDown(k_key_f5)});
    ASSERT_TRUE(m_state.cameras.debug_spectate);
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);

    (void)frame({InputAction::k_move_forward}, {keyDown(k_key_w)});
    for (int i = 0; i < 3; ++i) (void)frame({InputAction::k_move_forward});
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.cameras.moved_to_free_fly);
}

// A suicide in play starts the death zoom-out, which puts the spectator cameras on.
TEST_F(ReplayFreeFlySmokeTest, ADeathZoomFollowIsNotLeftByAMoveKey) {
    liveWatcher();
    m_has_body = true;
    for (int i = 0; i < 3; ++i) (void)frame();
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    m_local_death = LocalDeathView{1, app::DeathCause::k_suicide};
    (void)frame();
    ASSERT_TRUE(m_state.death.death_zoom.has_value());
    (void)frame();
    ASSERT_TRUE(m_state.cameras.spectating);
    m_state.cameras.spectator_camera.followInstant(1, ui::FollowView::k_first);
    (void)frame();
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);

    (void)frame({InputAction::k_move_forward}, {keyDown(k_key_w)});
    for (int i = 0; i < 3; ++i) (void)frame({InputAction::k_move_forward});
    ASSERT_TRUE(m_state.death.death_zoom.has_value());
    EXPECT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    EXPECT_FALSE(m_state.cameras.moved_to_free_fly);
}

// The forward key is a kill-cam camera key only while the spectator camera flies free.
TEST_F(ReplayFreeFlySmokeTest, AFreeFlyKeyDuringAKillCamKeepsItUp) {
    watchLive();
    m_killcam = true;
    for (int i = 0; i < 3; ++i) (void)frame();
    ASSERT_TRUE(m_state.death.killcam_on);
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_follow);
    auto const interacts = [](ShellOutputs const& out) {
        return out.requests.killcam.has_value() &&
               out.requests.killcam->kind == KillCamRequestKind::k_interact;
    };
    EXPECT_FALSE(interacts(frame({InputAction::k_move_forward}, {keyDown(k_key_w)})));
    (void)frame({}, {keyUp(k_key_w)});

    m_state.cameras.spectator_camera.freeFly();
    (void)frame();
    ASSERT_EQ(camera().mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_TRUE(interacts(frame({InputAction::k_move_forward}, {keyDown(k_key_w)})));
    EXPECT_TRUE(m_state.death.killcam_on);
}

TEST_F(ReplayFreeFlySmokeTest, AMoveKeyReleasesTheCameraTrack) {
    m_session.camera_track = std::make_shared<CameraTrack const>();
    m_state = makeShellState(m_session, m_config);
    followTheViewer();
    ASSERT_FALSE(m_state.camera_track.released);

    (void)frame({InputAction::k_move_forward}, {keyDown(k_key_w)});
    EXPECT_TRUE(m_state.cameras.moved_to_free_fly);
    EXPECT_TRUE(m_state.camera_track.released);
}

}  // namespace
}  // namespace unbound::shell
