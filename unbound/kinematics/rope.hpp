#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/vec3.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The rope's pure geometry over map structures in untyped millimetre doubles: the axis a pivot
// wraps and the closed-form taut rope around it. Shared by the sim, both renderers and the preview.
namespace unbound {

/// \brief The line a pivot wraps around, in mm: `origin` + t * `direction` for t in
///   [`extent_min`, `extent_max`], wrapped at `radius` (the surface radius plus the rope radius;
///   the rope radius alone for an edge).
struct RopeAxis {
    Vec3<double> origin_mm;
    Vec3<double> direction;
    double radius_mm = 0.0;
    double extent_min_mm = 0.0;
    double extent_max_mm = 0.0;
};

/// \brief The axis of `feature` of `structure` for a `kind` pivot whose rope neighbours are
///   `far_side_mm` and `owner_side_mm`, or nullopt when `structure` has no such feature or `kind`
///   is `k_point`.
/// \pre `rope_radius_mm > 0`.
/// \detail Box (`k_box`, tapered by its insets), `k_edge`, feature 0..11. Corners in the yaw-local
///   frame: bottom b0..b3 = (-hx,-hy), (+hx,-hy), (+hx,+hy), (-hx,+hy) at z = -hz. Top t0..t3 =
///   the same with the insets applied: (-hx+in_neg_x, -hy+in_neg_y), (hx-in_pos_x, -hy+in_neg_y),
///   (hx-in_pos_x, hy-in_pos_y), (-hx+in_neg_x, hy-in_pos_y) at z = +hz. All are rotated by
///   `yaw_rad` (local (x, y) maps to (cos yaw x - sin yaw y, sin yaw x + cos yaw y)) and offset by
///   the centre. Edges: 0..3 b_i->b_(i+1 mod 4), 4..7 t_i->t_(i+1 mod 4), 8..11 b_i->t_i.
///   Wedge (`k_wedge`), `k_edge`, feature 0..8: b0..b3 as the box. Ridge r1 = (+hx,-hy,+hz),
///   r2 = (+hx,+hy,+hz). Edges: 0..3 bottom, 4 r1->r2, 5 b1->r1, 6 b2->r2, 7 b0->r1, 8 b3->r2.
///   Every edge axis: origin = start vertex, direction = unit(end - start), extent [0, |end -
///   start|], radius = `rope_radius_mm`.
///   Frustum (`k_frustum`), `k_round`, feature 0 (the side): origin = (cx, cy, cz - hz),
///   direction +z, extent [0, 2 hz], radius = r(zm) + `rope_radius_mm` with r(z) = `radius_mm` +
///   (`top_radius_mm` - `radius_mm`) * z / (2 hz) (`radius_mm` when hz is 0) and zm = the mean of
///   both neighbours' z minus the origin's z, clamped to [0, 2 hz] (exact for a cylinder, an
///   approximation on a cone).
///   Sphere (`k_sphere`), `k_round`, feature 0: origin = centre, direction = unit(cross(far - c,
///   owner - c)); when that cross product is shorter than 1e-6 mm^2, unit(cross(far - c, +z)), and
///   if that also degenerates unit(cross(far - c, +x)) (and +z when far lies on the centre).
///   Extent [-inf, +inf], radius = `radius_mm` + `rope_radius_mm`.
///   Every other (kind, structure, feature) combination: nullopt. Pure.
[[nodiscard]] std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure,
                                                    RopePivotKind kind, std::uint8_t feature,
                                                    Vec3<double> const& far_side_mm,
                                                    Vec3<double> const& owner_side_mm,
                                                    double rope_radius_mm);

/// \brief A solved pivot: the two contact points, the wrapped angle, the arc and full lengths,
///   and whether the rope still wraps it.
struct PivotSolution {
    Vec3<double> far_point_mm;
    Vec3<double> owner_point_mm;
    double wrapped_rad = 0.0;
    double arc_length_mm = 0.0;
    double path_length_mm = 0.0;
    bool holds = false;
};

/// \brief The shortest rope from `far_side_mm` (A) around `axis` in `winding` direction to
///   `owner_side_mm` (P), continuing a wrap of `previous_wrapped_rad`.
/// \pre `axis.direction` is a unit vector; `axis.radius_mm >= 0`; `winding` is +1 or -1;
///   `previous_wrapped_rad >= 0`.
/// \detail Frame: e1 = unit of (A - origin) without its `direction` component (when shorter than
///   1e-9 mm: unit(cross(direction, +x)), or unit(cross(direction, +y)) when that degenerates),
///   e2 = cross(direction, e1). `winding` +1 runs the rope from A toward increasing angle about
///   `direction` (counter-clockwise seen from the tip of `direction`), -1 the other way. Per X in
///   {A, P}:
///   - z_X = dot(X - origin, direction);
///   - q_X = its (e1, e2) coordinates;
///   - d_X = max(|q_X|, r);
///   - phi_X = atan2(q_X);
///   - alpha_X = acos(r / d_X) (pi/2 when r = 0);
///   - t_X = sqrt(d_X^2 - r^2).
///   Tangent angles tau_A = phi_A + winding * alpha_A and tau_P = phi_P - winding * alpha_P.
///   theta_geo = winding * (tau_P - tau_A) reduced into [0, 2 pi). `wrapped_rad` = theta_geo +
///   2 pi k with the integer k (negative allowed) minimising |wrapped - previous| (the smaller
///   wrapped on a tie), so windings accumulate turn by turn.
///   L_planar = t_A + r * wrapped + t_P (the unrolled planar length) and dz = z_P - z_A. Contact
///   axial coordinates: z_TA = z_A + dz * t_A / L_planar and z_TP = z_A + dz * (t_A + r *
///   wrapped) / L_planar (both z_A when L_planar is 0).
///   For `clamp_to_extent` (an edge), both are clamped into the extent. Points: T_X = origin +
///   direction * z_TX + r * (cos tau_X e1 + sin tau_X e2). `far_point_mm` = T_A, `owner_point_mm`
///   = T_P.
///   `arc_length_mm` = sqrt((r * wrapped)^2 + (z_TP - z_TA)^2). `path_length_mm` = |A - T_A| +
///   `arc_length_mm` + |T_P - P|. Unclamped, with wrapped >= 0, this equals sqrt((t_A + r *
///   wrapped + t_P)^2 + dz^2), the unrolled straight line.
///   `holds` = wrapped > 0 and, without `clamp_to_extent`, both z_TA and z_TP inside the extent
///   (a rope that slides off the end of a pole releases it). A straight rope (A, axis and P in
///   line, rope tangent) gives wrapped = 0 and `holds` false; a rope that clears the axis on the
///   `winding` side gives a negative wrapped and `holds` false. Pure; no rounding.
[[nodiscard]] PivotSolution solvePivot(RopeAxis const& axis, int winding,
                                       double previous_wrapped_rad, Vec3<double> const& far_side_mm,
                                       Vec3<double> const& owner_side_mm, bool clamp_to_extent);

}  // namespace unbound
