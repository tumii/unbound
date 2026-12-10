/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <limits>
#include <span>
#include <vector>

#include "src/unbound/world/map_data.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief Total length in mm of the parts of the segment from `a_mm` to `b_mm` that lie inside
///   the map's solid.
/// \pre Every coordinate of `a_mm` and `b_mm` is finite; every layer height of `map` is finite
///   (MapLayer); `stop_at_mm > 0` (+infinity allowed).
/// \detail A point is solid iff `pointInSolidColumn(map, x, y, z)` holds or
///   `structureContainsPoint(s, p)` holds for some `s` in `map.structures`: clearanceAlong's
///   sample rule, surface inclusive. Deployables are not map solid. Points outside the map's
///   horizontal extent read the nearest edge column, as pointInSolidColumn does.
///   The result is |b - a| times the measure of the set of t in [0, 1] whose point
///   a + t (b - a) is solid, to within 0.01 mm. Nothing is sampled: a solid of any thickness
///   the segment crosses is counted (a 0.5 mm slab crossed square-on gives 0.5 mm), and so is a
///   segment lying in a face, along that face.
///   0 when a == b. Symmetric: swapping a and b gives the same value within 0.01 mm.
///   With L the true length: returns L when L < stop_at_mm; otherwise returns some value
///   >= stop_at_mm (the computation may stop there). The default always returns L.
///   Each source (the terrain and region columns, each structure) is split at every parameter
///   where the segment may cross its boundary: the real roots of its boundary polynomials in t
///   (degree at most 4), found exactly by bisecting the monotone brackets between the roots of
///   their derivative chains. Each piece between two such parameters is wholly inside or wholly
///   outside the source, and its midpoint decides which.
///   Pure; safe to call from several threads at once.
/// \todo ISSUE 26-12-08-12 Sampled line tests could use the exact segment query
[[nodiscard]] double segmentSolidLength(
    GameMap const& map, Vec3<double> const& a_mm, Vec3<double> const& b_mm,
    double stop_at_mm = std::numeric_limits<double>::infinity());

/// \brief A region footprint's plan-view bounding box in mm.
struct RegionPlanBox {
    double min_x = 0.0;
    double min_y = 0.0;
    double max_x = 0.0;
    double max_y = 0.0;
};

/// \brief The plan bounding box of each of `map.regions`' footprints, region i at index i: a
///   circle's centre +/- radius, a wall's two ends +/- half width, a polygon's least and greatest
///   point coordinates. Pure.
[[nodiscard]] std::vector<RegionPlanBox> regionPlanBoxes(GameMap const& map);

/// \brief `segmentSolidLength(map, a_mm, b_mm, stop_at_mm)`, bit for bit, reading the regions'
///   plan boxes from `region_boxes` instead of deriving them per query.
/// \detail A caller testing several segments against one map builds the boxes once. An empty
///   `region_boxes` derives them, as the overload without it does.
/// \pre `region_boxes` is empty or equals `regionPlanBoxes(map)`; otherwise as the overload
///   without it.
[[nodiscard]] double segmentSolidLength(
    GameMap const& map, std::span<RegionPlanBox const> region_boxes, Vec3<double> const& a_mm,
    Vec3<double> const& b_mm, double stop_at_mm = std::numeric_limits<double>::infinity());

}  // namespace unbound
