#pragma once

#include <cstdint>

namespace fpsz {

// Plan-view shape of a region's footprint. `k_wall` is a thick line segment
// (a 2D capsule): flat sides parallel to the segment, half-circle caps at the
// ends.
enum class RegionShape : std::uint8_t {
    k_circle = 0,
    k_polygon = 1,
    k_wall = 2,
};

// Whether a region carves solid away (k_void) or fills a gap in (k_solid),
// applied inside its footprint over base solidity from layer parity.
enum class RegionSign : std::uint8_t {
    k_void = 0,
    k_solid = 1,
};

// Which vertical span a region's override applies over.
enum class RegionExtent : std::uint8_t {
    k_layer_gap = 0,     // the whole interval between base_layer and base_layer+1,
                         // following both faces (a shaft through a slab)
    k_layer_offset = 1,  // base_layer's surface height + [z_min_mm, z_max_mm]
    k_z_span = 2,        // absolute world [z_min_mm, z_max_mm]
};

// One vertex of a polygon region's footprint. Polygon regions index into the
// shared pool on GameMap::region_points rather than owning their own vector,
// so Region stays flat.
struct RegionPoint {
    double x_mm = 0.0;
    double y_mm = 0.0;
};

// An analytic plan-view shape that overrides base solidity (from layer
// parity) inside its footprint, over the vertical span `extent` names. Flat
// POD -- no pointers, no variant; a polygon's vertices live outside the
// record, indexed by [first_point, first_point + point_count) into
// GameMap::region_points.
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
};

}  // namespace fpsz
