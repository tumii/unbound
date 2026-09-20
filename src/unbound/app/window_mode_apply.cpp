#include "src/unbound/app/window_mode_apply.hpp"

#include <cstdio>

namespace unbound::app {

namespace {

bool enterBorderless(SDL_Window* window) {
    if (!SDL_SetWindowFullscreenMode(window, nullptr)) return false;
    return SDL_SetWindowFullscreen(window, true);
}

bool enterFullscreen(SDL_Window* window) {
    SDL_DisplayID const display = SDL_GetDisplayForWindow(window);
    SDL_DisplayMode const* const desktop_mode = SDL_GetDesktopDisplayMode(display);
    if (desktop_mode == nullptr) return false;
    if (!SDL_SetWindowFullscreenMode(window, desktop_mode)) return false;
    return SDL_SetWindowFullscreen(window, true);
}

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

    SDL_SyncWindow(window);
    WindowPixelSize size;
    SDL_GetWindowSizeInPixels(window, &size.width, &size.height);
    return size;
}

}  // namespace unbound::app
