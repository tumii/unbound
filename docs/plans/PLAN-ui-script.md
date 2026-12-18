# PLAN-ui-script: `--ui-script` drives the client's menus with a smooth, drawn mouse

Status: ready
Pair: normal
Backlog source: docs/backlog/advent-18-spawning.md ("can we capture the menus and the mouse, and a smoothly moving mouse, not one jumping to the buttons?")
Concept sources: none (tooling; no `guidance/` row)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.
Series: `PLAN-RUNWAY-advent-18.md`, piece 4. The live capture plan (piece 5) builds on it. Not at the same time as `PLAN-role-counts` (both edit `src/unbound/app/main.cpp` and `src/unbound/app/BUILD.bazel`).

## Goal

Video 18 shows the spawn funnel, the loadout editor and the in-game hotkeys being used. The scene viewer's menus are frozen fixtures, and replays carry no UI, so neither can show this. After this plan, `./play --ui-script FILE` (local play, `--host` or `--connect`) plays a timed script: the mouse glides with easing, clicks, drags, presses keys and types text, all as real input to the real client. The script's own cursor is drawn into the frame, so a later live capture shows it. The developer's own mouse and keyboard are ignored while the script runs.

## Scope

- In: the script grammar and its parser; a pure player that turns elapsed time into input events and held state; an SDL adapter that injects them into the frame pump, replacing real keyboard and mouse input; `actionLevelsFrom`, so held keys and buttons reach the game's action levels from the injected state; the drawn cursor; the `--ui-script` flag; one checked-in demo script.
- Out: recording frames or audio (piece 5, live capture); the scene viewer; targets by widget name (a follow-up: scripts address window coordinates); waiting on game state (scripts are timed only); gamepad input; any change to how menus behave.

## Current state

- Event pump: `src/unbound/app/frame_pump.hpp` / `.cpp:113` `pumpFrame`: `SDL_PollEvent` into `FramePump::raw` and, index-aligned, `inputs.events` (`toShellEvent`, mouse buttons get `cursor_ray`); then `inputs.mouse_x/y` and `mouse_buttons` from `SDL_GetMouseState`, `mouse_dx/dy` from `SDL_GetRelativeMouseState`, `held_keys` from `SDL_GetKeyboardState` (`FrameInputs`, `src/unbound/shell/frame_inputs.hpp:221-228`). Raw string pointers are valid until the next pump (`frame_pump.hpp:24`).
- Main loop: `src/unbound/app/main.cpp:1675` calls `pumpFrame`; `:1690` `frame.levels = unbound::sampleActions(bindings, WheelNotches{})`; `:1744-1757` forwards each `raw` event whose route says so to `ImGui_ImplSDL3_ProcessEvent` (through `uiScaledMouseEvent`); `:1800` applies relative mouse mode; `:1854` `renderer->beginFrame()`, which runs `ImGui_ImplSDL3_NewFrame` then `ImGui::NewFrame` (`render/renderer3d_impl.cpp:420-425`, `renderer2d_impl.cpp:150-153`). The loop's clock is the steady clock (`main.cpp:1390`); local play and the host run on their own threads on the wall clock (`session/local_session.cpp:381`), so a script runs in real time.
- `src/unbound/input/input_sampler.cpp:22` `sampleActions` reads `SDL_GetKeyboardState` and `SDL_GetMouseState` itself; an action is held when one of its two keys is held or its `mouse_mask` meets the buttons (`input/bindings.hpp:24-34`, keys are SDL scancode values).
- Startup flag errors print one line and `return 2` before any window (`main.cpp:424-437`). `NetConfig` and `parseNetConfig`: `src/unbound/app/cli_args.hpp:37-97`.
- Libraries, as built (MODULE.bazel: imgui 1.92.8; SDL 3.4.14 per `SDL_version.h`):
  - `SDL_GetScancodeFromName` is a case-insensitive scan of a static name table with no init needed (`src/events/SDL_keymap.c:1081-1101`); unknown gives `SDL_SCANCODE_UNKNOWN`. Config bindings use the same names (`app/binding_resolve.cpp:11`).
  - `SDL_GetKeyFromScancode(sc, mod, true)` reads the current keymap (`src/events/SDL_keyboard.c:491-510`), so it needs the initialised keyboard: call it in the running app, not in tests.
  - `SDL_BUTTON_LMASK/MMASK/RMASK` are 1, 2, 4 (`SDL_mouse.h:167-170`).
  - `imgui_impl_sdl3.cpp` accepts a mouse, wheel, text or key event only when its `windowID` is the app window's (`:168-172`, `:390`, `:399`, `:428`, `:436`). Key events go through `event->key.key` and `scancode` and set modifiers from `event->key.mod` (`:438-443`). Text goes in through `io.AddInputCharactersUTF8(event->text.text)` (`:430`).
  - `ImGui_ImplSDL3_UpdateMouseData` (`:666-690`, called from `ImGui_ImplSDL3_NewFrame`): when the app is focused, the OS mouse is outside the window, no button is down and relative mode is off, it queues the OS global mouse position. A script run must therefore re-assert its cursor after `beginFrame`, or the developer's real mouse outside the window would move the UI cursor.

## Design

### Files and targets (all in `//src/unbound/app` unless noted)

- `ui_script.hpp/.cpp`, target `:ui_script`: the grammar, `parseUiScript`, `UiScriptPlayer`. Standard library only; no SDL, no ImGui.
- `ui_script_input.hpp/.cpp`, target `:ui_script_input`: `loadUiScript` (file plus SDL name lookup), `UiScriptInjector` (maps to window coordinates, builds `SDL_Event`s, rewrites a `FramePump`), `drawUiScriptCursor` (ImGui). Deps `:ui_script`, `:frame_pump`, SDL3, imgui.
- `input/input_sampler.hpp/.cpp` (`//src/unbound/input:input`): add the pure `actionLevelsFrom`; `sampleActions` delegates to it.
- `cli_args.hpp/.cpp`: `NetConfig::ui_script_path`.
- `main.cpp`: load, inject, levels, re-assert, cursor, quit.
- `tools/capture/ui_script/funnel_demo.uis`: the demo script (below), with `tools/capture/ui_script/BUILD.bazel` holding `exports_files(["funnel_demo.uis"])` so the `ui_script_input` test can take it as `data`.

### The script language (normative; the parser's doc carries it)

A UTF-8 text file. Lines end with `\n`; a trailing `\r` is dropped. Each line is trimmed of ASCII whitespace; an empty line or one starting with `#` is skipped. A line is a command word and its arguments, separated by runs of ASCII whitespace. Commands run one after another; each starts when the previous one ends. Times are integers in ms.

| command | arguments | duration | effect |
|---|---|---|---|
| `size W H` | W 64..7680, H 64..4320 | 0 | script coordinate space; must be the first command, exactly once |
| `wait MS` | MS 0..600000 | MS | nothing |
| `move X Y MS [linear]` | X 0..W−1, Y 0..H−1, MS 0..600000 | MS | the cursor glides from where it is to (X, Y); eased (smoothstep `3s²−2s³` of the elapsed fraction s) unless `linear`; MS 0 jumps |
| `down [BUTTON]`, `up [BUTTON]` | BUTTON `left`/`middle`/`right`, default `left` | 0 | press / release at the cursor |
| `click [BUTTON]` | | 80 | down at the start, up after `k_ui_script_tap_ms` (80) |
| `drag X Y MS [BUTTON]` | as `move` (eased) | MS | down at the start, eased glide to (X, Y), up at the end |
| `key NAME` | NAME = the rest of the line, an SDL scancode name (`Return`, `Left Shift`, `Y`) | 80 | key down at the start, up after 80 |
| `keydown NAME`, `keyup NAME` | as `key` | 0 | key down / up |
| `type TEXT` | TEXT = the rest of the line after the word and its whitespace, verbatim, non-empty | n × 60 | one text-input event per UTF-8 code point, the i-th (from 0) at start + i × `k_ui_script_type_step_ms` (60); n = code points |
| `look DX DY MS` | DX, DY −100000..100000, MS 1..600000 | MS | relative mouse motion of (DX, DY) counts, spread linearly over MS (mouselook); counts are not scaled to the window |
| `mark TEXT` | TEXT non-empty, the rest of the line | 0 | logs `[ui-script] mark <ms> <TEXT>` |
| `quit` | | 0 | ends the client; nothing may follow |

Rules: the cursor starts at (W / 2, H / 2), integer division. `down` of a held button or `keydown` of a held key is an error, as is `up`/`keyup` of one not held. The player releases whatever is still held when the script ends (buttons left, middle, right, then keys by ascending scancode). Numbers are whole tokens read by `std::from_chars` (an optional leading `-` for DX/DY only, no `+`).

### Mapping and injection

- Script (x, y) maps to window coordinates (SDL points, what mouse events carry) as `x * window_w / W`, `y * window_h / H` (floats), with `window_w/h` from `SDL_GetWindowSize`. A window of another size still works; the script just scales. The start line logs both sizes.
- Each frame, while the script runs (from the first frame after load until the frame it finishes), `UiScriptInjector::inject`:
  1. removes every keyboard, mouse (motion, button, wheel), text-input and text-editing event from `pump->raw` and the same indices from `pump->inputs.events`. Other events (quit, window) stay, so closing the window still works;
  2. appends one `SDL_Event` per player event, in order. Each is converted with `toShellEvent`, and a button event gets `cursor_ray`, as `pumpFrame` does for real ones;
  3. overwrites `inputs.mouse_x/y` with the mapped cursor, `mouse_buttons` with the player's mask, `mouse_dx/dy` with this frame's look counts, and `held_keys` with a `SDL_SCANCODE_COUNT`-long vector of the player's held keys.
- Event fields: every event gets `windowID` = the app window's and `timestamp = SDL_GetTicksNS()`. Motion: `which = 0`, `state` = held mask, `x, y`, `xrel, yrel`. Button: `button` 1/2/3, `down`, `clicks = 1`, `x, y`. Key: `scancode`, `key` = the lookup function's keycode, `mod` = the modifiers of the held keys (Shift, Ctrl, Alt, GUI, left and right), `down`, `repeat = false`. Text: `text` points into the injector's per-frame storage, valid until the next `inject`.
- Order within a frame: for each discrete event at time t, a motion event first moves the cursor to its position at t, if it differs from the last position sent; then the event. After the last discrete event, a motion to the frame-end cursor, if different. Look counts ride on motion events' `xrel/yrel`.
- `main.cpp` then computes `frame.levels = actionLevelsFrom(bindings, frame.held_keys, frame.mouse_buttons, WheelNotches{})` on every frame, scripted or not. Without a script that equals `sampleActions`. After `renderer->beginFrame()`, while the script runs and the window is not in relative mouse mode, it calls `ImGui::GetIO().AddMousePosEvent(cursor_x / ui.scale, cursor_y / ui.scale)`. That defeats the backend's global-mouse fallback: ImGui processes the queued events in order, and this one is the last.
- Cursor: while the script runs and the window is not in relative mouse mode, `drawUiScriptCursor` draws an arrow on `ImGui::GetForegroundDrawList()` as the frame's last UI. Its outline, in logical px from the tip, scaled by nothing (UI logical px already scale with the window): (0,0) (0,16) (4,12) (7,19) (10,18) (7,11) (12,11). White fill `IM_COL32(255,255,255,255)`, a 1 px black outline. `SDL_HideCursor()` when the script starts, `SDL_ShowCursor()` when it finishes.
- Log lines (stdout): `[ui-script] start <path> script <W>x<H> window <w>x<h>`; each `mark`; `[ui-script] finished <ms>`; `[ui-script] quit <ms>`.
- `quit`: on the frame that reaches it, `main` sets `running = false`. A script that ends without `quit` leaves the client running with real input restored.
- Flag rules (checked right after `parseNetConfig`, before any window, each printing its message and `return 2`): `--ui-script` with an empty path gives "--ui-script needs a file". `--ui-script` in a mode other than local play, `--host` or `--connect` (that is with `--replay`, `--capture*`, `--serve`, `--configure`, `--model-shot`) gives "--ui-script needs local play, --host or --connect". A load or parse failure prints `loadUiScript`'s error.

### Public API sketch

```cpp
// src/unbound/app/ui_script.hpp
namespace unbound::app {

/// \brief How long `click` and `key` hold before releasing, ms.
inline constexpr std::int64_t k_ui_script_tap_ms = 80;
/// \brief The gap between two code points of `type`, ms.
inline constexpr std::int64_t k_ui_script_type_step_ms = 60;
/// \brief The longest `wait`, `move`, `drag` or `look`, ms.
inline constexpr std::int64_t k_ui_script_max_step_ms = 600'000;

enum class UiScriptButton : std::uint8_t { k_left, k_middle, k_right };

/// \brief One timed input edge of a script, at `at_ms` from the script's start.
struct UiScriptEdge {
    enum class Kind : std::uint8_t { k_button, k_key, k_text, k_mark, k_quit };
    Kind kind = Kind::k_button;
    std::int64_t at_ms = 0;
    bool down = false;                               ///< k_button, k_key
    UiScriptButton button = UiScriptButton::k_left;  ///< k_button
    int scancode = 0;                                ///< k_key
    std::string text;                                ///< k_text: one code point; k_mark: the text
};

/// \brief One cursor glide: from (x0, y0) at start_ms to (x1, y1) at start_ms + duration_ms.
struct UiScriptGlide {
    std::int64_t start_ms = 0;
    std::int64_t duration_ms = 0;
    float x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool eased = true;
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

/// \brief Parses `text` in the script language; `key_code` maps a key NAME to its scancode,
///   nullopt for an unknown name. Pure given `key_code`. (The coder writes the whole grammar
///   table and rules of Design "The script language" into this header's file comment; code
///   comments never name a plan.)
/// \detail Errors, "line <n>: <message>" with n the 1-based line number:
///   "the script must start with size W H" (n = the first command's line, or 1 for a script
///   with no command); "size may appear only once, first"; "unknown command '<word>'";
///   "<cmd>: wrong number of arguments"; "<cmd>: invalid <width|height|x|y|ms|dx|dy>
///   '<token>'"; "<cmd>: invalid button '<token>'"; "move: invalid ease '<token>'" (only
///   `linear` is accepted) and the same for drag's fifth token being no button;
///   "<cmd>: unknown key '<name>'"; "<cmd>: <left|middle|right|NAME> is already down";
///   "<cmd>: <left|middle|right|NAME> is not down"; "nothing may follow quit".
///   Timeline: as the grammar's duration column; `drag` adds a down edge at its start, a glide
///   and an up edge at its end; `click`/`key` add a down at the start and an up 80 ms later;
///   `type` adds one k_text edge per code point; held buttons and keys at the end get up edges
///   at length_ms (buttons left, middle, right, then keys by ascending scancode); `quit` adds a
///   k_quit edge.
[[nodiscard]] UiScriptParse parseUiScript(
    std::string_view text, std::function<std::optional<int>(std::string_view)> const& key_code);

/// \brief What one frame of a script does.
struct UiScriptFrame {
    float cursor_x = 0, cursor_y = 0;  ///< script space, at the frame's time
    float look_dx = 0, look_dy = 0;    ///< look counts of (previous time, this time]
    /// Edges with at_ms in (previous time, this time] (the first frame: [0, this time]), each
    /// with the cursor position at its own at_ms, in time order.
    struct Timed {
        UiScriptEdge edge;
        float x = 0, y = 0;
    };
    std::vector<Timed> edges;
    std::uint32_t buttons = 0;   ///< held after this frame: bit 0 left, 1 middle, 2 right
    std::vector<int> held_keys;  ///< held after this frame, ascending scancodes
    bool quit = false;           ///< a k_quit edge is in `edges`
    bool finished = false;       ///< this time >= length_ms
};

/// \brief Plays a script against elapsed time.
class UiScriptPlayer {
public:
    explicit UiScriptPlayer(UiScript script);
    /// \brief The frame at `elapsed_ms` since the script's start.
    /// \pre elapsed_ms >= 0 and >= the previous call's (assert).
    /// \detail Cursor at t: the glide whose span holds t, at fraction s = (t - start) /
    ///   duration, eased by 3s^2 - 2s^3 unless linear; between glides the last glide's end
    ///   (the start (W/2, H/2) before the first). Look: the sum over looks of each one's share
    ///   of (previous, this] at a constant rate. After the frame that finishes, every later call
    ///   returns no edges, zero look, the final cursor and finished true.
    [[nodiscard]] UiScriptFrame advance(std::int64_t elapsed_ms);
};

}  // namespace unbound::app
```

```cpp
// src/unbound/app/ui_script_input.hpp
namespace unbound::app {

/// \brief Reads and parses the script at `path` with SDL_GetScancodeFromName as the key lookup
///   (SDL_SCANCODE_UNKNOWN = unknown). Errors: "--ui-script: cannot read <path>" when the file
///   cannot be read; "--ui-script: <path>: <parse error>" otherwise.
[[nodiscard]] UiScriptParse loadUiScript(std::string const& path);

/// \brief (x, y) of a W x H script in a window of window_w x window_h points:
///   (x * window_w / W, y * window_h / H). Pure.
/// \pre W > 0, H > 0.
[[nodiscard]] std::pair<float, float> uiScriptToWindow(float x, float y, int W, int H,
                                                       int window_w, int window_h);

/// \brief Whether `event` is real keyboard, mouse, text-input or text-editing input, which a
///   running script replaces. Pure.
[[nodiscard]] bool isUiScriptReplacedEvent(SDL_Event const& event);

/// \brief The window a frame is injected into.
struct UiScriptWindow {
    SDL_WindowID id = 0;
    int width = 0;   ///< SDL_GetWindowSize, points
    int height = 0;
};

/// \brief Turns a running script into each frame's input.
class UiScriptInjector {
public:
    /// \param key_of the keycode for a scancode; the app passes
    ///   SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, true).
    UiScriptInjector(UiScript script, std::function<SDL_Keycode(SDL_Scancode)> key_of);
    /// \brief Advances the script to `now_ns` (its start is the first call's `now_ns`) and
    ///   rewrites `pump` as Design "Mapping and injection" says: replaced events removed from raw
    ///   and inputs.events alike (indices stay aligned), the frame's events appended in order
    ///   with their shell twins (button twins with cursor_ray(x, y)), and mouse_x/y,
    ///   mouse_buttons (SDL masks 1/2/4), mouse_dx/dy and held_keys (size SDL_SCANCODE_COUNT)
    ///   overwritten. Returns the player's frame. Does nothing to `pump` once finished() was
    ///   true before the call.
    /// \pre now_ns never decreases between calls; `pump` came from pumpFrame this frame.
    UiScriptFrame inject(std::int64_t now_ns, UiScriptWindow const& window, FramePump* pump,
                         WorldPicker const& pick_world, CursorRayer const& cursor_ray);
    /// \brief True from construction until the frame whose UiScriptFrame was finished.
    [[nodiscard]] bool running() const;
    /// \brief The last mapped cursor, window points.
    [[nodiscard]] std::pair<float, float> cursorWindow() const;
};

/// \brief Draws the script cursor (Design's arrow) with its tip at `tip` (UI logical px) on
///   `draw_list`. ImGui; not unit-tested.
void drawUiScriptCursor(ImDrawList* draw_list, ImVec2 tip);

}  // namespace unbound::app
```

```cpp
// src/unbound/input/input_sampler.hpp
/// \brief The action levels of `held_keys` (indexed by SDL scancode; an index past its end is
///   not held) and `mouse_buttons` (SDL_BUTTON_*MASK bits), then ORs in `notches` (see
///   applyWheelNotches): an action is held when either of its keys is held or its mouse_mask
///   meets mouse_buttons. Pure. sampleActions is this over SDL's live state.
[[nodiscard]] ActionLevels actionLevelsFrom(InputBindings const& bindings,
                                            std::span<bool const> held_keys,
                                            std::uint32_t mouse_buttons, WheelNotches notches);
```

`std::vector<bool>` (the type of `FrameInputs::held_keys`) cannot give a `span<bool const>`. The coder either takes `std::vector<bool> const&` in place of the span (and says so in the doc) or changes nothing else; the contract is the same.

`cli_args.hpp`: `NetConfig` gains `/// --ui-script: the script a run plays (app/ui_script_input.hpp); nullopt when absent, "" for a trailing flag with no value. std::optional<std::string> ui_script_path;` and `parseNetConfig`'s doc gains: "`--ui-script` consumes the following argv entry into ui_script_path (a trailing flag stores ""); it sets no other field and does not set explicit_mode."

### The demo script

`tools/capture/ui_script/funnel_demo.uis`, checked in verbatim. Coordinates are a 1920x1080 window at `ui_scale_percent = 100` (UI scale 1.25, logical 1536 x 864, `render/ui_scale.hpp:36`). They come from `funnelColumnLayout` (`ui/funnel_panels.hpp:331`; column 320 wide, 16 from the top-right, panel padding 8, row gap 4, item spacing 8): team 1 button centre logical (1382, 42), team 2 (1382, 82), AUTO (1300, 118), loadout row 8 "Clear" (1333, 387), times 1.25.

```
# --ui-script demo: the spawn funnel of a two-team mode without roles (tdm or ftdm),
# 1920x1080 window, ui_scale_percent 100.
size 1920 1080
wait 1500
mark hover-teams
move 1727 52 900
wait 700
move 1727 102 500
wait 700
mark auto
move 1625 147 600
click
wait 900
mark loadout-clear
move 1666 484 900
click
wait 900
mark spawn-drag
move 760 560 1200
drag 960 500 900
wait 1200
mark chat
key Y
type gl hf
key Return
wait 2000
quit
```

### Blast radius

| header | target | rdeps |
|---|---|---|
| `app/ui_script.hpp` (new) | `//src/unbound/app:ui_script` | new leaf |
| `app/ui_script_input.hpp` (new) | `//src/unbound/app:ui_script_input` | new leaf |
| `input/input_sampler.hpp` | `//src/unbound/input:input` | 10 |
| `app/cli_args.hpp` | `//src/unbound/app:cli_args` | 15 |

`main.cpp` belongs to the `main` binary. Size: 12 files (4 new sources, `input_sampler.hpp/.cpp`, `cli_args.hpp/.cpp`, `main.cpp`, `app/BUILD.bazel`, the demo script and its BUILD), modules app and input (plus the demo under tools), about 110 coder turns.

### Derived data

None. No sim, wire, snapshot, config or map change; KEYS.md is unchanged (a script uses existing bindings).

## Acceptance criteria

- `parseUiScript`, `UiScriptPlayer`, `uiScriptToWindow`, `isUiScriptReplacedEvent`, `UiScriptInjector` and `actionLevelsFrom` exist as sketched; `sampleActions` calls `actionLevelsFrom`; `main.cpp` sets `frame.levels` from `actionLevelsFrom` over `frame.held_keys` and `frame.mouse_buttons`.
- `main.cpp` rejects the flag cases of Design with the exact messages and exit 2, before any window is created.
- While a script runs, `main.cpp` injects after `pumpFrame` and before `stepShell`, re-asserts the cursor after `beginFrame` (not in relative mode), draws the cursor (not in relative mode), and ends the run on `quit`.
- `tools/capture/ui_script/funnel_demo.uis` exists verbatim and `parseUiScript` accepts it with an SDL-name lookup (a test reads it through `loadUiScript`).
- `python3 scripts/unused_deps.py --check` and `scripts/dependency-graph.sh --check` pass.

## Test contract

- `parseUiScript` (fake key table, e.g. {"Y": 28, "Return": 40, "Left Shift": 225}):
  - accepts: every command once in a valid script; comments, blank lines, CRLF line ends, extra whitespace between tokens; `key Left Shift` (a name with a space); `type` text with spaces and a multi-byte code point ("ä" is one edge).
  - timeline: `move` then `click` gives a down at the move's end and an up 80 ms later; `type abc` gives three k_text edges 60 ms apart and lasts 180 ms; `drag` gives down, glide, up; length_ms is the sum of durations; held-at-end releases at length_ms in the documented order.
  - boundaries: `size 64 64` and `size 7680 4320` accepted, 63 and 7681 rejected; `move` X = W−1 accepted, X = W rejected; MS 600000 accepted, 600001 rejected; `look` DX −100000 accepted, −100001 rejected; `look ... 0` rejected (MS ≥ 1).
  - errors: one case per message in the doc, asserting the full "line <n>: ..." text.
- `UiScriptPlayer::advance`: eased glide: cursor at 0 %, 50 % (exact midpoint), 100 % of the span and one ms before the end strictly short of the target; linear glide at 25 % is a quarter of the way; edges are emitted exactly once across frames whatever the frame steps (1 ms, 16 ms, one big step over the whole script); an edge's x/y is the cursor at its own at_ms; `look` counts over any partition of its span sum to (DX, DY) within 1e-3; `quit` frame has quit true; after finishing, calls return no edges and finished true.
- `uiScriptToWindow`: identity at equal sizes; half at a half-size window; corners map to corners.
- `isUiScriptReplacedEvent`: true for key down/up, mouse motion/button/wheel, text input, text editing; false for quit and window events.
- `UiScriptInjector::inject` (no SDL video needed: a fake `key_of`, a `UiScriptWindow` with an id, a hand-built `FramePump` holding one real key event, one real motion event and one quit event): after inject the real key and motion are gone and quit stays; raw and inputs.events have equal length and matching kinds; a scripted click appears as a motion to the cursor then a button down (window id set, clicks 1); held_keys has size SDL_SCANCODE_COUNT with the held key set; mouse_buttons uses masks 1/2/4; text events' pointers read the code point; after finish a further inject leaves the pump untouched.
- `actionLevelsFrom`: a key binding held through either slot; a mouse binding held through its mask; a key index past held_keys' end is not held; notches OR in as `applyWheelNotches` does; for the same state it equals what `sampleActions` would return (assert on the pure function only).
- Smoke: `loadUiScript("tools/capture/ui_script/funnel_demo.uis")` parses (path read through the test's runfiles: the test target gets the file in `data`), and a player advanced in 16 ms steps to the end yields, in order, the down/up pairs of the two clicks, the drag's down and up, the Y and Return taps and the text "gl hf" as five code points, then quit.
- Not tested: ImGui drawing of the cursor, the `AddMousePosEvent` re-assertion, `SDL_HideCursor`, wall-clock pacing.

## Playtest steps

- P-SHELL-12 UI script demo (`./play --ui-script tools/capture/ui_script/funnel_demo.uis` with `window_mode = windowed`, `window_width = 1920`, `window_height = 1080`, `ui_scale_percent = 100`, server config `game_mode = tdm` on `ubd_drop`, `bots 7`). Do not touch mouse or keyboard after the window opens.
  - Correct: a white arrow glides (no jumps, slowing in and out) to the first team button, then the second, and each lights its zones while hovered. It clicks AUTO, then the "Clear" loadout row, which glows. It glides onto the map and drags a spawn arrow (or the map shows the refusal veil if that spot is outside the zone). The chat field opens, "gl hf" appears letter by letter and is sent. The client then closes by itself. The OS cursor is never visible over the window. The terminal shows `[ui-script] start ...`, five `mark` lines and `[ui-script] quit ...`.
  - Wrong: the arrow jumps, a click misses its button, moving the real mouse during the run moves the arrow or hovers buttons, or the chat text arrives all at once.
  - Over-corrected: real input stays dead after a script that ends without `quit` (edit a copy without its last line: after the script the real mouse and keyboard work again).
- P-SHELL-13 UI script in game (`./play`, local play, any map, 1280x720 windowed): a copy of the demo script with `size 1920 1080` kept. Correct: everything lands on the same controls, scaled to the smaller window. Then append before `quit`: `wait 5000`, `keydown W`, `wait 1500`, `keyup W`, `look 400 0 1000`. The body walks forward for 1.5 s, then turns right smoothly. Wrong: no movement (held keys not reaching the game), or a turn in one step.

Supersedes no step.

## Sequencing

1. `input/input_sampler.hpp/.cpp`: `actionLevelsFrom`, `sampleActions` delegating. `bazel test //src/unbound/input/...`.
2. `app/ui_script.hpp/.cpp` and `:ui_script` in `app/BUILD.bazel`. Builds alone.
3. `app/ui_script_input.hpp/.cpp` and `:ui_script_input`. `bazel build //src/unbound/app:ui_script_input`.
4. `app/cli_args.hpp/.cpp`: `ui_script_path`. `bazel test //src/unbound/app:cli_args_test` (existing).
5. `app/main.cpp`: flag checks, load, `frame.levels` from `actionLevelsFrom` (also without a script), inject, re-assert, cursor, hide/show, quit; the `main` binary's deps. `bazel build //src/unbound/app:main`.
6. `tools/capture/ui_script/funnel_demo.uis` and its `BUILD.bazel` (`exports_files`). Then `tools/run_tests.sh`.

Not in parallel with `PLAN-role-counts` (`main.cpp`, `app/BUILD.bazel`). Parallel with the two own-team spawn plans.

## Out of scope / follow-ups

- Live capture of a script run (frames and audio), runway piece 5.
- Named targets (`move @team:2`), resolved from the widgets drawn last frame, so scripts survive layout changes.
- Waiting on game state (`waitfor phase live`) instead of fixed waits.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan (ImGui 1.92.8, SDL 3.4.14 sources in the Bazel repository cache).
- [x] Geometric, manoeuvre or search premises carry a probe result: none here; the demo's coordinates are derived from the layout functions, and P-SHELL-12 checks them by eye.
- [x] Playtest steps hold only what a human must see, in absolute terms, and name the steps they supersede.
- [x] Playtest and issue IDs are free or exist; no scene shots; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md (app depends on everything; input unchanged).
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
