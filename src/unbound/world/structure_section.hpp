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

/// \brief The world z interval where the vertical line through world (x_mm, y_mm) lies inside
///   `s`, a box or wedge in any orientation; std::nullopt when the line misses it or `s` is
///   another kind.
/// \pre A box or wedge has half_x_mm, half_y_mm, half_z_mm > 0, and a box boxShapeValid.
/// \detail The solid is the convex hull of structureCorners(s) placed by structureAxes, the
///   solid structureContainsPoint tests. Every z strictly inside [bottom_mm, top_mm] at (x, y) is
///   contained, and every z outside it is not (to rounding: 1e-3 mm). A line that only touches an
///   edge or a vertical face may return a span with bottom_mm == top_mm or nothing. Pure.
[[nodiscard]] std::optional<ColumnSpan> structureColumnSpan(StructurePrimitive const& s,
                                                            double x_mm, double y_mm);

/// \brief The corners of the cut of `s` (a box or wedge in any orientation) by the vertical
///   plane through `slice`'s line, as (slice coordinate, world z) pairs; unordered, possibly
///   repeated; empty when the plane misses the solid or `s` is another kind.
/// \pre As structureColumnSpan; `slice.direction` is a unit vector with z == 0.
/// \detail The slice coordinate of a world point q is (q.x - origin.x) * direction.x + (q.y -
///   origin.y) * direction.y (renderer.hpp's sliceCoordinate). Each point is where one edge of
///   the solid (box: 12, wedge: 9, between structureCorners placed by structureWorldPoint)
///   crosses the plane, or both ends of an edge lying in it. So every point lies on the solid's
///   surface and in the plane, and the convex hull of the points is the solid's cross-section:
///   a plane point lies inside the hull exactly when structureContainsPoint holds there (to 1e-2
///   mm). Pure.
[[nodiscard]] std::vector<std::pair<double, double>> structureSlicePoints(
    Slice const& slice, StructurePrimitive const& s);

}  // namespace unbound
