/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/structure/structure_style.hpp"

namespace unbound {

/// \brief Plan-view shape of a region's footprint.
/// \detail `k_wall` is a thick line segment (a 2D capsule): flat sides
/// parallel to the segment, half-circle caps at the ends.
enum class RegionShape : std::uint8_t {
    k_circle = 0,
    k_polygon = 1,
    k_wall = 2,
};

/// \brief Whether a region carves solid away (k_void) or fills a gap in
/// (k_solid), applied inside its footprint over base solidity from layer
/// parity.
enum class RegionSign : std::uint8_t {
    k_void = 0,
    k_solid = 1,
};

/// \brief Which vertical span a region's override applies over.
enum class RegionExtent : std::uint8_t {
    k_layer_gap = 0,     ///< The whole interval between base_layer and
                         ///< base_layer+1, following both faces (a shaft
                         ///< through a slab).
    k_layer_offset = 1,  ///< base_layer's surface height + [z_min_mm, z_max_mm].
    k_z_span = 2,        ///< Absolute world [z_min_mm, z_max_mm].
};

/// \brief One vertex of a polygon footprint.
/// \detail Polygon shapes index into the shared pool on
/// GameMap::region_points rather than owning their own vector, so every
/// record that names a footprint stays flat.
struct RegionPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
};

/// \brief A plan-view footprint on its own: the shape tag plus the fields
/// that shape reads, with no vertical span and no solid/void meaning.
/// \detail THE map's one footprint vocabulary -- anything else placed on the
/// ground plane (a spawn zone, say) names its extent with this rather than a
/// second geometry language. A polygon's vertices live outside the record,
/// indexed by [first_point, first_point + point_count) into
/// GameMap::region_points.
struct PlanShape {
    RegionShape shape = RegionShape::k_circle;

    // k_circle: center + radius.
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double radius_mm = 0.0;

    // k_wall: a thick segment from (ax_mm, ay_mm) to (bx_mm, by_mm),
    // half_width_mm to either side plus round caps at the ends.
    double ax_mm = 0.0;
    double ay_mm = 0.0;
    double bx_mm = 0.0;
    double by_mm = 0.0;
    double half_width_mm = 0.0;

    // k_polygon: vertex range into GameMap::region_points, a simple polygon.
    std::uint32_t first_point = 0;
    std::uint32_t point_count = 0;
};

/// \brief An analytic plan-view shape that overrides base solidity (from
/// layer parity) inside its footprint, over the vertical span `extent`
/// names.
/// \detail No pointers; one optional render style. A polygon's vertices live
/// outside the record, indexed by [first_point, first_point + point_count)
/// into GameMap::region_points.
/// \todo ISSUE 26-08-03-01 Region boundary limits: vertical walls, top climb, re-probe
/// \todo ISSUE 26-08-03-04 Region freeform path and straight-segment height resampling
struct Region {
    RegionShape shape = RegionShape::k_circle;
    RegionSign sign = RegionSign::k_void;
    RegionExtent extent = RegionExtent::k_layer_gap;

    // k_layer_gap / k_layer_offset: the layer the span is measured against;
    // k_layer_gap also reads base_layer + 1's own surface. Unused by k_z_span.
    std::uint32_t base_layer = 0;

    // k_layer_offset: added to base_layer's surface height, giving [surface +
    // z_min_mm, surface + z_max_mm]. k_z_span: absolute world z. Unused by
    // k_layer_gap (that extent follows both slab faces exactly, no z needed).
    double z_min_mm = 0.0;
    double z_max_mm = 0.0;

    // k_circle footprint: center + radius.
    double center_x_mm = 0.0;
    double center_y_mm = 0.0;
    double radius_mm = 0.0;

    // k_wall footprint: a thick segment from (ax_mm, ay_mm) to (bx_mm, by_mm),
    // half_width_mm to either side plus round caps at the ends.
    double ax_mm = 0.0;
    double ay_mm = 0.0;
    double bx_mm = 0.0;
    double by_mm = 0.0;
    double half_width_mm = 0.0;

    // k_polygon footprint: vertex range [first_point, first_point +
    // point_count) into GameMap::region_points, tracing a simple polygon.
    std::uint32_t first_point = 0;
    std::uint32_t point_count = 0;

    // Render only: when set, this region's walls are drawn by the structure pass in this style
    // (fill, 1 m grid, rim outline) instead of the terrain pass; unset = today's look. The sim
    // never reads it.
    std::optional<StructureStyle> style;
};

/// \brief A region's footprint alone.
/// \detail Region spells the same fields inline (its record is flat, and
/// on-disk), so this is the one adapter between the two -- every footprint
/// query takes a PlanShape and reads a Region through here.
[[nodiscard]] constexpr PlanShape planShapeOf(Region const& r) {
    return PlanShape{
        .shape = r.shape,
        .center_x_mm = r.center_x_mm,
        .center_y_mm = r.center_y_mm,
        .radius_mm = r.radius_mm,
        .ax_mm = r.ax_mm,
        .ay_mm = r.ay_mm,
        .bx_mm = r.bx_mm,
        .by_mm = r.by_mm,
        .half_width_mm = r.half_width_mm,
        .first_point = r.first_point,
        .point_count = r.point_count,
    };
}

/// \brief The inverse of planShapeOf: writes a footprint back onto `*r`,
/// leaving its sign/extent/z span untouched.
/// \pre `r` is non-null.
constexpr void setPlanShape(Region* r, PlanShape const& s) {
    r->shape = s.shape;
    r->center_x_mm = s.center_x_mm;
    r->center_y_mm = s.center_y_mm;
    r->radius_mm = s.radius_mm;
    r->ax_mm = s.ax_mm;
    r->ay_mm = s.ay_mm;
    r->bx_mm = s.bx_mm;
    r->by_mm = s.by_mm;
    r->half_width_mm = s.half_width_mm;
    r->first_point = s.first_point;
    r->point_count = s.point_count;
}

}  // namespace unbound
