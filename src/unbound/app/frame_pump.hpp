/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "src/unbound/shell/frame_inputs.hpp"
#include "unbound/common/vec3.hpp"

// The SDL edge of a frame: polls the window's events and turns each into the SDL-free
// shell::ShellEvent the frame logic reads, keeping the raw events for the SDL- and ImGui-bound
// consumers.
namespace unbound::app {

/// \brief The spawn-map point under a window pixel, as the renderer picks it (nullopt when nothing
///   is under it).
using WorldPicker = std::function<std::optional<Vec3d>(float x, float y)>;

/// \brief The world ray under a window pixel through the renderer's last drawn cameras (nullopt on
///   a backend without 3D cameras).
using CursorRayer = std::function<std::optional<Ray3d>(float x, float y)>;

/// \brief One frame's polled events: `raw` as SDL sent them and `inputs.events` the same events as
///   shell values, index-aligned (`inputs.events[i]` is `raw[i]` converted by toShellEvent).
/// \detail The string pointers inside `raw` (`text.text`, `edit.text`, `drop.data`) are SDL's and
///   valid only until the next pumpFrame polls again.
struct FramePump {
    std::vector<SDL_Event> raw;
    shell::FrameInputs inputs;
};

/// \brief `event` as a shell value: key down/up -> KeyEvent (scancode, repeat, modifiers); mouse
///   button down/up -> MouseButtonEvent (button, position, clicks, and `world_pick` =
///   `pick_world(x, y)`); motion -> MouseMotionEvent (position, relative motion); wheel ->
///   MouseWheelEvent (`notches` is SDL's float `wheel.y`, fractional on smooth-scrolling wheels,
///   negated when SDL reports the flipped direction; the cursor position from `wheel.mouse_x`/
///   `wheel.mouse_y`); text input -> TextInputEvent; window pixel size change -> PixelSizeEvent
///   (`width`/`height` from `window.data1`/ `window.data2`); quit -> QuitEvent; any other event ->
///   OtherEvent.
/// \pre `pick_world` is callable.
[[nodiscard]] shell::ShellEvent toShellEvent(SDL_Event const& event, WorldPicker const& pick_world);

/// \brief `event` with every mouse position it carries divided by `ui_scale`: `motion.x/y`,
///   `button.x/y`, `wheel.mouse_x/mouse_y`. Every other field and every other event type
///   (keys, text, window, ...) is unchanged; `motion.xrel/yrel` are unchanged. What main
///   forwards to ImGui_ImplSDL3_ProcessEvent, so ImGui reads logical coordinates. Pure.
/// \pre ui_scale > 0.
[[nodiscard]] SDL_Event uiScaledMouseEvent(SDL_Event const& event, float ui_scale);

/// \brief Polls every pending SDL event into a FramePump and fills, besides the events, the
///   pump-time fields of `inputs`: `now_ns`, `held_keys` (SDL's keyboard state, indexed by
///   scancode), each mouse button event's `cursor_ray` (`cursor_ray(x, y)`), the cursor position
///   and held buttons (SDL_GetMouseState), the relative motion since the last read
///   (SDL_GetRelativeMouseState), whether `window` is in relative mouse mode,
///   `display_width`/`display_height` and `ui_scale` from render::uiViewport of the window's
///   drawable size in pixels (SDL_GetWindowSizeInPixels) and `ui_scale_percent`, the ImGui capture
///   flags as ImGui left them at the end of the last frame, `panels`, `backend_3d` and
///   `supports_mouselook`.
/// \detail Does not feed ImGui. `levels`, `aim_world`, `view` and the other app-owned fields are
///   left default for the caller.
/// \pre Called on the thread that pumps SDL, between ImGui frames; `window` is the live window;
///   `pick_world` and `cursor_ray` are callable.
[[nodiscard]] FramePump pumpFrame(std::int64_t now_ns, shell::PanelFlags const& panels,
                                  bool backend_3d, bool supports_mouselook, int ui_scale_percent,
                                  WorldPicker const& pick_world, CursorRayer const& cursor_ray,
                                  SDL_Window* window);

}  // namespace unbound::app
