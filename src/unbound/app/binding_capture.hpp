/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <string>
#include <string_view>

namespace unbound::app {

/// \brief What one SDL event means to a keybind capture.
enum class BindingCaptureKind : std::uint8_t { k_none, k_assign, k_clear, k_cancel };

/// \brief A capture result; `name` is meaningful only for `k_assign`.
struct BindingCapture {
    BindingCaptureKind kind = BindingCaptureKind::k_none;
    std::string name;
};

/// \brief The binding name a mouse button index uses ("Mouse Left", "Mouse Right",
///   "Mouse Middle", "Mouse X1", "Mouse X2"), or an empty view for any other index.
[[nodiscard]] std::string_view mouseButtonBindingName(std::uint8_t button);

/// \brief Reads one SDL event as a keybind capture.
/// \detail SDL_EVENT_KEY_DOWN: Escape -> k_cancel; Backspace -> k_clear; any other scancode ->
///   k_assign with `SDL_GetScancodeName`'s text, except a scancode with a null/empty name,
///   which is k_none (the caller keeps capturing). SDL_EVENT_MOUSE_BUTTON_DOWN -> k_assign with
///   mouseButtonBindingName, k_none for an index that has none. SDL_EVENT_MOUSE_WHEEL -> after
///   the SDL_MOUSEWHEEL_FLIPPED sign correction, y > 0 is k_assign "Mouse Wheel Up", y < 0 is
///   k_assign "Mouse Wheel Down", y == 0 is k_none. Every other event type is k_none. Reads
///   nothing but `event` and SDL's static scancode-name table.
[[nodiscard]] BindingCapture captureBinding(SDL_Event const& event);

}  // namespace unbound::app
