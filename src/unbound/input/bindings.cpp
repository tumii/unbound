#include "src/unbound/input/bindings.hpp"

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

}  // namespace unbound
