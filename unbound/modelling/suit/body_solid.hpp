/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>

#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"

// The one solid definition of a body part: how far a body-frame point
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

/// \brief A point or vector `(right, forward, up)` in mm.
using SolidPoint = std::array<double, 3>;

/// \brief `a - b`, componentwise.
[[nodiscard]] inline SolidPoint solidMinus(SolidPoint const& a, SolidPoint const& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

/// \brief The dot product of `a` and `b`.
[[nodiscard]] inline double solidDot(SolidPoint const& a, SolidPoint const& b) {
    return (a[0] * b[0]) + (a[1] * b[1]) + (a[2] * b[2]);
}

/// \brief The cross product `a x b`.
[[nodiscard]] inline SolidPoint solidCross(SolidPoint const& a, SolidPoint const& b) {
    return {(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]),
            (a[0] * b[1]) - (a[1] * b[0])};
}

/// \brief The Euclidean distance from `p` to the segment `a`-`b` (to `a` when `a == b`).
[[nodiscard]] inline double segmentDistanceMm(SolidPoint const& p, SolidPoint const& a,
                                              SolidPoint const& b) {
    SolidPoint const edge = solidMinus(b, a);
    double const length_squared = solidDot(edge, edge);
    double const along =
        length_squared > 0.0
            ? std::clamp(solidDot(solidMinus(p, a), edge) / length_squared, 0.0, 1.0)
            : 0.0;
    SolidPoint const rest = solidMinus(
        p, {a[0] + (edge[0] * along), a[1] + (edge[1] * along), a[2] + (edge[2] * along)});
    return std::sqrt(solidDot(rest, rest));
}

/// \brief The Euclidean distance from `p` to the planar convex quadrilateral with corners
///   `corners` in boundary order.
/// \detail The plane's normal is the cross product of the two diagonals. When the projection of
///   `p` onto the plane lies inside the quadrilateral (on the inner side of, or on, each of its
///   four edges) the value is `p`'s distance to the plane, else the smallest distance from `p` to
///   one of its four edges.
/// \pre The corners are coplanar, in boundary order and span a convex quadrilateral of non-zero
///   area.
[[nodiscard]] inline double quadDistanceMm(SolidPoint const& p,
                                           std::array<SolidPoint, 4> const& corners) {
    SolidPoint const normal =
        solidCross(solidMinus(corners[2], corners[0]), solidMinus(corners[3], corners[1]));
    double const length = std::sqrt(solidDot(normal, normal));
    double const height = solidDot(solidMinus(p, corners[0]), normal) / length;
    SolidPoint const foot{p[0] - (normal[0] * height / length),
                          p[1] - (normal[1] * height / length),
                          p[2] - (normal[2] * height / length)};
    bool inside = true;
    double edge_distance = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < corners.size(); ++i) {
        SolidPoint const& from = corners[i];
        SolidPoint const& to = corners[(i + 1) % corners.size()];
        if (solidDot(solidCross(solidMinus(to, from), solidMinus(foot, from)), normal) < 0.0) {
            inside = false;
        }
        edge_distance = std::min(edge_distance, segmentDistanceMm(p, from, to));
    }
    return inside ? std::fabs(height) : edge_distance;
}

/// \brief The exact signed distance from `p` to the convex polytope `P = {|u| <= half_up, |r| <=
///   R(u), |f| <= F(u)}` with `R` linear from `bottom_r` at `u = -half_up` to `top_r` at `u =
///   half_up` and `F` likewise from `bottom_f` to `top_f` (`p = (r, f, u)`); negative inside.
/// \detail With `p` folded into `r, f >= 0`: inside `P` (on the inner side of the top, bottom,
///   side `r = R(u)` and front `f = F(u)` planes) the largest of the four signed plane distances;
///   outside, the smallest distance to the four faces of `P` in the folded octant, each a planar
///   convex quadrilateral (`quadDistanceMm`).
/// \pre `half_up > 0`; `bottom_r`, `top_r`, `bottom_f`, `top_f` > 0.
[[nodiscard]] inline double taperedBoxDistanceMm(SolidPoint const& p, double bottom_r, double top_r,
                                                 double bottom_f, double top_f, double half_up) {
    double const r = std::fabs(p[0]);
    double const f = std::fabs(p[1]);
    double const u = p[2];
    double const slope_r = (top_r - bottom_r) / (2.0 * half_up);
    double const slope_f = (top_f - bottom_f) / (2.0 * half_up);
    double const side =
        (r - ((top_r + bottom_r) / 2.0) - (slope_r * u)) / std::sqrt(1.0 + (slope_r * slope_r));
    double const front =
        (f - ((top_f + bottom_f) / 2.0) - (slope_f * u)) / std::sqrt(1.0 + (slope_f * slope_f));
    double const top = u - half_up;
    double const bottom = -u - half_up;
    if (side <= 0.0 && front <= 0.0 && top <= 0.0 && bottom <= 0.0) {
        return std::max({side, front, top, bottom});
    }
    double const h = half_up;
    std::array<std::array<SolidPoint, 4>, 4> const faces{{
        {{{0.0, 0.0, h}, {top_r, 0.0, h}, {top_r, top_f, h}, {0.0, top_f, h}}},
        {{{0.0, 0.0, -h}, {bottom_r, 0.0, -h}, {bottom_r, bottom_f, -h}, {0.0, bottom_f, -h}}},
        {{{bottom_r, 0.0, -h}, {top_r, 0.0, h}, {top_r, top_f, h}, {bottom_r, bottom_f, -h}}},
        {{{0.0, bottom_f, -h}, {0.0, top_f, h}, {top_r, top_f, h}, {bottom_r, bottom_f, -h}}},
    }};
    SolidPoint const folded{r, f, u};
    double distance = std::numeric_limits<double>::infinity();
    for (std::array<SolidPoint, 4> const& face : faces) {
        distance = std::min(distance, quadDistanceMm(folded, face));
    }
    return distance;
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
///   `k_box`, with `(r, f, u) = p - a`, `ρ = rounding`, `U = half_extents.up - ρ`, `top_r =
///   half_extents.right`, `bottom_r = taper_bottom_half_right` (or `top_r` when 0), `top_f =
///   half_extents.forward`, `bottom_f = taper_bottom_half_forward` (or `top_f` when 0): the solid
///   is `P ⊕ B(ρ)`, with `P = {|u| <= U, |r| <= R(u), |f| <= F(u)}`, `R` linear from `bottom_r -
///   ρ` at `u = -U` to `top_r - ρ` at `u = U`, `F` likewise from `bottom_f - ρ` to `top_f - ρ` (a
///   convex polytope symmetric in `r` and `f`). The value is the exact Euclidean signed distance
///   to that solid: outside `P`, the Euclidean distance to `P` minus `ρ`; inside `P`, the largest
///   signed distance to `P`'s six face planes minus `ρ`. When `bottom_f == top_f` it equals the
///   product formula `sqrt(max(d_trap, 0)² + max(d_slab, 0)²) - ρ` (either positive) or
///   `max(d_trap, d_slab) - ρ`, with `d_trap` the exact 2D signed distance to the `(r, u)`
///   trapezoid of `P` and `d_slab = |f| - (top_f - ρ)`, computed by that formula. So the top and
///   bottom faces lie at `u = ±half_extents.up`, and `half_extents`, `taper_bottom_half_right` and
///   `taper_bottom_half_forward` are outer sizes, reached where the straight walls end (`ρ` inside
///   the top and bottom faces). `bottom_r` and `bottom_f` may each exceed or undercut the top's.
///   Lower-bound property, every shape: a positive value never exceeds the
///   Euclidean distance from the point to the solid (for the ellipsoid because the solid scaled
///   by `k = |(p - a) / h|` contains the solid grown by `(k - 1) min(h)`). A capsule with `a == b`
///   is the sphere of the larger of its two radii (as is any capsule with `|b - a| <= |radius -
///   end_radius|`). Pure, deterministic, finite for finite input.
/// \pre `part` well formed: positive radii and half extents; for a box `0 <= rounding <
///   min(top_f, bottom_f, half_extents.up, top_r, bottom_r)`. A malformed part gives an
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
        case BodyPartShape::k_box: {
            double const rho = detail::solidMm(part.rounding);
            double const top = detail::solidMm(part.half_extents.right);
            double const tapered = detail::solidMm(part.taper_bottom_half_right);
            double const bottom = tapered > 0.0 ? tapered : top;
            double const inner_up = detail::solidMm(part.half_extents.up) - rho;
            double const top_f = detail::solidMm(part.half_extents.forward);
            double const tapered_f = detail::solidMm(part.taper_bottom_half_forward);
            double const bottom_f = tapered_f > 0.0 ? tapered_f : top_f;
            if (bottom_f != top_f) {
                return detail::taperedBoxDistanceMm({rel[0], rel[1], rel[2]}, bottom - rho,
                                                    top - rho, bottom_f - rho, top_f - rho,
                                                    inner_up) -
                       rho;
            }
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
