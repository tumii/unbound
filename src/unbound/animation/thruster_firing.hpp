#pragma once

#include "src/unbound/core/vec3.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Which of a suit's thrusters fire for a thrust direction: the one drawn-only rule over the
// thruster table in //unbound/modelling:suit (`suitThrusters`). Pure; never read by the simulation.
namespace unbound {

/// \brief Whether a thruster of `role` mounted on `side` fires for world thrust direction `t`
///   (unit), given the agent's world `right` (unit).
/// \detail `k_main` always fires. The shoulder roles on `k_left` are off exactly when `dot(-right,
///   t) > 0`, on `k_right` exactly when `dot(right, t) > 0` -- the shoulder pod mounted on the side
///   the agent is thrusting toward turns off, the opposite one fires. The boot roles are off
///   exactly when `t.z < 0`.
[[nodiscard]] constexpr bool thrusterFires(ThrusterRole role, ThrusterSide side,
                                           Vec3<double> const& t, Vec3<double> const& right) {
    switch (role) {
        case ThrusterRole::k_main:
            return true;
        case ThrusterRole::k_shoulder:
        case ThrusterRole::k_shoulder_top:
        case ThrusterRole::k_shoulder_flank:
            return side == ThrusterSide::k_left ? !(dot(right * -1.0, t) > 0.0)
                                                : !(dot(right, t) > 0.0);
        case ThrusterRole::k_boot_shin:
        case ThrusterRole::k_boot_ankle:
            return !(t.z < 0.0);
    }
    return true;
}

}  // namespace unbound
