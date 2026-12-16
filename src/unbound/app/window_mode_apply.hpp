/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include "src/unbound/config/window_mode.hpp"

// Applies a WindowMode (config/window_mode.hpp) to a live SDL_Window*.
// The one SDL-dependent, shell-only piece of the feature -- config stays SDL-free, this is
// where the enum meets the real window.
namespace unbound::app {

/// \brief A window's drawable size in pixels.
struct WindowPixelSize {
    int width = 0;
    int height = 0;
};

/// \brief Whether a window in \p mode keeps the cursor inside it while focused: true for
///   `k_fullscreen` and `k_borderless`, false for `k_windowed`. Pure, constexpr, never throws.
[[nodiscard]] constexpr bool confinesCursor(WindowMode mode) {
    return mode == WindowMode::k_fullscreen || mode == WindowMode::k_borderless;
}

/// \brief Puts \p window into \p mode and returns its drawable size in pixels afterwards.
/// \detail `k_borderless` clears any explicit fullscreen display mode and enters fullscreen,
///   which SDL3 treats as desktop-size borderless fullscreen when no mode is set.
///   `k_fullscreen` sets the display mode to the current display's own desktop mode
///   (`SDL_GetDesktopDisplayMode`) before entering fullscreen -- exclusive fullscreen at the
///   display's native resolution, never a resolution choice of its own. `k_windowed` leaves
///   fullscreen and resizes to \p windowed_width x \p windowed_height, centred on the window's
///   current display. Every branch finishes with `SDL_SyncWindow` (block until the compositor
///   applied the change) and reads the result back with `SDL_GetWindowSizeInPixels`. On any SDL
///   failure (mode query, `SDL_SetWindowFullscreenMode`, `SDL_SetWindowFullscreen`, resize or
///   position all report their error through `SDL_GetError()`): the window is left windowed at
///   \p windowed_width x \p windowed_height instead, and \p applied (if non-null) receives
///   `k_windowed`; otherwise it receives \p mode. After the mode is applied (or the windowed
///   fallback), the window's mouse grab is set to `confinesCursor` of the mode reported
///   through \p applied; SDL holds the grab only while the window has input focus. A failure
///   of the grab call prints `[window] cursor confinement failed: <SDL_GetError()>` and is
///   otherwise ignored. Never throws.
/// \pre window != nullptr; windowed_width > 0 && windowed_height > 0. Render thread only (the
///   thread that owns `window` and its SDL_Renderer/SDL_GPU device).
[[nodiscard]] WindowPixelSize applyWindowMode(SDL_Window* window, WindowMode mode,
                                              int windowed_width, int windowed_height,
                                              WindowMode* applied);

}  // namespace unbound::app
