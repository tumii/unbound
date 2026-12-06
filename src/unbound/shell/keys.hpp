/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/ui/voice_grid.hpp"

namespace unbound::shell {

/// \brief An SDL-free key code: numerically an SDL_Scancode (the app's SDL boundary
///   static_asserts each named constant below against SDL).
using KeyCode = std::uint32_t;

/// \brief No key; never matches a binding slot.
inline constexpr KeyCode k_key_unknown = 0;

/// \brief The letter keys the free fly reads (SDL_SCANCODE_A, C, D, E, Q, S, W).
inline constexpr KeyCode k_key_a = 4;
inline constexpr KeyCode k_key_c = 6;
inline constexpr KeyCode k_key_d = 7;
inline constexpr KeyCode k_key_e = 8;
inline constexpr KeyCode k_key_q = 20;
inline constexpr KeyCode k_key_s = 22;
inline constexpr KeyCode k_key_w = 26;
/// \brief The vote keys the voice menu reads (SDL_SCANCODE_Y, SDL_SCANCODE_N).
inline constexpr KeyCode k_key_y = 28;
inline constexpr KeyCode k_key_n = 17;
/// \brief Space (SDL_SCANCODE_SPACE).
inline constexpr KeyCode k_key_space = 44;
/// \brief The letter-row digit keys 1 .. 9 (SDL_SCANCODE_1 .. SDL_SCANCODE_9, consecutive).
inline constexpr KeyCode k_key_1 = 30;
inline constexpr KeyCode k_key_2 = 31;
inline constexpr KeyCode k_key_3 = 32;
inline constexpr KeyCode k_key_4 = 33;
inline constexpr KeyCode k_key_5 = 34;
inline constexpr KeyCode k_key_6 = 35;
inline constexpr KeyCode k_key_7 = 36;
inline constexpr KeyCode k_key_8 = 37;
inline constexpr KeyCode k_key_9 = 38;
/// \brief The letter-row digit key 0 (SDL_SCANCODE_0, right after SDL_SCANCODE_9).
inline constexpr KeyCode k_key_0 = 39;
/// \brief Return (SDL_SCANCODE_RETURN).
inline constexpr KeyCode k_key_return = 40;
/// \brief Escape (SDL_SCANCODE_ESCAPE).
inline constexpr KeyCode k_key_escape = 41;
/// \brief Tab (SDL_SCANCODE_TAB), held for the scoreboard.
inline constexpr KeyCode k_key_tab = 43;
/// \brief The function keys F1 .. F11 the shell reads (SDL_SCANCODE_F1 .. F11, consecutive).
inline constexpr KeyCode k_key_f1 = 58;
inline constexpr KeyCode k_key_f3 = 60;
inline constexpr KeyCode k_key_f5 = 62;
inline constexpr KeyCode k_key_f8 = 65;
inline constexpr KeyCode k_key_f9 = 66;
inline constexpr KeyCode k_key_f10 = 67;
inline constexpr KeyCode k_key_f11 = 68;
/// \brief Home (SDL_SCANCODE_HOME).
inline constexpr KeyCode k_key_home = 74;
/// \brief End (SDL_SCANCODE_END).
inline constexpr KeyCode k_key_end = 77;
/// \brief Right arrow (SDL_SCANCODE_RIGHT).
inline constexpr KeyCode k_key_right = 79;
/// \brief Left arrow (SDL_SCANCODE_LEFT).
inline constexpr KeyCode k_key_left = 80;
/// \brief Keypad Enter (SDL_SCANCODE_KP_ENTER).
inline constexpr KeyCode k_key_kp_enter = 88;
/// \brief The keypad digit keys 1 .. 9 (SDL_SCANCODE_KP_1 .. SDL_SCANCODE_KP_9, consecutive).
inline constexpr KeyCode k_key_kp_1 = 89;
inline constexpr KeyCode k_key_kp_2 = 90;
inline constexpr KeyCode k_key_kp_3 = 91;
inline constexpr KeyCode k_key_kp_4 = 92;
inline constexpr KeyCode k_key_kp_5 = 93;
inline constexpr KeyCode k_key_kp_6 = 94;
inline constexpr KeyCode k_key_kp_7 = 95;
inline constexpr KeyCode k_key_kp_8 = 96;
inline constexpr KeyCode k_key_kp_9 = 97;
/// \brief The modifier keys (SDL_SCANCODE_LSHIFT, LALT, RSHIFT, RALT).
inline constexpr KeyCode k_key_lshift = 225;
inline constexpr KeyCode k_key_lalt = 226;
inline constexpr KeyCode k_key_rshift = 229;
inline constexpr KeyCode k_key_ralt = 230;

/// \brief Modifier bits of a key event (SDL_KMOD_* values).
using KeyMods = std::uint16_t;
/// \brief Either shift key held (SDL_KMOD_SHIFT).
inline constexpr KeyMods k_mod_shift = 0x0003;
/// \brief Either ctrl key held (SDL_KMOD_CTRL).
inline constexpr KeyMods k_mod_ctrl = 0x00c0;
/// \brief Either alt key held (SDL_KMOD_ALT).
inline constexpr KeyMods k_mod_alt = 0x0300;
/// \brief Either GUI key held (SDL_KMOD_GUI).
inline constexpr KeyMods k_mod_gui = 0x0c00;

/// \brief A mouse button (SDL_BUTTON_* values: left 1, middle 2, right 3, X1 4, X2 5).
using MouseButton = std::uint8_t;
/// \brief No button; never matches a binding mask.
inline constexpr MouseButton k_button_none = 0;
inline constexpr MouseButton k_button_left = 1;
inline constexpr MouseButton k_button_middle = 2;
inline constexpr MouseButton k_button_right = 3;
inline constexpr MouseButton k_button_x1 = 4;
inline constexpr MouseButton k_button_x2 = 5;

/// \brief The mask bit of `button` (SDL_BUTTON_MASK: bit `button - 1`) for buttons 1 .. 32; 0 for
///   k_button_none and for any button above 32, which has no bit in a 32-bit mask.
[[nodiscard]] constexpr std::uint32_t buttonMask(MouseButton button) {
    return button == k_button_none || button > 32u ? 0u : (1u << (button - 1u));
}

/// \brief One shell binding resolved to codes: two key slots and a mouse-button mask.
struct ResolvedKey {
    std::array<KeyCode, 2> keys{k_key_unknown, k_key_unknown};
    std::uint32_t mouse_mask = 0;
};

/// \brief Whether `key` is one of the binding's two slots.
/// \detail k_key_unknown never matches, even an unbound (also k_key_unknown) slot.
[[nodiscard]] bool matches(ResolvedKey const& binding, KeyCode key);

/// \brief Whether `button`'s mask bit (buttonMask) is in the binding's mouse mask.
/// \detail k_button_none and any button above 32 never match (buttonMask gives them no bit).
[[nodiscard]] bool matchesButton(ResolvedKey const& binding, MouseButton button);

/// \brief Every non-gameplay binding the shell matches, one ResolvedKey each, named after its
///   GameConfig field minus the `bind_` prefix; `loadout[i]` is `bind_loadout_<i + 1>` and
///   `voice_grid[i]` is the voice-grid binding at grid index i.
/// \detail The gameplay bindings (movement, weapons, FOV, trajectory preview, marker laser) are
///   levels sampled through InputBindings (input/bindings.hpp), not shell keys.
struct ShellBindings {
    ResolvedKey open_menu;
    ResolvedKey loadout_screen;
    ResolvedKey match_summary;
    ResolvedKey chat;
    ResolvedKey chat_team;
    ResolvedKey voice_menu;
    ResolvedKey respawn;
    ResolvedKey map;
    ResolvedKey toggle_view;
    ResolvedKey view_first;
    ResolvedKey view_third_1;
    ResolvedKey view_third_2;
    ResolvedKey view_third_3;
    ResolvedKey toggle_slice_view;
    ResolvedKey screenshot;
    ResolvedKey time_faster;
    ResolvedKey time_slower;
    ResolvedKey time_reset;
    ResolvedKey time_pause;
    ResolvedKey replay_record;
    ResolvedKey replay_save_ring;
    ResolvedKey replay_back;
    ResolvedKey replay_forward;
    ResolvedKey replay_start;
    ResolvedKey replay_end;
    ResolvedKey spec_next_team_1;
    ResolvedKey spec_next_team_2;
    ResolvedKey spec_prev_team_1;
    ResolvedKey spec_prev_team_2;
    ResolvedKey spec_top_view;
    ResolvedKey spec_first_person;
    ResolvedKey spec_third_person;
    ResolvedKey spec_freelook;
    ResolvedKey spec_toggle_free;
    ResolvedKey spec_next;
    ResolvedKey spec_slower;       ///< bind_spec_slower: playback 5 % slower
    ResolvedKey spec_faster;       ///< bind_spec_faster: playback 5 % faster
    ResolvedKey spec_pause;        ///< bind_spec_pause: pause / resume playback
    ResolvedKey spec_speed_reset;  ///< bind_spec_speed_reset: playback at 100 %, playing
    ResolvedKey spec_hud;          ///< bind_spec_hud: hide / show the spectator's HUD
    ResolvedKey spec_fly_boost;    ///< bind_spec_fly_boost: free-fly boost
    std::array<ResolvedKey, 9> loadout{};
    /// \brief bind_voice_top_1..5, bind_voice_mid_1..5, bind_voice_bot_1..5 at grid index
    ///   row * 5 + column (top_<c> at c - 1, mid_<c> at 4 + c, bot_<c> at 9 + c).
    std::array<ResolvedKey, ui::k_voice_grid_size> voice_grid{};
};

/// \brief The voice menu's canonical key for `key`: a grid letter, a digit, 'Y' or 'N'. Pure.
/// \detail In this order: ui::k_voice_grid_letters[i] for the lowest i with
///   matches(grid[i], key); else '1'..'9' for k_key_1..k_key_9 and '0' for k_key_0 (fixed, not
///   bindable); else 'Y' for k_key_y and 'N' for k_key_n (fixed vote keys); else nullopt (every
///   other key, k_key_unknown included). Mouse buttons are not keys: a grid binding's mouse_mask
///   is ignored, so a binding with only a mouse mask matches no key. A key bound to a grid
///   position yields that position's letter even when it is also a digit, Y or N; a key bound to
///   several positions yields the letter of the lowest index.
[[nodiscard]] std::optional<char> voiceMenuKeyOf(
    KeyCode key, std::array<ResolvedKey, ui::k_voice_grid_size> const& grid);

}  // namespace unbound::shell
