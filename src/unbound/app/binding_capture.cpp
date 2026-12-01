/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/binding_capture.hpp"

namespace unbound::app {

std::string_view mouseButtonBindingName(std::uint8_t button) {
    switch (button) {
        case SDL_BUTTON_LEFT:
            return "Mouse Left";
        case SDL_BUTTON_MIDDLE:
            return "Mouse Middle";
        case SDL_BUTTON_RIGHT:
            return "Mouse Right";
        case SDL_BUTTON_X1:
            return "Mouse X1";
        case SDL_BUTTON_X2:
            return "Mouse X2";
        default:
            return {};
    }
}

BindingCapture captureBinding(SDL_Event const& event) {
    if (event.type == SDL_EVENT_KEY_DOWN) {
        if (event.key.scancode == SDL_SCANCODE_ESCAPE) {
            return BindingCapture{BindingCaptureKind::k_cancel, {}};
        }
        if (event.key.scancode == SDL_SCANCODE_BACKSPACE) {
            return BindingCapture{BindingCaptureKind::k_clear, {}};
        }
        char const* name = SDL_GetScancodeName(event.key.scancode);
        if (name == nullptr || name[0] == '\0') return BindingCapture{};
        return BindingCapture{BindingCaptureKind::k_assign, std::string(name)};
    }
    if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
        std::string_view const name = mouseButtonBindingName(event.button.button);
        if (name.empty()) return BindingCapture{};
        return BindingCapture{BindingCaptureKind::k_assign, std::string(name)};
    }
    if (event.type == SDL_EVENT_MOUSE_WHEEL) {
        float const wheel_y =
            event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y;
        if (wheel_y == 0.0f) return BindingCapture{};
        return BindingCapture{BindingCaptureKind::k_assign,
                              wheel_y > 0.0f ? "Mouse Wheel Up" : "Mouse Wheel Down"};
    }
    return BindingCapture{};
}

}  // namespace unbound::app
