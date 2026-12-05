/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>

#include "unbound/common/angle.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/held_controls.hpp"
#include "unbound/state/rules.hpp"

// The steering rule of the held move keys: axes, view heading, walk direction and the hover gate,
// shared by the sim and every viewer that resolves an agent's steering from its replicated levels.
namespace unbound {

/// \brief The held move keys as axes: `x` +1 right only, -1 left only, 0 with neither or both;
///   `f` +1 forward only, -1 back only, 0 with neither or both; `z = held.thrust_z`.
struct SteerAxes {
    double x = 0.0;
    double f = 0.0;
    double z = 0.0;
};

/// \brief The axes of `held` (as `SteerAxes` documents). Reads only the four move keys and
///   `thrust_z`. Pure.
[[nodiscard]] constexpr SteerAxes steerAxes(HeldControls const& held) {
    SteerAxes axes;
    if (held.move_left && !held.move_right) axes.x = -1.0;
    if (held.move_right && !held.move_left) axes.x = 1.0;
    if (held.move_forward && !held.move_back) axes.f = 1.0;
    if (held.move_back && !held.move_forward) axes.f = -1.0;
    axes.z = static_cast<double>(held.thrust_z);
    return axes;
}

/// \brief The horizontal unit view heading of `view_yaw`: `(cos h, sin h, 0)`, `h =
///   yawFromQuantum(view_yaw)`; yaw 0 faces +x, 16384 faces +y. Pure.
[[nodiscard]] inline Vec3<double> steerViewForward(std::uint16_t view_yaw) {
    double const heading = yawFromQuantum(view_yaw);
    return Vec3<double>{std::cos(heading), std::sin(heading), 0.0};
}

/// \brief The horizontal walk direction of `(move_x, move_f)` under `constraint`.
/// \detail Clamped: `slice.direction * move_x` (`move_f` and `view_forward` ignored). Free
///   heading: `view_forward * move_f + (view_forward.y, -view_forward.x, 0) * move_x`, the right
///   vector being the heading turned 90 degrees clockwise seen from +z. Not normalised: a
///   free-heading diagonal of unit axes has length sqrt 2. Pure.
[[nodiscard]] inline Vec3<double> steerWalkDirection(MovementConstraint const& constraint,
                                                     Vec3<double> const& view_forward,
                                                     double move_x, double move_f) {
    if (constraint.clamped()) {
        Slice const& slice = constraint.slice();
        Vec3<double> const slice_dir{slice.direction.x, slice.direction.y, slice.direction.z};
        return slice_dir * move_x;
    }
    Vec3<double> const right_dir{view_forward.y, -view_forward.x, 0.0};
    return view_forward * move_f + right_dir * move_x;
}

/// \brief Whether a burning jet with walk direction `walk` and vertical axis `z` is a hover:
///   `dot(walk, walk) <= 1e-9 && z == 0`. Pure.
[[nodiscard]] constexpr bool jetHovers(Vec3<double> const& walk, double z) {
    return dot(walk, walk) <= 1e-9 && z == 0.0;
}

}  // namespace unbound
