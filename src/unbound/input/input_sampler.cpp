/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <cstddef>

namespace unbound {

namespace {

bool held(bool const* keys, SDL_MouseButtonFlags mouse_buttons,
          InputBindings::Action const& action) {
    return (action.keys[0] != SDL_SCANCODE_UNKNOWN && keys[action.keys[0]]) ||
           (action.keys[1] != SDL_SCANCODE_UNKNOWN && keys[action.keys[1]]) ||
           (mouse_buttons & action.mouse_mask) != 0;
}

}  // namespace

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
