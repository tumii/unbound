/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/tuning.hpp"

namespace unbound {

/// \brief The jump cooldown after one physics tick's decay: `max(0, remaining - one physics
///   tick)`. What step()'s jump gate compares on the tick that starts with `remaining`. Pure.
[[nodiscard]] constexpr NanosecondI64 decayedJumpCooldown(NanosecondI64 remaining) {
    return std::max<NanosecondI64>(0 * ns, remaining - k_physics_tick_ns * ns);
}

/// \brief Whether the cooldown part of the jump gate is open on the tick that starts with
///   `remaining`: `decayedJumpCooldown(remaining) <= 0`, i.e. `remaining` is at most one physics
///   tick (a negative `remaining` counts as open). Pure.
[[nodiscard]] constexpr bool jumpCooldownOpen(NanosecondI64 remaining) {
    return decayedJumpCooldown(remaining) <= 0 * ns;
}

}  // namespace unbound
