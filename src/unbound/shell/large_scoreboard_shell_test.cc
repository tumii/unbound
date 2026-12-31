/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"
#include "src/unbound/overview/overview_structure_levels.hpp"
#include "src/unbound/render/renderer_api.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/shell/shell.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_level.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/spectator_list.hpp"

namespace unbound::shell {
namespace {

constexpr std::int64_t k_frame_ns = 16'000'000;
constexpr KeyCode k_loadout_key = k_key_n;
constexpr KeyCode k_chat_key = k_key_y;
Vec3d const k_pick{-4000.0, 500.0, 0.0};

// A living body in first person on the 3D backend, driven only through stepShell; the mouse moves
// in every frame.
class LargeScoreboardShellTest : public ::testing::Test {
   protected:
    void SetUp() override {
        SpawnZone zone;
        zone.footprint.center_x_mm = k_pick.x;
        zone.footprint.radius_mm = 2000.0;
        zone.team_id = 1;
        m_map.spawn_zones = {zone};
        m_session.net_mode = ShellNetMode::k_local;
        m_session.config_dir = ::testing::TempDir();
        m_bindings.open_menu.keys[0] = k_key_escape;
        m_bindings.loadout_screen.keys[0] = k_loadout_key;
        m_bindings.chat.keys[0] = k_chat_key;
        m_bindings.view_first.keys[0] = k_key_f1;
        m_held_keys.assign(512, false);
        m_state = makeShellState(m_session, m_config);

        (void)frame({down(k_key_1)});
        (void)frame({down(k_key_1)});
        MouseButtonEvent press{k_button_left, true, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        MouseButtonEvent release{k_button_left, false, 600.0F, 300.0F, 1, k_pick, std::nullopt};
        ASSERT_TRUE(frame({press, release}).requests.respawn.has_value());

        m_view = playing();
        (void)frame();
        (void)frame({down(k_key_f1)});
        ASSERT_EQ(m_state.screen.app_mode, AppMode::k_playing);
        ASSERT_EQ(m_state.cameras.view_mode, ViewMode::k_first);
        ASSERT_TRUE(frame().window.relative_mouse);
    }

    static std::shared_ptr<SessionView> bodiless() {
        auto v = std::make_shared<SessionView>();
        v->team_count = 2;
        return v;
    }

    // The local player's body, one scored player and two watchers.
    static std::shared_ptr<SessionView> playing() {
        auto v = bodiless();
        v->local.has_body = true;
        v->local.state.live.vitals.armor = 500;
        v->local.server_team = 1;
        PlayerScore row;
        row.team_id = 1;
        v->stats = std::make_shared<std::vector<PlayerScore> const>(std::vector<PlayerScore>{row});
        SpectatorList watchers;
        watchers.total = 2;
        watchers.names = {"Ann", "Bob"};
        v->spectators = std::make_shared<SpectatorList const>(watchers);
        return v;
    }

    static std::shared_ptr<MatchSummaryTag const> summary() {
        auto tag = std::make_shared<MatchSummaryTag>();
        tag->summary.kind = MatchSummaryKind::k_match;
        tag->summary.tick = tickFromNanos(1'000'000'000);
        return tag;
    }

    static KeyEvent down(KeyCode key, KeyMods mods = 0) { return KeyEvent{key, true, false, mods}; }

    void hold(InputAction action) { m_levels[static_cast<std::size_t>(action)] = true; }

    static bool level(ShellOutputs const& out, InputAction action) {
        return out.controls.levels[static_cast<std::size_t>(action)];
    }

    ShellOutputs frame(std::vector<ShellEvent> events = {}) {
        m_now_ns += k_frame_ns;
        FrameInputs in;
        in.now_ns = m_now_ns;
        in.epoch_now_ns = m_now_ns;
        in.events = std::move(events);
        in.levels = m_levels;
        in.held_keys = m_held_keys;
        in.mouse_dx = 8.0F;
        in.mouse_dy = -3.0F;
        in.display_width = 1280.0F;
        in.display_height = 720.0F;
        in.window_width = 1280;
        in.window_height = 720;
        in.backend_3d = true;
        in.supports_mouselook = true;
        in.window_relative_mouse = m_relative_mouse.value_or(false);
        in.applied_relative_mouse = m_relative_mouse;
        in.view = m_view;
        in.config = &m_config;
        in.bindings = &m_bindings;
        in.input_bindings = &m_input_bindings;
        in.session = &m_session;
        in.map = ShellMap{&m_map, &m_overview_levels, &m_structures, &m_flag_stands, 0.0};
        ShellOutputs out = stepShell(m_state, in);
        m_relative_mouse = out.window.relative_mouse;
        return out;
    }

    // Presses Tab (held from now on) with `mods`.
    ShellOutputs pressTab(KeyMods mods = 0) {
        m_held_keys[k_key_tab] = true;
        return frame({down(k_key_tab, mods)});
    }

    ShellOutputs releaseTab() {
        m_held_keys[k_key_tab] = false;
        return frame({KeyEvent{k_key_tab, false, false, 0}});
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    GameMap m_map = flatFloor();
    OverviewLevels m_overview_levels{.terrains = {OverviewTerrain{}}};
    OverviewStructureLevels m_structures;
    std::vector<MapObjective> m_flag_stands;
    ShellState m_state;
    std::shared_ptr<SessionView const> m_view = bodiless();
    std::int64_t m_now_ns = 0;
    std::optional<bool> m_relative_mouse;
    ActionLevels m_levels{};
    std::vector<bool> m_held_keys;  ///< the keys held at the pump, by KeyCode
};

// Open with fire and forward held, read a while, let Tab go, close with Escape; then a summary
// arrives over the reopened board.
TEST_F(LargeScoreboardShellTest, OpensInPlayHoldsTheViewAndGivesWayToEscapeAndASummary) {
    double const yaw = m_state.cameras.look_heading_yaw;
    double const pitch = m_state.cameras.look_view_pitch;
    hold(InputAction::k_fire);
    hold(InputAction::k_throw);
    hold(InputAction::k_melee_attack);
    hold(InputAction::k_move_forward);
    hold(InputAction::k_jet);

    ShellOutputs out = pressTab(k_mod_shift);
    for (int i = 0; i < 6; ++i) {
        EXPECT_TRUE(out.labels.large_scoreboard) << i;
        EXPECT_FALSE(out.window.relative_mouse) << i;
        EXPECT_FALSE(out.frame.overlays.show_scoreboard) << i;
        EXPECT_EQ(out.frame.overlays.scoreboard.size(), 1U) << i;
        EXPECT_EQ(out.frame.overlays.spectators, *m_view->spectators) << i;
        EXPECT_FALSE(level(out, InputAction::k_fire)) << i;
        EXPECT_FALSE(level(out, InputAction::k_throw)) << i;
        EXPECT_FALSE(level(out, InputAction::k_melee_attack)) << i;
        EXPECT_FALSE(out.controls.input.controls.fire_held) << i;
        EXPECT_TRUE(level(out, InputAction::k_move_forward)) << i;
        EXPECT_TRUE(level(out, InputAction::k_jet)) << i;
        EXPECT_DOUBLE_EQ(m_state.cameras.look_heading_yaw, yaw) << i;
        EXPECT_DOUBLE_EQ(m_state.cameras.look_view_pitch, pitch) << i;
        out = i == 2 ? releaseTab() : frame();
    }

    ShellOutputs const closed = frame({down(k_key_escape)});
    EXPECT_FALSE(closed.labels.large_scoreboard);
    EXPECT_TRUE(closed.window.relative_mouse);
    EXPECT_TRUE(closed.panels.empty()) << "Escape on the board opens no settings";
    EXPECT_TRUE(level(closed, InputAction::k_fire));
    (void)frame();
    EXPECT_NE(m_state.cameras.look_heading_yaw, yaw);
    EXPECT_NE(m_state.cameras.look_view_pitch, pitch);

    ASSERT_TRUE(pressTab(k_mod_shift).labels.large_scoreboard);
    auto ended = playing();
    ended->match_summary = summary();
    m_view = ended;
    ShellOutputs const arrived = frame();
    EXPECT_FALSE(arrived.labels.large_scoreboard);
    EXPECT_TRUE(arrived.window.relative_mouse);
    EXPECT_EQ(arrived.labels.match_summary, ended->match_summary)
        << "drawn at once, the Tab that opened the board still held";
}

TEST_F(LargeScoreboardShellTest, TabAndShiftTabCloseTheBoardAndTheMouseIsCapturedAgain) {
    for (KeyMods const mods : {KeyMods{0}, k_mod_shift}) {
        ASSERT_TRUE(pressTab(k_mod_shift).labels.large_scoreboard);
        (void)releaseTab();
        ShellOutputs const closed = pressTab(mods);
        EXPECT_FALSE(closed.labels.large_scoreboard) << mods;
        EXPECT_TRUE(closed.window.relative_mouse) << mods;
        (void)releaseTab();
    }
}

TEST_F(LargeScoreboardShellTest, TheNextEscapeAfterTheClosingOneOpensTheSettings) {
    ASSERT_TRUE(pressTab(k_mod_shift).labels.large_scoreboard);
    EXPECT_TRUE(frame({down(k_key_escape)}).panels.empty());
    ShellOutputs const next = frame({down(k_key_escape)});
    ASSERT_EQ(next.panels.size(), 1U);
    EXPECT_TRUE(std::holds_alternative<OpenSettingsPanel>(next.panels[0]));
}

TEST_F(LargeScoreboardShellTest, TheTabThatOpenedOrClosedTheBoardShowsNoTabBoard) {
    // Closed by Escape with the opening Tab still held.
    (void)pressTab(k_mod_shift);
    EXPECT_FALSE(frame({down(k_key_escape)}).frame.overlays.show_scoreboard);
    EXPECT_FALSE(frame().frame.overlays.show_scoreboard);
    (void)releaseTab();

    // Closed by a second Tab, which stays held.
    (void)pressTab(k_mod_shift);
    (void)releaseTab();
    ShellOutputs const closed = pressTab();
    EXPECT_FALSE(closed.labels.large_scoreboard);
    EXPECT_FALSE(closed.frame.overlays.show_scoreboard);
    EXPECT_FALSE(frame().frame.overlays.show_scoreboard);

    // Let go and pressed again: the Tab board is back.
    (void)releaseTab();
    EXPECT_TRUE(pressTab().frame.overlays.show_scoreboard);
}

TEST_F(LargeScoreboardShellTest, APassiveSummaryHidesUnderTheBoardAndIsBackWhenItCloses) {
    auto ended = playing();
    ended->match_summary = summary();
    m_view = ended;
    ASSERT_NE(frame().labels.match_summary, nullptr);

    ShellOutputs const open = pressTab(k_mod_shift);
    EXPECT_TRUE(open.labels.large_scoreboard) << "only an arriving summary closes the board";
    EXPECT_EQ(open.labels.match_summary, nullptr);
    ShellOutputs const released = releaseTab();
    EXPECT_TRUE(released.labels.large_scoreboard);
    EXPECT_EQ(released.labels.match_summary, nullptr);

    ShellOutputs const closed = pressTab();
    EXPECT_FALSE(closed.labels.large_scoreboard);
    EXPECT_EQ(closed.labels.match_summary, ended->match_summary) << "the closing Tab is spent";
}

TEST_F(LargeScoreboardShellTest, OpeningTheLoadoutScreenClosesTheBoard) {
    ASSERT_TRUE(pressTab(k_mod_shift).labels.large_scoreboard);
    ShellOutputs const loadout = frame({down(k_loadout_key)});
    ASSERT_EQ(loadout.panels.size(), 1U);
    EXPECT_TRUE(std::holds_alternative<OpenLoadoutPanel>(loadout.panels[0]));
    EXPECT_FALSE(loadout.labels.large_scoreboard);
    EXPECT_FALSE(loadout.window.relative_mouse) << "the loadout screen has the mouse";
}

TEST_F(LargeScoreboardShellTest, TheChatFieldOpensOverTheBoardAndItsEscapeLeavesTheBoardOpen) {
    ASSERT_TRUE(pressTab(k_mod_shift).labels.large_scoreboard);
    EXPECT_TRUE(frame({down(k_chat_key)}).labels.large_scoreboard);
    ASSERT_TRUE(m_state.routing.chat_input_open);
    EXPECT_TRUE(frame({down(k_key_escape)}).labels.large_scoreboard);
    EXPECT_FALSE(m_state.routing.chat_input_open);
    EXPECT_FALSE(frame({down(k_key_escape)}).labels.large_scoreboard);
}

}  // namespace
}  // namespace unbound::shell
