/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/state/rules.hpp"
#include "unbound/state/world.hpp"

// The movement constraint a world's session rules put on every agent.
namespace unbound {

/// \brief The movement constraint stepWorld threads into every agent's step() for `world`:
///   `clampedTo(world.rules.slice)` when `world.rules.constraint.clamped()`, else `freeHeading()`.
/// \detail `world.rules.slice` is the single source of truth for the clamped plane; a plane stored
///   in `world.rules.constraint` itself is ignored.
[[nodiscard]] constexpr MovementConstraint effectiveConstraint(WorldState const& world) {
    return world.rules.constraint.clamped() ? clampedTo(world.rules.slice) : freeHeading();
}

}  // namespace unbound
