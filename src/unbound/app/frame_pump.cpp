/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/frame_pump.hpp"

#include <imgui.h>

#include <algorithm>
#include <utility>
#include <variant>

#include "src/unbound/render/ui_scale.hpp"
#include "src/unbound/shell/keys.hpp"

namespace unbound::app {

namespace {

namespace sh = unbound::shell;
static_assert(sh::k_key_a == SDL_SCANCODE_A && sh::k_key_c == SDL_SCANCODE_C &&
              sh::k_key_d == SDL_SCANCODE_D && sh::k_key_e == SDL_SCANCODE_E &&
              sh::k_key_q == SDL_SCANCODE_Q && sh::k_key_s == SDL_SCANCODE_S &&
              sh::k_key_w == SDL_SCANCODE_W && sh::k_key_space == SDL_SCANCODE_SPACE);
static_assert(sh::k_key_y == SDL_SCANCODE_Y && sh::k_key_n == SDL_SCANCODE_N);
static_assert(sh::k_key_1 == SDL_SCANCODE_1 && sh::k_key_2 == SDL_SCANCODE_2 &&
              sh::k_key_3 == SDL_SCANCODE_3 && sh::k_key_4 == SDL_SCANCODE_4 &&
              sh::k_key_5 == SDL_SCANCODE_5 && sh::k_key_6 == SDL_SCANCODE_6 &&
              sh::k_key_7 == SDL_SCANCODE_7 && sh::k_key_8 == SDL_SCANCODE_8 &&
              sh::k_key_9 == SDL_SCANCODE_9 && sh::k_key_0 == SDL_SCANCODE_0);
static_assert(sh::k_key_unknown == SDL_SCANCODE_UNKNOWN &&
              sh::k_key_return == SDL_SCANCODE_RETURN && sh::k_key_escape == SDL_SCANCODE_ESCAPE &&
              sh::k_key_tab == SDL_SCANCODE_TAB);
static_assert(sh::k_key_f1 == SDL_SCANCODE_F1 && sh::k_key_f3 == SDL_SCANCODE_F3 &&
              sh::k_key_f5 == SDL_SCANCODE_F5 && sh::k_key_f8 == SDL_SCANCODE_F8 &&
              sh::k_key_f9 == SDL_SCANCODE_F9 && sh::k_key_f10 == SDL_SCANCODE_F10 &&
              sh::k_key_f11 == SDL_SCANCODE_F11);
static_assert(sh::k_key_home == SDL_SCANCODE_HOME && sh::k_key_end == SDL_SCANCODE_END &&
              sh::k_key_right == SDL_SCANCODE_RIGHT && sh::k_key_left == SDL_SCANCODE_LEFT);
static_assert(sh::k_key_kp_enter == SDL_SCANCODE_KP_ENTER && sh::k_key_kp_1 == SDL_SCANCODE_KP_1 &&
              sh::k_key_kp_2 == SDL_SCANCODE_KP_2 && sh::k_key_kp_3 == SDL_SCANCODE_KP_3 &&
              sh::k_key_kp_4 == SDL_SCANCODE_KP_4 && sh::k_key_kp_5 == SDL_SCANCODE_KP_5 &&
              sh::k_key_kp_6 == SDL_SCANCODE_KP_6 && sh::k_key_kp_7 == SDL_SCANCODE_KP_7 &&
              sh::k_key_kp_8 == SDL_SCANCODE_KP_8 && sh::k_key_kp_9 == SDL_SCANCODE_KP_9);
static_assert(sh::k_key_lshift == SDL_SCANCODE_LSHIFT && sh::k_key_lalt == SDL_SCANCODE_LALT &&
              sh::k_key_rshift == SDL_SCANCODE_RSHIFT && sh::k_key_ralt == SDL_SCANCODE_RALT);
static_assert(sh::k_mod_shift == SDL_KMOD_SHIFT && sh::k_mod_ctrl == SDL_KMOD_CTRL &&
              sh::k_mod_alt == SDL_KMOD_ALT && sh::k_mod_gui == SDL_KMOD_GUI);
static_assert(sh::k_button_left == SDL_BUTTON_LEFT && sh::k_button_middle == SDL_BUTTON_MIDDLE &&
              sh::k_button_right == SDL_BUTTON_RIGHT && sh::k_button_x1 == SDL_BUTTON_X1 &&
              sh::k_button_x2 == SDL_BUTTON_X2);
static_assert(sh::buttonMask(sh::k_button_left) == SDL_BUTTON_LMASK &&
              sh::buttonMask(sh::k_button_middle) == SDL_BUTTON_MMASK &&
              sh::buttonMask(sh::k_button_right) == SDL_BUTTON_RMASK &&
              sh::buttonMask(sh::k_button_x1) == SDL_BUTTON_X1MASK &&
              sh::buttonMask(sh::k_button_x2) == SDL_BUTTON_X2MASK);

}  // namespace

shell::ShellEvent toShellEvent(SDL_Event const& event, WorldPicker const& pick_world) {
    switch (event.type) {
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP:
            return shell::KeyEvent{static_cast<shell::KeyCode>(event.key.scancode),
                                   event.type == SDL_EVENT_KEY_DOWN, event.key.repeat,
                                   static_cast<shell::KeyMods>(event.key.mod)};
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            return shell::MouseButtonEvent{
                event.button.button, event.type == SDL_EVENT_MOUSE_BUTTON_DOWN,
                event.button.x,      event.button.y,
                event.button.clicks, pick_world(event.button.x, event.button.y)};
        case SDL_EVENT_MOUSE_MOTION:
            return shell::MouseMotionEvent{event.motion.x, event.motion.y, event.motion.xrel,
                                           event.motion.yrel};
        case SDL_EVENT_MOUSE_WHEEL:
            return shell::MouseWheelEvent{
                event.wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -event.wheel.y : event.wheel.y,
                event.wheel.mouse_x, event.wheel.mouse_y};
        case SDL_EVENT_TEXT_INPUT:
            return shell::TextInputEvent{};
        case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
            return shell::PixelSizeEvent{event.window.data1, event.window.data2};
        case SDL_EVENT_QUIT:
            return shell::QuitEvent{};
        default:
            return shell::OtherEvent{};
    }
}

SDL_Event uiScaledMouseEvent(SDL_Event const& event, float ui_scale) {
    SDL_Event scaled = event;
    switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION:
            scaled.motion.x = event.motion.x / ui_scale;
            scaled.motion.y = event.motion.y / ui_scale;
            break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP:
            scaled.button.x = event.button.x / ui_scale;
            scaled.button.y = event.button.y / ui_scale;
            break;
        case SDL_EVENT_MOUSE_WHEEL:
            scaled.wheel.mouse_x = event.wheel.mouse_x / ui_scale;
            scaled.wheel.mouse_y = event.wheel.mouse_y / ui_scale;
            break;
        default:
            break;
    }
    return scaled;
}

FramePump pumpFrame(std::int64_t now_ns, shell::PanelFlags const& panels, bool backend_3d,
                    bool supports_mouselook, int ui_scale_percent, WorldPicker const& pick_world,
                    CursorRayer const& cursor_ray, SDL_Window* window) {
    FramePump pump;
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
        pump.raw.push_back(event);
        shell::ShellEvent converted = toShellEvent(event, pick_world);
        if (auto* const button = std::get_if<shell::MouseButtonEvent>(&converted)) {
            button->cursor_ray = cursor_ray(button->x, button->y);
        }
        pump.inputs.events.push_back(std::move(converted));
    }
    shell::FrameInputs& inputs = pump.inputs;
    inputs.now_ns = now_ns;
    inputs.mouse_buttons = SDL_GetMouseState(&inputs.mouse_x, &inputs.mouse_y);
    SDL_GetRelativeMouseState(&inputs.mouse_dx, &inputs.mouse_dy);
    inputs.window_relative_mouse = SDL_GetWindowRelativeMouseMode(window);
    int key_count = 0;
    bool const* const keys = SDL_GetKeyboardState(&key_count);
    inputs.held_keys.assign(keys, keys + key_count);
    int pixel_width = 0;
    int pixel_height = 0;
    SDL_GetWindowSizeInPixels(window, &pixel_width, &pixel_height);
    render::UiViewport const ui =
        render::uiViewport(std::max(1, pixel_width), std::max(1, pixel_height), ui_scale_percent);
    inputs.display_width = ui.width;
    inputs.display_height = ui.height;
    inputs.ui_scale = ui.scale;
    ImGuiIO const& io = ImGui::GetIO();
    inputs.imgui.want_text_input = io.WantTextInput;
    inputs.imgui.want_capture_mouse = io.WantCaptureMouse;
    inputs.imgui.popup_open = ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId);
    inputs.panels = panels;
    inputs.backend_3d = backend_3d;
    inputs.supports_mouselook = supports_mouselook;
    return pump;
}

}  // namespace unbound::app
