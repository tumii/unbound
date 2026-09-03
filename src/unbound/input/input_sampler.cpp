#include "src/unbound/input/input_sampler.hpp"

#include <SDL3/SDL.h>

namespace unbound {

namespace {

bool held(bool const* keys, SDL_MouseButtonFlags mouse_buttons,
          InputBindings::Action const& action) {
    return (action.keys[0] != SDL_SCANCODE_UNKNOWN && keys[action.keys[0]]) ||
           (action.keys[1] != SDL_SCANCODE_UNKNOWN && keys[action.keys[1]]) ||
           (mouse_buttons & action.mouse_mask) != 0;
}

}  // namespace

void applyWheelNotches(InputBindings const& bindings, WheelNotches notches, ActionLevels* levels) {
    std::uint8_t const notched_mask =
        (notches.up ? k_wheel_up_bit : 0u) | (notches.down ? k_wheel_down_bit : 0u);
    if (notched_mask == 0) return;
    for (std::size_t i = 0; i < levels->size(); ++i) {
        if ((bindings.actions[i].wheel_mask & notched_mask) != 0) (*levels)[i] = true;
    }
}

bool wheelDirectionBound(InputBindings const& bindings, std::uint8_t bit) {
    for (InputBindings::Action const& action : bindings.actions) {
        if ((action.wheel_mask & bit) != 0) return true;
    }
    return false;
}

ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches) {
    bool const* keys = SDL_GetKeyboardState(nullptr);
    SDL_MouseButtonFlags const mouse_buttons = SDL_GetMouseState(nullptr, nullptr);
    ActionLevels levels{};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        levels[i] = held(keys, mouse_buttons, bindings.actions[i]);
    }
    applyWheelNotches(bindings, notches, &levels);
    return levels;
}

}  // namespace unbound
