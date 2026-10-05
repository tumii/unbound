#pragma once

#include <algorithm>
#include <cmath>

#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

// The one solid definition of a body part (PLAN-mannequin-skeleton P2): how far a body-frame point
// lies outside a `BodyPart`. Meshing, the thruster clearance and the no-clip check all read it.
// Double arithmetic, header-only.
namespace unbound {

namespace detail {

/// \brief `v` in millimetres as a double.
[[nodiscard]] inline double solidMm(MilliMeterI32 v) {
    return static_cast<double>(v.numerical_value_in(mm));
}

/// \brief The exact signed distance from `(x, y)` to the trapezoid symmetric about `x = 0` with
///   half width `bottom` at `y = -half_height` and `top` at `y = half_height`; negative inside.
/// \pre `half_height > 0`; `bottom > 0`; `top > 0`.
[[nodiscard]] inline double trapezoidDistanceMm(double x, double y, double bottom, double top,
                                                double half_height) {
    double const px = std::fabs(x);
    double const cap_x = px - std::min(px, y < 0.0 ? bottom : top);
    double const cap_y = std::fabs(y) - half_height;
    double const side_x = top - bottom;
    double const side_y = 2.0 * half_height;
    double const along = std::clamp((((top - px) * side_x) + ((half_height - y) * side_y)) /
                                        ((side_x * side_x) + (side_y * side_y)),
                                    0.0, 1.0);
    double const edge_x = px - top + (side_x * along);
    double const edge_y = y - half_height + (side_y * along);
    double const sign = (edge_x < 0.0 && cap_y < 0.0) ? -1.0 : 1.0;
    return sign * std::sqrt(std::min((cap_x * cap_x) + (cap_y * cap_y),
                                     (edge_x * edge_x) + (edge_y * edge_y)));
}

/// \brief The exact signed distance from `p` to the convex hull of sphere(`a`, `ra`) and
///   sphere(`b`, `rb`) (a round cone); the larger sphere when one contains the other (`|b - a| <=
///   |ra - rb|`, including `a == b`).
[[nodiscard]] inline double roundConeDistanceMm(double const (&p)[3], double const (&a)[3],
                                                double const (&b)[3], double ra, double rb) {
    double const axis[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]};
    double const rel[3] = {p[0] - a[0], p[1] - a[1], p[2] - a[2]};
    double const length =
        std::sqrt((axis[0] * axis[0]) + (axis[1] * axis[1]) + (axis[2] * axis[2]));
    double const to_a = std::sqrt((rel[0] * rel[0]) + (rel[1] * rel[1]) + (rel[2] * rel[2]));
    double const rel_b[3] = {p[0] - b[0], p[1] - b[1], p[2] - b[2]};
    double const to_b =
        std::sqrt((rel_b[0] * rel_b[0]) + (rel_b[1] * rel_b[1]) + (rel_b[2] * rel_b[2]));
    if (length <= std::fabs(ra - rb)) return ra >= rb ? to_a - ra : to_b - rb;
    double const along = ((rel[0] * axis[0]) + (rel[1] * axis[1]) + (rel[2] * axis[2])) / length;
    double const radial = std::sqrt(std::max(0.0, (to_a * to_a) - (along * along)));
    double const sin_t = (ra - rb) / length;
    double const cos_t = std::sqrt(std::max(0.0, 1.0 - (sin_t * sin_t)));
    double const side = (along * cos_t) - (radial * sin_t);
    if (side < 0.0) return to_a - ra;
    if (side > length * cos_t) return to_b - rb;
    return (along * sin_t) + (radial * cos_t) - ra;
}

}  // namespace detail

inline namespace modelling {

/// \brief How far `(right, forward, up)` (body frame, mm) lies outside `part`'s solid: negative
///   strictly inside, zero on the surface, positive outside, for every shape.
/// \detail The value is the exact Euclidean signed distance for `k_sphere`, `k_capsule` (the
///   round-cone distance: the convex hull of sphere(`a`, `radius`) and sphere(`b`, `end_radius`))
///   and `k_box`; for `k_ellipsoid` it is `(|((p - a) / h)| - 1) * min(h)` (`h` the semi-axes
///   `half_extents`, componentwise division), sign exact.
///   `k_box`, with `(r, f, u) = p - a`, `top = half_extents.right`, `bottom =
///   taper_bottom_half_right` (or `top` when 0), `ρ = rounding`: the solid is `P ⊕ B(ρ)`, `P`
///   the product of the trapezoid in `(r, u)` symmetric about `r = 0` with half widths `top - ρ`
///   at `u = half_extents.up - ρ` and `bottom - ρ` at `u = -(half_extents.up - ρ)`, and the
///   interval `|f| <= half_extents.forward - ρ`. With `d_trap` the exact 2D signed distance to
///   that trapezoid and `d_slab = |f| - (half_extents.forward - ρ)`, the value is
///   `sqrt(max(d_trap, 0)² + max(d_slab, 0)²) - ρ` when either is positive, else `max(d_trap,
///   d_slab) - ρ`. So `half_extents` and `taper_bottom_half_right` are outer sizes: the top face
///   is at `u = half_extents.up`, the side faces at the top and bottom edges at `|r| = top` and
///   `|r| = bottom`, the front and back at `|f| = half_extents.forward`; `bottom` may exceed
///   `top`.
///   `k_cylinder` (transitional; flat ends): `max(radial - radius, -t L, (t - 1) L)` with `L =
///   |b - a|`, `t` the point's parameter along `a`-`b` and `radial` its distance from that line.
///   Lower-bound property, every shape but `k_cylinder`: a positive value never exceeds the
///   Euclidean distance from the point to the solid (for the ellipsoid because the solid scaled
///   by `k = |(p - a) / h|` contains the solid grown by `(k - 1) min(h)`). A capsule with `a == b`
///   is the sphere of the larger of its two radii (as is any capsule with `|b - a| <= |radius -
///   end_radius|`). Pure, deterministic, finite for finite input.
/// \pre `part` well formed: positive radii and half extents; for a box `0 <= rounding <
///   min(half_extents.forward, half_extents.up, top, bottom)`. A malformed part gives an
///   unspecified finite value.
[[nodiscard]] inline double bodyPartOutsideMm(BodyPart const& part, double right, double forward,
                                              double up) {
    double const a[3] = {detail::solidMm(part.a.right), detail::solidMm(part.a.forward),
                         detail::solidMm(part.a.up)};
    double const p[3] = {right, forward, up};
    double const rel[3] = {right - a[0], forward - a[1], up - a[2]};
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            return std::sqrt((rel[0] * rel[0]) + (rel[1] * rel[1]) + (rel[2] * rel[2])) -
                   detail::solidMm(part.radius);
        case BodyPartShape::k_ellipsoid: {
            double const h[3] = {detail::solidMm(part.half_extents.right),
                                 detail::solidMm(part.half_extents.forward),
                                 detail::solidMm(part.half_extents.up)};
            double const scaled[3] = {rel[0] / h[0], rel[1] / h[1], rel[2] / h[2]};
            double const k = std::sqrt((scaled[0] * scaled[0]) + (scaled[1] * scaled[1]) +
                                       (scaled[2] * scaled[2]));
            return (k - 1.0) * std::min({h[0], h[1], h[2]});
        }
        case BodyPartShape::k_capsule: {
            double const b[3] = {detail::solidMm(part.b.right), detail::solidMm(part.b.forward),
                                 detail::solidMm(part.b.up)};
            return detail::roundConeDistanceMm(p, a, b, detail::solidMm(part.radius),
                                               detail::solidMm(part.end_radius));
        }
        case BodyPartShape::k_cylinder: {
            double const axis[3] = {detail::solidMm(part.b.right) - a[0],
                                    detail::solidMm(part.b.forward) - a[1],
                                    detail::solidMm(part.b.up) - a[2]};
            double const length_sq =
                (axis[0] * axis[0]) + (axis[1] * axis[1]) + (axis[2] * axis[2]);
            double const t =
                length_sq > 0.0
                    ? ((rel[0] * axis[0]) + (rel[1] * axis[1]) + (rel[2] * axis[2])) / length_sq
                    : 0.0;
            double const off[3] = {rel[0] - (axis[0] * t), rel[1] - (axis[1] * t),
                                   rel[2] - (axis[2] * t)};
            double const radial =
                std::sqrt((off[0] * off[0]) + (off[1] * off[1]) + (off[2] * off[2]));
            double const length = std::sqrt(length_sq);
            return std::max(
                {radial - detail::solidMm(part.radius), -t * length, (t - 1.0) * length});
        }
        case BodyPartShape::k_box: {
            double const rho = detail::solidMm(part.rounding);
            double const top = detail::solidMm(part.half_extents.right);
            double const tapered = detail::solidMm(part.taper_bottom_half_right);
            double const bottom = tapered > 0.0 ? tapered : top;
            double const inner_up = detail::solidMm(part.half_extents.up) - rho;
            double const d_trap =
                detail::trapezoidDistanceMm(rel[0], rel[2], bottom - rho, top - rho, inner_up);
            double const d_slab =
                std::fabs(rel[1]) - (detail::solidMm(part.half_extents.forward) - rho);
            if (d_trap <= 0.0 && d_slab <= 0.0) return std::max(d_trap, d_slab) - rho;
            double const out_trap = std::max(d_trap, 0.0);
            double const out_slab = std::max(d_slab, 0.0);
            return std::sqrt((out_trap * out_trap) + (out_slab * out_slab)) - rho;
        }
    }
    return 0.0;
}

}  // namespace modelling
}  // namespace unbound
