/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/vec3.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief Whether `point_mm` lies inside `structure` (surface inclusive).
/// \detail Worked in the structure's local frame (structureLocalPoint, world/structure_frame.hpp:
///   world - centre, rotated by the inverse of structureAxes). For an untilted structure that is
///   the yaw-local frame (rotated by -yaw_rad).
///   Box: |local z| <= half_z and local (x, y) inside `boxSectionAt(box, local z)` (each side
///   inclusive); a plain box (no top inset) is inside its local half-extents on all three axes,
///   as before. Wedge: inside the box footprint
///   (|local x| <= half_x, |local y| <= half_y, local z >= -half_z) AND on the solid side of
///   the slanted top face (local z <= local x * half_z / half_x, the ramp rising from
///   -half_z at local -x to +half_z at local +x). A tilted box or wedge (structureTilted) is the
///   same solid rigidly turned: for every local point l, structureContainsPoint(s,
///   structureWorldPoint(s, l)) equals the result for s with pitch_rad = roll_rad = 0 at
///   structureWorldPoint of that untilted s and l. Pipe (k_arc): within the extrusion span
///   (|local y| <= length_mm / 2) and either (a) the radial distance from the local x-z axis
///   lies within [inner, outer] shell radius (arc_concave selects which shell is radius_mm)
///   and the point's sweep angle (0 at local -z, increasing toward local +x) lies within
///   [sweep_start_rad, sweep_start_rad + sweep_rad] (a sweep_rad >= 2*pi covers every angle),
///   or (b) arc_edge is k_rounded and the point falls within the rounded lip disc (radius
///   (outer - inner) / 2, centered at the shell midline along one sweep end's radial
///   direction) that fills in the corner a straight cut would leave empty. A sloped arc (slope !=
///   0) is the level arc sheared along local y: the point (x, y, z) is inside iff (x, y, z -
///   slope * y) is inside the same arc with slope 0. Pure.
///   Frustum (k_frustum, world axes, yaw ignored): center_z - half_z <= z <= center_z + half_z
///   and the horizontal distance from the axis is at most the radius linearly interpolated
///   between radius_mm (bottom) and top_radius_mm (top) at that z. Sphere (k_sphere, yaw
///   ignored): |point - centre| <= radius_mm. Both surface inclusive. Bend (k_bend): with
///   bendMeridianAt(bend, x, y) = (phi, s, in_range) (pipe_bend.hpp), the point is inside iff
///   in_range (phi <= bend_rad) and (s, z - center_z) lies inside the arc cross-section the same
///   fields describe (the shell band and sweep test plus the rounded lips above), surface
///   inclusive -- except that a bowl's sweep end on the bend axis (bendSweepEndFaced false) has
///   no lip. So a corner with bend_rad = 2*pi is the torus whose containment is that of the arc
///   cross-section at (d - bend_radius_mm, z - center_z) for every phi, and a point on a bowl's
///   axis is tested at s = 0 in the phi = 0 half-plane.
///   Capsule (k_capsule): the distance from the point to the segment from centre - half_z_mm * a
///   to centre + half_z_mm * a (a = structureAxes(structure).z) is at most radius_mm, surface
///   inclusive; so a capsule with half_z_mm 0 contains exactly what the k_sphere of the same centre
///   and radius contains, and a pitched capsule is the upright one rigidly turned about its centre.
/// \pre A tapered box (boxIsTapered) has `half_z_mm > 0` (boxSectionAt divides by it; the bake
///   guarantees it through boxShapeValid). A plain box has no such requirement.
[[nodiscard]] bool structureContainsPoint(StructurePrimitive const& structure,
                                          Vec3<double> const& point_mm);

}  // namespace unbound
