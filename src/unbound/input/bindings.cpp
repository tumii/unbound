/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/input/bindings.hpp"

#include <algorithm>

namespace unbound {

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

void dropKeyLevels(InputBindings const& bindings, std::span<std::uint32_t const> keys,
                   ActionLevels* levels) {
    for (std::size_t i = 0; i < levels->size(); ++i) {
        for (std::uint32_t const slot : bindings.actions[i].keys) {
            if (slot != 0 && std::ranges::find(keys, slot) != keys.end()) (*levels)[i] = false;
        }
    }
}

}  // namespace unbound
