#include "src/unbound/shell/shell.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;

constexpr KeyCode k_menu_key = k_key_f10;
constexpr KeyCode k_loadout_key = k_key_tab;
constexpr KeyCode k_chat_key = k_key_c;
constexpr KeyCode k_map_key = k_key_q;
constexpr KeyCode k_screenshot_key = k_key_f9;
constexpr KeyCode k_faster_key = k_key_home;
constexpr KeyCode k_record_key = k_key_end;

PlayerState plainBody(GameMap const& /*map*/, double /*x_mm*/, double /*y_mm*/,
                      Loadout const& /*loadout*/, NanosecondI64 spawn_hold) {
    PlayerState body;
    body.live.vitals.spawn_hold_remaining_ns = spawn_hold;
    return body;
}

GameMap teamFloor() {
    GameMap map = flatFloor();
    SpawnZone one;
    one.footprint.center_x_mm = -4000.0;
    one.footprint.radius_mm = 2000.0;
    one.team_id = 1;
    map.spawn_zones = {one};
    return map;
}

Vec3d const k_pick{-4000.0, 500.0, 0.0};

template <class T>
bool hasPanel(ShellOutputs const& out) {
    return std::any_of(out.panels.begin(), out.panels.end(),
                       [](PanelCommand const& c) { return std::holds_alternative<T>(c); });
}

template <class T>
bool hasRendererOp(ShellOutputs const& out) {
    return std::any_of(out.renderer.begin(), out.renderer.end(),
                       [](RendererOp const& op) { return std::holds_alternative<T>(op); });
}

KeyEvent keyDown(KeyCode key) { return KeyEvent{key, true, false, 0}; }

class StepShellTest : public ::testing::Test {
   protected:
    StepShellTest() {
        m_session.local_play = true;
        m_session.config_dir = ::testing::TempDir();
        m_bindings.open_menu.keys[0] = k_menu_key;
        m_bindings.loadout_screen.keys[0] = k_loadout_key;
        m_bindings.chat.keys[0] = k_chat_key;
        m_bindings.map.keys[0] = k_map_key;
        m_bindings.screenshot.keys[0] = k_screenshot_key;
        m_bindings.time_faster.keys[0] = k_faster_key;
        m_bindings.replay_record.keys[0] = k_record_key;
        m_bindings.loadout[0].keys[0] = k_key_1;
        m_state = makeShellState(m_session, m_config);
    }

    static std::shared_ptr<SessionView> view(bool has_body) {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = has_body;
        if (has_body) {
            v->local.state.live.vitals.armor = 500;
            v->local.server_team = 1;
        }
        return v;
    }

    FrameInputs inputs(std::shared_ptr<SessionView const> v, std::vector<ShellEvent> events = {}) {
        m_now_ns += k_frame_ns;
        FrameInputs in;
        in.now_ns = m_now_ns;
        in.epoch_now_ns = m_now_ns;
        in.events = std::move(events);
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.applied_relative_mouse = m_relative_mouse;
        in.view = std::move(v);
        in.config = &m_config;
        in.bindings = &m_bindings;
        in.input_bindings = &m_input_bindings;
        in.session = &m_session;
        in.make_body = &plainBody;
        in.map = ShellMap{&m_map, &m_terrain, &m_structures, &m_flag_stands, 0.0};
        return in;
    }

    ShellOutputs step(FrameInputs const& in) {
        ShellOutputs out = stepShell(m_state, in);
        m_relative_mouse = out.window.relative_mouse;
        return out;
    }

    ShellOutputs frame(std::shared_ptr<SessionView const> v, std::vector<ShellEvent> events = {}) {
        return step(inputs(std::move(v), std::move(events)));
    }

    // Team, loadout and a spawn pick through the funnel; returns the spawn frame's outputs.
    ShellOutputs pickAndSpawn() {
        frame(view(false), {keyDown(k_key_f1)});
        frame(view(false), {keyDown(k_key_1)});
        EXPECT_EQ(m_state.funnel.pending_loadout_index, std::optional<int>(1));
        MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        return frame(view(false), {press, release});
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    GameMap m_map = teamFloor();
    OverviewTerrain m_terrain;
    OverviewStructures m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    std::int64_t m_now_ns = 0;
    std::optional<bool> m_relative_mouse;
};

// makeShellState

TEST(MakeShellStateTest, LocalPlayStartsOnTheSpawnScreenWithTheDefaultSlice) {
    ShellSession session;
    session.local_play = true;
    session.config_dir = ::testing::TempDir();
    ShellState const state = makeShellState(session, GameConfig{});
    EXPECT_EQ(state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    Slice const fresh{};
    EXPECT_DOUBLE_EQ(state.active_slice.origin.x, fresh.origin.x);
    EXPECT_DOUBLE_EQ(state.active_slice.origin.y, fresh.origin.y);
    EXPECT_DOUBLE_EQ(state.active_slice.direction.x, fresh.direction.x);
    EXPECT_DOUBLE_EQ(state.active_slice.direction.y, fresh.direction.y);
}

TEST(MakeShellStateTest, JoinedClientStartsConnecting) {
    ShellSession session;
    session.joined_client = true;
    session.config_dir = ::testing::TempDir();
    EXPECT_EQ(makeShellState(session, GameConfig{}).screen.app_mode, AppMode::k_connecting);
}

TEST(MakeShellStateTest, TutorialStartsInPlay) {
    ShellSession session;
    session.local_play = true;
    session.tutorial_active = true;
    session.config_dir = ::testing::TempDir();
    EXPECT_EQ(makeShellState(session, GameConfig{}).screen.app_mode, AppMode::k_playing);
}

TEST(MakeShellStateTest, ReplayStartsInPlay) {
    ShellSession session;
    session.replay_mode = true;
    session.config_dir = ::testing::TempDir();
    EXPECT_EQ(makeShellState(session, GameConfig{}).screen.app_mode, AppMode::k_playing);
}

// Routing and the frame's own actions

TEST_F(StepShellTest, RoutesOneEntryPerEventInOrder) {
    ShellOutputs const out = frame(view(false), {OtherEvent{}, QuitEvent{}, keyDown(k_key_f11)});
    ASSERT_EQ(out.routes.size(), 3U);
    EXPECT_NE(out.routes[0].consumer, RouteConsumer::k_quit);
    EXPECT_EQ(out.routes[1].consumer, RouteConsumer::k_quit);
    EXPECT_NE(out.routes[2].consumer, RouteConsumer::k_quit);
}

TEST_F(StepShellTest, NoEventsGiveNoRoutes) { EXPECT_TRUE(frame(view(false)).routes.empty()); }

TEST_F(StepShellTest, WindowModeKeyCyclesTheWindowModeOncePerPress) {
    EXPECT_EQ(frame(view(false), {keyDown(k_key_f11)}).window.window_mode_cycles, 1);
    EXPECT_EQ(
        frame(view(false), {keyDown(k_key_f11), keyDown(k_key_f11)}).window.window_mode_cycles, 2);
    EXPECT_EQ(frame(view(false)).window.window_mode_cycles, 0);
}

TEST_F(StepShellTest, DifferingPixelSizeReappliesTheWindowMode) {
    EXPECT_TRUE(frame(view(false), {PixelSizeEvent{800, 600}}).window.reapply_window_mode);
    EXPECT_FALSE(frame(view(false), {PixelSizeEvent{1280, 720}}).window.reapply_window_mode);
}

TEST_F(StepShellTest, MenuKeyOpensAndALaterPressInTheSameFrameClosesTheSettings) {
    ShellOutputs const open = frame(view(false), {keyDown(k_menu_key)});
    EXPECT_TRUE(hasPanel<OpenSettingsPanel>(open));
    EXPECT_FALSE(hasPanel<CloseSettingsPanel>(open));

    ShellOutputs const both = frame(view(false), {keyDown(k_menu_key), keyDown(k_menu_key)});
    ASSERT_EQ(both.panels.size(), 2U);
    EXPECT_TRUE(std::holds_alternative<OpenSettingsPanel>(both.panels[0]));
    EXPECT_TRUE(std::holds_alternative<CloseSettingsPanel>(both.panels[1]));
}

TEST_F(StepShellTest, OpenSettingsFlagClosesOnTheMenuKey) {
    FrameInputs in = inputs(view(false), {keyDown(k_menu_key)});
    in.panels.settings_open = true;
    ShellOutputs const out = step(in);
    EXPECT_TRUE(hasPanel<CloseSettingsPanel>(out));
    EXPECT_FALSE(hasPanel<OpenSettingsPanel>(out));
}

TEST_F(StepShellTest, LoadoutKeyThenDigitInOneFrameOpensAndSelectsTheRow) {
    ShellOutputs const out = frame(view(false), {keyDown(k_loadout_key), keyDown(k_key_3)});
    ASSERT_EQ(out.panels.size(), 2U);
    EXPECT_TRUE(std::holds_alternative<OpenLoadoutPanel>(out.panels[0]));
    ASSERT_TRUE(std::holds_alternative<SelectLoadoutPanelRow>(out.panels[1]));
    EXPECT_EQ(std::get<SelectLoadoutPanelRow>(out.panels[1]).row, 3);
}

TEST_F(StepShellTest, ScreenshotKeyAsksTheRendererForAScreenshot) {
    EXPECT_TRUE(hasRendererOp<TakeScreenshot>(frame(view(false), {keyDown(k_screenshot_key)})));
    EXPECT_FALSE(hasRendererOp<TakeScreenshot>(frame(view(false))));
}

TEST_F(StepShellTest, TimeScaleKeyReportsTheScaleChangedFromTheInput) {
    FrameInputs in = inputs(view(false), {keyDown(k_faster_key)});
    in.time_scale = app::TimeScale{};
    ShellOutputs const out = step(in);
    ASSERT_TRUE(out.requests.time_scale.has_value());
    EXPECT_EQ(*out.requests.time_scale,
              app::applyTimeScaleCommand(app::TimeScale{}, app::TimeScaleCommand::k_faster));
    EXPECT_FALSE(frame(view(false)).requests.time_scale.has_value());
}

TEST_F(StepShellTest, ReplayKeyIssuesAReplayRequest) {
    ShellOutputs const out = frame(view(false), {keyDown(k_record_key)});
    ASSERT_TRUE(out.requests.replay.has_value());
    EXPECT_EQ(out.requests.replay->kind, ReplayRequestKind::k_toggle_recording);
    EXPECT_NE(out.requests.replay->request_id, 0U);
}

// Requests

TEST_F(StepShellTest, RequestIsIssuedOnlyInTheFrameThatAskedForIt) {
    ShellOutputs const pick = frame(view(false), {keyDown(k_key_f1)});
    ASSERT_TRUE(pick.requests.team.has_value());
    EXPECT_EQ(pick.requests.team->team_id, 1);
    EXPECT_FALSE(frame(view(false)).requests.team.has_value());
}

TEST_F(StepShellTest, SuccessiveRequestsOfOneKindCarryAdvancingIds) {
    ShellOutputs const first = frame(view(false), {keyDown(k_record_key)});
    ShellOutputs const second = frame(view(false), {keyDown(k_record_key)});
    ASSERT_TRUE(first.requests.replay.has_value());
    ASSERT_TRUE(second.requests.replay.has_value());
    EXPECT_NE(first.requests.replay->request_id, 0U);
    EXPECT_GT(second.requests.replay->request_id, first.requests.replay->request_id);
}

// Panel actions: the app hands the last frame's clicks to the next stepShell.

TEST_F(StepShellTest, PanelTeamPickTakesEffectInTheFrameItRides) {
    FrameInputs in = inputs(view(false));
    in.panel_actions.pick_team = 1;
    ShellOutputs const out = step(in);
    ASSERT_TRUE(out.requests.team.has_value());
    EXPECT_EQ(out.requests.team->team_id, 1);
    EXPECT_FALSE(frame(view(false)).requests.team.has_value());
}

TEST_F(StepShellTest, ChatSendIssuesTheLineInTheFieldScopeAndClosesTheField) {
    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);
    ChatScope const scope = m_state.routing.chat_scope;

    FrameInputs in = inputs(view(false));
    in.panel_actions.chat_send = std::string("hello");
    ShellOutputs const out = step(in);
    ASSERT_TRUE(out.requests.chat.has_value());
    EXPECT_EQ(out.requests.chat->text, "hello");
    EXPECT_EQ(out.requests.chat->scope, scope);
    EXPECT_FALSE(m_state.routing.chat_input_open);
}

TEST_F(StepShellTest, EmptyChatSendClosesTheFieldWithoutARequest) {
    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);

    FrameInputs in = inputs(view(false));
    in.panel_actions.chat_send = std::string();
    ShellOutputs const out = step(in);
    EXPECT_FALSE(out.requests.chat.has_value());
    EXPECT_FALSE(m_state.routing.chat_input_open);
}

TEST_F(StepShellTest, PanelActionsApplyBeforeTheFramesEvents) {
    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);

    // The send closes the field first, so the frame's chat key opens it again rather than being
    // taken by the open field.
    FrameInputs in = inputs(view(false), {keyDown(k_chat_key)});
    in.panel_actions.chat_send = std::string("hi");
    ShellOutputs const out = step(in);
    EXPECT_TRUE(out.requests.chat.has_value());
    EXPECT_TRUE(m_state.routing.chat_input_open);
    ASSERT_EQ(out.routes.size(), 1U);
    EXPECT_NE(out.routes[0].consumer, RouteConsumer::k_chat_field);
}

// Spawns and the renderer

TEST_F(StepShellTest, PublishedLocalSpawnRepointsTheSliceAndClearsTrails) {
    ShellOutputs const spawn = pickAndSpawn();
    ASSERT_TRUE(spawn.requests.respawn.has_value());
    EXPECT_TRUE(hasRendererOp<ClearTrails>(spawn));
    auto const it =
        std::find_if(spawn.renderer.begin(), spawn.renderer.end(),
                     [](RendererOp const& op) { return std::holds_alternative<SliceChanged>(op); });
    ASSERT_NE(it, spawn.renderer.end());
    Slice const announced = std::get<SliceChanged>(*it).slice;
    EXPECT_NEAR(announced.origin.x, spawn.requests.respawn->slice.origin.x, 1e-6);
    EXPECT_NEAR(m_state.active_slice.origin.x, announced.origin.x, 1e-6);
    EXPECT_NEAR(m_state.active_slice.origin.y, announced.origin.y, 1e-6);
}

TEST_F(StepShellTest, FrameWithoutASpawnAsksNoSliceChange) {
    EXPECT_FALSE(hasRendererOp<SliceChanged>(frame(view(false))));
    EXPECT_FALSE(hasRendererOp<ClearTrails>(frame(view(false))));
}

TEST_F(StepShellTest, MapKeyFromPlayOpensTheSpawnScreenAndResetsTheMapView) {
    pickAndSpawn();
    frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    ShellOutputs const out = frame(view(true), {keyDown(k_map_key)});
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(hasRendererOp<ResetMapView>(out));
    EXPECT_FALSE(out.requests.respawn.has_value());
}

}  // namespace
}  // namespace unbound::shell
