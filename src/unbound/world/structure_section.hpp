/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>
#include <utility>
#include <vector>

#include "unbound/common/types.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {

/// \brief A z interval in world millimetres, bottom <= top.
struct ColumnSpan {
    double bottom_mm = 0.0;
    double top_mm = 0.0;
};

/// \brief How many equally spaced directions structureSlicePoints starts a capsule's cut with.
/// \detail 360 / 48 = 7.5 degrees, the 3D structure mesh's facet turn bound
///   (render/structure_mesh.hpp k_structure_turn_rad).
inline constexpr int k_capsule_slice_directions = 48;

/// \brief The most an edge of a capsule's slice polygon lies inside the cut it approximates (mm),
///   below the refinement depth cap: the 3D structure mesh's chord gap (k_structure_gap_mm).
inline constexpr double k_capsule_slice_gap_mm = 10.0;

/// \brief How many times structureSlicePoints halves one starting edge of a capsule's cut at most.
inline constexpr int k_capsule_slice_max_depth = 6;

/// \brief The world z interval where the vertical line through world (x_mm, y_mm) lies inside
///   `s`, a box or wedge in any orientation or a capsule; std::nullopt when the line misses it or
///   `s` is another kind.
/// \pre A box or wedge has half_x_mm, half_y_mm, half_z_mm > 0, and a box boxShapeValid. A
///   capsule has radius_mm > 0 and half_z_mm >= 0.
/// \detail Box and wedge: the solid is the convex hull of structureCorners(s) placed by
///   structureAxes. Capsule: every point within radius_mm of the segment centre -+ half_z_mm * a,
///   a = structureAxes(s).z (pitch read, roll ignored). For every kind, the solid
///   structureContainsPoint tests: every z strictly inside [bottom_mm, top_mm] at (x, y) is
///   contained, and every z outside it is not (to rounding: 1e-3 mm). A line that only touches
///   the surface (an edge or vertical face of a box or wedge, a tangent of a capsule) may return
///   a span with bottom_mm == top_mm or nothing. Pure.
[[nodiscard]] std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s,
                                                            double x_mm, double y_mm);

/// \brief Points on the cut of `s` by the vertical plane through `slice`'s line, as (slice
///   coordinate, world z) pairs, whose convex hull is (box, wedge) or approximates from inside
///   (capsule) the cross-section; empty when the plane misses the solid or `s` is another kind.
/// \pre As structureColumnSpan; `slice.direction` is a unit vector with z == 0.
/// \detail The slice coordinate of a world point q is (q.x - origin.x) * direction.x + (q.y -
///   origin.y) * direction.y (renderer.hpp's sliceCoordinate).
///   Box and wedge (any orientation): unordered, possibly repeated. Each point is where one edge
///   of the solid (box: 12, wedge: 9, between structureCorners placed by structureWorldPoint)
///   crosses the plane, or both ends of an edge lying in it. So every point lies on the solid's
///   surface and in the plane, and the convex hull of the points is the solid's cross-section: a
///   plane point lies inside the hull exactly when structureContainsPoint holds there (to 1e-2
///   mm).
///   Capsule: empty when the plane misses or only touches it (the axis segment's smallest
///   distance to the plane is >= radius_mm). Otherwise at least k_capsule_slice_directions
///   points in convex position, ordered counter-clockwise in (s, z), each a point of the
///   cross-section where s * cos(theta) + z * sin(theta) is largest for some direction theta:
///   first the points for theta_k = 2 pi k / k_capsule_slice_directions, then between each
///   neighbouring pair the support point in the direction of their edge's outward normal,
///   inserted while it lies more than k_capsule_slice_gap_mm beyond that edge, recursively, at
///   most k_capsule_slice_max_depth levels below a starting edge. Every point lies on the
///   capsule's surface (its distance to the axis segment is radius_mm to 1e-6 mm) and in the
///   plane, so the polygon lies inside the cross-section; below the depth cap every plane point
///   whose distance to the axis segment is at most radius_mm - k_capsule_slice_gap_mm lies inside
///   the polygon. Pure.
[[nodiscard]] std::vector<std::pair<double, double>> structureSlicePoints(
    Slice const& slice, StructurePrimitive const& s);

}  // namespace unbound
