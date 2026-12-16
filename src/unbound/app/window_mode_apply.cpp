/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/window_mode_apply.hpp"

#include <cstdio>

namespace unbound::app {

namespace {

/// \brief Clears any explicit fullscreen display mode on `window` and enters fullscreen.
/// \detail SDL3 treats a null fullscreen mode as desktop-size borderless fullscreen. Returns
///   false on any SDL failure (`SDL_GetError()` carries the reason); never throws.
bool enterBorderless(SDL_Window* window) {
    if (!SDL_SetWindowFullscreenMode(window, nullptr)) return false;
    return SDL_SetWindowFullscreen(window, true);
}

/// \brief Sets `window`'s fullscreen display mode to its current display's own desktop mode,
///   then enters fullscreen -- exclusive fullscreen at the display's native resolution.
/// \detail Returns false if the desktop mode can't be queried or either SDL call fails
///   (`SDL_GetError()` carries the reason); never throws.
bool enterFullscreen(SDL_Window* window) {
    SDL_DisplayID const display = SDL_GetDisplayForWindow(window);
    SDL_DisplayMode const* const desktop_mode = SDL_GetDesktopDisplayMode(display);
    if (desktop_mode == nullptr) return false;
    if (!SDL_SetWindowFullscreenMode(window, desktop_mode)) return false;
    return SDL_SetWindowFullscreen(window, true);
}

/// \brief Leaves fullscreen and resizes `window` to `windowed_width` x `windowed_height`,
///   centred on its current display.
/// \detail Returns false on any SDL failure (`SDL_GetError()` carries the reason); never throws.
bool enterWindowed(SDL_Window* window, int windowed_width, int windowed_height) {
    if (!SDL_SetWindowFullscreen(window, false)) return false;
    if (!SDL_SetWindowSize(window, windowed_width, windowed_height)) return false;
    return SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

}  // namespace

WindowPixelSize applyWindowMode(SDL_Window* window, WindowMode mode, int windowed_width,
                                int windowed_height, WindowMode* applied) {
    bool ok = false;
    switch (mode) {
        case WindowMode::k_borderless:
            ok = enterBorderless(window);
            break;
        case WindowMode::k_fullscreen:
            ok = enterFullscreen(window);
            break;
        case WindowMode::k_windowed:
            ok = enterWindowed(window, windowed_width, windowed_height);
            break;
    }
    WindowMode result_mode = mode;
    if (!ok) {
        std::printf("[window] failed to apply window mode: %s -- falling back to windowed\n",
                    SDL_GetError());
        result_mode = WindowMode::k_windowed;
        if (!enterWindowed(window, windowed_width, windowed_height)) {
            std::printf("[window] windowed fallback also failed: %s\n", SDL_GetError());
        }
    }
    if (applied != nullptr) *applied = result_mode;

    if (!SDL_SetWindowMouseGrab(window, confinesCursor(result_mode))) {
        std::printf("[window] cursor confinement failed: %s\n", SDL_GetError());
    }

    SDL_SyncWindow(window);
    WindowPixelSize size;
    SDL_GetWindowSizeInPixels(window, &size.width, &size.height);
    return size;
}

}  // namespace unbound::app
