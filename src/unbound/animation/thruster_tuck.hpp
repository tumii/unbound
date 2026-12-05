/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstddef>
#include <numbers>
#include <vector>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// The body and orbs of a suit with the legs seated at a flight tuck, and the step grid the
// thruster clearance tables and the pack carve share. Pure; presentation only.

namespace unbound {

/// \brief The tuck between two clearance tables, radians (5 degrees).
inline constexpr double k_thruster_tuck_step = 5.0 * std::numbers::pi / 180.0;
/// \brief How many tuck tables a suit has: steps 0 to 8, tucks 0 to 40 degrees.
inline constexpr std::size_t k_thruster_tuck_steps = 9;

/// \brief The body and orbs of `suit` at rest with the legs seated at tuck `phi`.
struct ThrusterTuckedBody {
    std::vector<BodyPart> parts;
    std::vector<ThrusterGeometry> pods;
};

/// \brief `suitBody(suit)` and `suitThrusters(suit)`, same order and counts, with both legs at
///   tuck `phi`.
/// \pre `suit` valid; `phi` finite.
/// \detail Per side, with `H` the `k_hip_joint` part's `a`, `K` the `k_knee_joint` part's `a`,
///   `turn(p)` the point `p` turned by `phi` about the right axis through `H` (a point below `H`
///   swings forward for `phi > 0`) and `s = turn(K) - K`: the `k_thigh` part's `a` and `b` and the
///   `k_knee_joint` part's `a` and `b` become their `turn`; the `k_shin`, `k_ankle_joint` and
///   `k_foot` parts' `a` and `b` and the centres of that side's foot-role pods (`k_heel_outer`,
///   `k_heel_inner`) move by `s`; every coordinate rounded to whole mm. Every other part and pod
///   is unchanged. `phi == 0` returns the rest body and pods exactly. Pure.
[[nodiscard]] ThrusterTuckedBody thrusterTuckedBody(suit::SuitType suit, double phi);

/// \brief The tuck table step for a drawn tuck of `phi` radians: `min(k_thruster_tuck_steps - 1,
///   floor(max(phi, 0) / k_thruster_tuck_step + 1e-9))`. Rounded down, so the table's legs are
///   not further out of the way than the drawn ones, except inside the `1e-9` band: a `phi`
///   within `1e-9` steps (about 9e-11 radians) below a whole step takes that step, so a whole
///   step computed with rounding error (e.g. `flightTuck` of a lean that should land on it)
///   still selects it; there the table's tuck exceeds the drawn one by at most that band. Pure.
[[nodiscard]] constexpr std::size_t thrusterTuckStep(double phi) {
    double const steps = (std::max(phi, 0.0) / k_thruster_tuck_step) + 1e-9;
    if (steps >= static_cast<double>(k_thruster_tuck_steps - 1)) return k_thruster_tuck_steps - 1;
    return static_cast<std::size_t>(steps);
}

}  // namespace unbound
