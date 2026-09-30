#pragma once

#include "src/unbound/core/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Which of a suit's thrusters fire for a thrust direction: the one drawn-only rule over the
// thruster table in //unbound/modelling:suit (`suitThrusters`). Pure; never read by the simulation.
namespace unbound {

/// \brief Whether a thruster mounted on `side` fires for world thrust direction `t` (unit), given
///   the agent's world `right` (unit).
/// \detail `k_none` always fires. `k_left` is off exactly when `dot(-right, t) > 0`; `k_right` is
///   off exactly when `dot(right, t) > 0` -- the shoulder thruster mounted on the side the agent is
///   thrusting toward turns off, the opposite one fires. `k_down` (boots) is off exactly when
///   `t.z < 0`.
[[nodiscard]] constexpr bool thrusterFires(ThrusterSide side, Vec3<double> const& t,
                                           Vec3<double> const& right) {
    switch (side) {
        case ThrusterSide::k_none:
            return true;
        case ThrusterSide::k_left:
            return !(dot(right * -1.0, t) > 0.0);
        case ThrusterSide::k_right:
            return !(dot(right, t) > 0.0);
        case ThrusterSide::k_down:
            return !(t.z < 0.0);
    }
    return true;
}

}  // namespace unbound
