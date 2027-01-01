/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/shell.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/config/loadout_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/overview/overview_structures.hpp"
#include "src/unbound/render/camera_pose.hpp"
#include "src/unbound/render/hud_layout.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/spectator_hud_geometry.hpp"
#include "src/unbound/render/spectator_row.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/camera_track.hpp"
#include "src/unbound/shell/cameras.hpp"
#include "src/unbound/shell/color_settings.hpp"
#include "src/unbound/shell/death.hpp"
#include "src/unbound/shell/death_cause.hpp"
#include "src/unbound/shell/follow_camera_pose.hpp"
#include "src/unbound/shell/follow_layout.hpp"
#include "src/unbound/shell/frame_assembly.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/frame_scene.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/loadout_notice.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/time_scale.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/bodiless_kind.hpp"
#include "src/unbound/ui/death_zoom.hpp"
#include "src/unbound/ui/spectator_camera.hpp"
#include "src/unbound/world/chat_rate.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/color_scheme.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/explosion.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/structure/structure_primitive.hpp"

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
constexpr KeyCode k_respawn_key = k_key_y;
constexpr KeyCode k_voice_key = k_key_a + ('V' - 'A');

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
        m_session.net_mode = ShellNetMode::k_local;
        m_session.config_dir = ::testing::TempDir();
        m_bindings.open_menu.keys[0] = k_menu_key;
        m_bindings.loadout_screen.keys[0] = k_loadout_key;
        m_bindings.chat.keys[0] = k_chat_key;
        m_bindings.map.keys[0] = k_map_key;
        m_bindings.screenshot.keys[0] = k_screenshot_key;
        m_bindings.time_faster.keys[0] = k_faster_key;
        m_bindings.replay_record.keys[0] = k_record_key;
        m_bindings.loadout[0].keys[0] = k_key_kp_1;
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
        in.map = ShellMap{&m_map, &m_overview_levels, &m_structures, &m_flag_stands, 0.0};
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
        frame(view(false), {keyDown(k_key_1)});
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
    OverviewLevels m_overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    std::int64_t m_now_ns = 0;
    std::optional<bool> m_relative_mouse;
};

// --- loadout notice label ---

// Team 1 picked, then the digit of a saved heavy row while the match closes heavy.
TEST_F(StepShellTest, RefusedLoadoutKeyLabelsARefusedNoticeWithItsReasonUntilTheFadeEnds) {
    loadoutToConfig(m_config, 2, "Tank", defaultLoadout(suit::SuitType::k_heavy));
    auto closed = view(false);
    closed->match.suit_cap_thirds = {3, 3, 0};
    closed->match.team_count = 2;
    closed->match.team_population[1] = 1;
    closed->match.local_team = 1;

    (void)frame(closed, {keyDown(k_key_1)});
    ASSERT_EQ(m_state.funnel.join_funnel.team, std::optional<std::uint8_t>{1});
    ShellOutputs const refused = frame(closed, {keyDown(k_key_2)});
    ASSERT_TRUE(refused.labels.loadout_notice.has_value());
    EXPECT_TRUE(refused.labels.loadout_notice->refused);
    EXPECT_EQ(refused.labels.loadout_notice->text, app::loadoutRefusedText("Tank"));
    EXPECT_EQ(refused.labels.loadout_notice->reason,
              app::suitCapReasonText(suit::SuitType::k_heavy, 0, 0, 0));
    EXPECT_FALSE(refused.labels.loadout_notice->reason.empty());

    m_now_ns += static_cast<std::int64_t>(
        (app::k_loadout_notice_hold_s + app::k_loadout_notice_fade_s) * 1e9);
    EXPECT_FALSE(frame(closed).labels.loadout_notice.has_value());
}

TEST_F(StepShellTest, AcceptedLoadoutKeyLabelsAnAmberNoticeWithoutAReason) {
    (void)frame(view(false), {keyDown(k_key_1)});
    ShellOutputs const taken = frame(view(false), {keyDown(k_key_1)});
    ASSERT_TRUE(taken.labels.loadout_notice.has_value());
    EXPECT_FALSE(taken.labels.loadout_notice->refused);
    EXPECT_TRUE(taken.labels.loadout_notice->reason.empty());
}

// makeShellState

TEST(MakeShellStateTest, LocalPlayStartsOnTheSpawnScreenWithTheDefaultSlice) {
    ShellSession session;
    session.net_mode = ShellNetMode::k_local;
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
    session.net_mode = ShellNetMode::k_joined_client;
    session.config_dir = ::testing::TempDir();
    EXPECT_EQ(makeShellState(session, GameConfig{}).screen.app_mode, AppMode::k_connecting);
}

TEST(MakeShellStateTest, TutorialStartsInPlay) {
    ShellSession session;
    session.net_mode = ShellNetMode::k_local;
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

TEST_F(StepShellTest, HighlightHintFollowsTheViewsHighlight) {
    auto v = view(true);
    v->highlight.active = true;
    v->highlight.viewer_id = 7;
    EXPECT_TRUE(frame(v).labels.highlight_hint);
    EXPECT_FALSE(frame(view(true)).labels.highlight_hint);
}

TEST_F(StepShellTest, RewindFirstTickIsPassedThrough) {
    auto v = view(true);
    v->rewind_first_tick = tickFromNanos(5'000'000'000);
    std::optional<TickPoint> const got = frame(v).labels.rewind_first_tick;
    ASSERT_TRUE(got.has_value());
    EXPECT_TRUE(*got == tickFromNanos(5'000'000'000));
    EXPECT_FALSE(frame(view(true)).labels.rewind_first_tick.has_value());
}

TEST_F(StepShellTest, HighlightsAllowedOutsideALivePhaseAndOutsideAReplay) {
    auto v = view(true);
    v->match.phase = MatchPhase::k_intermission;
    EXPECT_TRUE(frame(v).labels.highlights_allowed);
    auto live = view(true);
    live->match.phase = MatchPhase::k_live;
    EXPECT_FALSE(frame(live).labels.highlights_allowed);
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

// Smoke: a replay driven through stepShell for three frames: the HUD key hides the spectator HUD
// (an empty layout), the slower key issues a k_slower playback command with the HUD still hidden,
// and the HUD key shows the spectator HUD again.
TEST_F(StepShellTest, SmokeReplayHudKeyHidesThenSlowerKeyThenHudKeyShows) {
    constexpr KeyCode k_hud_key = 21;  // R
    constexpr KeyCode k_slower_key = k_key_q;
    m_session.net_mode = ShellNetMode::k_none;
    m_session.replay_mode = true;
    m_bindings.map = ResolvedKey{};
    m_bindings.spec_hud.keys[0] = k_hud_key;
    m_bindings.spec_slower.keys[0] = k_slower_key;
    m_state = makeShellState(m_session, m_config);

    auto v = view(false);
    v->local.bodiless_kind = ui::BodilessKind::k_watching;
    v->replay_playback.active = true;
    v->replay_playback.start_ns = 1'000'000'000;
    v->replay_playback.end_ns = 100'000'000'000;
    v->replay_playback.position_ns = 5'000'000'000;
    auto replay_frame = [&](KeyCode key) {
        FrameInputs in = inputs(v, {keyDown(key)});
        in.supports_mouselook = true;
        return step(in);
    };

    // A first frame without keys: the replay's watching starts (stepShell step 4, after routing).
    {
        FrameInputs in = inputs(v);
        in.supports_mouselook = true;
        (void)step(in);
    }
    ASSERT_TRUE(m_state.cameras.spectating);

    ShellOutputs const hidden = replay_frame(k_hud_key);
    ASSERT_EQ(hidden.routes.size(), 1U);
    EXPECT_TRUE(std::ranges::any_of(hidden.routes[0].commands, [](ShellCommand const& c) {
        return std::holds_alternative<ToggleSpectatorHud>(c);
    }));
    EXPECT_TRUE(hidden.frame.hud_hidden);
    EXPECT_TRUE(m_state.assembly.hud_hidden);
    ASSERT_NE(hidden.frame.hud.layout, nullptr);
    EXPECT_TRUE(hidden.frame.hud.layout->elements.empty());
    EXPECT_EQ(hidden.frame.hud.spectator_rows, nullptr);

    ShellOutputs const slower = replay_frame(k_slower_key);
    ASSERT_TRUE(slower.requests.playback.has_value());
    EXPECT_EQ(slower.requests.playback->kind, PlaybackCommandKind::k_slower);
    EXPECT_TRUE(slower.frame.hud_hidden);

    ShellOutputs const shown = replay_frame(k_hud_key);
    EXPECT_FALSE(shown.frame.hud_hidden);
    EXPECT_FALSE(m_state.assembly.hud_hidden);
    EXPECT_EQ(shown.frame.hud.layout, &m_state.assembly.drawn_layout);
    render::HudLayout const want =
        resolveFollowLayout(m_state.reload.spectator_hud_layout, m_state.assembly.followed_team);
    ASSERT_FALSE(want.elements.empty());
    ASSERT_EQ(shown.frame.hud.layout->elements.size(), want.elements.size());
    for (std::size_t i = 0; i < want.elements.size(); ++i) {
        EXPECT_EQ(render::serializeHudElement(shown.frame.hud.layout->elements[i]),
                  render::serializeHudElement(want.elements[i]))
            << i;
    }
    EXPECT_TRUE(shown.frame.hud.spectator_layout);
}

// SceneOverlays::scoreboard_clickable through a whole frame: the board takes the click only while
// the cursor is free and the same click fires no weapon.

TEST_F(StepShellTest, ALivingBodysBoardTakesNoClickInTheSideViewWithItsFreeCursor) {
    pickAndSpawn();
    (void)frame(view(true));
    ShellOutputs const out = frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ASSERT_EQ(m_state.cameras.view_mode, ViewMode::k_side);
    ASSERT_FALSE(out.window.relative_mouse);
    EXPECT_FALSE(out.frame.overlays.scoreboard_clickable);
}

TEST_F(StepShellTest, ALivingBodysBoardTakesNoClickInAMouselookView) {
    m_config.view_mode = "first";
    m_state = makeShellState(m_session, m_config);
    auto const look = [this](std::shared_ptr<SessionView const> v,
                             std::vector<ShellEvent> events = {}) {
        FrameInputs in = inputs(std::move(v), std::move(events));
        in.backend_3d = true;
        in.supports_mouselook = true;
        return step(in);
    };
    (void)look(view(false), {keyDown(k_key_1)});
    (void)look(view(false), {keyDown(k_key_1)});
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    (void)look(view(false), {press, release});
    (void)look(view(true));
    ShellOutputs const out = look(view(true));
    ASSERT_TRUE(out.window.relative_mouse);
    EXPECT_FALSE(out.frame.overlays.scoreboard_clickable);
}

TEST_F(StepShellTest, ABodyInItsSpawnHoldLeavesTheBoardClickableUntilItGoesLive) {
    pickAndSpawn();
    auto held = view(true);
    held->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    held->local.spawn_hold_left = 1'000'000'000 * ns;
    (void)frame(held);
    ShellOutputs const waiting = frame(held);
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ASSERT_FALSE(waiting.window.relative_mouse);
    EXPECT_TRUE(waiting.frame.overlays.scoreboard_clickable);

    EXPECT_FALSE(frame(view(true)).frame.overlays.scoreboard_clickable);
}

TEST_F(StepShellTest, AWatchersBoardIsClickable) {
    auto v = view(false);
    v->local.bodiless_kind = ui::BodilessKind::k_watching;
    FrameInputs in = inputs(v);
    in.panel_actions.spectate = true;
    (void)step(in);
    (void)frame(v);
    ShellOutputs const out = frame(v);
    ASSERT_TRUE(m_state.cameras.spectating);
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(out.frame.overlays.scoreboard_clickable);
}

TEST_F(StepShellTest, TheSpawnScreensBoardIsClickableWithAndWithoutABody) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(frame(view(false)).frame.overlays.scoreboard_clickable);

    pickAndSpawn();
    (void)frame(view(true));
    (void)frame(view(true), {keyDown(k_map_key)});
    ShellOutputs const out = frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(out.frame.overlays.scoreboard_clickable) << "the map screen fires no weapon";
}

// A highlight shows the recorded match with a free cursor while the own body still takes input.
TEST_F(StepShellTest, AHighlightOverALivingBodyLeavesTheBoardUnclickable) {
    pickAndSpawn();
    (void)frame(view(true));
    auto v = view(true);
    v->highlight.active = true;
    v->highlight.viewer_id = 7;
    v->replay_playback.active = true;
    v->replay_playback.live = true;
    for (int i = 0; i < 2; ++i) (void)frame(v);
    ShellOutputs const out = frame(v);
    ASSERT_FALSE(out.window.relative_mouse);
    ASSERT_TRUE(out.controls.input_live);
    EXPECT_FALSE(out.frame.overlays.scoreboard_clickable);
}

// Requests

TEST_F(StepShellTest, RequestIsIssuedOnlyInTheFrameThatAskedForIt) {
    ShellOutputs const pick = frame(view(false), {keyDown(k_key_1)});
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

// The local chat gate: a second line inside the sender's own cooldown issues nothing and keeps
// the field open; once the silence has passed a line goes out again.
TEST_F(StepShellTest, ChatSendInsideTheCooldownIsHeldAndTheFieldStaysOpen) {
    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);

    FrameInputs first = inputs(view(false));
    std::int64_t const t = first.now_ns;
    first.panel_actions.chat_send = std::string("a");
    ShellOutputs const sent = step(first);
    ASSERT_TRUE(sent.requests.chat.has_value());
    EXPECT_FALSE(m_state.routing.chat_input_open);

    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);
    FrameInputs early = inputs(view(false));
    early.now_ns = t + 1'000'000;
    early.epoch_now_ns = early.now_ns;
    early.panel_actions.chat_send = std::string("b");
    ShellOutputs const held = step(early);
    EXPECT_FALSE(held.requests.chat.has_value());
    EXPECT_TRUE(m_state.routing.chat_input_open);

    FrameInputs later = inputs(view(false));
    later.now_ns = t + k_chat_base_cooldown_ns;
    later.epoch_now_ns = later.now_ns;
    later.panel_actions.chat_send = std::string("b");
    ShellOutputs const resent = step(later);
    ASSERT_TRUE(resent.requests.chat.has_value());
    EXPECT_EQ(resent.requests.chat->text, "b");
    EXPECT_FALSE(m_state.routing.chat_input_open);
}

// A command line is no chat message: inside the silence it goes out and leaves the cooldown as is.
TEST_F(StepShellTest, CommandSendInsideTheCooldownIsIssuedAndLeavesTheCooldown) {
    frame(view(false), {keyDown(k_chat_key)});
    FrameInputs first = inputs(view(false));
    std::int64_t const t = first.now_ns;
    first.panel_actions.chat_send = std::string("a");
    ASSERT_TRUE(step(first).requests.chat.has_value());
    ChatCooldown const before = m_state.routing.chat_cooldown;

    frame(view(false), {keyDown(k_chat_key)});
    ASSERT_TRUE(m_state.routing.chat_input_open);
    FrameInputs early = inputs(view(false));
    early.now_ns = t + 1'000'000;
    early.epoch_now_ns = early.now_ns;
    early.panel_actions.chat_send = std::string("/y");
    ShellOutputs const out = step(early);
    ASSERT_TRUE(out.requests.chat.has_value());
    EXPECT_EQ(out.requests.chat->text, "/y");
    EXPECT_FALSE(m_state.routing.chat_input_open);
    EXPECT_EQ(m_state.routing.chat_cooldown.last_line_ns, before.last_line_ns);
    EXPECT_EQ(m_state.routing.chat_cooldown.cooldown_ns, before.cooldown_ns);

    // The command did not lengthen the silence: a rated line after the base silence still goes out.
    frame(view(false), {keyDown(k_chat_key)});
    FrameInputs later = inputs(view(false));
    later.now_ns = t + k_chat_base_cooldown_ns;
    later.epoch_now_ns = later.now_ns;
    later.panel_actions.chat_send = std::string("b");
    EXPECT_TRUE(step(later).requests.chat.has_value());
}

TEST_F(StepShellTest, RatedSendAfterTheSilenceAdvancesTheCooldown) {
    frame(view(false), {keyDown(k_chat_key)});
    FrameInputs first = inputs(view(false));
    std::int64_t const t = first.now_ns;
    first.panel_actions.chat_send = std::string("a");
    ASSERT_TRUE(step(first).requests.chat.has_value());
    ChatCooldown const before = m_state.routing.chat_cooldown;

    frame(view(false), {keyDown(k_chat_key)});
    FrameInputs later = inputs(view(false));
    later.now_ns = t + k_chat_base_cooldown_ns;
    later.epoch_now_ns = later.now_ns;
    later.panel_actions.chat_send = std::string("b");
    ASSERT_TRUE(step(later).requests.chat.has_value());
    EXPECT_EQ(m_state.routing.chat_cooldown.last_line_ns, later.now_ns);
    EXPECT_NE(m_state.routing.chat_cooldown.last_line_ns, before.last_line_ns);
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

// Debug spectate: the body route of a frame is the one of the spectator mode that frame's keys
// left, so a key that sends the camera to free fly stops the body in that same frame.
TEST_F(StepShellTest, DebugSpectateRouteFollowsTheSpectatorKeysOfTheSameFrame) {
    m_bindings.spec_toggle_free.keys[0] = k_key_f9;
    pickAndSpawn();
    auto const playing = [this](std::vector<ShellEvent> events = {}) {
        FrameInputs in = inputs(view(true), std::move(events));
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.levels[static_cast<std::size_t>(InputAction::k_move_left)] = true;
        return step(in);
    };
    (void)playing();
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    ShellOutputs const on = playing({keyDown(k_key_f5)});
    ASSERT_TRUE(m_state.cameras.debug_spectate);
    EXPECT_TRUE(on.controls.input.controls.move_left);
    EXPECT_TRUE(playing().controls.input.controls.move_left);

    ShellOutputs const freed = playing({keyDown(k_key_f9)});
    ASSERT_EQ(m_state.cameras.spectator_camera.mode(), ui::SpectatorMode::k_free_fly);
    EXPECT_FALSE(freed.controls.input.controls.move_left);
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

// A crater death the server refuses: the death publishes nothing, the refusal opens the spawn
// screen, and a spot pick there respawns as usual.
TEST_F(StepShellTest, SmokeRefusedDeathOpensTheSpawnScreenAndAPickRespawns) {
    pickAndSpawn();
    for (int i = 0; i < 3; ++i) frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    auto dead = view(false);
    dead->local_death.count = 1;
    dead->local_death.cause = app::DeathCause::k_crater;
    FrameInputs death = inputs(dead);
    death.supports_mouselook = true;
    ShellOutputs const death_out = step(death);
    EXPECT_FALSE(death_out.requests.respawn.has_value()) << "a death publishes no respawn";
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    auto refused = view(false);
    refused->local_death.count = 1;
    refused->local_death.cause = app::DeathCause::k_crater;
    refused->local.respawn_refusals = 1;
    FrameInputs refusal = inputs(refused);
    refusal.supports_mouselook = true;
    (void)step(refusal);
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);

    auto held = view(true);
    held->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    held->local.state.spawn.hold_until_release = true;
    (void)frame(held);
    MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
    ShellOutputs const pick = frame(held, {press, release});
    EXPECT_TRUE(pick.requests.respawn.has_value()) << "a spot pick respawns as normal";
}

// teamFloor with a flag zone in the middle and a spawn zone linked to it; the ego of team 1 in play
// with its spot there.
class LostSpotShellTest : public StepShellTest {
   protected:
    LostSpotShellTest() {
        SpawnZone linked;
        linked.footprint.radius_mm = 1000.0;
        linked.zone_index = 0;
        MapZone zone;
        zone.kind = MapZoneKind::k_flag;
        zone.footprint = linked.footprint;
        m_map.zones = {zone};
        m_map.spawn_zones.push_back(linked);
    }
    static std::shared_ptr<SessionView> ownedView(bool has_body, std::uint8_t owner) {
        auto v = view(has_body);
        v->local.server_team = 1;
        v->match.zone_owners = {owner};
        return v;
    }
    void playWithASpotInTheZone() {
        pickAndSpawn();
        for (int i = 0; i < 3; ++i) frame(ownedView(true, 1));
        m_state.funnel.remembered_spawn = Slice{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
        frame(ownedView(true, 1));
        ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
        ASSERT_TRUE(m_state.funnel.remembered_spawn.has_value()) << "its team still owns the zone";
    }
};

TEST_F(LostSpotShellTest, TheFrameThatShowsTheZoneLostForgetsTheSpotWhileThePlayerLives) {
    ASSERT_NO_FATAL_FAILURE(playWithASpotInTheZone());
    ShellOutputs const out = frame(ownedView(true, 2));
    EXPECT_FALSE(m_state.funnel.remembered_spawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing) << "nothing interrupts play";
    EXPECT_FALSE(out.requests.respawn.has_value());
    EXPECT_FALSE(out.requests.suicide.has_value());
}

TEST_F(LostSpotShellTest, ARefusalWithTheZoneLostOpensTheSpawnScreenWithoutASpot) {
    ASSERT_NO_FATAL_FAILURE(playWithASpotInTheZone());
    auto withdrawn = ownedView(false, 2);
    withdrawn->local.respawn_refusals = 1;
    ShellOutputs const out = frame(withdrawn);
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(m_state.funnel.remembered_spawn.has_value());
    EXPECT_FALSE(m_state.funnel.reopen_with_spot);
    EXPECT_FALSE(out.requests.respawn.has_value());
}

// A crater death the server answers with a body held at the pick: the shell publishes nothing,
// the death cam runs, K latches the release, which fires once the body is release-ready; a later
// refusal of a further respawn opens the spawn screen.
TEST_F(StepShellTest, SmokeHeldDeathAnswerZoomsLatchesAndReleasesThenARefusalOpensTheSpawnScreen) {
    m_bindings.respawn.keys[0] = k_respawn_key;
    pickAndSpawn();
    for (int i = 0; i < 3; ++i) frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    auto held_view = [](bool ready) {
        auto v = view(true);
        v->local_death.count = 1;
        v->local_death.cause = app::DeathCause::k_crater;
        v->local.state.live.body.position = Vec3Point<ExactLength>{-4'000 * mm, 500 * mm, 0 * mm};
        v->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
        v->local.state.spawn.hold_until_release = true;
        v->local.spawn_release_ready = ready;
        return v;
    };
    auto mouselook = [this](std::shared_ptr<SessionView const> v, std::vector<ShellEvent> ev = {}) {
        FrameInputs in = inputs(std::move(v), std::move(ev));
        in.supports_mouselook = true;
        return step(in);
    };

    ShellOutputs const death_out = mouselook(held_view(false));
    EXPECT_FALSE(death_out.requests.respawn.has_value()) << "a death publishes no respawn";
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    EXPECT_TRUE(m_state.death.death_cam.has_value())
        << "the crater's death cam starts on the frame of the death's count";

    ShellOutputs const latch = mouselook(held_view(false), {keyDown(k_respawn_key)});
    EXPECT_FALSE(latch.requests.spawn_release.has_value()) << "not ready yet";
    EXPECT_FALSE(latch.requests.suicide.has_value());
    EXPECT_TRUE(m_state.death.spawn_release_latched);

    ShellOutputs const ready = mouselook(held_view(true));
    EXPECT_TRUE(ready.requests.spawn_release.has_value()) << "the latch fires once ready";
    EXPECT_FALSE(ready.requests.respawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);

    auto refused = view(false);
    refused->local_death.count = 1;
    refused->local_death.cause = app::DeathCause::k_crater;
    refused->local.respawn_refusals = 1;
    ShellOutputs const refusal = mouselook(refused);
    EXPECT_FALSE(refusal.requests.respawn.has_value());
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// A death the server answers with a body held for 5 s, frames 16 ms apart, without and with a
// kill-cam over the first 2.5 s; each run samples the scene's camera override per frame.
class DeathCamTimelineTest : public StepShellTest {
   protected:
    static constexpr std::int64_t k_hold_ns = 5'000'000'000;
    static constexpr std::int64_t k_step_ns = 16'000'000;
    static constexpr std::int64_t k_killcam_ns = 2'500'000'000;

   public:
    struct Sample {
        std::int64_t since_death_ns = 0;
        std::int64_t remaining_ns = 0;
        std::optional<CameraPose> override_pose;
        bool death_cam_posed = false;
        bool spectator_hud = false;
        bool voice_menu_open = false;
        ListenerPose listener;
        std::optional<DeathCam> death_cam;
    };

   protected:
    // The frame `since` the death on which run() presses the voice-menu key.
    std::optional<std::int64_t> m_voice_key_at;

    std::vector<Sample> run(bool killcam) {
        m_session.killcam_possible = true;
        m_bindings.voice_menu.keys[0] = k_voice_key;
        m_config.view_mode = "first";
        m_state = makeShellState(m_session, m_config);
        m_now_ns = 0;
        m_relative_mouse.reset();
        (void)look(mouselookView(false), {keyDown(k_key_1)});
        (void)look(mouselookView(false), {keyDown(k_key_1)});
        MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        (void)look(mouselookView(false), {press, release});
        for (int i = 0; i < 3; ++i) (void)look(mouselookView(true));
        EXPECT_EQ(m_state.screen.app_mode, AppMode::k_playing);
        EXPECT_EQ(m_state.cameras.view_mode, ViewMode::k_first);

        std::vector<Sample> samples;
        std::int64_t const death_ns = m_now_ns + k_frame_ns;
        bool killcam_ended = false;
        for (std::int64_t since = 0; since <= k_hold_ns; since += k_step_ns) {
            std::int64_t const remaining = k_hold_ns - since;
            auto v = mouselookView(true);
            v->local_death.count = 1;
            v->local_death.cause = app::DeathCause::k_killed;
            v->local.state.live.body.position =
                Vec3Point<ExactLength>{-4'000 * mm, 500 * mm, 0 * mm};
            v->local.state.live.vitals.spawn_hold_remaining_ns = remaining * ns;
            v->local.spawn_hold_left = remaining * ns;
            v->local.state.spawn.hold_until_release = true;
            v->local.spawn_release_ready = false;
            if (killcam) {
                bool const on = since < k_killcam_ns;
                v->killcam.active = on;
                v->killcam.viewer_id = 9;
                v->killcam.death_time_ns = death_ns;
                if (!on) killcam_ended = true;
                v->killcam.ends = killcam_ended ? 1 : 0;
            }
            // inputs() adds k_frame_ns
            m_now_ns = death_ns + since - k_frame_ns;
            std::vector<ShellEvent> events;
            if (m_voice_key_at == since) events.push_back(keyDown(k_voice_key));
            ShellOutputs const out = look(v, std::move(events));
            samples.push_back({since, remaining, out.frame.scene.camera_override,
                               m_state.death.death_cam_posed, m_state.assembly.spectator_hud_active,
                               m_state.routing.voice_menu.has_value(), out.listener,
                               m_state.death.death_cam});
        }
        return samples;
    }

    // A first-person-capable session on a 3D backend.
    static std::shared_ptr<SessionView> mouselookView(bool has_body) {
        auto v = view(has_body);
        v->session.unclamped = true;
        v->session.slice_view_allowed = true;
        return v;
    }

    ShellOutputs look(std::shared_ptr<SessionView const> v, std::vector<ShellEvent> events = {}) {
        FrameInputs in = inputs(std::move(v), std::move(events));
        in.backend_3d = true;
        in.supports_mouselook = true;
        return step(in);
    }
};

double distanceMm(CameraPose const& a, CameraPose const& b) {
    Vec3d const d = a.position_mm - b.position_mm;
    return std::sqrt(dot(d, d));
}

// Rise to the top, the descent to the own view, then the own camera from 4 s after the death.
TEST_F(DeathCamTimelineTest, SmokeTheDeathCamRisesDescendsAndHandsOverToTheOwnView) {
    std::vector<Sample> const s = run(false);
    ASSERT_FALSE(s.empty());
    // with a 5 s hold the descent starts at the top
    std::int64_t const rise_ns = ui::k_death_cam_rise_ns;
    std::optional<CameraPose> top;
    std::optional<CameraPose> last_shown;
    for (Sample const& x : s) {
        if (x.since_death_ns <= rise_ns) top = x.override_pose;
        if (x.override_pose) last_shown = x.override_pose;
    }
    ASSERT_TRUE(top.has_value());
    ASSERT_TRUE(last_shown.has_value());
    double to_top = 1e300;
    double to_end = 1e300;
    for (Sample const& x : s) {
        SCOPED_TRACE(x.since_death_ns);
        if (x.remaining_ns <= 1'000'000'000) {
            EXPECT_FALSE(x.override_pose.has_value()) << "the own camera shows";
            continue;
        }
        ASSERT_TRUE(x.override_pose.has_value());
        if (x.since_death_ns < ui::k_death_cam_look_ns) continue;
        if (x.since_death_ns <= rise_ns) {
            double const d = distanceMm(*x.override_pose, *top);
            EXPECT_LE(d, to_top + 1e-6) << "the rise approaches the top";
            to_top = d;
        } else {
            double const d = distanceMm(*x.override_pose, *last_shown);
            EXPECT_LE(d, to_end + 1e-6) << "the descent approaches the own view";
            to_end = d;
        }
    }
    EXPECT_GT(distanceMm(s.front().override_pose.value_or(*top), *top), 1000.0)
        << "the rise starts away from the top";
    EXPECT_GT(distanceMm(*top, *last_shown), 1000.0) << "the descent leaves the top";
}

// A kill-cam over the first 2.5 s hides the death cam, which runs on underneath it.
TEST_F(DeathCamTimelineTest, SmokeAKillCamPlaysOverTheDeathCamWhichKeepsItsClock) {
    std::vector<Sample> const plain = run(false);
    std::vector<Sample> const over = run(true);
    ASSERT_EQ(plain.size(), over.size());
    std::size_t after = 0;
    while (after < over.size() && over[after].since_death_ns < k_killcam_ns) {
        if (over[after].override_pose && plain[after].override_pose) {
            EXPECT_GT(distanceMm(*over[after].override_pose, *plain[after].override_pose), 1e-3)
                << "no death-cam override under the kill-cam at " << over[after].since_death_ns;
        }
        ++after;
    }
    ASSERT_LT(after, over.size());
    ASSERT_TRUE(plain[after].override_pose.has_value());
    ASSERT_TRUE(over[after].override_pose.has_value()) << "the death cam shows again";
    CameraPose const& a = *plain[after].override_pose;
    CameraPose const& b = *over[after].override_pose;
    EXPECT_NEAR(distanceMm(a, b), 0.0, 1e-6);
    EXPECT_NEAR(a.yaw_rad, b.yaw_rad, 1e-9);
    EXPECT_NEAR(a.pitch_rad, b.pitch_rad, 1e-9);
}

// The top view the death cam shows: with the 5 s hold the descent starts exactly at the rise's
// end, where the pose is the top view (deathCamRisePose at R, descendDeathCamPose at s = 0).
std::optional<CameraPose> topViewOf(std::vector<DeathCamTimelineTest::Sample> const& s) {
    for (DeathCamTimelineTest::Sample const& x : s) {
        if (x.since_death_ns == ui::k_death_cam_rise_ns) return x.override_pose;
    }
    return std::nullopt;
}

void expectSamePose(CameraPose const& a, CameraPose const& b) {
    EXPECT_EQ(a.position_mm.x, b.position_mm.x);
    EXPECT_EQ(a.position_mm.y, b.position_mm.y);
    EXPECT_EQ(a.position_mm.z, b.position_mm.z);
    EXPECT_EQ(a.yaw_rad, b.yaw_rad);
    EXPECT_EQ(a.pitch_rad, b.pitch_rad);
}

void expectSameRise(ui::DeathCamRise const& a, ui::DeathCamRise const& b, double tol) {
    expectSamePose(a.start, b.start);
    for (auto const& [p, q] :
         {std::pair{a.dolly_end_mm, b.dolly_end_mm}, std::pair{a.leg_from_mm, b.leg_from_mm}}) {
        EXPECT_NEAR(p.x, q.x, tol);
        EXPECT_NEAR(p.y, q.y, tol);
        EXPECT_NEAR(p.z, q.z, tol);
    }
    ASSERT_EQ(a.arc_control_mm.has_value(), b.arc_control_mm.has_value());
    if (a.arc_control_mm) {
        EXPECT_NEAR(a.arc_control_mm->x, b.arc_control_mm->x, tol);
        EXPECT_NEAR(a.arc_control_mm->y, b.arc_control_mm->y, tol);
        EXPECT_NEAR(a.arc_control_mm->z, b.arc_control_mm->z, tol);
    }
}

TEST_F(DeathCamTimelineTest, TheRiseIsBuiltOnTheFirstFrameAndNotRecomputed) {
    std::vector<Sample> const s = run(false);
    std::optional<CameraPose> const top = topViewOf(s);
    ASSERT_TRUE(top.has_value());
    ASSERT_EQ(app::maxTerrainHeightMm(m_map), 0.0) << "premise: the inputs' max_terrain_mm is 0";
    std::optional<ui::DeathCamRise> first;
    for (Sample const& x : s) {
        if (!x.death_cam) continue;
        SCOPED_TRACE(x.since_death_ns);
        ASSERT_FALSE(x.death_cam->from_top) << "premise: a death cam from the death point";
        ASSERT_TRUE(x.death_cam->rise.has_value()) << "built on the death cam's first frame";
        if (!first) {
            first = x.death_cam->rise;
            expectSameRise(*first, app::deathCamRise(m_map, x.death_cam->start, *top, 0.0), 0.0);
            continue;
        }
        expectSameRise(*x.death_cam->rise, *first, 0.0);
    }
    EXPECT_TRUE(first.has_value()) << "a death cam ran";
}

// The death point (-4000, 500, 0) inside a closed box 20 m x 20 m x 6 m standing on the floor:
// the start is inside it, and the rise passes through its walls and roof without a cut.
TEST_F(DeathCamTimelineTest, AStartInsideARoofedStructureRisesThroughTheRoofWithoutACut) {
    StructurePrimitive house;
    house.kind = StructureKind::k_box;
    house.center_x_mm = -4000.0;
    house.center_y_mm = 500.0;
    house.center_z_mm = 3500.0;
    house.half_x_mm = 10'000.0;
    house.half_y_mm = 10'000.0;
    house.half_z_mm = 3500.0;
    m_map.structures.push_back(house);
    std::vector<Sample> const s = run(false);
    std::optional<CameraPose> const top = topViewOf(s);
    ASSERT_TRUE(top.has_value());
    Sample const* at = nullptr;
    for (Sample const& x : s) {
        if (x.since_death_ns >= 500'000'000) {
            at = &x;
            break;
        }
    }
    ASSERT_NE(at, nullptr);
    ASSERT_TRUE(at->death_cam.has_value());
    ASSERT_TRUE(at->override_pose.has_value());
    CameraPose const& start = at->death_cam->start;
    EXPECT_LT(start.position_mm.z, 7000.0) << "premise: the start is under the roof";
    ASSERT_TRUE(at->death_cam->rise.has_value());
    expectSameRise(*at->death_cam->rise, ui::openDeathCamRise(start), 1e-9);
    std::int64_t const elapsed = at->since_death_ns - s.front().since_death_ns;
    CameraPose const expected = ui::deathCamRisePose(ui::openDeathCamRise(start), *top, elapsed);
    Vec3d const d = at->override_pose->position_mm - expected.position_mm;
    EXPECT_LT(std::sqrt(dot(d, d)), 1e-6);
    EXPECT_NEAR(at->override_pose->yaw_rad, expected.yaw_rad, 1e-12);
    EXPECT_NEAR(at->override_pose->pitch_rad, expected.pitch_rad, 1e-12);
}

// A death, the map key to the spawn screen and the map key back to play with the body still
// held: the death cam restarts from the top view and shows it throughout its rise. The frame's top
// view is read off the first frame past the rise, where every death cam shows it.
TEST_F(DeathCamTimelineTest, AFromTopDeathCamShowsTheTopViewThroughoutItsRise) {
    m_bindings.map.keys[0] = k_map_key;
    (void)run(false);
    auto held = [] {
        auto v = mouselookView(true);
        v->local_death.count = 1;
        v->local_death.cause = app::DeathCause::k_killed;
        v->local.state.live.body.position = Vec3Point<ExactLength>{-4'000 * mm, 500 * mm, 0 * mm};
        v->local.state.live.vitals.spawn_hold_remaining_ns = 100 * k_hold_ns * ns;
        v->local.spawn_hold_left = 100 * k_hold_ns * ns;
        v->local.state.spawn.hold_until_release = true;
        return v;
    };
    (void)look(held(), {keyDown(k_map_key)});
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn) << "premise";
    (void)look(held());
    (void)look(held(), {keyDown(k_map_key)});
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing) << "premise: back in play";
    ASSERT_TRUE(m_state.death.death_cam.has_value()) << "premise";
    ASSERT_TRUE(m_state.death.death_cam->from_top) << "premise";
    std::int64_t const started = m_state.death.death_cam->started_ns;
    std::vector<std::pair<std::int64_t, CameraPose>> rising;
    std::optional<CameraPose> top;
    while (!top) {
        ShellOutputs const out = look(held());
        ASSERT_TRUE(out.frame.scene.camera_override.has_value()) << m_now_ns - started;
        if (m_now_ns - started < ui::k_death_cam_rise_ns) {
            rising.emplace_back(m_now_ns - started, *out.frame.scene.camera_override);
        } else {
            top = out.frame.scene.camera_override;
        }
    }
    EXPECT_GT(rising.size(), 100U);
    for (auto const& [e, pose] : rising) {
        SCOPED_TRACE(e);
        expectSamePose(pose, *top);
    }
}

// The remaining hold stepShell hands ui::deathCamPose, seen at its boundary k_death_cam_ego_ns:
// at or below it the death cam gives no pose and the own camera shows.
class DeathCamHoldTest : public DeathCamTimelineTest {
   protected:
    // Plays to the death frame (as run() does), then one frame `since` after the death with the
    // given published hold; returns whether the death cam's pose had a value on that frame
    // (death_cam_posed).
    bool posedAfterDeath(std::int64_t hold_left_ns, std::int64_t vitals_hold_ns,
                         bool hold_until_release, bool has_body = true) {
        m_session.killcam_possible = true;
        m_config.view_mode = "first";
        m_state = makeShellState(m_session, m_config);
        m_now_ns = 0;
        m_relative_mouse.reset();
        (void)look(mouselookView(false), {keyDown(k_key_1)});
        (void)look(mouselookView(false), {keyDown(k_key_1)});
        MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        (void)look(mouselookView(false), {press, release});
        for (int i = 0; i < 3; ++i) (void)look(mouselookView(true));
        auto dead = [&](std::int64_t left, std::int64_t vitals, bool until_release, bool body) {
            auto v = mouselookView(body);
            v->local_death.count = 1;
            v->local_death.cause = app::DeathCause::k_killed;
            v->local.state.live.body.position =
                Vec3Point<ExactLength>{-4'000 * mm, 500 * mm, 0 * mm};
            v->local.state.live.vitals.spawn_hold_remaining_ns = vitals * ns;
            v->local.spawn_hold_left = left * ns;
            v->local.state.spawn.hold_until_release = until_release;
            v->local.spawn_release_ready = false;
            return v;
        };
        (void)look(dead(k_hold_ns, k_hold_ns, true, true));
        EXPECT_TRUE(m_state.death.death_cam.has_value()) << "test setup: the death cam runs";
        (void)look(dead(hold_left_ns, vitals_hold_ns, hold_until_release, has_body));
        EXPECT_TRUE(m_state.death.death_cam.has_value()) << "test setup: the death cam still runs";
        return m_state.death.death_cam_posed;
    }
};

TEST_F(DeathCamHoldTest, AHoldUntilReleaseBodyPassesTheHoldLessOnePhysicsTick) {
    std::int64_t const left = ui::k_death_cam_ego_ns + k_physics_tick_ns;
    EXPECT_FALSE(posedAfterDeath(left, left, true))
        << "a hold one tick above the boundary is passed as the boundary itself";
    EXPECT_TRUE(posedAfterDeath(left, left, false)) << "a timed hold is passed whole";
}

TEST_F(DeathCamHoldTest, AHoldUntilReleaseBodyWithOneTickLeftPassesZero) {
    EXPECT_FALSE(posedAfterDeath(k_physics_tick_ns, k_physics_tick_ns, true))
        << "deathCamPose with a remaining hold of 0 gives no pose";
}

TEST_F(DeathCamHoldTest, ABodyNotSpawnHeldPassesNoRemainingHold) {
    // No body is not spawn-held: with no remaining hold the death cam keeps its rise pose, where
    // the stale published hold (at or below the boundary) would give none.
    EXPECT_TRUE(posedAfterDeath(ui::k_death_cam_ego_ns / 2, ui::k_death_cam_ego_ns / 2, true,
                                /*has_body=*/false));
}

// death_cam_posed follows the death cam's own pose; in the own-view phase the player HUD shows.
TEST_F(DeathCamTimelineTest, TheOwnViewPhaseShowsThePlayerHudAndPosedFollowsThePose) {
    std::vector<Sample> const s = run(false);
    std::int64_t const ego_ns = ui::k_death_cam_ego_ns;
    std::int64_t const margin_ns = 100'000'000;
    bool saw_posed = false;
    bool saw_own = false;
    for (Sample const& x : s) {
        SCOPED_TRACE(x.since_death_ns);
        // the death frame itself
        if (x.since_death_ns < margin_ns) continue;
        if (x.remaining_ns > ego_ns + margin_ns) {
            saw_posed = true;
            EXPECT_TRUE(x.override_pose.has_value());
            EXPECT_TRUE(x.death_cam_posed);
            EXPECT_TRUE(x.spectator_hud) << "the death cam's own pose gets the spectator HUD";
        } else if (x.remaining_ns < ego_ns - margin_ns) {
            saw_own = true;
            EXPECT_FALSE(x.override_pose.has_value());
            EXPECT_FALSE(x.death_cam_posed);
            EXPECT_FALSE(x.spectator_hud) << "the own-view phase gets the player HUD";
        }
    }
    EXPECT_TRUE(saw_posed);
    EXPECT_TRUE(saw_own);
}

// While the death cam shows its pose (no kill-cam) the listener sits there: its position, its
// yaw, no velocity and no agent.
TEST_F(DeathCamTimelineTest, TheListenerMovesToTheDeathCamPose) {
    std::vector<Sample> const s = run(false);
    std::size_t posed = 0;
    for (Sample const& x : s) {
        if (!x.override_pose) continue;
        SCOPED_TRACE(x.since_death_ns);
        ++posed;
        EXPECT_NEAR(x.listener.position.x, x.override_pose->position_mm.x, 1e-6);
        EXPECT_NEAR(x.listener.position.y, x.override_pose->position_mm.y, 1e-6);
        EXPECT_NEAR(x.listener.position.z, x.override_pose->position_mm.z, 1e-6);
        EXPECT_NEAR(std::remainder(x.listener.facing_yaw - x.override_pose->yaw_rad,
                                   2.0 * std::numbers::pi),
                    0.0, 1e-9);
        EXPECT_EQ(x.listener.velocity.x, 0.0);
        EXPECT_EQ(x.listener.velocity.y, 0.0);
        EXPECT_EQ(x.listener.velocity.z, 0.0);
        EXPECT_FALSE(x.listener.agent_id.has_value());
    }
    EXPECT_GT(posed, 0U);
}

// The voice menu opens as in play during the own-view phase, not while the death cam is posed.
TEST_F(DeathCamTimelineTest, TheVoiceMenuRoutesAsPlayOnlyInTheOwnViewPhase) {
    std::int64_t const own_view = k_hold_ns - (ui::k_death_cam_ego_ns / 2);
    std::int64_t const posed = k_hold_ns / 2;
    auto on_frame = [](std::vector<Sample> const& s, std::int64_t since) -> Sample const* {
        for (Sample const& x : s) {
            if (x.since_death_ns >= since) return &x;
        }
        return nullptr;
    };
    m_voice_key_at = posed - (posed % k_step_ns);
    std::vector<Sample> const a = run(false);
    Sample const* at_posed = on_frame(a, *m_voice_key_at);
    ASSERT_NE(at_posed, nullptr);
    ASSERT_TRUE(at_posed->death_cam_posed);
    EXPECT_FALSE(at_posed->voice_menu_open);

    m_voice_key_at = own_view - (own_view % k_step_ns);
    std::vector<Sample> const b = run(false);
    Sample const* at_own = on_frame(b, *m_voice_key_at);
    ASSERT_NE(at_own, nullptr);
    ASSERT_FALSE(at_own->death_cam_posed);
    EXPECT_TRUE(at_own->voice_menu_open);
}

// The spawn screen's gates: map presses and keys 1-9 follow the active panel.

bool anyMapPress(ShellOutputs const& out) {
    for (EventRoute const& route : out.routes) {
        for (ShellCommand const& command : route.commands) {
            if (std::holds_alternative<MapPress>(command)) return true;
        }
    }
    return false;
}

MouseButtonEvent leftPress() {
    return MouseButtonEvent{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
}

TEST_F(StepShellTest, AFreshJoinIgnoresMapPressesAndLoadoutKeys) {
    EXPECT_FALSE(anyMapPress(frame(view(false), {leftPress()})));
    frame(view(false), {keyDown(k_key_kp_1)});
    EXPECT_EQ(m_state.funnel.loadout_picks, 0U);
    EXPECT_FALSE(m_state.funnel.pending_loadout_index.has_value());
}

TEST_F(StepShellTest, TheLoadoutStepIgnoresMapPressesAndKeysPickWithoutClosing) {
    frame(view(false), {keyDown(k_key_1)});
    EXPECT_FALSE(anyMapPress(frame(view(false), {leftPress()})));
    frame(view(false), {keyDown(k_key_1)});
    EXPECT_EQ(m_state.funnel.pending_loadout_index, std::optional<int>(1));
    EXPECT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
}

// The keypad loadout key the blocking tests press does pick once the team step is done.
TEST_F(StepShellTest, TheKeypadLoadoutKeyPicksOnTheLoadoutStep) {
    frame(view(false), {keyDown(k_key_1)});
    frame(view(false), {keyDown(k_key_kp_1)});
    EXPECT_EQ(m_state.funnel.pending_loadout_index, std::optional<int>(1));
}

TEST_F(StepShellTest, AReopenedTeamPanelBlocksMapPressesAndLoadoutKeys) {
    frame(view(false), {keyDown(k_key_1)});
    frame(view(false), {keyDown(k_key_1)});
    std::uint32_t const picks = m_state.funnel.loadout_picks;
    m_state.funnel.team_panel_open = true;
    EXPECT_FALSE(anyMapPress(frame(view(false), {leftPress()})));
    frame(view(false), {keyDown(k_key_kp_1)});
    EXPECT_EQ(m_state.funnel.loadout_picks, picks);
}

TEST_F(StepShellTest, LoadoutKeysStillPickInPlay) {
    m_bindings.loadout[1].keys[0] = k_key_2;
    pickAndSpawn();
    frame(view(true));
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
    frame(view(true), {keyDown(k_key_2)});
    EXPECT_EQ(m_state.funnel.pending_loadout_index, std::optional<int>(2));
}

// The colour palette

void setFullOverride(GameConfig& config) {
    config.color_scheme = "override";
    config.color_own_effect_percent = 100;
    config.color_own_effect_g = 0;
    config.color_own_team_percent = 100;
    config.color_own_player_percent = 100;
    config.color_enemy_effect_percent = 100;
    config.color_enemy_effect_r = 0;
    config.color_enemy_team_percent = 100;
    config.color_enemy_team_g = 0;
    config.color_enemy_player_percent = 100;
    config.color_enemy_player_b = 0;
}

TEST(MakeShellStateTest, PaletteIsBuiltFromTheConfigsColourSettings) {
    ShellSession session;
    session.net_mode = ShellNetMode::k_local;
    session.config_dir = ::testing::TempDir();
    GameConfig config;
    config.color_scheme = "override";
    config.color_own_effect_percent = 40;
    ShellState const state = makeShellState(session, config);
    EXPECT_EQ(state.palette.settings, colorSettingsFromConfig(config));
    EXPECT_EQ(state.palette, buildColorPalette(state.palette.settings, state.palette.viewer));
}

TEST_F(StepShellTest, CanonicalSchemeResolvesTeamOnesEffectAfterTheFirstFrame) {
    m_config.color_scheme = "canonical";
    frame(view(true));
    EXPECT_EQ(paletteTeam(m_state.palette, 1).effect, canonicalTeamColors(1).effect);
    EXPECT_EQ(m_state.palette.settings.scheme, ColorScheme::k_canonical);
    EXPECT_EQ(m_state.palette.viewer.team_id, 1);
}

TEST_F(StepShellTest, UnchangedConfigAndViewerLeaveThePaletteUnchanged) {
    setFullOverride(m_config);
    frame(view(true));
    ColorPalette const before = m_state.palette;
    frame(view(true));
    EXPECT_EQ(m_state.palette, before);
}

TEST_F(StepShellTest, ChangedColourKeyRebuildsThePaletteOnTheNextFrame) {
    m_config.color_scheme = "override";
    frame(view(true));
    ColorPalette const before = m_state.palette;
    m_config.color_enemy_effect_percent = 100;
    m_config.color_enemy_effect_r = 0;
    frame(view(true));
    EXPECT_NE(m_state.palette, before);
    EXPECT_EQ(m_state.palette,
              buildColorPalette(colorSettingsFromConfig(m_config), m_state.palette.viewer));
}

TEST_F(StepShellTest, ChangedLocalTeamRebuildsThePaletteOnTheNextFrame) {
    setFullOverride(m_config);
    frame(view(true));
    ColorPalette const before = m_state.palette;
    auto other = view(true);
    other->local.server_team = 2;
    frame(other);
    EXPECT_NE(m_state.palette, before);
    EXPECT_EQ(m_state.palette.viewer.team_id, 2);
    EXPECT_EQ(m_state.palette,
              buildColorPalette(colorSettingsFromConfig(m_config), m_state.palette.viewer));
}

TEST_F(StepShellTest, ChangedEffectColourChangesTheNextFramesEgoColours) {
    ShellOutputs const first = frame(view(true));
    RenderColor const before = buildAssembledScene(first.frame, m_state.palette).ego_colors.effect;
    m_config.effect_color_r = m_config.effect_color_r == 0 ? 255 : 0;
    ShellOutputs const second = frame(view(true));
    RenderColor const after = buildAssembledScene(second.frame, m_state.palette).ego_colors.effect;
    EXPECT_NE(before.r, after.r);
}

TEST(ReplayPaletteTest, AReplayViewerUnderAFullOverrideSeesTheCanonicalPalette) {
    ShellSession session;
    session.replay_mode = true;
    session.config_dir = ::testing::TempDir();
    GameConfig config;
    setFullOverride(config);
    ShellState const state = makeShellState(session, config);
    GameConfig canonical;
    canonical.color_scheme = "canonical";
    EXPECT_EQ(state.palette.teams,
              buildColorPalette(colorSettingsFromConfig(canonical), state.palette.viewer).teams);
}

TEST_F(StepShellTest, AReplayFrameUnderAFullOverrideKeepsTheCanonicalPalette) {
    m_session.net_mode = ShellNetMode::k_none;
    m_session.replay_mode = true;
    setFullOverride(m_config);
    frame(view(true));
    EXPECT_EQ(m_state.palette.teams, ColorPalette{}.teams);
    for (std::uint8_t t = 0; t <= k_max_teams; ++t) {
        EXPECT_EQ(paletteTeam(m_state.palette, t),
                  paletteTeam(buildColorPalette(ColorSettings{ColorScheme::k_canonical, {}, {}},
                                                m_state.palette.viewer),
                              t));
    }
}

// The palette viewer names the local agent by id; id 0 is a real id, nullopt is none.

bool sameRenderColor(RenderColor a, RenderColor b) {
    return a.r == b.r && a.g == b.g && a.b == b.b && a.a == b.a;
}

bool sameRoles(RenderAgentColors const& a, RenderAgentColors const& b) {
    return sameRenderColor(a.team, b.team) && sameRenderColor(a.player, b.player) &&
           sameRenderColor(a.effect, b.effect);
}

// A bodiless view on `team` naming `agent_id`, with one other agent `other_id` on `other_team`.
std::shared_ptr<SessionView> bodilessViewNextTo(std::optional<std::uint64_t> agent_id,
                                                std::uint8_t team, std::uint64_t other_id,
                                                std::uint8_t other_team) {
    auto v = std::make_shared<SessionView>();
    v->team_count = 2;
    v->local.has_body = false;
    v->local.agent_id = agent_id;
    v->local.server_team = team;
    PlayerState other;
    other.spawn.agent_id = other_id;
    other.spawn.team_id = other_team;
    v->others = std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{other});
    return v;
}

TEST_F(StepShellTest, AnUnspawnedRemoteClientNeverTakesTheHostsAgentZeroAsItsOwn) {
    m_session.net_mode = ShellNetMode::k_none;
    setFullOverride(m_config);
    ShellOutputs const out = frame(bodilessViewNextTo(std::nullopt, 1, 0, 2));
    EXPECT_EQ(m_state.palette.viewer.agent_id, std::nullopt);
    FrameScene const scene = buildAssembledScene(out.frame, m_state.palette);
    RenderAgentColors const host = sceneAgentColors(scene, m_state.palette, 0, 2);
    EXPECT_FALSE(sameRoles(host, scene.ego_colors));
    auto const listed =
        std::find_if(scene.agents.begin(), scene.agents.end(),
                     [](RenderAgent const& a) { return a.state.spawn.agent_id == 0; });
    ASSERT_NE(listed, scene.agents.end()) << "the other agent is drawn";
    EXPECT_TRUE(sameRoles(host, listed->colors));
}

TEST_F(StepShellTest, AnUnspawnedRemoteClientDrawsAnAbsentAgentZeroInItsTeamColours) {
    m_session.net_mode = ShellNetMode::k_none;
    setFullOverride(m_config);
    auto v = bodilessViewNextTo(std::nullopt, 1, 0, 2);
    v->others = std::make_shared<std::vector<PlayerState> const>();
    ShellOutputs const out = frame(v);
    FrameScene const scene = buildAssembledScene(out.frame, m_state.palette);
    EXPECT_TRUE(sameRoles(sceneAgentColors(scene, m_state.palette, 0, 2),
                          renderAgentColorsOf(paletteTeam(m_state.palette, std::uint8_t{2}))));
}

TEST_F(StepShellTest, ABodilessRemoteClientWithAnIdOwnsThatIdsThings) {
    m_session.net_mode = ShellNetMode::k_none;
    setFullOverride(m_config);
    ShellOutputs const out = frame(bodilessViewNextTo(7, 2, 0, 1));
    EXPECT_EQ(m_state.palette.viewer.agent_id, std::optional<std::uint64_t>{7});
    FrameScene const scene = buildAssembledScene(out.frame, m_state.palette);
    EXPECT_TRUE(sameRoles(sceneAgentColors(scene, m_state.palette, 7, 2), scene.ego_colors));
}

TEST_F(StepShellTest, LocalPlayWithBodyZeroHasViewerIdZero) {
    auto v = view(true);
    v->local.agent_id = 0;
    v->local.state.spawn.agent_id = 0;
    frame(v);
    EXPECT_EQ(m_state.palette.viewer.agent_id, std::optional<std::uint64_t>{0});
}

TEST_F(StepShellTest, AReplayViewerIsNoAgentOnTheSpectatorTeam) {
    m_session.net_mode = ShellNetMode::k_none;
    m_session.replay_mode = true;
    m_state = makeShellState(m_session, m_config);
    EXPECT_EQ(m_state.palette.viewer, (ColorViewer{std::nullopt, k_spectator_team}));
    auto v = view(true);
    v->local.agent_id = 0;
    frame(v);
    EXPECT_EQ(m_state.palette.viewer, (ColorViewer{std::nullopt, k_spectator_team}));
}

TEST(MakeShellStateTest, ALivePaletteViewerStartsAsNoAgentOnTeamZero) {
    ShellSession session;
    session.net_mode = ShellNetMode::k_local;
    session.config_dir = ::testing::TempDir();
    EXPECT_EQ(makeShellState(session, GameConfig{}).palette.viewer, (ColorViewer{std::nullopt, 0}));
}

TEST_F(StepShellTest, TheSpawnButtonsHueIsTheLocalTeamsPaletteEffect) {
    setFullOverride(m_config);
    std::optional<SpawnButtonView> button;
    auto held = view(true);
    held->local.state.live.vitals.spawn_hold_remaining_ns =
        NanosecondI64{5'000'000'000 * mp_units::si::nano<mp_units::si::second>};
    held->local.state.spawn.hold_until_release = true;
    for (int i = 0; i < 4 && !button; ++i) button = frame(held).labels.spawn_button;
    ASSERT_TRUE(button.has_value());
    ASSERT_EQ(m_state.palette.viewer.team_id, 1);
    EXPECT_EQ(button->hue, paletteTeam(m_state.palette, 1).effect);
    EXPECT_NE(button->hue, SpawnButtonView{}.hue);
}

std::shared_ptr<SessionView> heldView() {
    auto v = std::make_shared<SessionView>();
    v->team_count = 2;
    v->local.has_body = true;
    v->local.state.live.vitals.armor = 500;
    v->local.server_team = 1;
    v->local.state.live.vitals.spawn_hold_remaining_ns =
        NanosecondI64{5'000'000'000 * mp_units::si::nano<mp_units::si::second>};
    v->local.state.spawn.hold_until_release = true;
    return v;
}

TEST_F(StepShellTest, TheSpawnButtonShowsOnTheSpawnScreenWhileTheBodyIsHeld) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_TRUE(frame(heldView()).labels.spawn_button.has_value());
}

TEST_F(StepShellTest, NoSpawnButtonWithoutAHeldBody) {
    ASSERT_EQ(m_state.screen.app_mode, AppMode::k_birds_eye_select_spawn);
    EXPECT_FALSE(frame(view(true)).labels.spawn_button.has_value());
    EXPECT_FALSE(frame(view(false)).labels.spawn_button.has_value());
}

TEST_F(StepShellTest, NoSpawnButtonOutsideTheSpawnScreen) {
    m_state.screen.app_mode = AppMode::k_playing;
    EXPECT_FALSE(frame(heldView()).labels.spawn_button.has_value());
}

// The sub-tick override: a set fraction, clamped to [0, 1], is the frame's draw fraction.

TEST_F(StepShellTest, SubTickOverrideIsTheFramesDrawFractionClampedToTheUnitRange) {
    struct Case {
        double set;
        double drawn;
    };
    for (Case const c :
         {Case{0.0, 0.0}, Case{0.37, 0.37}, Case{1.0, 1.0}, Case{-0.5, 0.0}, Case{1.5, 1.0}}) {
        FrameInputs in = inputs(view(true));
        in.sub_tick_override = c.set;
        ShellOutputs const out = step(in);
        EXPECT_DOUBLE_EQ(out.frame.scene.agent_frac, c.drawn) << "override " << c.set;
        EXPECT_DOUBLE_EQ(out.frame.scene.pose_frac, c.drawn) << "override " << c.set;
    }
}

TEST_F(StepShellTest, SubTickOverrideMovesTheAssembledScenesPoseTimeWithTheClampedFraction) {
    auto pose_ns_at = [this](double set) {
        FrameInputs in = inputs(view(true));
        in.sub_tick_override = set;
        ShellOutputs const out = step(in);
        return buildAssembledScene(out.frame, m_state.palette).pose_ns;
    };
    auto const at_zero = pose_ns_at(0.0);
    auto const at_mid = pose_ns_at(0.37);
    auto const at_one = pose_ns_at(1.0);
    EXPECT_LT(at_zero, at_mid);
    EXPECT_LT(at_mid, at_one);
    EXPECT_EQ(pose_ns_at(-0.5), at_zero);
    EXPECT_EQ(pose_ns_at(1.5), at_one);
}

TEST_F(StepShellTest, AnUnsetSubTickOverrideDrawsTheSameFractionsAsAFrameWithoutIt) {
    // A twin shell steps the same frames, each naming the field unset explicitly.
    ShellState twin = makeShellState(m_session, m_config);
    for (int i = 0; i < 4; ++i) {
        FrameInputs const plain = inputs(view(true));
        FrameInputs unset = plain;
        unset.sub_tick_override = std::nullopt;
        ShellOutputs const a = step(plain);
        ShellOutputs const b = stepShell(twin, unset);
        EXPECT_DOUBLE_EQ(a.frame.scene.agent_frac, b.frame.scene.agent_frac);
        EXPECT_DOUBLE_EQ(a.frame.scene.pose_frac, b.frame.scene.pose_frac);
    }
}

TEST_F(StepShellTest, AnUnsetFrameAfterOverrideFramesContinuesFromTheLastUnsetFrame) {
    // The twin sees the same frames with the override frames left out.
    ShellState twin = makeShellState(m_session, m_config);
    for (int round = 0; round < 3; ++round) {
        FrameInputs const unset = inputs(view(true));
        ShellOutputs const a = step(unset);
        ShellOutputs const b = stepShell(twin, unset);
        EXPECT_DOUBLE_EQ(a.frame.scene.agent_frac, b.frame.scene.agent_frac) << round;
        EXPECT_DOUBLE_EQ(a.frame.scene.pose_frac, b.frame.scene.pose_frac) << round;
        for (double const set : {0.9, -0.5}) {
            FrameInputs in = inputs(view(true));
            in.sub_tick_override = set;
            (void)step(in);
        }
    }
}

// A replay's start camera: the first frame follows the recorded viewer, first person by default
// and third person with replay_follow_third.

class ReplayStartCameraTest : public StepShellTest {
   protected:
    static constexpr std::uint64_t k_viewer = 7;

    ReplayStartCameraTest() {
        m_session.net_mode = ShellNetMode::k_none;
        m_session.replay_mode = true;
    }

    static std::shared_ptr<SessionView> replayView(bool viewer_present) {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        v->local.has_body = false;
        v->local.bodiless_kind = ui::BodilessKind::k_watching;
        v->replay_playback.active = true;
        v->replay_playback.viewer = k_viewer;
        std::vector<PlayerState> others;
        for (std::uint64_t const id : {std::uint64_t{3}, k_viewer}) {
            if (id == k_viewer && !viewer_present) continue;
            PlayerState agent;
            agent.spawn.agent_id = id;
            agent.spawn.team_id = 1;
            agent.live.vitals.armor = 500;
            others.push_back(agent);
        }
        v->others = std::make_shared<std::vector<PlayerState> const>(std::move(others));
        return v;
    }

    void firstFrame(bool viewer_present) {
        m_state = makeShellState(m_session, m_config);
        FrameInputs in = inputs(replayView(viewer_present));
        in.backend_3d = true;
        in.supports_mouselook = true;
        step(in);
    }
};

TEST_F(ReplayStartCameraTest, TheFirstFrameFollowsTheRecordedViewerInFirstPersonByDefault) {
    firstFrame(true);
    ui::SpectatorCamera const& camera = m_state.cameras.spectator_camera;
    EXPECT_EQ(camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(camera.target(), std::optional<std::uint64_t>{k_viewer});
    EXPECT_EQ(camera.followView(), ui::FollowView::k_first);
}

TEST_F(ReplayStartCameraTest, ReplayFollowThirdStartsTheFollowInThirdPerson) {
    m_session.replay_follow_third = true;
    firstFrame(true);
    ui::SpectatorCamera const& camera = m_state.cameras.spectator_camera;
    EXPECT_EQ(camera.mode(), ui::SpectatorMode::k_follow);
    EXPECT_EQ(camera.target(), std::optional<std::uint64_t>{k_viewer});
    EXPECT_EQ(camera.followView(), ui::FollowView::k_third);
}

TEST_F(ReplayStartCameraTest, AViewerAbsentFromTheViewStartsNoFollow) {
    for (bool const third : {false, true}) {
        m_session.replay_follow_third = third;
        firstFrame(false);
        ui::SpectatorCamera const& camera = m_state.cameras.spectator_camera;
        EXPECT_NE(camera.mode(), ui::SpectatorMode::k_follow) << "third " << third;
        EXPECT_NE(camera.target(), std::optional<std::uint64_t>{k_viewer}) << "third " << third;
    }
}

// A replay's camera track: its shot replaces the drawn camera and FOV; follow and listener stay.

class ReplayCameraTrackTest : public ReplayStartCameraTest {
   protected:
    static constexpr double k_frac = 0.5;

    bool m_inactive = false;

    std::shared_ptr<SessionView> trackView() const {
        auto v = replayView(true);
        v->replay_playback.active = !m_inactive;
        v->replay_playback.start_ns = 0;
        v->replay_playback.end_ns = 10'000'000'000;
        v->replay_playback.position_ns = 2'000'000'000;
        return v;
    }

    // Steps the same frames with and without `track`; returns the last frame of each.
    std::pair<ShellOutputs, ShellOutputs> twinFrames(std::shared_ptr<CameraTrack const> track) {
        ShellSession tracked = m_session;
        tracked.camera_track = std::move(track);
        m_state = makeShellState(m_session, m_config);
        ShellState twin = makeShellState(tracked, m_config);
        std::pair<ShellOutputs, ShellOutputs> last;
        for (int i = 0; i < 3; ++i) {
            FrameInputs in = inputs(trackView());
            in.backend_3d = true;
            in.supports_mouselook = true;
            in.sub_tick_override = k_frac;
            FrameInputs with = in;
            with.session = &tracked;
            last.first = step(in);
            last.second = stepShell(twin, with);
        }
        return last;
    }

    static std::shared_ptr<CameraTrack const> parsed(std::string const& text) {
        CameraTrackParse p = parseCameraTrack(text);
        EXPECT_TRUE(p.track.has_value()) << p.error;
        return std::make_shared<CameraTrack const>(p.track.value_or(CameraTrack{}));
    }
};

void expectSameListener(ShellOutputs const& a, ShellOutputs const& b) {
    EXPECT_EQ(a.listener.position.x, b.listener.position.x);
    EXPECT_EQ(a.listener.position.y, b.listener.position.y);
    EXPECT_EQ(a.listener.position.z, b.listener.position.z);
    EXPECT_EQ(a.listener.facing_yaw, b.listener.facing_yaw);
    EXPECT_EQ(a.listener.agent_id, b.listener.agent_id);
}

void expectSameCamera(ShellOutputs const& a, ShellOutputs const& b) {
    auto const& sa = a.frame.scene;
    auto const& sb = b.frame.scene;
    EXPECT_EQ(sa.fly_active, sb.fly_active);
    EXPECT_EQ(sa.camera_override.has_value(), sb.camera_override.has_value());
    if (sa.camera_override && sb.camera_override) {
        EXPECT_EQ(sa.camera_override->position_mm.x, sb.camera_override->position_mm.x);
        EXPECT_EQ(sa.camera_override->position_mm.y, sb.camera_override->position_mm.y);
        EXPECT_EQ(sa.camera_override->position_mm.z, sb.camera_override->position_mm.z);
        EXPECT_EQ(sa.camera_override->yaw_rad, sb.camera_override->yaw_rad);
        EXPECT_EQ(sa.camera_override->pitch_rad, sb.camera_override->pitch_rad);
    }
    EXPECT_EQ(sa.follow_active, sb.follow_active);
    EXPECT_EQ(sa.follow_first_person, sb.follow_first_person);
    EXPECT_EQ(sa.fov_target_deg, sb.fov_target_deg);
    EXPECT_EQ(sa.fov_transition_ms, sb.fov_transition_ms);
}

TEST_F(ReplayCameraTrackTest, ATrackShotReplacesTheDrawnCameraAndFov) {
    auto const track = parsed("pose @0 eye 1000,-2000,3000 at 5000,4000,500 fov 60");
    auto const [plain, tracked] = twinFrames(track);
    std::int64_t const shown = displayedRecordingNs(trackView()->replay_playback, k_frac);
    auto const want = cameraTrackShot(*track, shown, {}, {}, tickFromNanos(0), k_frac, 90.0);
    ASSERT_TRUE(want.has_value());
    auto const& scene = tracked.frame.scene;
    ASSERT_TRUE(scene.camera_override.has_value());
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.x, want->pose.position_mm.x);
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.y, want->pose.position_mm.y);
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.z, want->pose.position_mm.z);
    EXPECT_DOUBLE_EQ(scene.camera_override->yaw_rad, want->pose.yaw_rad);
    EXPECT_DOUBLE_EQ(scene.camera_override->pitch_rad, want->pose.pitch_rad);
    EXPECT_TRUE(scene.fly_active);
    EXPECT_FALSE(scene.follow_first_person);
    EXPECT_DOUBLE_EQ(scene.fov_target_deg, 60.0);
    EXPECT_DOUBLE_EQ(scene.fov_transition_ms, 0.0);
    EXPECT_EQ(scene.follow_active, plain.frame.scene.follow_active);
    expectSameListener(plain, tracked);
}

TEST_F(ReplayCameraTrackTest, TheShotIsTakenAtTheDisplayedTimeNotThePlaybackPosition) {
    // The second key sits at position_ns, after the displayed time of a mid-tick frame.
    auto const track = parsed(
        "pose @0 eye 0,0,0 at 1000,0,0 fov 50\n"
        "pose @2000 eye 0,0,500 at 0,1000,0 fov 70\n");
    PlaybackView const pb = trackView()->replay_playback;
    std::int64_t const shown = displayedRecordingNs(pb, k_frac);
    ASSERT_LT(shown, pb.position_ns);
    auto const at_shown = cameraTrackShot(*track, shown, {}, {}, tickFromNanos(0), k_frac, 90.0);
    auto const at_position =
        cameraTrackShot(*track, pb.position_ns, {}, {}, tickFromNanos(0), k_frac, 90.0);
    ASSERT_TRUE(at_shown && at_position);
    ASSERT_NE(at_shown->fov_deg, at_position->fov_deg);
    auto const [plain, tracked] = twinFrames(track);
    auto const& scene = tracked.frame.scene;
    ASSERT_TRUE(scene.camera_override.has_value());
    EXPECT_DOUBLE_EQ(scene.camera_override->position_mm.z, at_shown->pose.position_mm.z);
    EXPECT_DOUBLE_EQ(scene.camera_override->yaw_rad, at_shown->pose.yaw_rad);
    EXPECT_DOUBLE_EQ(scene.fov_target_deg, at_shown->fov_deg);
}

TEST_F(ReplayCameraTrackTest, ATrackIsIgnoredOutsideAnActiveReplay) {
    auto const track = parsed("pose @0 eye 1000,-2000,3000 at 5000,4000,500 fov 60");
    m_session.replay_mode = false;
    {
        auto const [plain, tracked] = twinFrames(track);
        expectSameCamera(plain, tracked);
        expectSameListener(plain, tracked);
    }
    m_session.replay_mode = true;
    m_inactive = true;
    auto const [plain, tracked] = twinFrames(track);
    expectSameCamera(plain, tracked);
    expectSameListener(plain, tracked);
}

TEST_F(ReplayCameraTrackTest, ANullTrackDrawsTheTracklessFrame) {
    auto const [plain, tracked] = twinFrames(nullptr);
    expectSameCamera(plain, tracked);
    expectSameListener(plain, tracked);
}

TEST_F(ReplayCameraTrackTest, ATimeWithoutAShotDrawsTheTracklessFrame) {
    // Before the first key, and on a pov key.
    for (char const* text :
         {"pose @9000 eye 0,0,0 at 1000,0,0", "pose @0 eye 0,0,0 at 1000,0,0\npov @1000"}) {
        auto const [plain, tracked] = twinFrames(parsed(text));
        expectSameCamera(plain, tracked);
        expectSameListener(plain, tracked);
    }
}

// A track's pov agent puts the spectator camera in that agent's first person.

class ReplayTrackPovTest : public ReplayCameraTrackTest {
   protected:
    static constexpr std::uint64_t k_other = 3;

    // Steps three frames of the replay view with `text` as the track.
    void stepTracked(std::string const& text) {
        m_session.camera_track = parsed(text);
        m_state = makeShellState(m_session, m_config);
        for (int i = 0; i < 3; ++i) {
            FrameInputs in = inputs(trackView());
            in.backend_3d = true;
            in.supports_mouselook = true;
            in.sub_tick_override = k_frac;
            step(in);
        }
    }
};

TEST_F(ReplayTrackPovTest, APovKeyWithAnAgentFollowsThatAgentInFirstPerson) {
    for (bool const third : {false, true}) {
        m_session.replay_follow_third = third;
        stepTracked("pov @0 3");
        ui::SpectatorCamera const& camera = m_state.cameras.spectator_camera;
        EXPECT_EQ(camera.mode(), ui::SpectatorMode::k_follow) << "third " << third;
        EXPECT_EQ(camera.target(), std::optional<std::uint64_t>{k_other}) << "third " << third;
        EXPECT_EQ(camera.followView(), ui::FollowView::k_first) << "third " << third;
        EXPECT_FALSE(m_state.camera_track.released) << "third " << third;
    }
}

TEST_F(ReplayTrackPovTest, ABarePovLeavesTheRecordedViewersFollow) {
    stepTracked("pov @0");
    ui::SpectatorCamera const& camera = m_state.cameras.spectator_camera;
    EXPECT_EQ(camera.target(), std::optional<std::uint64_t>{k_viewer});
}

TEST_F(ReplayTrackPovTest, APovKeyNotYetReachedDoesNotMoveTheCamera) {
    stepTracked("pose @0 eye 0,0,0 at 1000,0,0\npov @9000 3");
    EXPECT_EQ(m_state.cameras.spectator_camera.target(), std::optional<std::uint64_t>{k_viewer});
}

TEST_F(ReplayTrackPovTest, OutsideAnActiveReplayThePovAgentIsIgnored) {
    m_inactive = true;
    stepTracked("pov @0 3");
    EXPECT_NE(m_state.cameras.spectator_camera.target(), std::optional<std::uint64_t>{k_other});
}

// The interactive preview: the track's speed keys as k_set_speed commands, and the hand-back.

class TrackPreviewTest : public ReplayCameraTrackTest {
   protected:
    static constexpr KeyCode k_spec_next_key = 10;
    static constexpr KeyCode k_toggle_view_key = 11;
    static constexpr KeyCode k_view_first_key = 12;
    static constexpr KeyCode k_slower_key = 13;
    static constexpr KeyCode k_reset_key = 17;
    static constexpr KeyCode k_pause_key = 18;
    static constexpr KeyCode k_back_key = 19;
    static constexpr std::uint64_t k_row_agent = 3;

    // A speed key of 25 % at 1 s; the view sits at 2 s, displayed exactly there (fraction 1).
    TrackPreviewTest() {
        m_bindings.spec_next.keys[0] = k_spec_next_key;
        m_bindings.toggle_view.keys[0] = k_toggle_view_key;
        m_bindings.view_first.keys[0] = k_view_first_key;
        m_bindings.time_slower.keys[0] = k_slower_key;
        m_bindings.time_reset.keys[0] = k_reset_key;
        m_bindings.time_pause.keys[0] = k_pause_key;
        m_bindings.replay_back.keys[0] = k_back_key;
        m_track = parsed("pose @0 eye 1000,-2000,3000 at 5000,4000,500 fov 60\nspeed @1000 25\n");
        reset();
    }

    void reset() {
        m_tracked = m_session;
        m_tracked.camera_track = m_track;
        m_state = makeShellState(m_tracked, m_config);
        m_plain = makeShellState(m_session, m_config);
    }

    FrameInputs previewInputs(std::vector<ShellEvent> events) {
        auto v = trackView();
        v->replay_playback.percent = m_percent;
        v->replay_playback.paused = m_paused;
        FrameInputs in = inputs(v, std::move(events));
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.sub_tick_override = 1.0;
        return in;
    }

    // One frame of the tracked session.
    ShellOutputs tracked(std::vector<ShellEvent> events = {}) {
        FrameInputs in = previewInputs(std::move(events));
        in.session = &m_tracked;
        return step(in);
    }

    // The same frame for the tracked session and a trackless twin; returns {plain, tracked}.
    std::pair<ShellOutputs, ShellOutputs> twin(std::vector<ShellEvent> events = {}) {
        FrameInputs in = previewInputs(std::move(events));
        FrameInputs with = in;
        with.session = &m_tracked;
        std::pair<ShellOutputs, ShellOutputs> out;
        out.first = stepShell(m_plain, in);
        out.second = step(with);
        return out;
    }

    static bool isSetSpeed(ShellOutputs const& out) {
        return out.requests.playback &&
               out.requests.playback->kind == PlaybackCommandKind::k_set_speed;
    }

    // A player-list layout over one row of agent k_row_agent in both states; returns the press
    // and release on that row.
    std::vector<ShellEvent> rowClick() {
        render::HudElement element;
        auto const parsed_element = render::parseHudElement(
            "type=player_list anchor=left pivot=left offset=12,0 size=380,300 team=0", 0);
        EXPECT_TRUE(std::holds_alternative<render::HudElement>(parsed_element));
        if (std::holds_alternative<render::HudElement>(parsed_element)) {
            element = std::get<render::HudElement>(parsed_element);
        }
        render::SpectatorRow row;
        row.agent_id = k_row_agent;
        row.name = "p3";
        for (ShellState* s : {&m_state, &m_plain}) {
            s->reload.spectator_hud_layout.elements = {element};
            s->assembly.drawn_layout.elements = {element};
            s->assembly.spectator_rows = {row};
            s->assembly.follow_hud_active = false;
        }
        render::HudRect const rect = render::resolveHudRect(element, 1280, 720, 0.0F, 0.0F);
        auto const laid = render::playerListRows(rect, element.font_px, 1);
        EXPECT_EQ(laid.size(), 1U);
        if (laid.empty()) return {};
        float const x = laid[0].row.x + laid[0].row.w / 2.0F;
        float const y = laid[0].row.y + laid[0].row.h / 2.0F;
        return {MouseButtonEvent{k_button_left, true, x, y, 1, std::nullopt, std::nullopt},
                MouseButtonEvent{k_button_left, false, x, y, 1, std::nullopt, std::nullopt}};
    }

    std::shared_ptr<CameraTrack const> m_track;
    ShellSession m_tracked;
    ShellState m_plain;
    int m_percent = 100;
    bool m_paused = false;
};

TEST_F(TrackPreviewTest, TheTracksSpeedIsIssuedOnceWhileTheViewStaysAtAHundred) {
    int issued = 0;
    for (int i = 0; i < 6; ++i) {
        ShellOutputs const out = tracked();
        if (out.requests.playback) {
            ASSERT_EQ(out.requests.playback->kind, PlaybackCommandKind::k_set_speed) << i;
            EXPECT_EQ(out.requests.playback->percent, 25) << i;
            ++issued;
        }
    }
    EXPECT_EQ(issued, 1);
    EXPECT_FALSE(m_state.camera_track.released);
}

TEST_F(TrackPreviewTest, NoSpeedIsIssuedOnceTheViewReadsTheTracksSpeed) {
    m_percent = 25;
    for (int i = 0; i < 4; ++i) EXPECT_FALSE(tracked().requests.playback.has_value()) << i;
    reset();
    m_percent = 100;
    EXPECT_TRUE(isSetSpeed(tracked()));
    m_percent = 25;
    for (int i = 0; i < 4; ++i) EXPECT_FALSE(tracked().requests.playback.has_value()) << i;
}

TEST_F(TrackPreviewTest, AViewThatDriftsAwayAfterApplyingIsCorrectedAgain) {
    EXPECT_TRUE(isSetSpeed(tracked()));
    m_percent = 25;
    EXPECT_FALSE(tracked().requests.playback.has_value());
    m_percent = 100;
    ShellOutputs const again = tracked();
    ASSERT_TRUE(isSetSpeed(again));
    EXPECT_EQ(again.requests.playback->percent, 25);
}

TEST_F(TrackPreviewTest, NoSpeedIsIssuedWhilePaused) {
    m_paused = true;
    for (int i = 0; i < 4; ++i) EXPECT_FALSE(isSetSpeed(tracked())) << i;
    EXPECT_FALSE(m_state.camera_track.released);
}

TEST_F(TrackPreviewTest, AJumpKeysFrameCarriesTheJumpAndDoesNotRelease) {
    ShellOutputs const jump = tracked({keyDown(k_back_key)});
    ASSERT_TRUE(jump.requests.playback.has_value());
    EXPECT_EQ(jump.requests.playback->kind, PlaybackCommandKind::k_jump_by);
    EXPECT_FALSE(m_state.camera_track.released);
    EXPECT_TRUE(jump.frame.scene.camera_override.has_value());
    ShellOutputs const next = tracked();
    ASSERT_TRUE(isSetSpeed(next));
    EXPECT_EQ(next.requests.playback->percent, 25);
    EXPECT_TRUE(next.frame.scene.camera_override.has_value());
}

TEST_F(TrackPreviewTest, APauseKeyDoesNotRelease) {
    ShellOutputs const pause = tracked({keyDown(k_pause_key)});
    ASSERT_TRUE(pause.requests.playback.has_value());
    EXPECT_EQ(pause.requests.playback->kind, PlaybackCommandKind::k_toggle_pause);
    EXPECT_FALSE(m_state.camera_track.released);
    EXPECT_TRUE(pause.frame.scene.camera_override.has_value());
    EXPECT_TRUE(isSetSpeed(tracked()));
}

TEST_F(TrackPreviewTest, CameraAndSpeedKeysReleaseTheTrackForTheRestOfTheSession) {
    struct Trigger {
        char const* name;
        KeyCode key;
    };
    for (Trigger const t :
         {Trigger{"spectator key", k_spec_next_key}, Trigger{"toggle view", k_toggle_view_key},
          Trigger{"select view", k_view_first_key}, Trigger{"faster", k_faster_key},
          Trigger{"slower", k_slower_key}, Trigger{"reset", k_reset_key}}) {
        reset();
        (void)twin();
        ASSERT_FALSE(m_state.camera_track.released) << t.name;
        auto const [plain, released] = twin({keyDown(t.key)});
        EXPECT_TRUE(m_state.camera_track.released) << t.name;
        expectSameCamera(plain, released);
        EXPECT_FALSE(isSetSpeed(released)) << t.name;
        for (int i = 0; i < 3; ++i) {
            auto const [p, r] = twin();
            expectSameCamera(p, r);
            EXPECT_FALSE(r.requests.playback.has_value()) << t.name << " " << i;
        }
        EXPECT_TRUE(m_state.camera_track.released) << t.name;
    }
}

TEST_F(TrackPreviewTest, AHudPlayerRowFollowReleasesTheTrack) {
    (void)twin();
    ASSERT_FALSE(m_state.camera_track.released);
    std::vector<ShellEvent> const click = rowClick();
    auto const [plain, released] = twin(click);
    EXPECT_EQ(m_state.cameras.spectator_camera.target(), std::optional<std::uint64_t>{k_row_agent});
    EXPECT_TRUE(m_state.camera_track.released);
    expectSameCamera(plain, released);
    EXPECT_FALSE(isSetSpeed(released));
    auto const [p, r] = twin();
    expectSameCamera(p, r);
    EXPECT_FALSE(r.requests.playback.has_value());
}

TEST_F(TrackPreviewTest, ASpeedKeyIsIssuedWhenTheTrackHasNoShotThere) {
    // Before the first camera key, and on a pov key: no shot, but the speed at the displayed time.
    for (char const* text : {"speed @1000 25\npose @9000 eye 0,0,0 at 1000,0,0\n",
                             "pose @0 eye 0,0,0 at 1000,0,0\npov @500\nspeed @1000 25\n"}) {
        m_track = parsed(text);
        reset();
        auto const [plain, with_track] = twin();
        expectSameCamera(plain, with_track);
        ASSERT_TRUE(isSetSpeed(with_track)) << text;
        EXPECT_EQ(with_track.requests.playback->percent, 25) << text;
        EXPECT_FALSE(m_state.camera_track.released) << text;
    }
}

TEST_F(TrackPreviewTest, AReleaseWhilePlaybackIsInactiveHoldsOnceItIsActive) {
    for (KeyCode const key :
         {k_toggle_view_key, k_view_first_key, k_faster_key, k_slower_key, k_reset_key}) {
        reset();
        m_inactive = true;
        (void)tracked({keyDown(key)});
        EXPECT_TRUE(m_state.camera_track.released) << "key " << key;
        m_inactive = false;
        for (int i = 0; i < 3; ++i) {
            auto const [plain, released] = twin();
            expectSameCamera(plain, released);
            EXPECT_FALSE(isSetSpeed(released)) << "key " << key << " frame " << i;
        }
        EXPECT_TRUE(m_state.camera_track.released) << "key " << key;
    }
}

TEST_F(TrackPreviewTest, ASpectatorNextKeyWhilePlaybackIsInactiveDoesNotRelease) {
    reset();
    m_inactive = true;
    (void)tracked({keyDown(k_spec_next_key)});
    EXPECT_FALSE(m_state.camera_track.released);
    m_inactive = false;
    EXPECT_TRUE(isSetSpeed(tracked())) << "the track still drives the speed once active";
    EXPECT_FALSE(m_state.camera_track.released);
}

TEST_F(TrackPreviewTest, OutsideAReplayNothingReleasesAndNoSpeedIsIssued) {
    m_session.replay_mode = false;
    reset();
    for (KeyCode const key : {k_spec_next_key, k_toggle_view_key, k_faster_key, k_reset_key}) {
        EXPECT_FALSE(isSetSpeed(tracked({keyDown(key)})));
        EXPECT_FALSE(m_state.camera_track.released);
    }
    for (int i = 0; i < 3; ++i) EXPECT_FALSE(isSetSpeed(tracked())) << i;
    EXPECT_FALSE(m_state.camera_track.released);
}

// --- the knowledge POV: whose side's knowledge the drawn shot filters by ---

class KnowledgePovAgentTest : public ::testing::Test {
   protected:
    KnowledgePovAgentTest() {
        m_session.replay_mode = true;
        m_playback.active = true;
        m_playback.start_ns = 0;
        m_playback.end_ns = 10'000'000'000;
        m_playback.position_ns = 2'000'000'000;
        m_cameras.spectator_camera.followInstant(k_followed, ui::FollowView::k_first);
    }

    void setTrack(std::string const& text) {
        CameraTrackParse p = parseCameraTrack(text);
        ASSERT_TRUE(p.track.has_value()) << p.error;
        m_session.camera_track = std::make_shared<CameraTrack const>(*p.track);
    }

    std::optional<std::uint64_t> pov() const {
        return knowledgePovAgent(m_cameras, m_track_state, m_session, m_playback, 0.5);
    }

    static constexpr std::uint64_t k_followed = 7;
    static constexpr std::uint64_t k_pov = 3;
    CameraState m_cameras;
    CameraTrackState m_track_state;
    ShellSession m_session;
    PlaybackView m_playback;
};

TEST_F(KnowledgePovAgentTest, ATracksPovKeyGivesItsAgent) {
    setTrack("pov @0 3");
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_pov});
    m_cameras.spectator_camera.freeFly();
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_pov});
}

TEST_F(KnowledgePovAgentTest, ATracksNonPovKeyGivesNoOneWhileTheCameraFollowsInFirstPerson) {
    for (char const* text : {"pose @0 eye 0,0,0 at 1000,0,0", "pov @0",
                             "pov @0 3\npose @1000 eye 0,0,0 at 1000,0,0"}) {
        setTrack(text);
        ASSERT_EQ(firstPersonFollowTarget(m_cameras), std::optional<std::uint64_t>{k_followed});
        EXPECT_EQ(pov(), std::nullopt) << text;
    }
}

TEST_F(KnowledgePovAgentTest, AReleasedTrackGivesTheFirstPersonFollowTarget) {
    setTrack("pov @0 3");
    m_track_state.released = true;
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_followed});
    m_cameras.spectator_camera.followInstant(k_followed, ui::FollowView::k_third);
    EXPECT_EQ(pov(), std::nullopt);
}

TEST_F(KnowledgePovAgentTest, NoTrackGivesTheFirstPersonFollowTarget) {
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_followed});
    m_cameras.spectator_camera.freeFly();
    EXPECT_EQ(pov(), std::nullopt);
}

TEST_F(KnowledgePovAgentTest, ATrackOutsideAnActiveReplayGivesTheFirstPersonFollowTarget) {
    setTrack("pov @0 3");
    m_playback.active = false;
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_followed});
    m_playback.active = true;
    m_session.replay_mode = false;
    EXPECT_EQ(pov(), std::optional<std::uint64_t>{k_followed});
}

// stepShell asks knowledge_for with the POV of the frame it draws.

class StepShellKnowledgeTest : public ReplayTrackPovTest {
   protected:
    // One replay frame at `position_ns`; records the POV knowledge_for was called with.
    ShellOutputs povFrame(std::int64_t position_ns) {
        auto v = trackView();
        v->replay_playback.position_ns = position_ns;
        FrameInputs in = inputs(v);
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.sub_tick_override = k_frac;
        in.knowledge = &m_given;
        m_calls.clear();
        m_knowledge_for = [this](std::optional<std::uint64_t> agent) -> TeamKnowledge const* {
            m_calls.push_back(agent);
            return &m_returned;
        };
        in.knowledge_for = &m_knowledge_for;
        return step(in);
    }

    void startTrack(std::string const& text) {
        m_session.camera_track = parsed(text);
        m_state = makeShellState(m_session, m_config);
    }

    TeamKnowledge m_given;
    TeamKnowledge m_returned;
    std::vector<std::optional<std::uint64_t>> m_calls;
    KnowledgeFor m_knowledge_for;
};

TEST_F(StepShellKnowledgeTest, AFreshFirstPersonFollowIsTheFirstFramesPov) {
    m_state = makeShellState(m_session, m_config);
    ShellOutputs const out = povFrame(2'000'000'000);
    ASSERT_EQ(m_calls.size(), 1u);
    EXPECT_EQ(m_calls[0], std::optional<std::uint64_t>{k_viewer});
    EXPECT_EQ(out.frame.scene.knowledge, &m_returned);
}

TEST_F(StepShellKnowledgeTest, ACutIntoAPovKeyIsThatFramesPov) {
    startTrack("pose @0 eye 0,0,0 at 1000,0,0\npov @2000 3");
    povFrame(1'000'000'000);
    ASSERT_EQ(m_calls.size(), 1u);
    EXPECT_EQ(m_calls[0], std::nullopt);
    povFrame(3'000'000'000);
    ASSERT_EQ(m_calls.size(), 1u);
    EXPECT_EQ(m_calls[0], std::optional<std::uint64_t>{k_other});
}

TEST_F(StepShellKnowledgeTest, ACutOutOfAPovKeyGivesNoPovInThatFrame) {
    startTrack("pov @0 3\npose @2000 eye 0,0,0 at 1000,0,0");
    povFrame(1'000'000'000);
    ASSERT_EQ(m_calls.size(), 1u);
    EXPECT_EQ(m_calls[0], std::optional<std::uint64_t>{k_other});
    povFrame(3'000'000'000);
    ASSERT_EQ(m_calls.size(), 1u);
    EXPECT_EQ(m_calls[0], std::nullopt);
}

TEST_F(StepShellKnowledgeTest, AnUnsetKnowledgeForKeepsTheGivenKnowledge) {
    m_state = makeShellState(m_session, m_config);
    FrameInputs in = inputs(trackView());
    in.backend_3d = true;
    in.supports_mouselook = true;
    in.knowledge = &m_given;
    EXPECT_EQ(step(in).frame.scene.knowledge, &m_given);
}

TEST_F(StepShellKnowledgeTest, TheReplacementLivesInTheSceneNotInTheCallersInputs) {
    m_state = makeShellState(m_session, m_config);
    FrameInputs in = inputs(trackView());
    in.backend_3d = true;
    in.supports_mouselook = true;
    in.knowledge = &m_given;
    KnowledgeFor const knowledge_for = [this](std::optional<std::uint64_t>) {
        return static_cast<TeamKnowledge const*>(&m_returned);
    };
    in.knowledge_for = &knowledge_for;
    ShellOutputs const out = step(in);
    EXPECT_EQ(out.frame.scene.knowledge, &m_returned);
    EXPECT_EQ(in.knowledge, &m_given);
    EXPECT_EQ(in.knowledge_for, &knowledge_for);
}

// --- the round-knowledge step ---

// A shootout player of team 1 waiting for its turn, with one enemy blast in the view: whether the
// blast is drawn tells which round knowledge the frame used.
class StepShellRoundKnowledgeTest : public StepShellTest {
   protected:
    static constexpr std::uint64_t k_blast = 20;

    StepShellRoundKnowledgeTest() {
        m_agents.side = KnowledgeSide{1, 9};
        m_blind.side = m_agents.side;
        m_seeing.side = m_agents.side;
        m_seeing.explosions = {ObjectKnowledge{.id = k_blast, .subject = true, .known = true}};
    }

    FrameInputs waitingFrame() {
        auto v = view(false);
        v->local.server_team = 1;
        v->local.bodiless_kind = ui::BodilessKind::k_waiting_turn;
        Explosion blast;
        blast.projectile_id = k_blast;
        blast.source_weapon = weapon::WeaponType::k_disc_launcher_s;
        v->explosions =
            std::make_shared<std::vector<Explosion> const>(std::vector<Explosion>{blast});
        FrameInputs in = inputs(v);
        in.backend_3d = true;
        in.supports_mouselook = true;
        return in;
    }

    TeamKnowledge m_agents;
    RoundKnowledge m_blind;   ///< knows nothing
    RoundKnowledge m_seeing;  ///< knows the blast
};

TEST_F(StepShellRoundKnowledgeTest, ItIsCalledOnceAFrameAfterTheKnowledgeStepWithItsResult) {
    TeamKnowledge const given;
    std::vector<std::string> calls;
    TeamKnowledge const* returned = nullptr;
    TeamKnowledge const* received = &given;
    KnowledgeFor const knowledge_for = [&](std::optional<std::uint64_t>) {
        calls.emplace_back("agents");
        return returned;
    };
    RoundKnowledgeFor const round_knowledge_for =
        [&](TeamKnowledge const* agents) -> RoundKnowledge const* {
        calls.emplace_back("rounds");
        received = agents;
        return nullptr;
    };
    for (TeamKnowledge const* result : {static_cast<TeamKnowledge const*>(&m_agents),
                                        static_cast<TeamKnowledge const*>(nullptr)}) {
        returned = result;
        calls.clear();
        FrameInputs in = waitingFrame();
        in.knowledge = &given;
        in.knowledge_for = &knowledge_for;
        in.round_knowledge_for = &round_knowledge_for;
        (void)step(in);
        EXPECT_EQ(calls, (std::vector<std::string>{"agents", "rounds"}));
        EXPECT_EQ(received, result);
    }
}

TEST_F(StepShellRoundKnowledgeTest, WithoutAKnowledgeStepItGetsTheGivenKnowledge) {
    TeamKnowledge const* received = nullptr;
    RoundKnowledgeFor const round_knowledge_for = [&](TeamKnowledge const* agents) {
        received = agents;
        return static_cast<RoundKnowledge const*>(&m_seeing);
    };
    FrameInputs in = waitingFrame();
    in.knowledge = &m_agents;
    in.round_knowledge_for = &round_knowledge_for;
    (void)step(in);
    EXPECT_EQ(received, &m_agents);
}

TEST_F(StepShellRoundKnowledgeTest, TheFrameDrawsByTheReturnedRoundKnowledge) {
    struct Case {
        RoundKnowledge const* given;
        RoundKnowledge const* returned;
        std::size_t drawn;
    };
    for (Case const& c :
         {Case{&m_blind, &m_seeing, 1}, Case{&m_seeing, &m_blind, 0}, Case{&m_blind, nullptr, 1}}) {
        RoundKnowledgeFor const round_knowledge_for = [&c](TeamKnowledge const*) {
            return c.returned;
        };
        FrameInputs in = waitingFrame();
        in.knowledge = &m_agents;
        in.round_knowledge = c.given;
        in.round_knowledge_for = &round_knowledge_for;
        ShellOutputs const out = step(in);
        ASSERT_TRUE(m_state.assembly.spectator_hud_active);
        EXPECT_EQ(out.frame.scene.explosions.size(), c.drawn);
        EXPECT_EQ(in.round_knowledge, c.given) << "the caller's inputs keep theirs";
    }
}

TEST_F(StepShellRoundKnowledgeTest, AnUnsetStepKeepsTheGivenRoundKnowledge) {
    for (RoundKnowledge const* given : {&m_blind, &m_seeing}) {
        FrameInputs in = waitingFrame();
        in.knowledge = &m_agents;
        in.round_knowledge = given;
        EXPECT_EQ(step(in).frame.scene.explosions.size(), given == &m_seeing ? 1U : 0U);
    }
}

// --- the launch view on join ---

// A joined client launched in first person on a 3D backend: bodiless for a second, then with a
// body, in a session that is unclamped and allows the slice view.
TEST_F(StepShellTest, AJoinedClientEntersTheFirstPersonLaunchViewWithoutAConstraint) {
    m_session.net_mode = ShellNetMode::k_joined_client;
    m_config.view_mode = "first";
    m_state = makeShellState(m_session, m_config);

    auto joined = [&](bool has_body) {
        auto v = view(has_body);
        v->session.unclamped = true;
        v->session.slice_view_allowed = true;
        FrameInputs in = inputs(v);
        in.backend_3d = true;
        in.supports_mouselook = true;
        return step(in);
    };

    ShellOutputs const first = joined(false);
    EXPECT_EQ(m_state.cameras.view_mode, ViewMode::k_first);
    EXPECT_FALSE(first.requests.constraint.has_value());
    for (std::int64_t t = k_frame_ns; t < 1'000'000'000; t += k_frame_ns) {
        EXPECT_FALSE(joined(false).requests.constraint.has_value());
    }
    for (int i = 0; i < 10; ++i) {
        EXPECT_FALSE(joined(true).requests.constraint.has_value());
    }
    EXPECT_EQ(m_state.cameras.view_mode, ViewMode::k_first);
    EXPECT_FALSE(m_state.cameras.launch_view_pending);
}

// --- a left press over the HUD in the after-death view -------------------------------------------

// A player killed by k_killer whose re-spawned body is held. The player layout has a player list on
// the left, the spectator layout one on the right, so a point tells which layout was hit.
class AfterDeathHudPressTest : public StepShellTest {
   protected:
    static constexpr std::uint64_t k_killer = 9;
    static constexpr KeyCode k_freelook_key = k_key_f9;

    AfterDeathHudPressTest() {
        m_session.killcam_possible = true;
        m_bindings.screenshot = ResolvedKey{};
        m_bindings.spec_freelook.keys[0] = k_freelook_key;
        m_state = makeShellState(m_session, m_config);
        m_state.reload.hud_layout.elements = {list("left")};
        m_state.reload.spectator_hud_layout.elements = {list("right")};
    }

    static render::HudElement list(std::string const& side) {
        auto const parsed =
            render::parseHudElement("type=player_list anchor=" + side + " pivot=" + side +
                                        " offset=0,0 size=380,300 team=0",
                                    0);
        EXPECT_TRUE(std::holds_alternative<render::HudElement>(parsed));
        return std::get<render::HudElement>(parsed);
    }

    // A left press on the first row of `element`.
    static MouseButtonEvent pressOn(render::HudElement const& element) {
        render::HudRect const rect = render::resolveHudRect(element, 1280, 720, 0.0F, 0.0F);
        auto const laid = render::playerListRows(rect, element.font_px, 1);
        EXPECT_EQ(laid.size(), 1U);
        render::HudRect const row = laid.at(0).row;
        return MouseButtonEvent{
            k_button_left, true,        row.x + (row.w / 2.0F), row.y + (row.h / 2.0F), 1,
            std::nullopt,  std::nullopt};
    }

    ShellOutputs look(std::shared_ptr<SessionView const> v, std::vector<ShellEvent> events = {}) {
        FrameInputs in = inputs(std::move(v), std::move(events));
        in.backend_3d = true;
        in.supports_mouselook = true;
        return step(in);
    }

    // The local body held for release, with the killer alive.
    static std::shared_ptr<SessionView> heldView() {
        auto v = view(true);
        v->local.state.spawn.hold_until_release = true;
        v->local.state.live.vitals.spawn_hold_remaining_ns = 1'000'000 * ns;
        v->local.spawn_release_ready = true;
        PlayerState killer;
        killer.spawn.agent_id = k_killer;
        killer.spawn.team_id = 2;
        killer.live.vitals.armor = 500;
        v->others =
            std::make_shared<std::vector<PlayerState> const>(std::vector<PlayerState>{killer});
        return v;
    }

    static std::shared_ptr<SessionView> killcamView() {
        auto v = heldView();
        v->local_death.count = 1;
        v->local_death.cause = app::DeathCause::k_killed;
        v->killcam.active = true;
        v->killcam.viewer_id = k_killer;
        v->killcam.death_time_ns = 1'000'000'000;
        v->replay_playback.active = true;
        v->replay_playback.live = true;
        return v;
    }

    // Spawns, dies and watches the kill-cam past its skip delay.
    void enterKillCam() {
        pickAndSpawn();
        for (int i = 0; i < 3; ++i) (void)look(view(true));
        ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
        for (int i = 0; i < 3; ++i) (void)look(killcamView());
        m_now_ns += app::k_killcam_skip_cap_ns.numerical_value_in(ns);
        for (int i = 0; i < 2; ++i) (void)look(killcamView());
        ASSERT_TRUE(m_state.death.killcam_skip_allowed);
        ASSERT_TRUE(m_state.assembly.spectator_hud_active);
        ASSERT_EQ(m_state.assembly.spectator_rows.size(), 1U);
    }

    template <class T>
    static bool hasCommand(ShellOutputs const& out) {
        return std::ranges::any_of(out.routes, [](EventRoute const& route) {
            return std::ranges::any_of(
                route.commands, [](ShellCommand const& c) { return std::holds_alternative<T>(c); });
        });
    }

    void expectKept(ShellOutputs const& out) {
        EXPECT_TRUE(hasCommand<KillCamInteract>(out));
        EXPECT_FALSE(hasCommand<KillCamSkipAndRelease>(out));
        EXPECT_FALSE(out.requests.spawn_release.has_value());
        ASSERT_TRUE(out.requests.killcam.has_value());
        EXPECT_EQ(out.requests.killcam->kind, KillCamRequestKind::k_interact);
        (void)look(killcamView());
        EXPECT_TRUE(m_state.assembly.spectator_hud_active) << "the kill-cam is still up";
    }

    // The normal press of a held body: leave the view and release.
    void expectLeft(ShellOutputs const& out) {
        EXPECT_FALSE(hasCommand<KillCamInteract>(out));
        EXPECT_TRUE(hasCommand<KillCamSkipAndRelease>(out));
        EXPECT_TRUE(out.requests.spawn_release.has_value());
    }
};

TEST_F(AfterDeathHudPressTest, InAFollowTheDrawnPlayerLayoutsControlKeepsTheKillCam) {
    ASSERT_NO_FATAL_FAILURE(enterKillCam());
    ASSERT_TRUE(m_state.assembly.follow_hud_active);
    expectKept(look(killcamView(), {pressOn(list("left"))}));
}

TEST_F(AfterDeathHudPressTest, InAFollowTheUndrawnSpectatorLayoutsControlIsANormalPress) {
    ASSERT_NO_FATAL_FAILURE(enterKillCam());
    ASSERT_TRUE(m_state.assembly.follow_hud_active);
    expectLeft(look(killcamView(), {pressOn(list("right"))}));
}

TEST_F(AfterDeathHudPressTest, InFreelookTheDrawnSpectatorLayoutsControlKeepsTheKillCam) {
    ASSERT_NO_FATAL_FAILURE(enterKillCam());
    for (auto const& events : {std::vector<ShellEvent>{keyDown(k_freelook_key)}, {}}) {
        (void)look(killcamView(), events);
    }
    ASSERT_FALSE(m_state.assembly.follow_hud_active);
    expectKept(look(killcamView(), {pressOn(list("right"))}));
}

TEST_F(AfterDeathHudPressTest, InFreelookTheUndrawnPlayerLayoutsControlIsANormalPress) {
    ASSERT_NO_FATAL_FAILURE(enterKillCam());
    for (auto const& events : {std::vector<ShellEvent>{keyDown(k_freelook_key)}, {}}) {
        (void)look(killcamView(), events);
    }
    ASSERT_FALSE(m_state.assembly.follow_hud_active);
    expectLeft(look(killcamView(), {pressOn(list("left"))}));
}

// The press InAFollowTheDrawnPlayerLayoutsControlKeepsTheKillCam makes, after a frame whose
// spectator HUD was off.
TEST_F(AfterDeathHudPressTest, WithoutTheSpectatorHudADrawnControlIsANormalPress) {
    ASSERT_NO_FATAL_FAILURE(enterKillCam());
    ASSERT_TRUE(m_state.assembly.follow_hud_active);
    m_state.assembly.spectator_hud_active = false;
    expectLeft(look(killcamView(), {pressOn(list("left"))}));
}

}  // namespace
}  // namespace unbound::shell
