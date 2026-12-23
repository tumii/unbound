/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rope.hpp"
#include "unbound/structure/structure_primitive.hpp"

// The rope's pure geometry over map structures in untyped millimetre doubles: the axis a pivot
// wraps, the closed-form taut rope around it and the whole rope path. Shared by the sim, both
// renderers and the preview.
namespace unbound {

/// \brief Where the simulation's rope starts: the agent's capsule centre, `position + (0, 0, suit
///   height / 2)`. Does not turn with the view. Pure.
/// \pre `agent.spawn.suit_type` valid.
[[nodiscard]] Vec3<Length> ropeOwnerEnd(PlayerState const& agent);

/// \brief The line a pivot wraps around, in mm: `origin` + t * `direction` for t in
///   [`extent_min`, `extent_max`], wrapped at `radius` at t = 0 (the surface radius plus the rope
///   radius; the rope radius alone for a sharp edge) and at `radius + taper * t` along it.
struct RopeAxis {
    Vec3<double> origin_mm;
    Vec3<double> direction;
    double radius_mm = 0.0;
    double extent_min_mm = 0.0;
    double extent_max_mm = 0.0;
    double taper = 0.0;  ///< Radius gained per mm along `direction`; 0 on all but a frustum.
};

/// \brief The radius of the outer shell of the arc or bend `pipe`, mm: `radius_mm`, plus the wall's
///   thickness (not below 0) on a concave ride. Pure.
[[nodiscard]] double pipeOuterRadius(StructurePrimitive const& pipe);

/// \brief The axis of `feature` of `structure` for a `kind` pivot whose rope neighbours are
///   `far_side_mm` and `owner_side_mm`, or nullopt when `structure` has no such feature or `kind`
///   is `k_point`. `near_mm` is a point near the bend: it picks the place on a bend's circles.
/// \pre `rope_radius_mm > 0`.
/// \detail Box (`k_box`, tapered by its insets), `k_edge`, feature 0..11. Corners in the local
///   frame: bottom b0..b3 = (-hx,-hy), (+hx,-hy), (+hx,+hy), (-hx,+hy) at z = -hz. Top t0..t3 =
///   the same with the insets applied: (-hx+in_neg_x, -hy+in_neg_y), (hx-in_pos_x, -hy+in_neg_y),
///   (hx-in_pos_x, hy-in_pos_y), (-hx+in_neg_x, hy-in_pos_y) at z = +hz. All are turned by
///   Rz(`yaw_rad`) Ry(`pitch_rad`) Rx(`roll_rad`) (structureAxes of world/structure_frame.hpp) and
///   offset by the centre. Edges: 0..3 b_i->b_(i+1 mod 4), 4..7 t_i->t_(i+1 mod 4), 8..11 b_i->t_i.
///   Wedge (`k_wedge`), `k_edge`, feature 0..8: b0..b3 as the box. Ridge r1 = (+hx,-hy,+hz),
///   r2 = (+hx,+hy,+hz). Edges: 0..3 bottom, 4 r1->r2, 5 b1->r1, 6 b2->r2, 7 b0->r1, 8 b3->r2.
///   Every edge axis of both: origin = start vertex, direction = unit(end - start), extent [0,
///   |end - start|], radius = `rope_radius_mm`.
///   Frustum (`k_frustum`), `k_round`, feature 0 (the side): origin = (cx, cy, cz - hz),
///   direction +z, extent [0, 2 hz], taper = (`top_radius_mm` - `radius_mm`) / (2 hz) (0 when hz is
///   0), radius = `radius_mm` + `rope_radius_mm` * sqrt(1 + taper^2): the cone a rope radius off
///   the surface. The neighbours are not read.
///   Sphere (`k_sphere`), `k_round`, feature 0: origin = centre, direction = unit(cross(far - c,
///   owner - c)); when that cross product is shorter than 1e-6 mm^2, unit(cross(far - c, +z)), and
///   if that also degenerates unit(cross(far - c, +x)) (and +z when far lies on the centre).
///   Extent [-inf, +inf], radius = `radius_mm` + `rope_radius_mm`.
///   Capsule (`k_capsule`), `k_round`, feature 0 (its side): origin = centre - half_z_mm * a,
///   direction = a = (cos(yaw_rad) sin(pitch_rad), sin(yaw_rad) sin(pitch_rad), cos(pitch_rad))
///   (the capsule's axis, structureAxes(s).z of world/structure_frame.hpp; roll_rad ignored),
///   extent [0, 2 half_z_mm], radius = radius_mm + rope_radius_mm.
///   Arc and bend (`k_arc`, `k_bend`), with lo and hi the radii of the wall's inner and outer
///   shell, `k_edge`, feature 0..7, the rims:
///   - 0..3, the sweep ends: 2 * end + shell, end 0 at `sweep_start_rad`, 1 at `sweep_start_rad` +
///     `sweep_rad`, shell 0 inner (lo), 1 outer (hi), radius = `rope_radius_mm`. None on a full
///     ring (`sweep_rad` 2 pi). A rounded lip (`ArcEdge::k_rounded`) has feature 2 * end only, at
///     (lo + hi) / 2 with radius (hi - lo) / 2 + `rope_radius_mm`: the rope rolls over the lip.
///     An arc's is the straight line at that place of the section along its length, sheared by
///     `slope`: origin = its end at local -y, extent [0, its length]. A bend's is a circle.
///   - 4..7, the open ends: 4 + 2 * end + shell, end 0 at local y = -length / 2 (bend: phi 0), 1 at
///     +length / 2 (phi `bend_rad`): the circle of that shell within the sweep, radius =
///     `rope_radius_mm`. None at a joined end (`start_joined`, `end_joined`) and on a closed bend.
///   Arc and bend, `k_round`, feature 0, the outer shell, radius = hi + `rope_radius_mm`: an arc's
///   own axis over its length, sheared by `slope` (origin = its end at local -y); a bend's
///   centreline, a circle. On a slope and on a bend that cylinder only stands in for the shell.
///   A circle's axis is its tangent at the angle where |P - far| + |P - owner| is least, searched
///   within 0.3 rad of `near_mm`'s angle and inside the circle's range: origin = that point of the
///   circle, direction toward increasing angle (of the bend, or of the sweep), extent [-inf, +inf],
///   but 0 for the lower (upper) limit when the point is the start (end) of the circle's range. A
///   circle of radius 0 has none.
///   Every other (kind, structure, feature) combination: nullopt. Pure.
[[nodiscard]] std::optional<RopeAxis> ropePivotAxis(StructurePrimitive const& structure,
                                                    RopePivotKind kind, std::uint8_t feature,
                                                    Vec3<double> const& far_side_mm,
                                                    Vec3<double> const& owner_side_mm,
                                                    Vec3<double> const& near_mm,
                                                    double rope_radius_mm);

/// \brief The length of a rope lying `wrapped_rad` round `axis` between the axial coordinates
///   `z_far_mm` and `z_owner_mm`.
/// \pre `wrapped_rad >= 0`; both ends on the same side of a cone's apex.
/// \detail Taper 0 (less than 1e-6 either way): the helix, sqrt((radius * wrapped)^2 + dz^2). Else
///   the straight line on the unrolled cone: with a and b the distances of the ends from the apex
///   along the surface, sqrt(1 + taper^2) * |z + radius / taper|, and the angle turn = wrapped *
///   |taper| / sqrt(1 + taper^2), at most pi, it is sqrt(a^2 + b^2 - 2 a b cos(turn)). Pure.
[[nodiscard]] double wrappedLength(RopeAxis const& axis, double wrapped_rad, double z_far_mm,
                                   double z_owner_mm);

/// \brief A solved pivot: the two contact points, the wrapped angle, the arc and full lengths,
///   and whether the rope still wraps it.
struct PivotSolution {
    Vec3<double> far_point_mm;
    Vec3<double> owner_point_mm;
    double wrapped_rad = 0.0;
    double arc_length_mm = 0.0;
    double path_length_mm = 0.0;
    bool holds = false;
    bool clamped = false;  ///< An edge the taut rope would leave past one of its ends.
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
///   = T_P. `clamped` = `clamp_to_extent` and z_TA or z_TP lay outside the extent before that.
///   `arc_length_mm` = `wrappedLength(axis, wrapped, z_TA, z_TP)`. `path_length_mm` = |A - T_A| +
///   `arc_length_mm` + |T_P - P|. Unclamped, with wrapped >= 0, this equals sqrt((t_A + r *
///   wrapped + t_P)^2 + dz^2), the unrolled straight line.
///   With a taper of 1e-6 or more either way r is, at each end X and at each contact, the radius
///   at its own axial coordinate, r_X = radius + taper * z_X (d_X = max(|q_X|, |r_X|); r_X is
///   negative beyond the apex). The contacts come from the cone unrolled about its apex: a rope is
///   a straight line there, X lies at the angle psi_X = atan2(t_X, r_X * sqrt(1 + taper^2) /
///   |taper|) outside its contact, and wrapped shrinks by |taper| / sqrt(1 + taper^2). When the
///   whole unrolled angle between A and P is not inside (0, pi), the short way leads over the apex
///   or the rope clears the cone: the result is a default PivotSolution, `holds` false.
///   `holds` = wrapped > 0 and, without `clamp_to_extent`, both z_TA and z_TP inside the extent
///   (a rope that slides off the end of a pole releases it). A straight rope (A, axis and P in
///   line, rope tangent) gives wrapped = 0 and `holds` false; a rope that clears the axis on the
///   `winding` side gives a negative wrapped and `holds` false. Pure; no rounding.
[[nodiscard]] PivotSolution solvePivot(RopeAxis const& axis, int winding,
                                       double previous_wrapped_rad, Vec3<double> const& far_side_mm,
                                       Vec3<double> const& owner_side_mm, bool clamp_to_extent);

/// \brief The fewest arc samples `ropePath` emits per full turn of a pivot it draws as an arc.
inline constexpr int k_rope_arc_samples_per_turn = 16;

/// \brief The farthest a chord between two neighbouring arc points of `ropePath` leaves the arc, in
///   mm: a fifth of the rope's radius.
inline constexpr double k_rope_arc_sagitta_mm = 3.0;

/// \brief A rope as a line of points from its owner end to its far end, and its length.
struct RopePath {
    std::vector<Vec3<double>> points_mm;
    double length_mm = 0.0;
};

/// \brief The rope path of `grapple` from `owner_end_mm` to `far_end_mm` over its stored pivots,
///   reading round pivots' axes from `structures`.
/// \pre `grapple.pivot_count <= k_rope_max_pivots`.
/// \detail `points_mm` starts with `owner_end_mm`. Then, for pivot i = 0..pivot_count-1 (owner
///   side first): `pivots[i].owner_point`; for a pivot whose
///   `ropePivotAxis(structures[structure], kind, feature, its far neighbour, its owner neighbour,
///   its owner_point, Grapple::rope_radius)` has a value and which is a `k_round` or a `k_edge` of
///   a radius above 1.5 rope radii (a rounded lip),
///   n = clamp(ceil(wrapped / step), 1, 256) - 1 interior arc points. step = the smaller of 2 pi /
///   k_rope_arc_samples_per_turn and 2 acos(1 - k_rope_arc_sagitta_mm / r), r the larger radius of
///   the axis at the two contacts (at least k_rope_arc_sagitta_mm), so up to that cap no chord
///   leaves the arc by more than k_rope_arc_sagitta_mm. The points are evenly spaced in angle from
///   `owner_point` back to `far_point`, turning by `winding` * wrapped in total, on the curve the
///   rope takes: the helix about that axis at its radius (evenly spaced in axial coordinate too),
///   or on a cone the straight line of its unrolled surface. Then `pivots[i].far_point` when it
///   differs from `owner_point`. The list ends with `far_end_mm`. A pivot's far neighbour is the
///   next pivot's `owner_point` or `far_end_mm`; its owner neighbour is the previous pivot's
///   `far_point` or `owner_end_mm`.
///   `length_mm` = the sum of the straight legs (owner end to the first contact, between pivots,
///   last contact to the far end) plus every pivot's arc length, `wrappedLength(its axis, wrapped,
///   the axial coordinates of its two contact points)`. `wrapped` = `wrapped_urad * 1e-6`. A pivot
///   whose structure index is out of range, or whose axis is nullopt (every `k_point`), contributes
///   its two points (one when they are equal) and the straight distance between them, no arc. With
///   `pivot_count == 0`: `[owner_end_mm, far_end_mm]`, length = their distance. Pure.
[[nodiscard]] RopePath ropePath(AgentGrapple const& grapple, Vec3<double> const& owner_end_mm,
                                Vec3<double> const& far_end_mm,
                                std::span<StructurePrimitive const> structures);

}  // namespace unbound
