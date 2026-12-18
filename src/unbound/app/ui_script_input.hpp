/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>
#include <imgui.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/app/frame_pump.hpp"
#include "src/unbound/app/ui_script.hpp"

// The SDL edge of a UI script: loads it with SDL's key names, turns each frame of it into SDL
// events and pump-time state that replace the real keyboard and mouse, and draws its cursor.
namespace unbound::app {

/// \brief Reads and parses the script at `path` with SDL_GetScancodeFromName as the key lookup
///   (SDL_SCANCODE_UNKNOWN = unknown). Errors: "--ui-script: cannot read <path>" when the file
///   cannot be read; "--ui-script: <path>: <parse error>" otherwise.
/// \detail Needs no SDL initialisation.
[[nodiscard]] UiScriptParse loadUiScript(std::string const& path);

/// \brief (x, y) of a W x H script in a window of window_w x window_h points:
///   (x * window_w / W, y * window_h / H). Pure.
/// \pre W > 0, H > 0.
[[nodiscard]] std::pair<float, float> uiScriptToWindow(float x, float y, int w, int h, int window_w,
                                                       int window_h);

/// \brief Whether `event` is real keyboard, mouse, text-input or text-editing input, which a
///   running script replaces: key down/up, mouse motion, mouse button down/up, mouse wheel, text
///   input, text editing. Every other event (quit, window, ...) is false. Pure.
[[nodiscard]] bool isUiScriptReplacedEvent(SDL_Event const& event);

/// \brief The window a frame is injected into.
struct UiScriptWindow {
    SDL_WindowID id = 0;
    int width = 0;  ///< SDL_GetWindowSize, points
    int height = 0;
};

/// \brief Turns a running script into each frame's input.
class UiScriptInjector {
   public:
    /// \param key_of the keycode for a scancode; the app passes
    ///   SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, true).
    UiScriptInjector(UiScript script, std::function<SDL_Keycode(SDL_Scancode)> key_of);

    /// \brief Advances the script to `now_ns` (its start is the first call's `now_ns`; elapsed ms
    ///   rounds down) and rewrites `pump`:
    ///   1. every isUiScriptReplacedEvent event is removed from raw and the same indices from
    ///      inputs.events (indices stay aligned; other events stay, in order);
    ///   2. the frame's events are appended in order, each with its toShellEvent twin (a button
    ///      twin with cursor_ray(x, y)): for each button, key or text edge, a motion to the
    ///      cursor at the edge's time first when it differs from the last position sent, then the
    ///      edge's event; after the last edge, a motion to the frame-end cursor when it differs or
    ///      the frame has look counts (nothing having been sent before, the first call always
    ///      sends a motion: with no edge in its frame, the one to the frame-end cursor, which at
    ///      elapsed 0 is the start centre). Only that last motion carries the look counts in
    ///      xrel/yrel; the others carry 0. Mark and quit edges add no event;
    ///   3. inputs.mouse_x/y become the mapped frame-end cursor, mouse_buttons the held mask (SDL
    ///      masks 1/2/4), mouse_dx/dy the frame's look counts and held_keys a
    ///      SDL_SCANCODE_COUNT-long vector of the held keys.
    ///   Every event gets windowID = window.id and timestamp = SDL_GetTicksNS(). Motion: which 0,
    ///   state = held mask. Button: button 1/2/3, clicks 1. Key: scancode, key = key_of, mod = the
    ///   Shift/Ctrl/Alt/GUI bits of the keys held after the edge, repeat false. Text: `text`
    ///   points into this injector's storage, valid until the next inject. Positions are mapped
    ///   with uiScriptToWindow. Returns the player's frame. Does nothing to `pump` once running()
    ///   was false before the call (then returns a frame with no edges and finished true).
    /// \pre now_ns never decreases between calls; `pump` is non-null and came from pumpFrame
    ///   this frame.
    UiScriptFrame inject(std::int64_t now_ns, UiScriptWindow const& window, FramePump* pump,
                         WorldPicker const& pick_world, CursorRayer const& cursor_ray);

    /// \brief True from construction until the frame whose UiScriptFrame was finished.
    [[nodiscard]] bool running() const;

    /// \brief The last mapped cursor, window points ((0, 0) before the first inject).
    [[nodiscard]] std::pair<float, float> cursorWindow() const;

    /// \brief The script's coordinate space, width x height.
    [[nodiscard]] std::pair<int, int> scriptSize() const;

   private:
    UiScriptPlayer m_player;
    std::function<SDL_Keycode(SDL_Scancode)> m_key_of;
    std::optional<std::int64_t> m_start_ns;
    bool m_running = true;
    std::pair<float, float> m_cursor{0.0F, 0.0F};
    std::optional<std::pair<float, float>> m_sent;
    std::uint32_t m_buttons = 0;
    std::vector<int> m_held_keys;
    std::deque<std::string> m_text;
};

/// \brief Draws the script cursor with its tip at `tip` (UI logical px) on `draw_list`: an arrow
///   with outline (0,0) (0,16) (4,12) (7,19) (10,18) (7,11) (12,11) from the tip, white fill and
///   a 1 px black outline. ImGui; not unit-tested.
/// \pre draw_list is non-null.
void drawUiScriptCursor(ImDrawList* draw_list, ImVec2 tip);

}  // namespace unbound::app
