/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

// The window's display mode: the `graphics` config's `window_mode`
// field and the key that cycles it (F11 / Alt+Enter, app/main.cpp). A leaf header with no
// dependencies at all, so `config` (via the token string) and `app` (via the enum, applying it
// to a live SDL_Window* in app/window_mode_apply.hpp) can each reach the concept from their own
// side without an include cycle.
namespace unbound {

/// \brief The window's display mode; the `graphics` config's `window_mode` token words are
///   "borderless" | "fullscreen" | "windowed", in this order.
enum class WindowMode : std::uint8_t { k_borderless, k_fullscreen, k_windowed };

/// \brief Parses a config token: "borderless" -> k_borderless, "fullscreen" -> k_fullscreen,
///   "windowed" -> k_windowed; anything else (case-sensitive, no trimming -- the config reader
///   trims before calling, including "" and a trailing space) -> nullopt. Pure.
[[nodiscard]] constexpr std::optional<WindowMode> windowModeFromToken(std::string_view token) {
    if (token == "borderless") return WindowMode::k_borderless;
    if (token == "fullscreen") return WindowMode::k_fullscreen;
    if (token == "windowed") return WindowMode::k_windowed;
    return std::nullopt;
}

/// \brief The config token for `mode` (inverse of windowModeFromToken). Pure.
[[nodiscard]] constexpr std::string_view windowModeToken(WindowMode mode) {
    switch (mode) {
        case WindowMode::k_borderless:
            return "borderless";
        case WindowMode::k_fullscreen:
            return "fullscreen";
        case WindowMode::k_windowed:
            return "windowed";
    }
    return "borderless";
}

/// \brief The mode F11 / Alt+Enter switches to: borderless -> fullscreen -> windowed ->
///   borderless. Pure; three applications return to the start.
[[nodiscard]] constexpr WindowMode nextWindowMode(WindowMode mode) {
    switch (mode) {
        case WindowMode::k_borderless:
            return WindowMode::k_fullscreen;
        case WindowMode::k_fullscreen:
            return WindowMode::k_windowed;
        case WindowMode::k_windowed:
            return WindowMode::k_borderless;
    }
    return WindowMode::k_borderless;
}

}  // namespace unbound
