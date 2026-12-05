/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// Where a round's swept sphere first touches a raised buckler's dome: the front half of a ball
// around its wielder's capsule centre. The flat face is not a surface. Pure geometry.
namespace unbound {

/// \brief Where a round's swept sphere first touches a buckler dome's curved front surface.
struct DomeEntry {
    double t = 0.0;       ///< fraction of the tick's segment, in [0, 1]
    Vec3<double> normal;  ///< unit, outward from the dome centre at the touch
};

/// \brief The first touch of a sphere of radius `round_radius` moving from `round_prev` to
///   `round_now` on the front cap of a dome of radius `dome_radius` whose centre moves from
///   `centre_prev` to `centre_now` over the same tick, facing `pole`.
/// \pre `pole` unit; `round_radius >= 0`; `dome_radius > 0`.
/// \detail Relative path `q(t) = (round_prev - centre_prev) + t * ((round_now - centre_now) -
///   (round_prev - centre_prev))`. nullopt when `|q(0)| <= dome_radius + round_radius` (the
///   round starts inside or touching the ball), when `|q(t)|` never reaches that sum for t in
///   [0, 1], or when at the smallest such t `dot(q(t), pole) <= 0` (the touch is on the back
///   half; the flat face is not a surface). Otherwise `{t, q(t) / |q(t)|}`. The smallest t is the
///   closed-form root of the quadratic `|q(t)|^2 = (dome_radius + round_radius)^2`; a tangent path
///   (double root) touches. Both centres moving by the same vector as both round points gives the
///   same result. Pure.
[[nodiscard]] std::optional<DomeEntry> sweptSphereDomeEntry(
    Vec3<Length> const& round_prev, Vec3<Length> const& round_now, Length round_radius,
    Vec3<Length> const& centre_prev, Vec3<Length> const& centre_now, Length dome_radius,
    Vec3<double> const& pole);

}  // namespace unbound
