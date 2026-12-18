/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The UI script language: a timed list of mouse, key and text input that `--ui-script FILE`
// plays into the client as if a person sat at it.
//
// A UTF-8 text file. Lines end with `\n`; a trailing `\r` is dropped. Each line is trimmed of
// ASCII whitespace; an empty line or one starting with `#` is skipped. A line is a command word
// and its arguments, separated by runs of ASCII whitespace. Commands run one after another; each
// starts when the previous one ends. Times are integers in ms.
//
// clang-format off
// Commands (arguments; duration; effect):
//   size W H              W 64..7680, H 64..4320; 0 ms.
//                         The script coordinate space; must be the first command, exactly once.
//   wait MS               MS 0..600000; MS.
//                         Nothing.
//   move X Y MS [linear]  X 0..W-1, Y 0..H-1, MS 0..600000; MS.
//                         The cursor glides from where it is to (X, Y), eased (smoothstep
//                         3s^2 - 2s^3 of the elapsed fraction s) unless `linear`; MS 0 jumps.
//   down [BUTTON]         BUTTON left, middle or right, default left; 0 ms.
//                         Press at the cursor.
//   up [BUTTON]           as down; 0 ms.
//                         Release at the cursor.
//   click [BUTTON]        as down; k_ui_script_tap_ms (80).
//                         Down at the start, up after k_ui_script_tap_ms.
//   drag X Y MS [BUTTON]  as move and down; MS.
//                         Down at the start, eased glide to (X, Y), up at the end.
//   key NAME              NAME = the rest of the line, an SDL scancode name (`Return`,
//                         `Left Shift`, `Y`); 80 ms.
//                         Key down at the start, up after 80 ms.
//   keydown NAME          as key; 0 ms.
//                         Key down.
//   keyup NAME            as key; 0 ms.
//                         Key up.
//   type TEXT             TEXT = the rest of the line after the word and its whitespace,
//                         verbatim, non-empty; n x k_ui_script_type_step_ms (60), n = code points.
//                         One text-input event per UTF-8 code point, the i-th (from 0) at
//                         start + i x k_ui_script_type_step_ms.
//   look DX DY MS         DX, DY -100000..100000, MS 1..600000; MS.
//                         Relative mouse motion of (DX, DY) counts, spread linearly over MS
//                         (mouselook); counts are not scaled to the window.
//   mark TEXT             TEXT non-empty, the rest of the line; 0 ms.
//                         Logs `[ui-script] mark <ms> <TEXT>`, ms in script time.
//   quit                  no arguments; 0 ms.
//                         Ends the client; nothing may follow.
// clang-format on
//
// The cursor starts at (W / 2, H / 2), integer division. `down` of a held button or `keydown` of
// a held key is an error, as is `up`/`keyup` of one not held (and `click`, `drag` or `key` of a
// held one). Whatever is still held when the script ends is released at its end (buttons left,
// middle, right, then keys by ascending scancode). Numbers are whole tokens of decimal digits
// (an optional leading `-` for DX/DY only, no `+`).
namespace unbound::app {

/// \brief How long `click` and `key` hold before releasing, ms.
inline constexpr std::int64_t k_ui_script_tap_ms = 80;
/// \brief The gap between two code points of `type`, ms.
inline constexpr std::int64_t k_ui_script_type_step_ms = 60;
/// \brief The longest `wait`, `move`, `drag` or `look`, ms.
inline constexpr std::int64_t k_ui_script_max_step_ms = 600'000;

/// \brief A mouse button a script presses.
enum class UiScriptButton : std::uint8_t { k_left, k_middle, k_right };

/// \brief One timed input edge of a script, at `at_ms` from the script's start.
struct UiScriptEdge {
    /// \brief What the edge does.
    enum class Kind : std::uint8_t { k_button, k_key, k_text, k_mark, k_quit };
    Kind kind = Kind::k_button;
    std::int64_t at_ms = 0;
    bool down = false;                               ///< k_button, k_key: press (true) or release
    UiScriptButton button = UiScriptButton::k_left;  ///< k_button
    int scancode = 0;                                ///< k_key
    std::string text;                                ///< k_text: one code point; k_mark: the text
};

/// \brief One cursor glide: from (x0, y0) at start_ms to (x1, y1) at start_ms + duration_ms.
struct UiScriptGlide {
    std::int64_t start_ms = 0;
    std::int64_t duration_ms = 0;  ///< 0 jumps to (x1, y1) at start_ms
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool eased = true;  ///< smoothstep of the elapsed fraction; false: linear
};

/// \brief One look: (dx, dy) counts spread linearly over [start_ms, start_ms + duration_ms).
struct UiScriptLook {
    std::int64_t start_ms = 0;
    std::int64_t duration_ms = 1;
    float dx = 0, dy = 0;
};

/// \brief A parsed script: its coordinate space and its timeline, each list in time order (ties
///   in line order); length_ms is the end of the last command.
struct UiScript {
    int width = 0;
    int height = 0;
    std::vector<UiScriptEdge> edges;
    std::vector<UiScriptGlide> glides;
    std::vector<UiScriptLook> looks;
    std::int64_t length_ms = 0;
};

/// \brief parseUiScript's result: script exactly when error is empty.
struct UiScriptParse {
    std::optional<UiScript> script;
    std::string error;
};

/// \brief Parses `text` in the script language of this file's comment; `key_code` maps a key
///   NAME to its scancode, nullopt for an unknown name. Pure given `key_code`.
/// \detail Errors, "line <n>: <message>" with n the 1-based line number:
///   "the script must start with size W H" (n = the first command's line, or 1 for a script
///   with no command); "size may appear only once, first"; "unknown command '<word>'";
///   "<cmd>: wrong number of arguments" (also an empty NAME or TEXT); "<cmd>: invalid
///   <width|height|x|y|ms|dx|dy> '<token>'" (not a number, or out of its range);
///   "<cmd>: invalid button '<token>'"; "move: invalid ease '<token>'" (only `linear` is
///   accepted; drag's fifth token being no button is "drag: invalid button '<token>'");
///   "<cmd>: unknown key '<name>'"; "<cmd>: <left|middle|right|NAME> is already down" (down,
///   click, drag, keydown, key); "<cmd>: <left|middle|right|NAME> is not down" (up, keyup);
///   "nothing may follow quit". NAME in a message is the name as written. The first error ends
///   the parse.
///   Timeline: as the grammar's duration column; `move` adds a glide from the cursor (duration
///   0 for MS 0); `drag` adds a down edge at its start, a glide and an up edge at its end;
///   `click`/`key` add a down at the start and an up k_ui_script_tap_ms later; `type` adds one
///   k_text edge per code point; `look` adds a UiScriptLook; `mark` a k_mark edge; held buttons
///   and keys at the end get up edges at length_ms (buttons left, middle, right, then keys by
///   ascending scancode), before a `quit`'s k_quit edge, which is the last edge.
[[nodiscard]] UiScriptParse parseUiScript(
    std::string_view text, std::function<std::optional<int>(std::string_view)> const& key_code);

/// \brief What one frame of a script does.
struct UiScriptFrame {
    float cursor_x = 0, cursor_y = 0;  ///< script space, at the frame's time
    float look_dx = 0, look_dy = 0;    ///< look counts of (previous time, this time]
    /// \brief One edge of the frame with the cursor position at its own at_ms.
    struct Timed {
        UiScriptEdge edge;
        float x = 0, y = 0;
    };
    /// Edges with at_ms in (previous time, this time] (the first frame: [0, this time]), in time
    /// order.
    std::vector<Timed> edges;
    std::uint32_t buttons = 0;   ///< held after this frame: bit 0 left, 1 middle, 2 right
    std::vector<int> held_keys;  ///< held after this frame, ascending scancodes
    bool quit = false;           ///< a k_quit edge is in `edges`
    bool finished = false;       ///< this time >= length_ms
};

/// \brief Plays a script against elapsed time.
class UiScriptPlayer {
   public:
    /// \brief A player at the script's start: no frame played, nothing held, the cursor at
    ///   (width / 2, height / 2).
    explicit UiScriptPlayer(UiScript script);
    /// \brief The frame at `elapsed_ms` since the script's start.
    /// \pre elapsed_ms >= 0 and >= the previous call's (assert).
    /// \detail Cursor at t: the glide whose span holds t, at fraction s = (t - start) /
    ///   duration, eased by 3s^2 - 2s^3 unless linear (a glide of duration 0 is at its end from
    ///   its start on); between glides the last glide's end (the start (W/2, H/2) before the
    ///   first). Look: the sum over looks of each one's share of (previous, this] (the first
    ///   frame: [0, this]) at a constant rate. Buttons and held keys follow the frame's edges.
    ///   After the frame that finishes, every later call returns no edges, zero look, the final
    ///   cursor, nothing held and finished true.
    [[nodiscard]] UiScriptFrame advance(std::int64_t elapsed_ms);

    /// \brief The script being played.
    [[nodiscard]] UiScript const& script() const { return m_script; }

   private:
    /// \brief The cursor at `t_ms`, as advance's detail says.
    [[nodiscard]] std::pair<float, float> cursorAt(std::int64_t t_ms) const;

    UiScript m_script;
    std::optional<std::int64_t> m_previous_ms;
    std::size_t m_next_edge = 0;
    std::uint32_t m_buttons = 0;
    std::vector<int> m_held_keys;
    bool m_done = false;
};

}  // namespace unbound::app
