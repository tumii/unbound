/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A replay watched through stepShell: the forward binding leaves the follow for free fly, the view
// key goes back to the player, and a key bound to both a playback command and a strafe seeks only.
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
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/playback_command.hpp"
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
    static std::shared_ptr<SessionView> view() {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = false;
        v->local.bodiless_kind = ui::BodilessKind::k_watching;
        v->replay_playback.active = true;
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

}  // namespace
}  // namespace unbound::shell
