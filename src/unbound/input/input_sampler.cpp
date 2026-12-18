/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/input_sampler.hpp"

#include <SDL3/SDL.h>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

namespace {

/// \brief Whether `scancode` is a key and held in `held_keys` (an index past the end is not held).
bool keyHeld(std::vector<bool> const& held_keys, std::uint32_t scancode) {
    return scancode != SDL_SCANCODE_UNKNOWN && scancode < held_keys.size() && held_keys[scancode];
}

}  // namespace

ActionLevels actionLevelsFrom(InputBindings const& bindings, std::vector<bool> const& held_keys,
                              std::uint32_t mouse_buttons, WheelNotches notches) {
    ActionLevels levels{};
    for (std::size_t i = 0; i < levels.size(); ++i) {
        InputBindings::Action const& action = bindings.actions[i];
        levels[i] = keyHeld(held_keys, action.keys[0]) || keyHeld(held_keys, action.keys[1]) ||
                    (mouse_buttons & action.mouse_mask) != 0;
    }
    applyWheelNotches(bindings, notches, &levels);
    return levels;
}

ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches) {
    int key_count = 0;
    bool const* const keys = SDL_GetKeyboardState(&key_count);
    std::vector<bool> const held_keys(keys, keys + key_count);
    return actionLevelsFrom(bindings, held_keys, SDL_GetMouseState(nullptr, nullptr), notches);
}

}  // namespace unbound
