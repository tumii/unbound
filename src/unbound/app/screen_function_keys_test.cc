/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cstddef>
#include <variant>
#include <vector>

#include "src/unbound/app/binding_resolve.hpp"
#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/render/view_state.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/shell/routing.hpp"
#include "src/unbound/ui/spawn_screen_exit.hpp"

// With the default bindings resolved as the app resolves them, F1 acts as the map key and F2 as
// the loadout-screen key, in play, on the spawn screen and under the tutorial's gates.
namespace unbound::app {
namespace {

using shell::KeyCode;
using shell::KeyEvent;

// Letter scancodes (SDL numbering, A = 4).
constexpr KeyCode k_l = 15;
constexpr KeyCode k_m = 16;
constexpr KeyCode k_f1 = shell::k_key_f1;
// F1 .. F11 are consecutive scancodes (shell/keys.hpp).
constexpr KeyCode k_f2 = shell::k_key_f1 + 1;

template <class T>
std::size_t countOf(std::vector<shell::ShellCommand> const& commands) {
    std::size_t n = 0;
    for (shell::ShellCommand const& command : commands) {
        n += std::holds_alternative<T>(command) ? 1 : 0;
    }
    return n;
}

class ScreenFunctionKeysTest : public ::testing::Test {
   protected:
    ScreenFunctionKeysTest() : m_bindings(resolveShellBindings(m_config)) {
        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_context.killcam_bindings = &m_killcam_keys;
        m_context.play_release_bindings = &m_release_keys;
    }

    std::vector<shell::ShellCommand> route(KeyCode code, bool repeat = false) {
        shell::ShellEvent const event = KeyEvent{.key = code, .down = true, .repeat = repeat};
        m_in.events = {event};
        std::vector<shell::EventRoute> routes = shell::routeEvents(m_state, m_in, m_context);
        EXPECT_EQ(routes.size(), 1u);
        return routes.empty() ? std::vector<shell::ShellCommand>{} : routes.front().commands;
    }

    GameConfig m_config;
    shell::ShellBindings m_bindings;
    InputBindings m_input_bindings;
    shell::ShellSession m_session;
    KillCamBindings m_killcam_keys;
    KillCamBindings m_release_keys;
    shell::FrameInputs m_in;
    shell::RouteContext m_context;
    shell::RoutingState m_state;
};

TEST_F(ScreenFunctionKeysTest, F1InPlayGivesMapKeyLikeM) {
    m_context.app_mode = AppMode::k_playing;
    EXPECT_EQ(countOf<shell::MapKey>(route(k_m)), 1u);
    EXPECT_EQ(countOf<shell::MapKey>(route(k_f1)), 1u);
    EXPECT_EQ(countOf<shell::MapKey>(route(k_f1, true)), 0u) << "repeats stay ignored";
}

TEST_F(ScreenFunctionKeysTest, F1OnSpawnScreenGivesTheMapExitLikeM) {
    m_context.funnel_input_live = true;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    for (KeyCode const code : {k_m, k_f1}) {
        std::vector<shell::ShellCommand> const commands = route(code);
        ASSERT_EQ(countOf<shell::SpawnScreenExit>(commands), 1u) << code;
        for (shell::ShellCommand const& command : commands) {
            if (auto const* exit = std::get_if<shell::SpawnScreenExit>(&command)) {
                EXPECT_EQ(exit->key, ui::SpawnScreenExitKey::k_map) << code;
            }
        }
        EXPECT_EQ(countOf<shell::MapKey>(commands), 0u) << code;
    }
}

TEST_F(ScreenFunctionKeysTest, F2TogglesTheLoadoutScreenLikeL) {
    m_context.app_mode = AppMode::k_playing;
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_l)), 1u);
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_f2)), 1u);
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_f2, true)), 0u) << "repeats stay ignored";
}

TEST_F(ScreenFunctionKeysTest, TutorialMapGateGovernsF1AsItGovernsM) {
    m_session.tutorial_active = true;
    m_context.funnel_input_live = true;
    m_context.app_mode = AppMode::k_playing;
    m_context.tutorial_map_screen = false;
    EXPECT_EQ(countOf<shell::MapKey>(route(k_m)), 0u);
    EXPECT_EQ(countOf<shell::MapKey>(route(k_f1)), 0u);
    m_context.tutorial_map_screen = true;
    EXPECT_EQ(countOf<shell::MapKey>(route(k_m)), 1u);
    EXPECT_EQ(countOf<shell::MapKey>(route(k_f1)), 1u);
}

TEST_F(ScreenFunctionKeysTest, TutorialLoadoutGateGovernsF2AsItGovernsL) {
    m_session.tutorial_active = true;
    m_context.app_mode = AppMode::k_playing;
    m_context.tutorial_loadout_screen = false;
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_l)), 0u);
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_f2)), 0u);
    m_context.tutorial_loadout_screen = true;
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_l)), 1u);
    EXPECT_EQ(countOf<shell::ToggleLoadoutScreen>(route(k_f2)), 1u);
}

}  // namespace
}  // namespace unbound::app
