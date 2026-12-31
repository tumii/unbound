/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/shell/routing.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstddef>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "src/unbound/config/game_config.hpp"
#include "src/unbound/input/bindings.hpp"
#include "src/unbound/shell/frame_inputs.hpp"
#include "src/unbound/shell/keys.hpp"
#include "src/unbound/shell/killcam.hpp"
#include "src/unbound/ui/funnel_keys.hpp"
#include "src/unbound/ui/voice_grid.hpp"
#include "src/unbound/ui/voice_menu.hpp"
#include "unbound/game/player_role.hpp"
#include "unbound/game/poll_state.hpp"
#include "unbound/game/voice_line.hpp"

namespace unbound::shell {
namespace {

// Letter scancodes (SDL numbering, A = 4).
constexpr KeyCode k_a = 4;
constexpr KeyCode k_k = 14;
constexpr KeyCode k_m = 16;
constexpr KeyCode k_n = 17;
constexpr KeyCode k_p = 19;
constexpr KeyCode k_r = 21;
constexpr KeyCode k_t = 23;
constexpr KeyCode k_x = 27;
constexpr KeyCode k_y = 28;
constexpr KeyCode k_z = 29;
constexpr KeyCode k_b = 5;

ResolvedKey key(KeyCode code) {
    ResolvedKey resolved;
    resolved.keys[0] = code;
    return resolved;
}

class RoutingTest : public ::testing::Test {
   protected:
    RoutingTest() {
        m_bindings.open_menu = key(k_key_escape);
        m_bindings.loadout_screen = key(k_n);
        m_bindings.chat = key(k_t);
        m_bindings.chat_team = key(k_y);
        m_bindings.respawn = key(k_k);
        m_bindings.map = key(k_m);
        m_bindings.toggle_view = key(k_z);
        m_bindings.view_first = key(k_key_1);
        m_bindings.toggle_slice_view = key(k_x);
        m_bindings.replay_record = key(k_r);
        m_bindings.time_pause = key(k_p);
        m_bindings.spec_next = key(k_b);

        m_killcam_keys.screens = {static_cast<int>(k_key_escape), static_cast<int>(k_n),
                                  static_cast<int>(k_t), static_cast<int>(k_y)};
        m_killcam_keys.respawn = {static_cast<int>(k_k)};
        m_killcam_keys.map = {static_cast<int>(k_m)};
        m_killcam_keys.camera = {static_cast<int>(k_z), static_cast<int>(k_b)};
        m_killcam_keys.window_mode = {static_cast<int>(k_key_f11)};
        m_killcam_keys.window_mode_with_alt = {static_cast<int>(k_key_return)};

        m_in.config = &m_config;
        m_in.bindings = &m_bindings;
        m_in.input_bindings = &m_input_bindings;
        m_in.session = &m_session;
        m_context.killcam_bindings = &m_killcam_keys;
        m_context.play_release_bindings = &m_release_keys;
    }

    RouteStep step(ShellEvent const& event, RouteStage from = RouteStage::k_start) {
        m_in.events = {event};
        return routeEventStep(m_state, event, m_in, m_context, from);
    }

    EventRoute route(ShellEvent const& event) {
        m_in.events = {event};
        std::vector<EventRoute> routes = routeEvents(m_state, m_in, m_context);
        EXPECT_EQ(routes.size(), 1u);
        return routes.empty() ? EventRoute{} : routes.front();
    }

    std::vector<EventRoute> routeAll(std::vector<ShellEvent> events) {
        m_in.events = std::move(events);
        return routeEvents(m_state, m_in, m_context);
    }

    static KeyEvent down(KeyCode code, bool repeat = false, KeyMods mods = 0) {
        return KeyEvent{.key = code, .down = true, .repeat = repeat, .mods = mods};
    }

    static MouseButtonEvent press(MouseButton button, float x = 10.0F, float y = 20.0F) {
        MouseButtonEvent event;
        event.button = button;
        event.x = x;
        event.y = y;
        return event;
    }

    static MouseButtonEvent release(MouseButton button) {
        MouseButtonEvent event = press(button);
        event.down = false;
        return event;
    }

    GameConfig m_config;
    ShellBindings m_bindings;
    InputBindings m_input_bindings;
    ShellSession m_session;
    app::KillCamBindings m_killcam_keys;
    app::KillCamBindings m_release_keys;
    FrameInputs m_in;
    RouteContext m_context;
    RoutingState m_state;
};

template <class T>
std::size_t countOf(std::vector<ShellCommand> const& commands) {
    std::size_t n = 0;
    for (ShellCommand const& command : commands) n += std::holds_alternative<T>(command) ? 1 : 0;
    return n;
}

template <class T>
std::optional<std::size_t> indexOf(std::vector<ShellCommand> const& commands) {
    for (std::size_t i = 0; i < commands.size(); ++i) {
        if (std::holds_alternative<T>(commands[i])) return i;
    }
    return std::nullopt;
}

// --- precedence classes -------------------------------------------------------------------------

TEST_F(RoutingTest, QuitEventGoesToQuit) {
    EventRoute r = route(QuitEvent{});
    EXPECT_EQ(r.consumer, RouteConsumer::k_quit);
    EXPECT_TRUE(r.commands.empty());
}

TEST_F(RoutingTest, OpenChatFieldTakesKeysWithoutCommand) {
    m_state.chat_input_open = true;
    for (ShellEvent const& event :
         {ShellEvent{down(k_m)}, ShellEvent{down(k_k)}, ShellEvent{TextInputEvent{}},
          ShellEvent{press(k_button_left)}}) {
        EventRoute r = route(event);
        EXPECT_EQ(r.consumer, RouteConsumer::k_chat_field);
        EXPECT_TRUE(r.commands.empty());
    }
    EXPECT_TRUE(m_state.chat_input_open);
}

TEST_F(RoutingTest, EscapeClosesOpenChatFieldAndOpensNoMenu) {
    m_state.chat_input_open = true;
    EventRoute r = route(down(k_key_escape));
    EXPECT_EQ(r.consumer, RouteConsumer::k_chat_field);
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<CloseChat>(r.commands[0]));
    EXPECT_FALSE(m_state.chat_input_open);
}

TEST_F(RoutingTest, TutorialDialogTakesKeysAndButtons) {
    m_context.panels.tutorial_dialog_open = true;
    for (ShellEvent const& event : {ShellEvent{down(k_m)}, ShellEvent{press(k_button_left)}}) {
        EventRoute r = route(event);
        EXPECT_EQ(r.consumer, RouteConsumer::k_dialog);
        EXPECT_TRUE(r.commands.empty());
    }
}

TEST_F(RoutingTest, EscapeStillReachesMenuWithTutorialDialogOpen) {
    m_context.panels.tutorial_dialog_open = true;
    EventRoute r = route(down(k_key_escape));
    EXPECT_EQ(r.consumer, RouteConsumer::k_shell);
    EXPECT_EQ(countOf<OpenSettings>(r.commands), 1u);
}

TEST_F(RoutingTest, ChatKeyOpensFieldForItsScope) {
    EventRoute r = route(down(k_t));
    EXPECT_EQ(r.consumer, RouteConsumer::k_shell);
    ASSERT_EQ(r.commands.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<OpenChat>(r.commands[0]));
    EXPECT_EQ(std::get<OpenChat>(r.commands[0]).scope, ChatScope::k_all);
    EXPECT_TRUE(m_state.chat_input_open);
    EXPECT_EQ(m_state.chat_scope, ChatScope::k_all);

    m_state = RoutingState{};
    r = route(down(k_y));
    ASSERT_EQ(r.commands.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<OpenChat>(r.commands[0]));
    EXPECT_EQ(std::get<OpenChat>(r.commands[0]).scope, ChatScope::k_team);
    EXPECT_EQ(m_state.chat_scope, ChatScope::k_team);
}

TEST_F(RoutingTest, TextAfterChatKeyIsKeptFromImGuiForRestOfFrame) {
    std::vector<EventRoute> routes =
        routeAll({down(k_t), TextInputEvent{}, OtherEvent{}, TextInputEvent{}});
    ASSERT_EQ(routes.size(), 4u);
    EXPECT_TRUE(routes[0].forward_to_imgui);
    EXPECT_FALSE(routes[1].forward_to_imgui);
    EXPECT_EQ(routes[1].consumer, RouteConsumer::k_none);
    EXPECT_TRUE(routes[1].commands.empty());
    EXPECT_FALSE(routes[3].forward_to_imgui);
    EXPECT_TRUE(m_state.chat_opened_this_frame);
}

TEST_F(RoutingTest, TextInNextFrameReachesChatField) {
    (void)routeAll({down(k_t)});
    std::vector<EventRoute> routes = routeAll({TextInputEvent{}});
    ASSERT_EQ(routes.size(), 1u);
    EXPECT_TRUE(routes[0].forward_to_imgui);
    EXPECT_EQ(routes[0].consumer, RouteConsumer::k_chat_field);
    EXPECT_FALSE(m_state.chat_opened_this_frame);
}

TEST_F(RoutingTest, BeginRouteFrameClearsChatOpenedThisFrame) {
    m_state.chat_opened_this_frame = true;
    beginRouteFrame(m_state);
    EXPECT_FALSE(m_state.chat_opened_this_frame);
}

TEST_F(RoutingTest, ChatKeyDoesNotOpenFieldWithSettingsOrLoadoutOrInReplay) {
    m_context.panels.settings_open = true;
    (void)route(down(k_t));
    EXPECT_FALSE(m_state.chat_input_open);

    m_context.panels = PanelFlags{};
    m_context.panels.loadout_screen_open = true;
    (void)route(down(k_t));
    EXPECT_FALSE(m_state.chat_input_open);

    m_context.panels = PanelFlags{};
    m_session.replay_mode = true;
    (void)route(down(k_t));
    EXPECT_FALSE(m_state.chat_input_open);
}

TEST_F(RoutingTest, BindingCaptureTakesKeysButtonsAndWheel) {
    m_context.panels.settings_open = true;
    m_context.panels.settings_capturing = true;
    for (ShellEvent const& event :
         {ShellEvent{down(k_key_escape)}, ShellEvent{press(k_button_left)},
          ShellEvent{MouseWheelEvent{.notches = 1.0F}}}) {
        EventRoute r = route(event);
        EXPECT_EQ(r.consumer, RouteConsumer::k_binding_capture);
        EXPECT_TRUE(r.commands.empty());
    }
}

// --- kill-cam -----------------------------------------------------------------------------------

TEST_F(RoutingTest, KillCamCameraKeyInteracts) {
    m_context.killcam_on = true;
    EventRoute r = route(down(k_z));
    EXPECT_EQ(countOf<KillCamInteract>(r.commands), 1u);
    EXPECT_EQ(countOf<KillCamSkip>(r.commands), 0u);
}

TEST_F(RoutingTest, KillCamSkipKeyIsSwallowedBeforeDelayAndSkipsAfter) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = false;
    EXPECT_TRUE(route(down(k_a)).commands.empty());

    m_context.killcam_skip_allowed = true;
    EventRoute r = route(down(k_a));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSkip>(r.commands[0]));
}

TEST_F(RoutingTest, KillCamMapKeyGivesMapKeyEvenBeforeDelay) {
    m_context.killcam_on = true;
    EventRoute r = route(down(k_m));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamMapKey>(r.commands[0]));
}

TEST_F(RoutingTest, KillCamRespawnKeySkipsThenRespawns) {
    m_context.killcam_on = true;
    EventRoute r = route(down(k_k));
    auto skip = indexOf<KillCamSkip>(r.commands);
    auto respawn = indexOf<RespawnKey>(r.commands);
    ASSERT_TRUE(skip.has_value());
    ASSERT_TRUE(respawn.has_value());
    EXPECT_LT(*skip, *respawn);
}

TEST_F(RoutingTest, KillCamRepeatOfRespawnOrMapKeyEndsWithoutCommand) {
    m_context.killcam_on = true;
    EXPECT_TRUE(route(down(k_k, true)).commands.empty());
    EXPECT_TRUE(route(down(k_m, true)).commands.empty());
}

TEST_F(RoutingTest, KillCamWithHeldBodyAnyKeySkipsAndReleases) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    EventRoute r = route(down(k_a));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSkipAndRelease>(r.commands[0]));
}

// --- stage resumption ---------------------------------------------------------------------------

TEST_F(RoutingTest, ChatKeyDuringKillCamSkipsThenResumesToOpenField) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    RouteStep first = step(down(k_t));
    EXPECT_EQ(first.consumer, RouteConsumer::k_shell);
    ASSERT_EQ(first.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSkip>(first.commands[0]));
    ASSERT_TRUE(first.resume.has_value());
    EXPECT_EQ(*first.resume, RouteStage::k_chat_open_after_skip);
    EXPECT_FALSE(m_state.chat_input_open);

    RouteStep second = step(down(k_t), *first.resume);
    ASSERT_EQ(second.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<OpenChat>(second.commands[0]));
    EXPECT_FALSE(second.resume.has_value());
    EXPECT_TRUE(m_state.chat_input_open);
    EXPECT_TRUE(m_state.chat_opened_this_frame);
}

TEST_F(RoutingTest, ChatKeyDuringKillCamBeforeDelayEndsWithoutCommand) {
    m_context.killcam_on = true;
    RouteStep first = step(down(k_t));
    EXPECT_TRUE(first.commands.empty());
    EXPECT_FALSE(first.resume.has_value());
    EXPECT_FALSE(m_state.chat_input_open);
}

TEST_F(RoutingTest, KillCamRespawnSkipResumesAtRepeatStage) {
    m_context.killcam_on = true;
    RouteStep first = step(down(k_k));
    ASSERT_EQ(first.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSkip>(first.commands[0]));
    ASSERT_TRUE(first.resume.has_value());
    EXPECT_EQ(*first.resume, RouteStage::k_killcam_repeat);
}

TEST_F(RoutingTest, StepFromLaterStageSkipsEarlierHandlers) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    RouteStep from_start = step(down(k_key_escape));
    EXPECT_EQ(countOf<SpawnScreenExit>(from_start.commands), 1u);
    EXPECT_FALSE(from_start.resume.has_value());

    RouteStep from_menu = step(down(k_key_escape), RouteStage::k_open_menu);
    EXPECT_EQ(countOf<SpawnScreenExit>(from_menu.commands), 0u);
    EXPECT_EQ(countOf<OpenSettings>(from_menu.commands), 1u);
}

TEST_F(RoutingTest, StepFromEndGivesNothing) {
    RouteStep s = step(down(k_key_escape), RouteStage::k_end);
    EXPECT_TRUE(s.commands.empty());
    EXPECT_FALSE(s.resume.has_value());
}

// --- Escape -------------------------------------------------------------------------------------

TEST_F(RoutingTest, EscapeOpensThenClosesSettingsAcrossEvents) {
    std::vector<EventRoute> routes = routeAll({down(k_key_escape), down(k_key_escape)});
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(countOf<OpenSettings>(routes[0].commands), 1u);
    EXPECT_EQ(countOf<CloseSettings>(routes[0].commands), 0u);
    EXPECT_EQ(countOf<CloseSettings>(routes[1].commands), 1u);
    EXPECT_EQ(countOf<OpenSettings>(routes[1].commands), 0u);
}

TEST_F(RoutingTest, EscapeOnLoadoutScreenClosesItNotTheMenu) {
    m_context.panels.loadout_screen_open = true;
    EventRoute r = route(down(k_key_escape));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<CloseLoadoutScreen>(r.commands[0]));
}

TEST_F(RoutingTest, EscapeOnLoadoutScreenIsLeftToImGuiPopupOrTextField) {
    m_context.panels.loadout_screen_open = true;
    m_in.imgui.popup_open = true;
    EXPECT_TRUE(route(down(k_key_escape)).commands.empty());
    m_in.imgui.popup_open = false;
    m_in.imgui.want_text_input = true;
    EXPECT_TRUE(route(down(k_key_escape)).commands.empty());
}

TEST_F(RoutingTest, EscapeOnSpawnScreenGivesSpawnScreenExit) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute r = route(down(k_key_escape));
    ASSERT_EQ(r.commands.size(), 1u);
    ASSERT_TRUE(std::holds_alternative<SpawnScreenExit>(r.commands[0]));
    EXPECT_EQ(std::get<SpawnScreenExit>(r.commands[0]).key, ui::SpawnScreenExitKey::k_escape);
}

TEST_F(RoutingTest, LoadoutKeyThenEscapeClosesScreenInOneFrame) {
    std::vector<EventRoute> routes = routeAll({down(k_n), down(k_key_escape)});
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(countOf<ToggleLoadoutScreen>(routes[0].commands), 1u);
    EXPECT_EQ(countOf<CloseLoadoutScreen>(routes[1].commands), 1u);
    EXPECT_EQ(countOf<OpenSettings>(routes[1].commands), 0u);
}

// --- large scoreboard ---------------------------------------------------------------------------

// The by_tab of the one ToggleLargeScoreboard among `commands`; nullopt without exactly one.
std::optional<bool> toggledByTab(std::vector<ShellCommand> const& commands) {
    if (countOf<ToggleLargeScoreboard>(commands) != 1) return std::nullopt;
    return std::get<ToggleLargeScoreboard>(commands[*indexOf<ToggleLargeScoreboard>(commands)])
        .by_tab;
}

TEST_F(RoutingTest, ShiftTabOpensTheLargeScoreboardAndEndsTheEvent) {
    m_bindings.toggle_view = key(k_key_tab);
    constexpr KeyMods k_left_shift = 0x0001;
    constexpr KeyMods k_right_shift = 0x0002;
    for (KeyMods const mods : {k_left_shift, k_right_shift, k_mod_shift,
                               static_cast<KeyMods>(k_left_shift | k_mod_ctrl)}) {
        EventRoute const r = route(down(k_key_tab, false, mods));
        ASSERT_EQ(r.commands.size(), 1u) << mods;
        EXPECT_EQ(toggledByTab(r.commands), std::optional{true}) << mods;
        EXPECT_FALSE(step(down(k_key_tab, false, mods)).resume.has_value()) << mods;
    }
}

TEST_F(RoutingTest, TabWithoutShiftOpensNoLargeScoreboardAndReachesTheLaterStages) {
    m_bindings.toggle_view = key(k_key_tab);
    EventRoute const r = route(down(k_key_tab));
    EXPECT_EQ(countOf<ToggleLargeScoreboard>(r.commands), 0u);
    EXPECT_EQ(countOf<ToggleView>(r.commands), 1u);
}

TEST_F(RoutingTest, ARepeatOrAnAltOrGuiKeyOpensNoLargeScoreboard) {
    EXPECT_TRUE(route(down(k_key_tab, true, k_mod_shift)).commands.empty());
    constexpr KeyMods k_blockers[] = {0x0100, 0x0200, 0x0400, 0x0800};  // each Alt, each GUI key
    for (KeyMods const mods : k_blockers) {
        KeyMods const with_shift = static_cast<KeyMods>(mods | k_mod_shift);
        EXPECT_TRUE(route(down(k_key_tab, false, with_shift)).commands.empty()) << mods;
    }
}

TEST_F(RoutingTest, EachForbiddenContextAloneOpensNoLargeScoreboard) {
    // From the stage itself, so an earlier handler (the dialog's) does not hide the condition.
    auto const toggles = [this] {
        RouteStep const s =
            step(down(k_key_tab, false, k_mod_shift), RouteStage::k_large_scoreboard);
        return countOf<ToggleLargeScoreboard>(s.commands);
    };
    ASSERT_EQ(toggles(), 1u);

    for (AppMode const mode : {AppMode::k_birds_eye_select_spawn, AppMode::k_connecting}) {
        m_context.app_mode = mode;
        EXPECT_EQ(toggles(), 0u) << static_cast<int>(mode);
    }
    m_context.app_mode = AppMode::k_playing;

    m_session.tutorial_active = true;
    EXPECT_EQ(toggles(), 0u) << "tutorial";
    m_session.tutorial_active = false;

    for (bool PanelFlags::* const panel :
         {&PanelFlags::settings_open, &PanelFlags::loadout_screen_open,
          &PanelFlags::match_summary_focused, &PanelFlags::tutorial_dialog_open}) {
        m_context.panels = PanelFlags{};
        m_context.panels.*panel = true;
        EXPECT_EQ(toggles(), 0u);
    }
    m_context.panels = PanelFlags{};

    m_context.highlight_active = true;
    EXPECT_EQ(toggles(), 0u) << "highlight";
    m_context.highlight_active = false;
    EXPECT_EQ(toggles(), 1u);
}

TEST_F(RoutingTest, WatchingAReplayAndAKillCamOpenTheLargeScoreboard) {
    ShellEvent const shift_tab = down(k_key_tab, false, k_mod_shift);
    m_context.spectating = true;
    EXPECT_EQ(toggledByTab(route(shift_tab).commands), std::optional{true});
    m_context.spectating = false;

    m_session.replay_mode = true;
    m_context.replay_playback_active = true;
    EXPECT_EQ(toggledByTab(route(shift_tab).commands), std::optional{true});
    m_session.replay_mode = false;
    m_context.replay_playback_active = false;

    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    EventRoute const r = route(shift_tab);
    ASSERT_EQ(r.commands.size(), 1u) << "the kill-cam is not skipped";
    EXPECT_EQ(toggledByTab(r.commands), std::optional{true});
}

TEST_F(RoutingTest, TabShiftTabAndEscapeCloseTheOpenLargeScoreboardAndNothingElse) {
    m_bindings.toggle_view = key(k_key_tab);
    m_context.panels.large_scoreboard_open = true;
    m_context.killcam_skip_allowed = true;
    for (bool const killcam : {false, true}) {
        m_context.killcam_on = killcam;
        for (KeyMods const mods : {KeyMods{0}, k_mod_shift, k_mod_gui}) {
            EventRoute const tab = route(down(k_key_tab, false, mods));
            ASSERT_EQ(tab.commands.size(), 1u) << killcam << mods;
            EXPECT_EQ(toggledByTab(tab.commands), std::optional{true}) << killcam << mods;
        }
        EventRoute const escape = route(down(k_key_escape));
        ASSERT_EQ(escape.commands.size(), 1u) << killcam;
        EXPECT_EQ(toggledByTab(escape.commands), std::optional{false}) << killcam;
    }
}

TEST_F(RoutingTest, RepeatsOfTheClosingKeysAreSwallowedByTheOpenLargeScoreboard) {
    m_context.panels.large_scoreboard_open = true;
    for (KeyCode const code : {k_key_tab, k_key_escape}) {
        RouteStep const s = step(down(code, true));
        EXPECT_TRUE(s.commands.empty()) << code;
        EXPECT_FALSE(s.resume.has_value()) << code;
    }
}

TEST_F(RoutingTest, AltTabPassesTheOpenLargeScoreboard) {
    m_bindings.toggle_view = key(k_key_tab);
    m_context.panels.large_scoreboard_open = true;
    EventRoute const r = route(down(k_key_tab, false, k_mod_alt));
    EXPECT_EQ(countOf<ToggleLargeScoreboard>(r.commands), 0u);
    EXPECT_EQ(countOf<ToggleView>(r.commands), 1u);
}

TEST_F(RoutingTest, PressesAndTheWheelEndOnTheOpenLargeScoreboardButReachImGui) {
    m_in.supports_mouselook = true;
    m_context.spectating = true;
    ShellEvent const wheel = MouseWheelEvent{.notches = 1.0F};
    ASSERT_EQ(countOf<SpectatorClick>(route(press(k_button_left)).commands), 1u);
    ASSERT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 1u);
    ASSERT_EQ(countOf<Wheel>(route(wheel).commands), 1u);

    m_context.panels.large_scoreboard_open = true;
    m_context.killcam_skip_allowed = true;
    for (bool const killcam : {false, true}) {
        m_context.killcam_on = killcam;
        for (ShellEvent const& event :
             {ShellEvent{press(k_button_left)}, ShellEvent{press(k_button_right)},
              ShellEvent{press(k_button_middle)}, wheel}) {
            EventRoute const r = route(event);
            EXPECT_TRUE(r.commands.empty()) << killcam;
            EXPECT_TRUE(r.forward_to_imgui) << killcam;
        }
    }
}

TEST_F(RoutingTest, ReleasesMotionAndOtherKeysPassTheOpenLargeScoreboard) {
    m_context.panels.large_scoreboard_open = true;
    EXPECT_EQ(countOf<ScrubRelease>(route(release(k_button_left)).commands), 1u);
    EXPECT_EQ(countOf<MapPanEnd>(route(release(k_button_right)).commands), 1u);
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_k)).commands), 1u);
    m_context.map_pan_active = true;
    EXPECT_EQ(countOf<MapPan>(route(MouseMotionEvent{.dx = 3.0F}).commands), 1u);
    m_context.map_pan_active = false;

    RouteStep const move = step(down(k_key_w));
    EXPECT_TRUE(move.commands.empty());
    EXPECT_TRUE(move.forward_to_imgui);
}

TEST_F(RoutingTest, TheLargeScoreboardFlagFollowsTheCommandsWithinAFrame) {
    std::vector<EventRoute> const routes =
        routeAll({down(k_key_tab, false, k_mod_shift), press(k_button_left), down(k_key_escape),
                  down(k_key_escape)});
    ASSERT_EQ(routes.size(), 4u);
    EXPECT_EQ(toggledByTab(routes[0].commands), std::optional{true});
    EXPECT_TRUE(routes[1].commands.empty());
    EXPECT_EQ(toggledByTab(routes[2].commands), std::optional{false});
    EXPECT_EQ(countOf<OpenSettings>(routes[2].commands), 0u);
    EXPECT_EQ(countOf<OpenSettings>(routes[3].commands), 1u);
    EXPECT_EQ(countOf<ToggleLargeScoreboard>(routes[3].commands), 0u);
}

TEST_F(RoutingTest, TheChatFieldOverTheLargeScoreboardKeepsItsTabAndEscape) {
    m_context.panels.large_scoreboard_open = true;
    m_state.chat_input_open = true;
    EventRoute const tab = route(down(k_key_tab));
    EXPECT_EQ(tab.consumer, RouteConsumer::k_chat_field);
    EXPECT_TRUE(tab.commands.empty());
    EventRoute const escape = route(down(k_key_escape));
    ASSERT_EQ(escape.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<CloseChat>(escape.commands[0]));
}

TEST_F(RoutingTest, AnOpenVoiceMenuTakesEscapeBeforeTheLargeScoreboard) {
    m_context.panels.large_scoreboard_open = true;
    m_state.voice_menu = std::string(ui::k_voice_menu_root);
    EXPECT_TRUE(route(down(k_key_escape)).commands.empty());
    EXPECT_FALSE(m_state.voice_menu.has_value());
}

// --- match summary -----------------------------------------------------------------------------

TEST_F(RoutingTest, SummaryKeyTogglesAndItsRepeatGivesNothing) {
    m_bindings.match_summary = key(k_a);
    EXPECT_EQ(countOf<ToggleMatchSummary>(route(down(k_a)).commands), 1u);
    EXPECT_TRUE(route(down(k_a, true)).commands.empty());
}

TEST_F(RoutingTest, SummaryKeyIgnoredWithSettingsOrLoadoutScreenOrInTutorial) {
    m_bindings.match_summary = key(k_a);
    m_context.panels.settings_open = true;
    EXPECT_EQ(countOf<ToggleMatchSummary>(route(down(k_a)).commands), 0u);
    m_context.panels.settings_open = false;
    m_context.panels.loadout_screen_open = true;
    EXPECT_EQ(countOf<ToggleMatchSummary>(route(down(k_a)).commands), 0u);
    m_context.panels.loadout_screen_open = false;
    m_session.tutorial_active = true;
    EXPECT_EQ(countOf<ToggleMatchSummary>(route(down(k_a)).commands), 0u);
}

TEST_F(RoutingTest, EscapeClosesTheSummaryOnlyWhenFocused) {
    EventRoute unfocused = route(down(k_key_escape));
    EXPECT_EQ(countOf<CloseMatchSummary>(unfocused.commands), 0u);
    EXPECT_EQ(countOf<OpenSettings>(unfocused.commands), 1u);

    m_context.panels.match_summary_focused = true;
    EventRoute focused = route(down(k_key_escape));
    ASSERT_EQ(focused.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<CloseMatchSummary>(focused.commands[0]));
    EXPECT_TRUE(route(down(k_key_escape, true)).commands.empty());
}

TEST_F(RoutingTest, SummaryKeyThenEscapeClosesTheSummaryInOneFrame) {
    m_bindings.match_summary = key(k_a);
    std::vector<EventRoute> routes = routeAll({down(k_a), down(k_key_escape)});
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(countOf<ToggleMatchSummary>(routes[0].commands), 1u);
    EXPECT_EQ(countOf<CloseMatchSummary>(routes[1].commands), 1u);
    EXPECT_EQ(countOf<OpenSettings>(routes[1].commands), 0u);
}

TEST_F(RoutingTest, DuringAHighlightEscapeSummaryKeyAndLeftPressLeaveIt) {
    m_bindings.match_summary = key(k_a);
    m_context.highlight_active = true;
    for (ShellEvent const& event : {ShellEvent{down(k_key_escape)}, ShellEvent{down(k_a)},
                                    ShellEvent{press(k_button_left)}}) {
        EventRoute r = route(event);
        ASSERT_EQ(r.commands.size(), 1u);
        EXPECT_TRUE(std::holds_alternative<LeaveHighlight>(r.commands[0]));
    }
}

// --- repeats ------------------------------------------------------------------------------------

TEST_F(RoutingTest, RepeatsOfRepeatGatedKeysGiveNoCommand) {
    m_context.panels.loadout_screen_open = true;
    EXPECT_EQ(countOf<CloseLoadoutScreen>(route(down(k_key_escape, true)).commands), 0u);
    m_context.panels = PanelFlags{};
    EXPECT_EQ(countOf<OpenSettings>(route(down(k_key_escape, true)).commands), 0u);
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_k, true)).commands), 0u);
    EXPECT_EQ(countOf<MapKey>(route(down(k_m, true)).commands), 0u);
    EXPECT_EQ(countOf<ReplayKey>(route(down(k_r, true)).commands), 0u);
    EXPECT_EQ(countOf<CycleWindowMode>(route(down(k_key_f11, true)).commands), 0u);
    m_session.net_mode = ShellNetMode::k_local;
    EXPECT_EQ(countOf<TimeScaleKey>(route(down(k_p, true)).commands), 0u);
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EXPECT_EQ(countOf<SpawnScreenExit>(route(down(k_key_escape, true)).commands), 0u);
}

TEST_F(RoutingTest, NonRepeatDownsOfThoseKeysGiveTheirCommand) {
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_k)).commands), 1u);
    EXPECT_EQ(countOf<MapKey>(route(down(k_m)).commands), 1u);
    EXPECT_EQ(countOf<ReplayKey>(route(down(k_r)).commands), 1u);
    EXPECT_EQ(countOf<CycleWindowMode>(route(down(k_key_f11)).commands), 1u);
    EXPECT_EQ(countOf<CycleWindowMode>(route(down(k_key_return, false, k_mod_alt)).commands), 1u);
    m_session.net_mode = ShellNetMode::k_local;
    EventRoute r = route(down(k_p));
    ASSERT_EQ(countOf<TimeScaleKey>(r.commands), 1u);
    EXPECT_EQ(std::get<TimeScaleKey>(r.commands[*indexOf<TimeScaleKey>(r.commands)]).command,
              app::TimeScaleCommand::k_toggle_pause);
}

TEST_F(RoutingTest, RepeatsOfLoadoutViewDebugAndFlyKeysGiveNothing) {
    m_in.supports_mouselook = true;
    EventRoute r = route(down(k_n, true));
    EXPECT_EQ(countOf<ToggleLoadoutScreen>(r.commands), 0u);
    EXPECT_EQ(countOf<ToggleView>(route(down(k_z, true)).commands), 0u);
    EXPECT_EQ(countOf<SelectView>(route(down(k_key_1, true)).commands), 0u);
    EXPECT_EQ(countOf<SideView>(route(down(k_x, true)).commands), 0u);
    EXPECT_EQ(countOf<ToggleDebugOverlay>(route(down(k_key_f3, true)).commands), 0u);
    EXPECT_EQ(countOf<ToggleDebugSpectate>(route(down(k_key_f5, true)).commands), 0u);
}

TEST_F(RoutingTest, RepeatedF5WithFunnelLiveDoesNotToggleDebugSpectate) {
    m_in.supports_mouselook = true;
    m_context.funnel_input_live = true;
    m_context.team_count = 2;
    EventRoute r = route(down(k_key_f5, true));
    EXPECT_EQ(countOf<ToggleDebugSpectate>(r.commands), 0u);
    EXPECT_EQ(countOf<AutoTeam>(r.commands), 0u);
    EXPECT_EQ(countOf<PickTeam>(r.commands), 0u);
    EXPECT_EQ(countOf<Spectate>(r.commands), 0u);
    EXPECT_EQ(countOf<ChooseLoadout>(r.commands), 0u);
}

TEST_F(RoutingTest, HeldF3WhileWatchingTogglesOverlayOnceAndPicksNoTeam) {
    m_in.supports_mouselook = true;
    m_context.spectating = true;
    m_context.funnel_input_live = true;
    m_context.team_count = 3;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    EXPECT_EQ(countOf<ToggleDebugOverlay>(route(down(k_key_f3)).commands), 1u);
    EventRoute r = route(down(k_key_f3, true));
    EXPECT_EQ(countOf<ToggleDebugOverlay>(r.commands), 0u);
    EXPECT_EQ(countOf<PickTeam>(r.commands), 0u);
}

TEST_F(RoutingTest, FunnelKeyRepeatsGiveNothingWhileNonRepeatsWork) {
    m_context.funnel_input_live = true;
    m_context.team_count = 4;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    for (KeyCode code = k_key_1; code <= KeyCode{k_key_1 + 3}; ++code) {
        EXPECT_EQ(countOf<PickTeam>(route(down(code, true)).commands), 0u) << code;
        EXPECT_EQ(countOf<PickTeam>(route(down(code)).commands), 1u) << code;
    }
    EXPECT_EQ(countOf<Spectate>(route(down(k_key_8, true)).commands), 0u);
    EXPECT_EQ(countOf<Spectate>(route(down(k_key_8)).commands), 1u);
    m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    for (KeyCode code = k_key_1; code <= k_key_9; ++code) {
        EXPECT_EQ(countOf<ChooseLoadout>(route(down(code, true)).commands), 0u) << code;
        EXPECT_EQ(countOf<ChooseLoadout>(route(down(code)).commands), 1u) << code;
    }
}

// --- play keys ----------------------------------------------------------------------------------

TEST_F(RoutingTest, MapKeyOnSpawnScreenTriesToLeaveAndNothingWhileConnecting) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute r = route(down(k_m));
    ASSERT_EQ(countOf<SpawnScreenExit>(r.commands), 1u);
    EXPECT_EQ(std::get<SpawnScreenExit>(r.commands[*indexOf<SpawnScreenExit>(r.commands)]).key,
              ui::SpawnScreenExitKey::k_map);
    EXPECT_EQ(countOf<MapKey>(r.commands), 0u);

    m_context.app_mode = AppMode::k_connecting;
    r = route(down(k_m));
    EXPECT_EQ(countOf<MapKey>(r.commands), 0u);
    EXPECT_EQ(countOf<SpawnScreenExit>(r.commands), 0u);
}

TEST_F(RoutingTest, FlyNeedsMouselookAndNotSpectating) {
    EXPECT_EQ(countOf<ToggleDebugSpectate>(route(down(k_key_f5)).commands), 0u);
    m_in.supports_mouselook = true;
    EXPECT_EQ(countOf<ToggleDebugSpectate>(route(down(k_key_f5)).commands), 1u);
    m_context.spectating = true;
    EXPECT_EQ(countOf<ToggleDebugSpectate>(route(down(k_key_f5)).commands), 0u);
}

TEST_F(RoutingTest, FlyDoesNotToggleDebugSpectateInTheTutorial) {
    m_in.supports_mouselook = true;
    m_session.tutorial_active = true;
    EXPECT_EQ(countOf<ToggleDebugSpectate>(route(down(k_key_f5)).commands), 0u);
}

TEST_F(RoutingTest, ViewAndSideViewKeysFollowTheirPolicyGates) {
    EXPECT_EQ(countOf<ToggleView>(route(down(k_z)).commands), 1u);
    EventRoute first = route(down(k_key_1));
    ASSERT_EQ(countOf<SelectView>(first.commands), 1u);
    EXPECT_EQ(std::get<SelectView>(first.commands[*indexOf<SelectView>(first.commands)]).view, 0);
    EXPECT_EQ(countOf<SideView>(route(down(k_x)).commands), 1u);

    m_context.view_keys_allowed = false;
    m_context.slice_toggle_allowed = false;
    EXPECT_EQ(countOf<ToggleView>(route(down(k_z)).commands), 0u);
    EXPECT_EQ(countOf<SideView>(route(down(k_x)).commands), 0u);
}

TEST_F(RoutingTest, PanelOpenBlocksPlayKeys) {
    m_context.panels.settings_open = true;
    m_in.supports_mouselook = true;
    for (KeyCode code : {k_k, k_m, k_z, k_x, k_key_f3, k_key_f5}) {
        EventRoute r = route(down(code));
        EXPECT_EQ(countOf<RespawnKey>(r.commands) + countOf<MapKey>(r.commands) +
                      countOf<ToggleView>(r.commands) + countOf<SideView>(r.commands) +
                      countOf<ToggleDebugOverlay>(r.commands) +
                      countOf<ToggleDebugSpectate>(r.commands),
                  0u)
            << code;
    }
}

TEST_F(RoutingTest, SpectatorKeyRecordsShift) {
    m_context.spectating = true;
    m_in.supports_mouselook = true;
    EventRoute r = route(down(k_b, false, k_mod_shift));
    ASSERT_EQ(countOf<SpectatorKey>(r.commands), 1u);
    SpectatorCommand command =
        std::get<SpectatorKey>(r.commands[*indexOf<SpectatorKey>(r.commands)]).command;
    EXPECT_EQ(command.kind, SpectatorCommandKind::k_next);
    EXPECT_TRUE(command.shift);
    EXPECT_EQ(countOf<SpectatorKey>(route(down(k_b, true)).commands), 0u);
}

// --- spectator playback speed and HUD keys -----------------------------------------------------

constexpr KeyCode k_q = 20;
constexpr KeyCode k_e = 8;
constexpr KeyCode k_hud_rebound = 10;  // G
constexpr KeyCode k_h = 11;

// Q/E/X/Z bound to spec_slower/spec_faster/spec_pause/spec_speed_reset and H to spec_hud (R is
// the fixture's replay-record key, so the HUD key gets a letter of its own).
class SpectatorSpeedHudKeysTest : public RoutingTest {
   protected:
    SpectatorSpeedHudKeysTest() {
        m_bindings.spec_slower = key(k_q);
        m_bindings.spec_faster = key(k_e);
        m_bindings.spec_pause = key(k_x);
        m_bindings.spec_speed_reset = key(k_z);
        m_bindings.spec_hud = key(k_h);
        m_in.supports_mouselook = true;
    }

    // Each speed key, without and with Shift: exactly one PlaybackKey of its kind.
    void expectEachSpeedKey(char const* what) {
        struct Case {
            KeyCode code;
            PlaybackKeyKind kind;
        };
        for (Case const c :
             {Case{k_q, PlaybackKeyKind::k_slower}, Case{k_e, PlaybackKeyKind::k_faster},
              Case{k_x, PlaybackKeyKind::k_toggle_pause}, Case{k_z, PlaybackKeyKind::k_reset}}) {
            for (bool const shift : {false, true}) {
                EventRoute const r = route(down(c.code, false, shift ? k_mod_shift : KeyMods{0}));
                ASSERT_EQ(countOf<PlaybackKey>(r.commands), 1u) << what << " " << c.code;
                auto const k = std::get<PlaybackKey>(r.commands[*indexOf<PlaybackKey>(r.commands)]);
                EXPECT_EQ(k.kind, c.kind) << what << " " << c.code;
                EXPECT_EQ(k.shift, shift) << what << " " << c.code;
            }
        }
    }

    std::size_t playbackKeysOf(KeyCode code, bool repeat = false) {
        return countOf<PlaybackKey>(route(down(code, repeat)).commands);
    }
};

TEST_F(SpectatorSpeedHudKeysTest, SpeedKeysInAReplayGiveTheirPlaybackKey) {
    m_session.replay_mode = true;
    expectEachSpeedKey("replay");
}

TEST_F(SpectatorSpeedHudKeysTest, SpeedKeysDuringALiveRewindGiveTheirPlaybackKey) {
    m_session.replay_mode = false;
    m_context.live_playback = true;
    expectEachSpeedKey("live rewind");
}

TEST_F(SpectatorSpeedHudKeysTest, SpeedKeysWithoutAnyPlaybackGiveNoPlaybackKey) {
    m_context.spectating = true;
    for (KeyCode const code : {k_q, k_e, k_x, k_z}) EXPECT_EQ(playbackKeysOf(code), 0u) << code;
}

TEST_F(SpectatorSpeedHudKeysTest, SpeedKeysAreGatedByRepeatSettingsAndTextInput) {
    m_session.replay_mode = true;
    for (KeyCode const code : {k_q, k_e, k_x, k_z}) {
        EXPECT_EQ(playbackKeysOf(code, true), 0u) << "repeat " << code;
    }
    m_context.panels.settings_open = true;
    for (KeyCode const code : {k_q, k_e, k_x, k_z}) {
        EXPECT_EQ(playbackKeysOf(code), 0u) << "settings " << code;
    }
    m_context.panels.settings_open = false;
    m_in.imgui.want_text_input = true;
    for (KeyCode const code : {k_q, k_e, k_x, k_z}) {
        EXPECT_EQ(playbackKeysOf(code), 0u) << "text input " << code;
    }
}

TEST_F(SpectatorSpeedHudKeysTest, HudKeyWhileSpectatingTogglesTheSpectatorHud) {
    m_context.spectating = true;
    EXPECT_EQ(countOf<ToggleSpectatorHud>(route(down(k_h)).commands), 1u);
    EXPECT_EQ(countOf<ToggleSpectatorHud>(route(down(k_h, true)).commands), 0u) << "repeat";
}

TEST_F(SpectatorSpeedHudKeysTest, HudKeyInDebugSpectateDoesNotToggleTheSpectatorHud) {
    m_context.spectating = false;
    m_context.debug_spectate = true;
    EXPECT_EQ(countOf<ToggleSpectatorHud>(route(down(k_h)).commands), 0u);
}

TEST_F(SpectatorSpeedHudKeysTest, HudKeyWithTheChatFieldOpenGivesNothing) {
    m_context.spectating = true;
    m_state.chat_input_open = true;
    EXPECT_TRUE(route(down(k_h)).commands.empty());
}

TEST_F(SpectatorSpeedHudKeysTest, HudKeyFollowsItsBinding) {
    m_context.spectating = true;
    m_bindings.spec_hud = key(k_hud_rebound);
    EXPECT_EQ(countOf<ToggleSpectatorHud>(route(down(k_h)).commands), 0u);
    EXPECT_EQ(countOf<ToggleSpectatorHud>(route(down(k_hud_rebound)).commands), 1u);
}

TEST_F(RoutingTest, TutorialRespawnKeyAsksForSuicide) {
    m_session.tutorial_active = true;
    EventRoute r = route(down(k_k));
    EXPECT_EQ(countOf<SuicideKey>(r.commands), 1u);
    EXPECT_EQ(countOf<RespawnKey>(r.commands), 0u);
}

TEST_F(RoutingTest, TutorialRespawnKeyRepeatAsksForNothing) {
    m_session.tutorial_active = true;
    EventRoute r = route(down(k_k, true));
    EXPECT_EQ(countOf<SuicideKey>(r.commands), 0u);
    EXPECT_EQ(countOf<RespawnKey>(r.commands), 0u);
}

TEST_F(RoutingTest, TutorialWithoutTheMapScreenGivesNoMapKeyAndNoLoadoutChoice) {
    m_session.tutorial_active = true;
    m_context.tutorial_map_screen = false;
    m_context.funnel_input_live = true;
    EXPECT_EQ(countOf<MapKey>(route(down(k_m)).commands), 0u);
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute const r = route(down(k_m));
    EXPECT_EQ(countOf<SpawnScreenExit>(r.commands), 0u);
    EXPECT_EQ(countOf<MapKey>(r.commands), 0u);
    for (KeyCode code = k_key_1; code <= k_key_9; ++code) {
        EXPECT_EQ(countOf<ChooseLoadout>(route(down(code)).commands), 0u) << code;
    }
}

TEST_F(RoutingTest, TutorialMapScreenDigitsOneToNineChooseTheirLoadout) {
    m_session.tutorial_active = true;
    m_context.tutorial_map_screen = true;
    m_context.funnel_input_live = true;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}}) {
        m_context.team_count = teams;
        for (KeyCode code = k_key_1; code <= k_key_9; ++code) {
            EventRoute const r = route(down(code));
            ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u) << code << " teams " << int{teams};
            EXPECT_EQ(
                std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index,
                code - k_key_1 + 1);
        }
    }
}

// Team, auto-team, spectate and role digits stay inert in a tutorial whether or not its map gate
// is open (the shell's flag covers every phase, completed included).
TEST_F(RoutingTest, TutorialNeverRoutesTeamAutoTeamOrSpectateKeys) {
    m_session.tutorial_active = true;
    m_context.funnel_input_live = true;
    for (bool const flag : {false, true}) {
        m_context.tutorial_map_screen = flag;
        for (AppMode const mode : {AppMode::k_playing, AppMode::k_birds_eye_select_spawn}) {
            m_context.app_mode = mode;
            for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}, std::uint8_t{4}}) {
                m_context.team_count = teams;
                for (ui::FunnelKeyStep const step :
                     {ui::FunnelKeyStep::k_team, ui::FunnelKeyStep::k_role}) {
                    m_context.funnel_key_step = step;
                    for (KeyCode code = k_key_1; code <= k_key_0; ++code) {
                        EventRoute const r = route(down(code));
                        EXPECT_EQ(countOf<PickTeam>(r.commands) + countOf<AutoTeam>(r.commands) +
                                      countOf<Spectate>(r.commands) + countOf<PickRole>(r.commands),
                                  0u)
                            << code << " flag " << flag;
                    }
                }
                m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
            }
        }
    }
}

TEST_F(RoutingTest, TutorialWithTheMapScreenRoutesMapAndLoadoutKeys) {
    m_session.tutorial_active = true;
    m_context.tutorial_map_screen = true;
    m_context.funnel_input_live = true;
    EXPECT_EQ(countOf<MapKey>(route(down(k_m)).commands), 1u);
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute r = route(down(k_m));
    ASSERT_EQ(countOf<SpawnScreenExit>(r.commands), 1u);
    EXPECT_EQ(std::get<SpawnScreenExit>(r.commands[*indexOf<SpawnScreenExit>(r.commands)]).key,
              ui::SpawnScreenExitKey::k_map);
    EXPECT_EQ(countOf<MapKey>(r.commands), 0u);
    r = route(down(KeyCode{k_key_1 + 1}));
    ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
    EXPECT_EQ(std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index, 2);
    EXPECT_EQ(countOf<MapKey>(route(down(k_m, true)).commands) +
                  countOf<SpawnScreenExit>(route(down(k_m, true)).commands),
              0u)
        << "repeats stay ignored";
}

TEST_F(RoutingTest, OutsideATutorialTheMapScreenFlagChangesNothing) {
    m_context.funnel_input_live = true;
    for (bool const flag : {false, true}) {
        m_context.tutorial_map_screen = flag;
        m_context.app_mode = AppMode::k_playing;
        EXPECT_EQ(countOf<MapKey>(route(down(k_m)).commands), 1u) << flag;
        m_context.app_mode = AppMode::k_birds_eye_select_spawn;
        EXPECT_EQ(countOf<SpawnScreenExit>(route(down(k_m)).commands), 1u) << flag;
        EXPECT_EQ(countOf<ChooseLoadout>(route(down(KeyCode{k_key_1 + 2})).commands), 1u) << flag;
        m_context.team_count = 2;
        m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
        EXPECT_EQ(countOf<PickTeam>(route(down(k_key_1)).commands), 1u) << flag;
        EXPECT_EQ(countOf<AutoTeam>(route(down(k_key_0)).commands), 1u) << flag;
        EXPECT_EQ(countOf<Spectate>(route(down(k_key_8)).commands), 1u) << flag;
        m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    }
}

TEST_F(RoutingTest, TutorialWithoutTheLoadoutGateGivesNoLoadoutScreenAndNoKeypadChoice) {
    m_session.tutorial_active = true;
    m_context.tutorial_loadout_screen = false;
    m_bindings.loadout[1] = key(k_key_kp_2);
    EXPECT_EQ(countOf<ToggleLoadoutScreen>(route(down(k_n)).commands), 0u);
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(k_key_kp_2)).commands), 0u);
}

TEST_F(RoutingTest, TutorialWithTheLoadoutGateRoutesTheLoadoutScreenAndKeypadKeys) {
    m_session.tutorial_active = true;
    m_context.tutorial_loadout_screen = true;
    m_bindings.loadout[1] = key(k_key_kp_2);
    EXPECT_EQ(countOf<ToggleLoadoutScreen>(route(down(k_n)).commands), 1u);
    EXPECT_EQ(countOf<ToggleLoadoutScreen>(route(down(k_n, true)).commands), 0u)
        << "repeats stay ignored";
    EventRoute const r = route(down(k_key_kp_2));
    ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
    EXPECT_EQ(std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index, 2);
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(k_key_kp_2, true)).commands), 0u);
}

// The loadout gate and the map gate are independent: the map screen's digits follow only
// tutorial_map_screen.
TEST_F(RoutingTest, TheLoadoutGateLeavesTheMapScreenDigitsToTheMapGate) {
    m_session.tutorial_active = true;
    m_context.funnel_input_live = true;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.tutorial_loadout_screen = true;
    m_context.tutorial_map_screen = false;
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(KeyCode{k_key_1 + 2})).commands), 0u);
    m_context.tutorial_map_screen = true;
    m_context.tutorial_loadout_screen = false;
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(KeyCode{k_key_1 + 2})).commands), 1u);
}

TEST_F(RoutingTest, OutsideATutorialTheLoadoutGateFlagChangesNothing) {
    m_bindings.loadout[1] = key(k_key_kp_2);
    for (bool const flag : {false, true}) {
        m_context.tutorial_loadout_screen = flag;
        EXPECT_EQ(countOf<ToggleLoadoutScreen>(route(down(k_n)).commands), 1u) << flag;
        EXPECT_EQ(countOf<ChooseLoadout>(route(down(k_key_kp_2)).commands), 1u) << flag;
    }
}

TEST_F(RoutingTest, PixelSizeChangeResizesOnlyWhenDifferent) {
    m_context.window_width = 800;
    m_context.window_height = 600;
    EXPECT_EQ(countOf<WindowResized>(route(PixelSizeEvent{800, 600}).commands), 0u);
    EXPECT_EQ(countOf<WindowResized>(route(PixelSizeEvent{1024, 600}).commands), 1u);
}

TEST_F(RoutingTest, FunnelKeysPickTeamsLoadoutsAndSpectate) {
    m_context.funnel_input_live = true;
    m_context.team_count = 2;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    EventRoute r = route(down(k_key_1));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 1);
    EXPECT_EQ(countOf<AutoTeam>(route(down(k_key_0)).commands), 1u);
    EXPECT_EQ(countOf<Spectate>(route(down(k_key_8)).commands), 1u);
    for (KeyCode code : {k_key_f1, k_key_f5, k_key_f8}) {
        EXPECT_TRUE(route(down(code)).commands.empty()) << code;
    }
    m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    r = route(down(k_key_3));
    ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
    EXPECT_EQ(std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index, 3);

    m_context.team_count = 0;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    r = route(down(k_key_1));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 0);
    EXPECT_EQ(countOf<AutoTeam>(route(down(k_key_0)).commands), 0u);

    m_context.funnel_input_live = false;
    EXPECT_EQ(countOf<PickTeam>(route(down(k_key_1)).commands), 0u);
}

// The funnel commands a route carries (team, auto, spectate, role, loadout).
std::size_t funnelCommandCount(EventRoute const& r) {
    return countOf<PickTeam>(r.commands) + countOf<AutoTeam>(r.commands) +
           countOf<Spectate>(r.commands) + countOf<PickRole>(r.commands) +
           countOf<ChooseLoadout>(r.commands);
}

TEST_F(RoutingTest, TeamStepDigitsOnTheSpawnScreenPickTeamAutoAndSpectate) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    m_context.team_count = 2;
    EventRoute r = route(down(k_key_1));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 1);
    r = route(down(KeyCode{k_key_1 + 1}));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 2);
    EXPECT_EQ(countOf<AutoTeam>(route(down(k_key_0)).commands), 1u);
    EXPECT_EQ(countOf<Spectate>(route(down(k_key_8)).commands), 1u);
    EXPECT_EQ(funnelCommandCount(route(down(KeyCode{k_key_1 + 2}))), 0u);
    EXPECT_EQ(funnelCommandCount(route(down(k_key_9))), 0u);
}

TEST_F(RoutingTest, TeamlessTeamStepDigitOnePlaysAndZeroDoesNothing) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    m_context.team_count = 0;
    EventRoute r = route(down(k_key_1));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 0);
    EXPECT_EQ(funnelCommandCount(route(down(k_key_0))), 0u);
    EXPECT_EQ(countOf<Spectate>(route(down(k_key_8)).commands), 1u);
}

TEST_F(RoutingTest, RoleStepDigitsPickRolesByRoleDigit) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_role;
    m_context.team_count = 2;
    EventRoute r = route(down(KeyCode{k_key_1 + 1}));
    ASSERT_EQ(countOf<PickRole>(r.commands), 1u);
    EXPECT_EQ(std::get<PickRole>(r.commands[*indexOf<PickRole>(r.commands)]).role,
              PlayerRole::k_offense);
    r = route(down(k_key_0));
    ASSERT_EQ(countOf<PickRole>(r.commands), 1u);
    EXPECT_EQ(std::get<PickRole>(r.commands[*indexOf<PickRole>(r.commands)]).role,
              PlayerRole::k_flex);
    EXPECT_EQ(funnelCommandCount(route(down(KeyCode{k_key_1 + 4}))), 0u);
}

TEST_F(RoutingTest, AFiredFunnelDigitBoundAsALoadoutKeyActsOnce) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    m_context.team_count = 2;
    m_bindings.loadout[1] = key(KeyCode{k_key_1 + 1});
    m_context.funnel_key_step = ui::FunnelKeyStep::k_role;
    EventRoute r = route(down(KeyCode{k_key_1 + 1}));
    ASSERT_EQ(countOf<PickRole>(r.commands), 1u);
    EXPECT_EQ(std::get<PickRole>(r.commands[*indexOf<PickRole>(r.commands)]).role,
              PlayerRole::k_offense);
    EXPECT_EQ(countOf<ChooseLoadout>(r.commands), 0u);
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    r = route(down(KeyCode{k_key_1 + 1}));
    EXPECT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(countOf<ChooseLoadout>(r.commands), 0u);
    m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    r = route(down(KeyCode{k_key_1 + 1}));
    EXPECT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
}

TEST_F(RoutingTest, LoadoutStepDigitNineChoosesNineAndZeroNothing) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_loadout;
    m_context.team_count = 2;
    EventRoute r = route(down(k_key_9));
    ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
    EXPECT_EQ(std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index, 9);
    EXPECT_EQ(funnelCommandCount(route(down(k_key_0))), 0u);
}

TEST_F(RoutingTest, NoFunctionKeyIsAFunnelKeyAtAnyStep) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.funnel_input_live = true;
    for (std::uint8_t const teams : {std::uint8_t{0}, std::uint8_t{2}}) {
        m_context.team_count = teams;
        for (ui::FunnelKeyStep const step :
             {ui::FunnelKeyStep::k_team, ui::FunnelKeyStep::k_role, ui::FunnelKeyStep::k_loadout}) {
            m_context.funnel_key_step = step;
            for (KeyCode code : {k_key_f1, KeyCode{k_key_f1 + 3}, k_key_f8}) {
                EXPECT_EQ(funnelCommandCount(route(down(code))), 0u) << code;
            }
        }
    }
}

TEST_F(RoutingTest, WatchingInPlayF3TogglesOnlyTheOverlayAndDigitThreePicksTeamThree) {
    m_context.app_mode = AppMode::k_playing;
    m_context.funnel_input_live = true;
    m_context.team_count = 3;
    m_context.funnel_key_step = ui::FunnelKeyStep::k_team;
    EventRoute r = route(down(k_key_f3));
    EXPECT_EQ(countOf<ToggleDebugOverlay>(r.commands), 1u);
    EXPECT_EQ(countOf<PickTeam>(r.commands), 0u);
    r = route(down(KeyCode{k_key_1 + 2}));
    ASSERT_EQ(countOf<PickTeam>(r.commands), 1u);
    EXPECT_EQ(std::get<PickTeam>(r.commands[*indexOf<PickTeam>(r.commands)]).team, 3);
}

// Enter on the spawn screen is the respawn key; Alt+Enter, a repeat and Enter in play are not.
TEST_F(RoutingTest, EnterOnSpawnScreenIsTheRespawnKey) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_key_return)).commands), 1u);
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_key_return, false, k_mod_alt)).commands), 0u);
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_key_return, true)).commands), 0u);
    m_context.app_mode = AppMode::k_playing;
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_key_return)).commands), 0u);
}

// In the tutorial the respawn key is SuicideKey; Enter on its spawn screen is the same.
TEST_F(RoutingTest, EnterOnTheTutorialSpawnScreenIsTheTutorialRespawnKey) {
    m_session.tutorial_active = true;
    m_context.tutorial_map_screen = true;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute const r = route(down(k_key_return));
    EXPECT_EQ(countOf<SuicideKey>(r.commands), 1u);
    EXPECT_EQ(countOf<RespawnKey>(r.commands), 0u);
}

TEST_F(RoutingTest, EnterOnTheTutorialSpawnScreenWithTheLoadoutScreenOpenIsNoRespawn) {
    m_session.tutorial_active = true;
    m_context.tutorial_map_screen = true;
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.panels.loadout_screen_open = true;
    EventRoute const r = route(down(k_key_return));
    EXPECT_EQ(countOf<SuicideKey>(r.commands), 0u);
    EXPECT_EQ(countOf<RespawnKey>(r.commands), 0u);
}

TEST_F(RoutingTest, SpawnNowButtonPressReleasesReadyBody) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.spawn_button_shown = true;
    m_context.over_spawn_button = true;
    m_context.spawn_release_ready = true;
    EventRoute r = route(press(k_button_left));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<SpawnNow>(r.commands[0]));
}

// --- mouse --------------------------------------------------------------------------------------

TEST_F(RoutingTest, WheelZoomsMapOnSpawnScreenElseWheel) {
    EventRoute r = route(MouseWheelEvent{.notches = 2.0F});
    ASSERT_EQ(countOf<Wheel>(r.commands), 1u);
    EXPECT_EQ(std::get<Wheel>(r.commands[*indexOf<Wheel>(r.commands)]).notches, 2.0F);
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    r = route(MouseWheelEvent{.notches = -1.0F});
    ASSERT_EQ(countOf<MapWheel>(r.commands), 1u);
    EXPECT_EQ(countOf<Wheel>(r.commands), 0u);
    EXPECT_EQ(std::get<MapWheel>(r.commands[*indexOf<MapWheel>(r.commands)]).notches, -1.0F);
}

TEST_F(RoutingTest, MapPressCarriesPositionAndPick) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_active = true;
    MouseButtonEvent event = press(k_button_left, 30.0F, 40.0F);
    event.world_pick = Vec3d{};
    EventRoute r = route(event);
    ASSERT_EQ(countOf<MapPress>(r.commands), 1u);
    MapPress const& p = std::get<MapPress>(r.commands[*indexOf<MapPress>(r.commands)]);
    EXPECT_EQ(p.x, 30.0F);
    EXPECT_EQ(p.y, 40.0F);
    EXPECT_TRUE(p.pick.has_value());
}

TEST_F(RoutingTest, MapPressNeedsMapActive) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EXPECT_EQ(countOf<MapPress>(route(press(k_button_left)).commands), 0u);
}

TEST_F(RoutingTest, PressImGuiWantsStartsNoMapPickOrPan) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_active = true;
    m_in.imgui.want_capture_mouse = true;
    EXPECT_EQ(countOf<MapPress>(route(press(k_button_left)).commands), 0u);
    EXPECT_EQ(countOf<MapPanStart>(route(press(k_button_right)).commands), 0u);
}

TEST_F(RoutingTest, PressOnTheFunnelColumnStartsNoMapPickOrPan) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_active = true;
    m_context.over_funnel_column = true;
    EXPECT_EQ(countOf<MapPress>(route(press(k_button_left)).commands), 0u);
    EXPECT_EQ(countOf<MapPanStart>(route(press(k_button_right)).commands), 0u);
}

TEST_F(RoutingTest, PickAndPanStartedOffPanelEndOnReleaseOverPanel) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_active = true;
    EXPECT_EQ(countOf<MapPress>(route(press(k_button_left)).commands), 1u);
    EXPECT_EQ(countOf<MapPanStart>(route(press(k_button_right)).commands), 1u);
    m_context.have_live_pick = true;
    m_context.map_pan_active = true;
    m_in.imgui.want_capture_mouse = true;
    EXPECT_EQ(
        countOf<MapPan>(route(MouseMotionEvent{.x = 0, .y = 0, .dx = 1.0F, .dy = 1.0F}).commands),
        1u);
    EXPECT_EQ(countOf<MapRelease>(route(release(k_button_left)).commands), 1u);
    EXPECT_EQ(countOf<MapPanEnd>(route(release(k_button_right)).commands), 1u);
}

TEST_F(RoutingTest, YieldedPressLeavesNoPickOrPanForItsReleaseAndMotion) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.map_active = true;
    m_in.imgui.want_capture_mouse = true;
    EXPECT_EQ(countOf<MapPress>(route(press(k_button_left)).commands), 0u);
    EXPECT_EQ(countOf<MapPanStart>(route(press(k_button_right)).commands), 0u);
    m_in.imgui.want_capture_mouse = false;
    EXPECT_EQ(
        countOf<MapPan>(route(MouseMotionEvent{.x = 0, .y = 0, .dx = 1.0F, .dy = 1.0F}).commands),
        0u);
    EventRoute left = route(release(k_button_left));
    EXPECT_EQ(countOf<MapRelease>(left.commands), 0u);
    EXPECT_EQ(countOf<MapPanEnd>(route(release(k_button_right)).commands), 1u);
}

TEST_F(RoutingTest, RightButtonPansMapOnSpawnScreen) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EXPECT_EQ(countOf<MapPanStart>(route(press(k_button_right)).commands), 1u);
    EXPECT_EQ(countOf<MapPanEnd>(route(release(k_button_right)).commands), 1u);
    m_context.map_pan_active = true;
    EventRoute r = route(MouseMotionEvent{.x = 0, .y = 0, .dx = 3.0F, .dy = -4.0F});
    ASSERT_EQ(countOf<MapPan>(r.commands), 1u);
    MapPan const& pan = std::get<MapPan>(r.commands[*indexOf<MapPan>(r.commands)]);
    EXPECT_EQ(pan.dx, 3.0F);
    EXPECT_EQ(pan.dy, -4.0F);
}

TEST_F(RoutingTest, LeftReleaseEndsLiveDragAndScrub) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    EventRoute r = route(release(k_button_left));
    EXPECT_EQ(countOf<MapRelease>(r.commands), 0u);
    EXPECT_EQ(countOf<ScrubRelease>(r.commands), 1u);
    m_context.have_live_pick = true;
    r = route(release(k_button_left));
    EXPECT_EQ(countOf<MapRelease>(r.commands), 1u);
    EXPECT_EQ(countOf<ScrubRelease>(r.commands), 1u);
}

TEST_F(RoutingTest, SpectatorClickNeedsImGuiNotWantingMouse) {
    m_context.spectating = true;
    m_in.supports_mouselook = true;
    EXPECT_EQ(countOf<SpectatorClick>(route(press(k_button_left)).commands), 1u);
    m_in.imgui.want_capture_mouse = true;
    EXPECT_EQ(countOf<SpectatorClick>(route(press(k_button_left)).commands), 0u);
    EXPECT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 0u);
}

TEST_F(RoutingTest, SpectatorClickGivesNothingWhileTheMouseIsRelative) {
    m_context.spectating = true;
    m_in.supports_mouselook = true;
    m_context.relative_mouse = true;
    EXPECT_EQ(countOf<SpectatorClick>(route(press(k_button_left)).commands), 0u);
    m_context.relative_mouse = false;
    EXPECT_EQ(countOf<SpectatorClick>(route(press(k_button_left)).commands), 1u);
}

// --- documented gates (panels, spawn release, kill-cam verdicts) -------------------------------

TEST_F(RoutingTest, TutorialDialogIsNotAPanelForLaterHandlers) {
    m_context.panels.tutorial_dialog_open = true;
    EventRoute r = route(MouseWheelEvent{.notches = 1.0F});
    EXPECT_EQ(r.consumer, RouteConsumer::k_shell);
    EXPECT_EQ(countOf<Wheel>(r.commands), 1u);
}

TEST_F(RoutingTest, KeysOneToNineOnLoadoutScreenSelectRow) {
    m_context.panels.loadout_screen_open = true;
    EventRoute r = route(down(k_key_4));
    ASSERT_EQ(countOf<SelectLoadoutRow>(r.commands), 1u);
    EXPECT_EQ(std::get<SelectLoadoutRow>(r.commands[*indexOf<SelectLoadoutRow>(r.commands)]).row,
              4);
    m_context.panels.settings_open = true;
    EXPECT_EQ(countOf<SelectLoadoutRow>(route(down(k_key_4)).commands), 0u);
}

TEST_F(RoutingTest, KeysOneToNineWithLoadoutScreenClosedSelectNoRow) {
    EXPECT_EQ(countOf<SelectLoadoutRow>(route(down(k_key_4)).commands), 0u);
}

TEST_F(RoutingTest, KeyInPlayLatchesReleaseOfUnreadyHeldBodyAndGoesOn) {
    m_context.spawn_button_shown = true;
    m_context.spawn_release_ready = false;
    RouteStep s = step(down(k_a));
    ASSERT_EQ(s.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<LatchSpawnRelease>(s.commands[0]));
    EXPECT_TRUE(s.resume.has_value());
}

TEST_F(RoutingTest, KeyInPlayReleasesReadyBodyAndResumes) {
    m_context.spawn_button_shown = true;
    m_context.spawn_release_ready = true;
    RouteStep s = step(down(k_k));
    ASSERT_EQ(s.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<SpawnNow>(s.commands[0]));
    ASSERT_TRUE(s.resume.has_value());
    EXPECT_EQ(*s.resume, RouteStage::k_loadout_escape);

    EventRoute r = route(down(k_k));
    auto now = indexOf<SpawnNow>(r.commands);
    auto respawn = indexOf<RespawnKey>(r.commands);
    ASSERT_TRUE(now.has_value());
    ASSERT_TRUE(respawn.has_value());
    EXPECT_LT(*now, *respawn);
}

TEST_F(RoutingTest, EnterOnTheSpawnScreenWithAHeldBodyIsTheRespawnKey) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.spawn_button_shown = true;
    m_context.spawn_release_ready = true;
    EventRoute const r = route(down(k_key_return));
    EXPECT_EQ(countOf<RespawnKey>(r.commands), 1u);
    EXPECT_EQ(countOf<SpawnNow>(r.commands), 0u);
}

TEST_F(RoutingTest, TheRespawnKeyOnTheSpawnScreenWithAHeldBodyIsTheRespawnKey) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.spawn_button_shown = true;
    m_context.spawn_release_ready = true;
    EXPECT_EQ(countOf<RespawnKey>(route(down(k_k)).commands), 1u);
}

TEST_F(RoutingTest, SpawnButtonPressNeedsMouseNotRelative) {
    m_context.app_mode = AppMode::k_birds_eye_select_spawn;
    m_context.spawn_button_shown = true;
    m_context.over_spawn_button = true;
    m_context.spawn_release_ready = true;
    m_context.relative_mouse = true;
    EXPECT_EQ(countOf<SpawnNow>(route(press(k_button_left)).commands), 0u);
}

TEST_F(RoutingTest, KillCamSkipAndReleaseWhenBodyWaitingButNotReady) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EventRoute r = route(press(k_button_middle));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSkipAndRelease>(r.commands[0]));
}

TEST_F(RoutingTest, KillCamPressOnReadySpawnButtonGivesKillCamSpawnNow) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    m_context.spawn_button_shown = true;
    m_context.over_spawn_button = true;
    m_context.spawn_release_ready = true;
    EventRoute r = route(press(k_button_left));
    ASSERT_EQ(r.commands.size(), 1u);
    EXPECT_TRUE(std::holds_alternative<KillCamSpawnNow>(r.commands[0]));
}

// --- the death cam routes as play ---

TEST_F(RoutingTest, DeathCamClickLatchesWithoutCutWhenTheBodyIsNotReady) {
    m_context.death_cam_active = true;
    m_context.spawn_button_shown = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EventRoute const r = route(press(k_button_left));
    auto const at = indexOf<LatchSpawnRelease>(r.commands);
    ASSERT_TRUE(at.has_value());
    EXPECT_FALSE(std::get<LatchSpawnRelease>(r.commands[*at]).cut_death_cam);
    EXPECT_EQ(countOf<SpawnNow>(r.commands), 0u);
}

TEST_F(RoutingTest, DeathCamClickReleasesAReadyBody) {
    m_context.death_cam_active = true;
    m_context.spawn_button_shown = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = true;
    EventRoute const r = route(press(k_button_left));
    EXPECT_EQ(countOf<SpawnNow>(r.commands), 1u);
    EXPECT_EQ(countOf<LatchSpawnRelease>(r.commands), 0u);
}

// A posed death cam over a held body, with the press on a control of the drawn spectator HUD.
void poseDeathCamOverAHudControl(RouteContext& context, bool ready) {
    context.death_cam_active = true;
    context.spawn_button_shown = true;
    context.body_waiting = true;
    context.spawn_release_ready = ready;
    context.over_hud_action = true;
}

TEST_F(RoutingTest, DeathCamClickOnAHudControlNeitherReleasesNorLatches) {
    for (bool const ready : {false, true}) {
        poseDeathCamOverAHudControl(m_context, ready);
        EventRoute const r = route(press(k_button_left));
        EXPECT_EQ(countOf<SpawnNow>(r.commands), 0u) << "ready " << ready;
        EXPECT_EQ(countOf<LatchSpawnRelease>(r.commands), 0u) << "ready " << ready;
    }
}

TEST_F(RoutingTest, DeathCamClickWithARelativeMouseIsNotOnAHudControl) {
    m_context.relative_mouse = true;
    poseDeathCamOverAHudControl(m_context, /*ready=*/true);
    EXPECT_EQ(countOf<SpawnNow>(route(press(k_button_left)).commands), 1u);
    poseDeathCamOverAHudControl(m_context, /*ready=*/false);
    EXPECT_EQ(countOf<LatchSpawnRelease>(route(press(k_button_left)).commands), 1u);
}

TEST_F(RoutingTest, DeathCamRespawnKeyReleasesOverAHudControl) {
    poseDeathCamOverAHudControl(m_context, /*ready=*/true);
    EXPECT_EQ(countOf<SpawnNow>(route(down(k_k)).commands), 1u);
    poseDeathCamOverAHudControl(m_context, /*ready=*/false);
    EXPECT_EQ(countOf<LatchSpawnRelease>(route(down(k_k)).commands), 1u);
}

TEST_F(RoutingTest, DeathCamRespawnKeyPressLatchesAndCuts) {
    m_context.death_cam_active = true;
    m_context.spawn_button_shown = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EventRoute const r = route(down(k_k));
    auto const at = indexOf<LatchSpawnRelease>(r.commands);
    ASSERT_TRUE(at.has_value());
    EXPECT_TRUE(std::get<LatchSpawnRelease>(r.commands[*at]).cut_death_cam);
}

bool anyCut(std::vector<ShellCommand> const& commands) {
    for (ShellCommand const& command : commands) {
        if (auto const* latch = std::get_if<LatchSpawnRelease>(&command)) {
            if (latch->cut_death_cam) return true;
        }
        if (auto const* skip = std::get_if<KillCamSkipAndRelease>(&command)) {
            if (skip->cut_death_cam) return true;
        }
    }
    return false;
}

TEST_F(RoutingTest, DeathCamRepeatedRespawnKeyDoesNotCut) {
    m_context.death_cam_active = true;
    m_context.spawn_button_shown = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EXPECT_FALSE(anyCut(route(down(k_k, /*repeat=*/true)).commands));
}

TEST_F(RoutingTest, KillCamOverTheDeathCamRepeatedRespawnKeyDoesNotCut) {
    m_context.death_cam_active = true;
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EXPECT_FALSE(anyCut(route(down(k_k, /*repeat=*/true)).commands));
}

TEST_F(RoutingTest, KillCamOverTheDeathCamRespawnKeySkipsReleasesAndCuts) {
    m_context.death_cam_active = true;
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EventRoute const r = route(down(k_k));
    auto const at = indexOf<KillCamSkipAndRelease>(r.commands);
    ASSERT_TRUE(at.has_value());
    EXPECT_TRUE(std::get<KillCamSkipAndRelease>(r.commands[*at]).cut_death_cam);
}

TEST_F(RoutingTest, KillCamOverTheDeathCamClickSkipsAndReleasesWithoutCut) {
    m_context.death_cam_active = true;
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    m_context.body_waiting = true;
    m_context.spawn_release_ready = false;
    EventRoute const r = route(press(k_button_left));
    auto const at = indexOf<KillCamSkipAndRelease>(r.commands);
    ASSERT_TRUE(at.has_value());
    EXPECT_FALSE(std::get<KillCamSkipAndRelease>(r.commands[*at]).cut_death_cam);
}

TEST_F(RoutingTest, KeypadLoadoutKeyChoosesLoadout) {
    m_bindings.loadout[1] = key(k_key_kp_2);
    EventRoute r = route(down(k_key_kp_2));
    ASSERT_EQ(countOf<ChooseLoadout>(r.commands), 1u);
    EXPECT_EQ(std::get<ChooseLoadout>(r.commands[*indexOf<ChooseLoadout>(r.commands)]).index, 2);
}

TEST_F(RoutingTest, KeypadLoadoutKeyGates) {
    m_bindings.loadout[1] = key(k_key_kp_2);
    auto gives = [&] { return countOf<ChooseLoadout>(route(down(k_key_kp_2)).commands); };
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(k_key_kp_2, true)).commands), 0u);
    m_context.spectating = true;
    EXPECT_EQ(gives(), 0u);
    m_context.spectating = false;
    m_context.killcam_on = true;
    EXPECT_EQ(countOf<ChooseLoadout>(route(down(k_key_kp_2)).commands), 0u);
    m_context.killcam_on = false;
    m_context.replay_playback_active = true;
    EXPECT_EQ(gives(), 0u);
    m_context.replay_playback_active = false;
    m_context.app_mode = AppMode::k_connecting;
    EXPECT_EQ(gives(), 0u);
    m_context.app_mode = AppMode::k_playing;
    m_session.tutorial_active = true;
    EXPECT_EQ(gives(), 0u);
    m_session.tutorial_active = false;
    m_session.replay_mode = true;
    EXPECT_EQ(gives(), 0u);
    m_session.replay_mode = false;
    m_context.panels.settings_open = true;
    EXPECT_EQ(gives(), 0u);
    m_context.panels.settings_open = false;
    EXPECT_EQ(gives(), 1u);
}

TEST_F(RoutingTest, PlaybackKeyRecordsShiftDuringLivePlayback) {
    m_bindings.replay_back = key(k_key_left);
    m_context.live_playback = true;
    EventRoute r = route(down(k_key_left, false, k_mod_shift));
    ASSERT_EQ(countOf<PlaybackKey>(r.commands), 1u);
    PlaybackKey const& p = std::get<PlaybackKey>(r.commands[*indexOf<PlaybackKey>(r.commands)]);
    EXPECT_EQ(p.kind, PlaybackKeyKind::k_back);
    EXPECT_TRUE(p.shift);
    r = route(down(k_key_left));
    ASSERT_EQ(countOf<PlaybackKey>(r.commands), 1u);
    EXPECT_FALSE(std::get<PlaybackKey>(r.commands[*indexOf<PlaybackKey>(r.commands)]).shift);
}

TEST_F(RoutingTest, PlaybackKeyGates) {
    m_bindings.replay_back = key(k_key_left);
    auto gives = [&] { return countOf<PlaybackKey>(route(down(k_key_left)).commands); };
    EXPECT_EQ(gives(), 0u);  // no playback
    m_context.live_playback = true;
    EXPECT_EQ(countOf<PlaybackKey>(route(down(k_key_left, true)).commands), 0u);
    m_in.imgui.want_text_input = true;
    EXPECT_EQ(gives(), 0u);
    m_in.imgui.want_text_input = false;
    m_context.panels.settings_open = true;
    EXPECT_EQ(gives(), 0u);
    m_context.panels.settings_open = false;
    EXPECT_EQ(gives(), 1u);
}

TEST_F(RoutingTest, ReplayAndTimeScaleKeysAreGatedByMode) {
    m_session.replay_mode = true;
    EXPECT_EQ(countOf<ReplayKey>(route(down(k_r)).commands), 0u);
    m_session.replay_mode = false;
    m_in.imgui.want_text_input = true;
    EXPECT_EQ(countOf<ReplayKey>(route(down(k_r)).commands), 0u);
    m_in.imgui.want_text_input = false;
    m_session.net_mode = ShellNetMode::k_none;
    EXPECT_EQ(countOf<TimeScaleKey>(route(down(k_p)).commands), 0u);
}

TEST_F(RoutingTest, TimeScaleKeysGiveNothingWhileATextFieldHasFocus) {
    m_session.net_mode = ShellNetMode::k_local;
    m_in.imgui.want_text_input = true;
    EXPECT_EQ(countOf<TimeScaleKey>(route(down(k_p)).commands), 0u);
    m_in.imgui.want_text_input = false;
    EXPECT_EQ(countOf<TimeScaleKey>(route(down(k_p)).commands), 1u);
}

TEST_F(RoutingTest, SpectatorLeftPressOnHudGivesHudPressUnlessMouseRelative) {
    m_context.spectating = true;
    EventRoute r = route(press(k_button_left, 5.0F, 6.0F));
    ASSERT_EQ(countOf<HudPress>(r.commands), 1u);
    HudPress const& h = std::get<HudPress>(r.commands[*indexOf<HudPress>(r.commands)]);
    EXPECT_EQ(h.x, 5.0F);
    EXPECT_EQ(h.y, 6.0F);
    m_context.relative_mouse = true;
    EXPECT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 0u);
}

TEST_F(RoutingTest, LeftPressInReplayGivesHudPress) {
    m_session.replay_mode = true;
    EXPECT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 1u);
}

TEST_F(RoutingTest, SpectatorLeftPressWhileConnectingGivesNoHudPress) {
    m_context.spectating = true;
    m_context.app_mode = AppMode::k_connecting;
    EXPECT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 0u);
    m_session.replay_mode = true;
    EXPECT_EQ(countOf<HudPress>(route(press(k_button_left)).commands), 0u);
}

// --- routeEvents freezes the context except the two panel flags
// -----------------------------------

TEST_F(RoutingTest, BatchKillCamSkipDoesNotChangeLaterEventsRoutes) {
    m_context.killcam_on = true;
    m_context.killcam_skip_allowed = true;
    std::vector<EventRoute> routes = routeAll({down(k_a), down(k_a)});
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(countOf<KillCamSkip>(routes[0].commands), 1u);
    EXPECT_EQ(countOf<KillCamSkip>(routes[1].commands), 1u);
}

TEST_F(RoutingTest, BatchMapKeyDoesNotChangeAppModeForLaterEvents) {
    std::vector<EventRoute> routes = routeAll({down(k_m), down(k_m)});
    ASSERT_EQ(routes.size(), 2u);
    EXPECT_EQ(countOf<MapKey>(routes[0].commands), 1u);
    EXPECT_EQ(countOf<MapKey>(routes[1].commands), 1u);
    EXPECT_EQ(countOf<SpawnScreenExit>(routes[1].commands), 0u);
}

// --- killCamInputEvent --------------------------------------------------------------------------

TEST(KillCamInputEventTest, ConvertsKeysButtonsAndDropsOthers) {
    auto key_event =
        killCamInputEvent(KeyEvent{.key = k_k, .down = true, .repeat = true, .mods = k_mod_alt});
    ASSERT_TRUE(key_event.has_value());
    EXPECT_EQ(key_event->kind, app::KillCamInputKind::k_key_down);
    EXPECT_EQ(key_event->scancode, static_cast<int>(k_k));
    EXPECT_TRUE(key_event->repeat);
    EXPECT_TRUE(key_event->alt);

    MouseButtonEvent up;
    up.button = k_button_right;
    up.down = false;
    auto button_event = killCamInputEvent(up);
    ASSERT_TRUE(button_event.has_value());
    EXPECT_EQ(button_event->kind, app::KillCamInputKind::k_mouse_up);
    EXPECT_EQ(button_event->button, app::KillCamMouseButton::k_right);

    MouseButtonEvent x1;
    x1.button = k_button_x1;
    EXPECT_EQ(killCamInputEvent(x1)->button, app::KillCamMouseButton::k_other);
    EXPECT_EQ(killCamInputEvent(MouseWheelEvent{})->kind, app::KillCamInputKind::k_wheel);
    EXPECT_EQ(killCamInputEvent(MouseMotionEvent{})->kind, app::KillCamInputKind::k_motion);
    EXPECT_FALSE(killCamInputEvent(TextInputEvent{}).has_value());
    EXPECT_FALSE(killCamInputEvent(QuitEvent{}).has_value());
    EXPECT_FALSE(killCamInputEvent(PixelSizeEvent{}).has_value());
}

// --- the voice menu ---------------------------------------------------------------------------

constexpr KeyCode k_g = 10;
constexpr KeyCode k_v = 25;
constexpr KeyCode k_s = 22;
constexpr KeyCode k_w = 26;

constexpr VoiceCall k_vgs_call{VoiceLineId::k_shazbot, VoiceAudience::k_all,
                               VoicePlacement::k_radio};

class VoiceMenuRoutingTest : public RoutingTest {
   protected:
    VoiceMenuRoutingTest() {
        m_bindings.voice_menu = key(k_v);
        for (std::size_t i = 0; i < ui::k_voice_grid_size; ++i) {
            m_bindings.voice_grid[i] = key(k_key_a + (ui::k_voice_grid_letters[i] - 'A'));
        }
    }

    static KeyEvent up(KeyCode code) { return KeyEvent{.key = code, .down = false}; }

    bool holdsKey(KeyCode code) const {
        return std::find(m_state.voice_menu_keys.begin(), m_state.voice_menu_keys.end(), code) !=
               m_state.voice_menu_keys.end();
    }

    void openAtRoot() {
        (void)route(down(k_v));
        ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{ui::k_voice_menu_root});
    }

    // The letter key of `letter` ('A'..'Z').
    static KeyCode letterKey(char letter) { return k_key_a + static_cast<KeyCode>(letter - 'A'); }

    // The single SayVoiceLine call of `r`, nullopt when it has none or several.
    static std::optional<VoiceCall> saidCall(EventRoute const& r) {
        if (countOf<SayVoiceLine>(r.commands) != 1u) return std::nullopt;
        return std::get<SayVoiceLine>(r.commands[*indexOf<SayVoiceLine>(r.commands)]).call;
    }
};

constexpr VoiceCall k_vbs_call{VoiceLineId::k_shazbot, VoiceAudience::k_team,
                               VoicePlacement::k_radio};

TEST_F(VoiceMenuRoutingTest, TheVoiceKeyOpensTheMenuAtTheRootAndHoldsTheKey) {
    EventRoute const r = route(down(k_v));
    EXPECT_EQ(r.consumer, RouteConsumer::k_shell);
    EXPECT_TRUE(r.commands.empty());
    EXPECT_EQ(m_state.voice_menu, std::optional<std::string>{ui::k_voice_menu_root});
    EXPECT_TRUE(holdsKey(k_v));
}

TEST_F(VoiceMenuRoutingTest, VgsDescendsThenSaysOnceAndCloses) {
    openAtRoot();
    EventRoute const g = route(down(k_g));
    EXPECT_EQ(g.consumer, RouteConsumer::k_shell);
    EXPECT_EQ(m_state.voice_menu, std::optional<std::string>{"VG"});
    EXPECT_TRUE(holdsKey(k_g));
    EventRoute const s = route(down(k_s));
    EXPECT_EQ(s.consumer, RouteConsumer::k_shell);
    ASSERT_EQ(countOf<SayVoiceLine>(s.commands), 1u);
    EXPECT_EQ(std::get<SayVoiceLine>(s.commands[*indexOf<SayVoiceLine>(s.commands)]).call,
              k_vgs_call);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(holdsKey(k_s));
}

TEST_F(VoiceMenuRoutingTest, AKeyUpReleasesAHeldKeyAndAKeyIsHeldOnce) {
    openAtRoot();
    (void)route(down(k_g));
    (void)route(up(k_v));
    EXPECT_FALSE(holdsKey(k_v));
    EXPECT_TRUE(holdsKey(k_g));
    EXPECT_EQ(std::count(m_state.voice_menu_keys.begin(), m_state.voice_menu_keys.end(), k_g), 1);
    (void)route(up(k_g));
    EXPECT_TRUE(m_state.voice_menu_keys.empty());
    EXPECT_TRUE(m_state.voice_menu.has_value()) << "a key up leaves the menu open";
}

TEST_F(VoiceMenuRoutingTest, AKeyUpReleasesTheKeyEvenWhenTheChatFieldConsumesIt) {
    openAtRoot();
    m_state.chat_input_open = true;  // the chat field takes the key up
    EventRoute const r = route(up(k_v));
    EXPECT_EQ(r.consumer, RouteConsumer::k_chat_field);
    EXPECT_FALSE(holdsKey(k_v));
}

TEST_F(VoiceMenuRoutingTest, AKeyUpReleasesTheKeyEvenWhenATutorialDialogConsumesIt) {
    openAtRoot();
    m_context.panels.tutorial_dialog_open = true;
    EventRoute const r = route(up(k_v));
    EXPECT_EQ(r.consumer, RouteConsumer::k_dialog);
    EXPECT_FALSE(holdsKey(k_v));
}

TEST_F(VoiceMenuRoutingTest, AMissedKeyClosesTheMenuAndStillDoesItsJob) {
    openAtRoot();
    EventRoute const r = route(down(k_z));  // the toggle-view key, not a root child
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_EQ(countOf<ToggleView>(r.commands), 1u);
    EXPECT_FALSE(holdsKey(k_z));
}

TEST_F(VoiceMenuRoutingTest, ANonLetterKeyClosesTheMenu) {
    openAtRoot();
    (void)route(down(k_key_1));
    EXPECT_FALSE(m_state.voice_menu.has_value());
}

TEST_F(VoiceMenuRoutingTest, EscapeClosesTheMenuWithoutOpeningSettings) {
    openAtRoot();
    EventRoute const r = route(down(k_key_escape));
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_EQ(countOf<OpenSettings>(r.commands), 0u);
}

TEST_F(VoiceMenuRoutingTest, RepeatsKeepTheMenuOpen) {
    openAtRoot();
    (void)route(down(k_w, /*repeat=*/true));  // an unrelated held key
    EXPECT_TRUE(m_state.voice_menu.has_value());
    EventRoute const own = route(down(k_v, /*repeat=*/true));  // the held open key
    EXPECT_TRUE(m_state.voice_menu.has_value());
    EXPECT_TRUE(own.commands.empty());
}

TEST_F(VoiceMenuRoutingTest, MouseButtonsMotionAndWheelLeaveTheMenuOpen) {
    openAtRoot();
    (void)route(press(k_button_left));
    (void)route(release(k_button_left));
    (void)route(MouseMotionEvent{});
    (void)route(MouseWheelEvent{});
    EXPECT_EQ(m_state.voice_menu, std::optional<std::string>{ui::k_voice_menu_root});
}

TEST_F(VoiceMenuRoutingTest, TheVoiceKeyDoesNotOpenTheMenuWhenNotAllowed) {
    m_context.spectating = true;
    (void)route(down(k_v));
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(m_state.voice_menu_keys.empty());
}

TEST_F(VoiceMenuRoutingTest, VoiceMenuAllowedHoldsInPlainPlayOnly) {
    EXPECT_TRUE(voiceMenuAllowed(m_state, m_in, m_context));
    auto const refused = [this](auto&& gate) {
        RoutingState state = m_state;
        FrameInputs in = m_in;
        RouteContext context = m_context;
        ShellSession session = m_session;
        in.session = &session;
        gate(state, in, context, session);
        return !voiceMenuAllowed(state, in, context);
    };
    using S = RoutingState;
    using I = FrameInputs;
    using C = RouteContext;
    using P = ShellSession;
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.app_mode = AppMode::k_birds_eye_select_spawn; }));
    EXPECT_TRUE(refused([](S&, I&, C&, P& p) { p.replay_mode = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.replay_playback_active = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.live_playback = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.spectating = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.debug_spectate = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.killcam_on = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.panels.match_summary_focused = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.death_cam_active = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.panels.settings_open = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.panels.loadout_screen_open = true; }));
    EXPECT_TRUE(refused([](S&, I&, C& c, P&) { c.panels.tutorial_dialog_open = true; }));
    EXPECT_TRUE(refused([](S& s, I&, C&, P&) { s.chat_input_open = true; }));
}

// --- the voice menu's poll entries -------------------------------------------------------------

TEST_F(VoiceMenuRoutingTest, VoteYesWithAVoteSendsThePollActionAndCloses) {
    m_context.voice_availability.vote = true;
    openAtRoot();
    EventRoute const y = route(down(k_y));
    EXPECT_EQ(y.consumer, RouteConsumer::k_shell);
    ASSERT_EQ(countOf<SendPollAction>(y.commands), 1u);
    EXPECT_EQ(std::get<SendPollAction>(y.commands[*indexOf<SendPollAction>(y.commands)]).action,
              PollAction::k_vote_yes);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(holdsKey(k_v));
    EXPECT_TRUE(holdsKey(k_y));
}

TEST_F(VoiceMenuRoutingTest, VoteNoWithAVoteSendsThePollAction) {
    m_context.voice_availability.vote = true;
    openAtRoot();
    EventRoute const n = route(down(k_n));
    ASSERT_EQ(countOf<SendPollAction>(n.commands), 1u);
    EXPECT_EQ(std::get<SendPollAction>(n.commands[*indexOf<SendPollAction>(n.commands)]).action,
              PollAction::k_vote_no);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(holdsKey(k_n));
}

TEST_F(VoiceMenuRoutingTest, VoteYesWithoutAVoteMissesAndIsNotCaptured) {
    m_context.voice_availability = {false, true, false};  // ready does not offer Y
    openAtRoot();
    EventRoute const r = route(down(k_y));
    EXPECT_EQ(countOf<SendPollAction>(r.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(k_y));
}

TEST_F(VoiceMenuRoutingTest, VoteNoWithoutAVoteMissesAndIsNotCaptured) {
    openAtRoot();
    EventRoute const r = route(down(k_n));
    EXPECT_EQ(countOf<SendPollAction>(r.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(k_n));
}

TEST_F(VoiceMenuRoutingTest, ReadyWithReadyAvailableTogglesReady) {
    m_context.voice_availability.ready = true;
    openAtRoot();
    EventRoute const r = route(down(k_w));
    EXPECT_EQ(r.consumer, RouteConsumer::k_shell);
    ASSERT_EQ(countOf<SendPollAction>(r.commands), 1u);
    EXPECT_EQ(std::get<SendPollAction>(r.commands[*indexOf<SendPollAction>(r.commands)]).action,
              PollAction::k_toggle_ready);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(holdsKey(k_w));
}

TEST_F(VoiceMenuRoutingTest, ReadyWithoutReadyAvailableMissesAndIsNotCaptured) {
    m_context.voice_availability = {true, false, true};  // a vote does not offer W
    openAtRoot();
    EventRoute const r = route(down(k_w));
    EXPECT_EQ(countOf<SendPollAction>(r.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(k_w));
}

// --- the voice menu through voiceMenuKeyOf -----------------------------------------------------

TEST_F(VoiceMenuRoutingTest, DefaultBindingsVbsSaysShazbotToTheTeam) {
    openAtRoot();
    (void)route(down(letterKey('B')));
    EXPECT_EQ(m_state.voice_menu, std::optional<std::string>{"VB"});
    EventRoute const s = route(down(letterKey('S')));
    EXPECT_EQ(saidCall(s), std::optional<VoiceCall>{k_vbs_call});
    EXPECT_FALSE(m_state.voice_menu.has_value());
}

TEST_F(VoiceMenuRoutingTest, AReboundGridPositionSaysByItsNewKeyAndTheOldKeyMisses) {
    std::size_t const mid_2 = *ui::voiceGridIndex('S');
    m_bindings.voice_grid[mid_2] = key(letterKey('K'));
    openAtRoot();
    (void)route(down(letterKey('B')));
    EventRoute const k = route(down(letterKey('K')));
    EXPECT_EQ(saidCall(k), std::optional<VoiceCall>{k_vbs_call});
    EXPECT_TRUE(holdsKey(letterKey('K')));

    openAtRoot();
    (void)route(down(letterKey('B')));
    ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{"VB"});
    EventRoute const s = route(down(letterKey('S')));
    EXPECT_EQ(countOf<SayVoiceLine>(s.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(letterKey('S')));
}

TEST_F(VoiceMenuRoutingTest, ADigitKeyOnACapperRoutePageSaysItsTimeStep) {
    m_context.voice_availability.role = PlayerRole::k_capper;
    openAtRoot();
    for (char const letter : {'R', 'W', 'S'}) (void)route(down(letterKey(letter)));
    ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{"VRWS"});
    EventRoute const four = route(down(k_key_4));
    VoiceCall const expected{VoiceLineId::k_grab_route, VoiceAudience::k_team,
                             VoicePlacement::k_radio,   VoiceDirection::k_front,
                             VoiceDirection::k_back,    4};
    EXPECT_EQ(saidCall(four), std::optional<VoiceCall>{expected});
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_TRUE(holdsKey(k_key_4));
}

TEST_F(VoiceMenuRoutingTest, AKeypadDigitOnACapperRoutePageMisses) {
    m_context.voice_availability.role = PlayerRole::k_capper;
    openAtRoot();
    for (char const letter : {'R', 'W', 'S'}) (void)route(down(letterKey(letter)));
    ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{"VRWS"});
    EventRoute const kp = route(down(k_key_kp_4));
    EXPECT_EQ(countOf<SayVoiceLine>(kp.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(k_key_kp_4));
}

TEST_F(VoiceMenuRoutingTest, EscapeClosesADeepPage) {
    m_context.voice_availability.role = PlayerRole::k_capper;
    openAtRoot();
    for (char const letter : {'R', 'W'}) (void)route(down(letterKey(letter)));
    ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{"VRW"});
    EventRoute const esc = route(down(k_key_escape));
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_EQ(countOf<SayVoiceLine>(esc.commands), 0u);
}

TEST_F(VoiceMenuRoutingTest, DefaultBindingsVvsSaysShazbotNearbyPositional) {
    openAtRoot();
    (void)route(down(k_v));  // V is also the Vicinity grid letter
    EXPECT_EQ(m_state.voice_menu, std::optional<std::string>{"VV"});
    EventRoute const s = route(down(letterKey('S')));
    EXPECT_EQ(saidCall(s),
              (std::optional<VoiceCall>{VoiceCall{VoiceLineId::k_shazbot, VoiceAudience::k_nearby,
                                                  VoicePlacement::k_positional}}));
    EXPECT_FALSE(m_state.voice_menu.has_value());
}

TEST_F(VoiceMenuRoutingTest, AKeyOnAPageNoLongerOpenMissesAndCloses) {
    m_context.voice_availability.role = PlayerRole::k_capper;
    openAtRoot();
    for (char const letter : {'R', 'W'}) (void)route(down(letterKey(letter)));
    ASSERT_EQ(m_state.voice_menu, std::optional<std::string>{"VRW"});
    m_context.voice_availability.role = PlayerRole::k_flex;
    EventRoute const four = route(down(k_key_4));
    EXPECT_EQ(countOf<SayVoiceLine>(four.commands), 0u);
    EXPECT_FALSE(m_state.voice_menu.has_value());
    EXPECT_FALSE(holdsKey(k_key_4));
}

TEST_F(VoiceMenuRoutingTest, RWithoutARolePageMissesAtTheRoot) {
    for (std::optional<PlayerRole> const role :
         {std::optional<PlayerRole>{}, std::optional<PlayerRole>{PlayerRole::k_flex}}) {
        m_context.voice_availability.role = role;
        openAtRoot();
        (void)route(down(letterKey('R')));
        EXPECT_FALSE(m_state.voice_menu.has_value());
        EXPECT_FALSE(holdsKey(letterKey('R')));
        (void)route(up(k_v));
    }
}

}  // namespace
}  // namespace unbound::shell
