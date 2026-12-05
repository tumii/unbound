/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound {

/// \brief Distance in mm from (px, py) to the segment a-b, and the segment's nearest point in
///   (*out_x, *out_y).
/// \detail A segment shorter than 1e-6 mm (squared length <= 1e-12) is treated as the point a.
/// \pre out_x and out_y are non-null.
inline double distancePointToSegment(double px, double py, double ax, double ay, double bx,
                                     double by, double* out_x, double* out_y) {
    double const dx = bx - ax;
    double const dy = by - ay;
    double const len2 = dx * dx + dy * dy;
    double const t =
        len2 > 1e-12 ? std::clamp(((px - ax) * dx + (py - ay) * dy) / len2, 0.0, 1.0) : 0.0;
    *out_x = ax + dx * t;
    *out_y = ay + dy * t;
    return std::hypot(px - *out_x, py - *out_y);
}

/// \brief pointInPlanShape's k_circle case: closed, distance to the centre <= radius.
/// \pre s.shape == RegionShape::k_circle (the circle fields are read whatever the shape says).
inline bool pointInCircle(PlanShape const& s, double x, double y) {
    double const dx = x - s.center_x_mm;
    double const dy = y - s.center_y_mm;
    return dx * dx + dy * dy <= s.radius_mm * s.radius_mm;
}

/// \brief pointInPlanShape's k_wall case: closed, distance to the segment <= half_width.
/// \pre s.shape == RegionShape::k_wall.
inline bool pointInWall(PlanShape const& s, double x, double y) {
    double nx = 0.0, ny = 0.0;
    double const d = distancePointToSegment(x, y, s.ax_mm, s.ay_mm, s.bx_mm, s.by_mm, &nx, &ny);
    return d <= s.half_width_mm;
}

/// \brief pointInPlanShape's k_polygon case: the half-open even-odd crossing test over
///   `map.region_points[s.first_point .. s.first_point + s.point_count)`; false when
///   point_count < 3.
/// \pre The index range lies inside `map.region_points`.
inline bool pointInPolygon(GameMap const& map, PlanShape const& s, double x, double y) {
    std::size_t const n = s.point_count;
    if (n < 3) return false;
    bool inside = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        RegionPoint const& a = map.region_points[s.first_point + i];
        RegionPoint const& b = map.region_points[s.first_point + j];
        bool const crosses = (a.y_mm > y) != (b.y_mm > y) &&
                             x < (b.x_mm - a.x_mm) * (y - a.y_mm) / (b.y_mm - a.y_mm) + a.x_mm;
        if (crosses) inside = !inside;
    }
    return inside;
}

/// \brief The same analytic test over a bare footprint -- what a spawn zone
/// (or anything else placed on the ground plane) is tested against.
/// \detail `map` is read only for the shared polygon vertex pool. Boundary behaviour per shape:
///   k_circle is closed (distance <= radius is inside); k_wall is closed (distance to the segment
///   <= half_width is inside); k_polygon is HALF-OPEN (even-odd crossing test): points on a
///   left/bottom edge usually count as inside, points on a right/top edge as outside, and a vertex
///   may go either way -- callers that need edges included use pointInOrOnPlanShape.
/// \todo ISSUE 26-07-31-04 Map compiler: layer-0 placement, zone mirror, z rounding, polygon rule
[[nodiscard]] inline bool pointInPlanShape(GameMap const& map, PlanShape const& shape, double x_mm,
                                           double y_mm) {
    switch (shape.shape) {
        case RegionShape::k_circle:
            return pointInCircle(shape, x_mm, y_mm);
        case RegionShape::k_wall:
            return pointInWall(shape, x_mm, y_mm);
        case RegionShape::k_polygon:
            return pointInPolygon(map, shape, x_mm, y_mm);
    }
    return false;
}

/// \brief pointInPlanShape with the boundary included for every shape: additionally true when
///   (x_mm, y_mm) lies on a polygon edge (distance to the edge segment <= 1e-6 mm), vertices
///   included. Circles and walls are unchanged (already closed). Pure.
/// \pre A polygon footprint is a baked one (point_count >= 3, indexing `map.region_points`).
[[nodiscard]] inline bool pointInOrOnPlanShape(GameMap const& map, PlanShape const& shape,
                                               double x_mm, double y_mm) {
    if (pointInPlanShape(map, shape, x_mm, y_mm)) return true;
    if (shape.shape != RegionShape::k_polygon || shape.point_count < 2) return false;
    constexpr double k_on_edge_tolerance_mm = 1e-6;
    std::size_t const n = shape.point_count;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        RegionPoint const& a = map.region_points[shape.first_point + i];
        RegionPoint const& b = map.region_points[shape.first_point + j];
        double nx = 0.0, ny = 0.0;
        if (distancePointToSegment(x_mm, y_mm, a.x_mm, a.y_mm, b.x_mm, b.y_mm, &nx, &ny) <=
            k_on_edge_tolerance_mm) {
            return true;
        }
    }
    return false;
}

/// \brief True iff (x_mm, y_mm) lies inside `region`'s plan-view footprint.
/// \detail The same analytic point-in-shape test solidIntervals/
/// nearestBoundaries use internally, exposed so a renderer's surface clip
/// tests exactly the geometry the sim carved rather than a second
/// implementation of the same curve.
[[nodiscard]] inline bool pointInRegionFootprint(GameMap const& map, Region const& region,
                                                 double x_mm, double y_mm) {
    return pointInPlanShape(map, planShapeOf(region), x_mm, y_mm);
}

}  // namespace unbound
