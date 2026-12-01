/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/input/bindings.hpp"
#include "src/unbound/input/keymap.hpp"

namespace unbound {

/// \brief Reads the current SDL keyboard/mouse state into action levels, one per InputAction, then
///   ORs in `notches` (see applyWheelNotches).
/// \pre Must be called from the thread pumping SDL events (SDL's main-thread requirement).
[[nodiscard]] ActionLevels sampleActions(InputBindings const& bindings, WheelNotches notches);

}  // namespace unbound
