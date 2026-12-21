/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <limits>
#include <string>
#include <vector>

#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/structure/structure_primitive.hpp"

// Tiny hand-built GameMaps, each exercising one volume-doctrine property as a
// geometric fundamental rather than a bug coordinate pinned on a shipped map.
// Every builder returns a fully-formed GameMap (region index already built);
// these are fixtures, not tests -- the tests that use them carry the assertions. Test-only (see
// BUILD).
namespace unbound {

namespace map_fixtures_detail {

// A grid_width x grid_height MapLayer, cell_size_mm apart, height(x_mm, y_mm)
// from `height_mm` -- world coordinates on the same centered grid GameMap
// itself uses (index 0 sits at -extent/2). Normals point straight up; a
// fixture that needs a real normal queries it live rather than pinning one
// here.
inline MapLayer buildLayer(std::uint32_t grid_width, std::uint32_t grid_height, double cell_size_mm,
                           std::function<double(double, double)> const& height_mm) {
    MapLayer layer;
    layer.grid_width = grid_width;
    layer.grid_height = grid_height;
    std::size_t const cells = static_cast<std::size_t>(grid_width) * grid_height;
    layer.heights_m.resize(cells);
    layer.normals_xyz_m.assign(cells * 3, 0.0f);
    double const half_w_mm = static_cast<double>(grid_width - 1) * cell_size_mm / 2.0;
    double const half_h_mm = static_cast<double>(grid_height - 1) * cell_size_mm / 2.0;
    for (std::uint32_t iy = 0; iy < grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < grid_width; ++ix) {
            double const x_mm = static_cast<double>(ix) * cell_size_mm - half_w_mm;
            double const y_mm = static_cast<double>(iy) * cell_size_mm - half_h_mm;
            std::size_t const i = static_cast<std::size_t>(iy) * grid_width + ix;
            layer.heights_m[i] = static_cast<float>(height_mm(x_mm, y_mm) / 1000.0);
            layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        }
    }
    return layer;
}

inline void initExtent(GameMap* map, std::uint32_t grid_width, std::uint32_t grid_height,
                       double cell_size_mm) {
    map->cell_size_m = cell_size_mm / 1000.0;
    map->width_m = static_cast<double>(grid_width - 1) * cell_size_mm / 1000.0;
    map->depth_m = static_cast<double>(grid_height - 1) * cell_size_mm / 1000.0;
}

// Like buildLayer, but bakes the plane's own analytic normal from its constant
// slope instead of a flat +z -- for fixtures whose whole point is a genuinely
// tilted baked normal (buildLayer's flat-normal shortcut is the wrong choice
// there).
inline MapLayer buildTiltedLayer(std::uint32_t grid_width, std::uint32_t grid_height,
                                 double cell_size_mm, double slope_x, double slope_y,
                                 std::function<double(double, double)> const& height_mm) {
    MapLayer layer = buildLayer(grid_width, grid_height, cell_size_mm, height_mm);
    double const nx = -slope_x;
    double const ny = -slope_y;
    double const nz = 1.0;
    double const len = std::sqrt(nx * nx + ny * ny + nz * nz);
    std::size_t const cells = static_cast<std::size_t>(grid_width) * grid_height;
    for (std::size_t i = 0; i < cells; ++i) {
        layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(nx / len);
        layer.normals_xyz_m[i * 3 + 1] = static_cast<float>(ny / len);
        layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(nz / len);
    }
    return layer;
}

}  // namespace map_fixtures_detail

/// \brief 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the origin):
/// a flat floor at z = 0 mm, a flat slab spanning z = [3000, 4000] mm, and a
/// circular void region (radius 3000 mm, centered at the origin) that removes
/// the slab within that radius -- the baseline shaft-through-a-roof case.
[[nodiscard]] inline GameMap flatSlabWithShaft() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 3000.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 4000.0; }));

    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = 0.0;
    shaft.center_y_mm = 0.0;
    shaft.radius_mm = 3000.0;
    map.regions.push_back(shaft);

    buildRegionIndex(&map);
    return map;
}

/// \brief The single-layer version of `flatSlabWithShaft`: 9x9 cells, 2000 mm apart (16 m x 16 m,
/// centered on the origin), one flat floor at z = 0 mm and nothing above it -- no slab, no shaft,
/// no regions. For anything that just wants solid ground under the origin (e.g. a viewer's
/// default spawn point), where `flatSlabWithShaft`'s void shaft through its slab would otherwise
/// put the origin in a pit with the slab reading as a ceiling.
[[nodiscard]] inline GameMap flatFloor() { return flatGroundMap(); }

/// \brief The x of `flatFloorWithWall`'s wall face, mm.
inline constexpr double k_fixture_wall_face_x_mm = 5500.0;

/// \brief `flatFloor` plus one map structure: a box 2 m thick and 6 m tall standing on the floor,
///   its -x face at x = `k_fixture_wall_face_x_mm`, spanning y = [-9000, 9000] mm (past the map's
///   own y extent).
[[nodiscard]] inline GameMap flatFloorWithWall() {
    GameMap map = flatFloor();
    StructurePrimitive wall;
    wall.kind = StructureKind::k_box;
    wall.center_x_mm = k_fixture_wall_face_x_mm + 1000.0;
    wall.center_y_mm = 0.0;
    wall.center_z_mm = 3000.0;
    wall.half_x_mm = 1000.0;
    wall.half_y_mm = 9000.0;
    wall.half_z_mm = 3000.0;
    map.structures.push_back(wall);
    return map;
}

/// \brief An 80 m x 80 m flat floor at z = 0 centred on the origin, for long fast runs.
[[nodiscard]] inline GameMap wideFlatFloor() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

/// \brief A 160 m x 160 m flat floor at z = 0 centred on the origin (81 x 81 cells, 2000 mm
///   apart), for marks tens of metres out.
[[nodiscard]] inline GameMap vastFlatFloor() {
    constexpr std::uint32_t k_n = 81;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

/// \brief A 2 km x 2 km flat floor at z = 0 centred on the origin (41 x 41 cells, 50 m apart),
///   for marks hundreds of metres out.
[[nodiscard]] inline GameMap kilometreFlatFloor() {
    constexpr std::uint32_t k_n = 41;
    constexpr double k_cell = 50'000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

/// \brief flatSlabWithShaft's geometry with a MOUNTAIN-thick slab: 9x9 cells,
/// 4000 mm apart (32 m x 32 m, centered on the origin), a flat floor at
/// z = 0 mm, a flat slab spanning z = [3000, 40000] mm (37 m thick), and a
/// circular void region (radius 5000 mm, centered at the origin) piercing it
/// with one shaft.
/// \detail Thickness is the property, not decoration -- every resolution
/// that picks a distant bound (a support that falls to the floor below, a
/// ceiling clamp against the cavern roof) moves a body a visible distance
/// here and none at all on a 1 m slab, so this is the fixture that can tell
/// a depenetration from a fall.
[[nodiscard]] inline GameMap thickSlabWithShaft() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 4000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 3000.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 40'000.0; }));

    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = 0.0;
    shaft.center_y_mm = 0.0;
    shaft.radius_mm = 5000.0;
    map.regions.push_back(shaft);

    buildRegionIndex(&map);
    return map;
}

/// \brief 11x11 cells, 2000 mm apart (20 m x 20 m, centered on the origin):
/// a sinusoidal floor `1000*sin(x_mm/6000) + 500*cos(y_mm/6000)` mm, a slab
/// following the same undulation from floor+4000 mm to floor+5000 mm, and a
/// circular void region (radius 2500 mm, centered at (2000, -1000) mm)
/// piercing it off-center -- the case where a straight vertical panel would
/// visibly fail to meet either curved surface.
[[nodiscard]] inline GameMap hillyGroundWithRoundShaft() {
    constexpr std::uint32_t k_n = 11;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double x_mm, double y_mm) {
        return 1000.0 * std::sin(x_mm / 6000.0) + 500.0 * std::cos(y_mm / 6000.0);
    };
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, floor_height_mm));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [&floor_height_mm](double x_mm, double y_mm) {
            return floor_height_mm(x_mm, y_mm) + 4000.0;
        }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [&floor_height_mm](double x_mm, double y_mm) {
            return floor_height_mm(x_mm, y_mm) + 5000.0;
        }));

    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = 2000.0;
    shaft.center_y_mm = -1000.0;
    shaft.radius_mm = 2500.0;
    map.regions.push_back(shaft);

    buildRegionIndex(&map);
    return map;
}

/// \brief 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the origin):
/// a flat floor at z = 0 mm and a ceiling descending linearly along +x, from
/// z = 5000 mm at the west edge (x = -8000 mm) to z = 0 mm (meeting the
/// floor) at the east edge (x = +8000 mm). No regions -- the cavern pinches
/// shut from layer parity alone.
[[nodiscard]] inline GameMap convergingGap() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [half_w_mm](double x_mm, double) {
            double const t = (x_mm + half_w_mm) / (2.0 * half_w_mm);  // 0 west, 1 east
            return 5000.0 * (1.0 - t);  // 5 m at the west wall, 0 (== floor) at the east
        }));

    buildRegionIndex(&map);
    return map;
}

/// \brief 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the origin):
/// a flat floor at z = 0 mm and a flat ceiling at z = 5000 mm (a 5 m
/// cavern), split by a solid wall-shape region running the full x extent at
/// y = 0 mm (200 mm half-width, i.e. 400 mm thick), rising from the floor
/// (base_layer 0) to half the cavern's height, z = [0, 2500] mm.
/// \detail The divider stands independent of either face.
[[nodiscard]] inline GameMap halfHeightDivider() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 5000.0; }));

    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    Region divider;
    divider.shape = RegionShape::k_wall;
    divider.sign = RegionSign::k_solid;
    divider.extent = RegionExtent::k_layer_offset;
    divider.base_layer = 0;  // rises from the floor
    divider.z_min_mm = 0.0;
    divider.z_max_mm = 2500.0;  // half the 5 m cavern
    divider.ax_mm = -half_w_mm;
    divider.ay_mm = 0.0;
    divider.bx_mm = half_w_mm;
    divider.by_mm = 0.0;
    divider.half_width_mm = 200.0;
    map.regions.push_back(divider);

    buildRegionIndex(&map);
    return map;
}

/// \brief 7x7 cells, 2000 mm apart (12 m x 12 m, centered on the origin):
/// five flat layers at z = 0, 3000, 3500, 6500, 7000 mm (floor, lower
/// ceiling, mid-floor, mid-ceiling, top), giving two 3 m void gaps
/// ([0, 3000] and [3500, 6500]) each capped by a 500 mm solid slab. No
/// regions -- layer parity alone.
[[nodiscard]] inline GameMap twoStackedGaps() {
    constexpr std::uint32_t k_n = 7;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double h_mm : {0.0, 3000.0, 3500.0, 6500.0, 7000.0}) {
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell, [h_mm](double, double) { return h_mm; }));
    }
    buildRegionIndex(&map);
    return map;
}

/// \brief 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the origin):
/// a flat floor at z = 0 mm and a flat ceiling at z = 4000 mm (a 4 m
/// cavern), bounded on its east side (x = +8000 mm) by a solid vertical
/// wall-shape region running the full y extent, 200 mm half-width, spanning
/// the whole floor-to-ceiling gap (base_layer 0, k_layer_gap) -- the case
/// where the side isn't terrain at all.
[[nodiscard]] inline GameMap verticalSideCavern() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 4000.0; }));

    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    Region side_wall;
    side_wall.shape = RegionShape::k_wall;
    side_wall.sign = RegionSign::k_solid;
    side_wall.extent = RegionExtent::k_layer_gap;
    side_wall.base_layer = 0;
    side_wall.ax_mm = half_w_mm;
    side_wall.ay_mm = -half_w_mm;
    side_wall.bx_mm = half_w_mm;
    side_wall.by_mm = half_w_mm;
    side_wall.half_width_mm = 200.0;
    map.regions.push_back(side_wall);

    buildRegionIndex(&map);
    return map;
}

/// \brief Like verticalSideCavern, but the floor undulates ALONG the wall's
/// own run: 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the origin),
/// floor height `1500 + 1500*sin(y_mm/3000)` mm, a flat ceiling at
/// z = 6000 mm, and the same east-side (x = +8000 mm) solid vertical
/// wall-shape region (200 mm half-width, base_layer 0, k_layer_gap) as
/// verticalSideCavern.
/// \detail The tall-wall shape of maps/ubdev_cave_fixture_source/gen_cave_fixture.py. Catches a
/// wall quad using a single value flattened across the whole segment instead of each endpoint's own
/// resolved height.
[[nodiscard]] inline GameMap curvedFloorVerticalWall() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double, double y_mm) {
        return 1500.0 + 1500.0 * std::sin(y_mm / 3000.0);
    };
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, floor_height_mm));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 6000.0; }));

    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    Region side_wall;
    side_wall.shape = RegionShape::k_wall;
    side_wall.sign = RegionSign::k_solid;
    side_wall.extent = RegionExtent::k_layer_gap;
    side_wall.base_layer = 0;
    side_wall.ax_mm = half_w_mm;
    side_wall.ay_mm = -half_w_mm;
    side_wall.bx_mm = half_w_mm;
    side_wall.by_mm = half_w_mm;
    side_wall.half_width_mm = 200.0;
    map.regions.push_back(side_wall);

    buildRegionIndex(&map);
    return map;
}

/// \brief Like halfHeightDivider, but the floor it rises from undulates
/// along the divider's own run: 9x9 cells, 2000 mm apart (16 m x 16 m,
/// centered on the origin), floor height `1500 + 1500*sin(x_mm/3000)` mm, a
/// ceiling following the same undulation at floor+5000 mm, and a solid
/// wall-shape divider running the full x extent at y = 0 mm (200 mm
/// half-width), spanning floor+[0, 2200] mm (base_layer 0, k_layer_offset).
/// \detail The half-height-divider shape of maps/ubdev_cave_fixture_source/gen_cave_fixture.py.
/// Exercises the same per-vertex seam requirement for a k_layer_offset extent.
[[nodiscard]] inline GameMap curvedFloorHalfHeightDivider() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double x_mm, double) {
        return 1500.0 + 1500.0 * std::sin(x_mm / 3000.0);
    };
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell, floor_height_mm));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [&floor_height_mm](double x_mm, double y_mm) {
            return floor_height_mm(x_mm, y_mm) + 5000.0;
        }));

    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    Region divider;
    divider.shape = RegionShape::k_wall;
    divider.sign = RegionSign::k_solid;
    divider.extent = RegionExtent::k_layer_offset;
    divider.base_layer = 0;
    divider.z_min_mm = 0.0;
    divider.z_max_mm = 2200.0;
    divider.ax_mm = -half_w_mm;
    divider.ay_mm = 0.0;
    divider.bx_mm = half_w_mm;
    divider.by_mm = 0.0;
    divider.half_width_mm = 200.0;
    map.regions.push_back(divider);

    buildRegionIndex(&map);
    return map;
}

/// \brief A tilted floor/mid-ceiling/slab-top stack (like flatSlabWithShaft,
/// but tilted): 9x9 cells, 2000 mm apart (16 m x 16 m, centered on the
/// origin), floor height `0.2 * x_mm` (a slope-0.2 tilted plane, with a
/// matching tilted baked normal via buildTiltedLayer), a mid layer at
/// floor+2000 mm and a top layer at floor+4000 mm (both carrying the same
/// tilt), a void wall-shape region (2000 mm half-width, running the full x
/// extent at y = 0 mm, base_layer 1, k_layer_gap) removing the natural
/// [mid, top] slab over that strip, and a solid wall-shape region (300 mm
/// half-width, same run, base_layer 0, k_layer_gap) re-filling only the
/// lower [floor, mid] gap inside that strip.
/// \detail So the wall's own standable top coincides with the mid layer's
/// real (tilted) surface, with open sky above it rather than the taller
/// natural slab clobbering it. Exercises a region bound that coincides with
/// a non-flat layer surface, whose baked normal should carry through rather
/// than a flat +z.
[[nodiscard]] inline GameMap tiltedSlabWithSolidGapWall() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    constexpr double k_slope_x = 0.2;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    auto const floor_height_mm = [](double x_mm, double) { return k_slope_x * x_mm; };
    auto const mid_height_mm = [&floor_height_mm](double x_mm, double y_mm) {
        return floor_height_mm(x_mm, y_mm) + 2000.0;
    };
    auto const top_height_mm = [&floor_height_mm](double x_mm, double y_mm) {
        return floor_height_mm(x_mm, y_mm) + 4000.0;
    };
    map.layers.push_back(
        map_fixtures_detail::buildTiltedLayer(k_n, k_n, k_cell, k_slope_x, 0.0, floor_height_mm));
    map.layers.push_back(
        map_fixtures_detail::buildTiltedLayer(k_n, k_n, k_cell, k_slope_x, 0.0, mid_height_mm));
    map.layers.push_back(
        map_fixtures_detail::buildTiltedLayer(k_n, k_n, k_cell, k_slope_x, 0.0, top_height_mm));

    double const half_w_mm = static_cast<double>(k_n - 1) * k_cell / 2.0;
    Region shaft;
    shaft.shape = RegionShape::k_wall;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;  // removes the natural [mid, top] slab
    shaft.ax_mm = -half_w_mm;
    shaft.ay_mm = 0.0;
    shaft.bx_mm = half_w_mm;
    shaft.by_mm = 0.0;
    shaft.half_width_mm = 1000.0;
    map.regions.push_back(shaft);

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_gap;
    wall.base_layer = 0;  // re-fills only [floor, mid], nested inside the shaft's strip
    wall.ax_mm = -half_w_mm;
    wall.ay_mm = 0.0;
    wall.bx_mm = half_w_mm;
    wall.by_mm = 0.0;
    wall.half_width_mm = 300.0;
    map.regions.push_back(wall);

    buildRegionIndex(&map);
    return map;
}

// Exact plan-view overlap, shape vs. an axis-aligned cell square -----------
//
// A test reference for the region index's safety property (below): each
// predicate is the true geometric overlap test, not the AABB approximation
// buildRegionIndex bakes with -- deliberately not shared with the bake, so a
// bug in the bake's conservative shortcut has something independent to be
// caught against. Correctness over speed; these run over tiny fixtures only.
namespace region_geometry_detail {

struct Vec2 {
    double x = 0.0;
    double y = 0.0;
};

constexpr double k_geom_eps = 1e-7;

inline bool pointInSquareClosed(Vec2 p, double cx, double cy, double half) {
    return p.x >= cx - half - k_geom_eps && p.x <= cx + half + k_geom_eps &&
           p.y >= cy - half - k_geom_eps && p.y <= cy + half + k_geom_eps;
}

// Closest distance from circle center `p` to the closed square; overlap iff
// this is <= the circle's radius.
inline double distancePointToSquare(Vec2 p, double cx, double cy, double half) {
    double const qx = std::clamp(p.x, cx - half, cx + half);
    double const qy = std::clamp(p.y, cy - half, cy + half);
    return std::hypot(p.x - qx, p.y - qy);
}

inline double dot(Vec2 a, Vec2 b) { return a.x * b.x + a.y * b.y; }
inline Vec2 sub(Vec2 a, Vec2 b) { return {a.x - b.x, a.y - b.y}; }

// Closest distance between two segments (Ericson, RTCD 5.1.9, clamped to
// both parameter ranges) -- exact, handles parallel/degenerate segments.
inline double segmentSegmentDistance(Vec2 p1, Vec2 q1, Vec2 p2, Vec2 q2) {
    Vec2 const d1 = sub(q1, p1);
    Vec2 const d2 = sub(q2, p2);
    Vec2 const r = sub(p1, p2);
    double const a = dot(d1, d1);
    double const e = dot(d2, d2);
    double const f = dot(d2, r);
    double s = 0.0;
    double t = 0.0;
    if (a <= k_geom_eps && e <= k_geom_eps) {
        s = t = 0.0;
    } else if (a <= k_geom_eps) {
        t = std::clamp(f / e, 0.0, 1.0);
    } else {
        double const c = dot(d1, r);
        if (e <= k_geom_eps) {
            s = std::clamp(-c / a, 0.0, 1.0);
        } else {
            double const b = dot(d1, d2);
            double const denom = a * e - b * b;
            s = denom != 0.0 ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
            t = (b * s + f) / e;
            if (t < 0.0) {
                t = 0.0;
                s = std::clamp(-c / a, 0.0, 1.0);
            } else if (t > 1.0) {
                t = 1.0;
                s = std::clamp((b - c) / a, 0.0, 1.0);
            }
        }
    }
    Vec2 const c1{p1.x + d1.x * s, p1.y + d1.y * s};
    Vec2 const c2{p2.x + d2.x * t, p2.y + d2.y * t};
    return std::hypot(c1.x - c2.x, c1.y - c2.y);
}

// Closest distance from segment ab to the closed square (0 whenever an
// endpoint lies inside it, or the segment crosses an edge -- the crossing
// point itself is distance 0 from that edge).
inline double distanceSegmentToSquare(Vec2 a, Vec2 b, double cx, double cy, double half) {
    if (pointInSquareClosed(a, cx, cy, half) || pointInSquareClosed(b, cx, cy, half)) return 0.0;
    Vec2 const corners[4] = {{cx - half, cy - half},
                             {cx + half, cy - half},
                             {cx + half, cy + half},
                             {cx - half, cy + half}};
    double best = std::numeric_limits<double>::infinity();
    for (int i = 0; i < 4; ++i) {
        best = std::min(best, segmentSegmentDistance(a, b, corners[i], corners[(i + 1) % 4]));
    }
    return best;
}

// True iff closed segments ab/cd intersect, including a touching endpoint or
// collinear overlap -- cell squares are closed sets, so a boundary touch
// counts as overlap.
inline bool segmentsIntersectClosed(Vec2 a, Vec2 b, Vec2 c, Vec2 d) {
    auto const cross = [](Vec2 o, Vec2 p, Vec2 q) {
        return (p.x - o.x) * (q.y - o.y) - (p.y - o.y) * (q.x - o.x);
    };
    auto const on_segment = [](Vec2 p, Vec2 q, Vec2 r) {
        return q.x >= std::min(p.x, r.x) - k_geom_eps && q.x <= std::max(p.x, r.x) + k_geom_eps &&
               q.y >= std::min(p.y, r.y) - k_geom_eps && q.y <= std::max(p.y, r.y) + k_geom_eps;
    };
    double const d1 = cross(c, d, a);
    double const d2 = cross(c, d, b);
    double const d3 = cross(a, b, c);
    double const d4 = cross(a, b, d);
    if (((d1 > k_geom_eps && d2 < -k_geom_eps) || (d1 < -k_geom_eps && d2 > k_geom_eps)) &&
        ((d3 > k_geom_eps && d4 < -k_geom_eps) || (d3 < -k_geom_eps && d4 > k_geom_eps))) {
        return true;
    }
    if (std::abs(d1) <= k_geom_eps && on_segment(c, a, d)) return true;
    if (std::abs(d2) <= k_geom_eps && on_segment(c, b, d)) return true;
    if (std::abs(d3) <= k_geom_eps && on_segment(a, c, b)) return true;
    if (std::abs(d4) <= k_geom_eps && on_segment(a, d, b)) return true;
    return false;
}

// Ray-cast point-in-polygon, plus an explicit on-edge check so the closed
// boundary counts as inside (ray casting alone is parity-only, ambiguous on
// an edge).
inline bool pointInPolygonClosed(Vec2 p, std::vector<RegionPoint> const& poly) {
    std::size_t const n = poly.size();
    for (std::size_t i = 0; i < n; ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % n].x_mm, poly[(i + 1) % n].y_mm};
        double const cross = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
        bool const within_bounds =
            p.x >= std::min(a.x, b.x) - k_geom_eps && p.x <= std::max(a.x, b.x) + k_geom_eps &&
            p.y >= std::min(a.y, b.y) - k_geom_eps && p.y <= std::max(a.y, b.y) + k_geom_eps;
        if (std::abs(cross) <= k_geom_eps && within_bounds) return true;
    }
    bool inside = false;
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        double const xi = poly[i].x_mm, yi = poly[i].y_mm;
        double const xj = poly[j].x_mm, yj = poly[j].y_mm;
        bool const crosses_ray =
            (yi > p.y) != (yj > p.y) && p.x < (xj - xi) * (p.y - yi) / (yj - yi) + xi;
        if (crosses_ray) inside = !inside;
    }
    return inside;
}

}  // namespace region_geometry_detail

/// \brief Exact circle-vs-cell-square overlap: true iff the closest point on
/// the closed axis-aligned square `[cell_cx_mm - half_cell_mm, cell_cx_mm +
/// half_cell_mm] x [cell_cy_mm - half_cell_mm, cell_cy_mm + half_cell_mm]`
/// to the circle's center is within `radius_mm` of it.
/// \detail The ground-truth overlap test used to verify buildRegionIndex's
/// conservative AABB approximation -- not shared with the bake, so a bug in
/// the bake's shortcut has something independent to be caught against.
[[nodiscard]] inline bool circleOverlapsSquareExact(double center_x_mm, double center_y_mm,
                                                    double radius_mm, double cell_cx_mm,
                                                    double cell_cy_mm, double half_cell_mm) {
    using namespace region_geometry_detail;
    return distancePointToSquare({center_x_mm, center_y_mm}, cell_cx_mm, cell_cy_mm,
                                 half_cell_mm) <= radius_mm + k_geom_eps;
}

/// \brief Exact 2D-capsule (thick segment)-vs-cell-square overlap: true iff
/// the closest distance from the segment `(ax_mm, ay_mm)`-`(bx_mm, by_mm)` to
/// the closed axis-aligned cell square is within `half_width_mm`.
/// \detail The ground-truth overlap test used to verify buildRegionIndex's
/// conservative AABB approximation -- not shared with the bake, so a bug in
/// the bake's shortcut has something independent to be caught against.
[[nodiscard]] inline bool wallOverlapsSquareExact(double ax_mm, double ay_mm, double bx_mm,
                                                  double by_mm, double half_width_mm,
                                                  double cell_cx_mm, double cell_cy_mm,
                                                  double half_cell_mm) {
    using namespace region_geometry_detail;
    return distanceSegmentToSquare({ax_mm, ay_mm}, {bx_mm, by_mm}, cell_cx_mm, cell_cy_mm,
                                   half_cell_mm) <= half_width_mm + k_geom_eps;
}

/// \brief Exact simple-polygon-vs-cell-square overlap: true iff any vertex
/// of either shape lies inside the other's closed boundary, or any pair of
/// edges crosses -- covers both nested containment directions plus a partial
/// edge-crossing overlap.
/// \detail The ground-truth overlap test used to verify buildRegionIndex's
/// conservative AABB approximation -- not shared with the bake, so a bug in
/// the bake's shortcut has something independent to be caught against.
[[nodiscard]] inline bool polygonOverlapsSquareExact(std::vector<RegionPoint> const& poly,
                                                     double cell_cx_mm, double cell_cy_mm,
                                                     double half_cell_mm) {
    using namespace region_geometry_detail;
    Vec2 const corners[4] = {{cell_cx_mm - half_cell_mm, cell_cy_mm - half_cell_mm},
                             {cell_cx_mm + half_cell_mm, cell_cy_mm - half_cell_mm},
                             {cell_cx_mm + half_cell_mm, cell_cy_mm + half_cell_mm},
                             {cell_cx_mm - half_cell_mm, cell_cy_mm + half_cell_mm}};
    for (RegionPoint const& v : poly) {
        if (pointInSquareClosed({v.x_mm, v.y_mm}, cell_cx_mm, cell_cy_mm, half_cell_mm)) {
            return true;
        }
    }
    for (Vec2 const& c : corners) {
        if (pointInPolygonClosed(c, poly)) return true;
    }
    std::size_t const n = poly.size();
    for (std::size_t i = 0; i < n; ++i) {
        Vec2 const a{poly[i].x_mm, poly[i].y_mm};
        Vec2 const b{poly[(i + 1) % n].x_mm, poly[(i + 1) % n].y_mm};
        for (int k = 0; k < 4; ++k) {
            if (segmentsIntersectClosed(a, b, corners[k], corners[(k + 1) % 4])) return true;
        }
    }
    return false;
}

/// \brief Dispatches a region's exact plan-view shape (`region.shape`)
/// against a cell square, via circleOverlapsSquareExact /
/// wallOverlapsSquareExact / polygonOverlapsSquareExact.
/// \detail z/layer span (`extent`, `base_layer`, `z_min_mm`/`z_max_mm`) is
/// irrelevant here -- the index is plan-view only. A polygon region's
/// vertices are read from `points[region.first_point, region.first_point +
/// region.point_count)`.
[[nodiscard]] inline bool shapeOverlapsSquareExact(Region const& region,
                                                   std::vector<RegionPoint> const& points,
                                                   double cell_cx_mm, double cell_cy_mm,
                                                   double half_cell_mm) {
    switch (region.shape) {
        case RegionShape::k_circle:
            return circleOverlapsSquareExact(region.center_x_mm, region.center_y_mm,
                                             region.radius_mm, cell_cx_mm, cell_cy_mm,
                                             half_cell_mm);
        case RegionShape::k_wall:
            return wallOverlapsSquareExact(region.ax_mm, region.ay_mm, region.bx_mm, region.by_mm,
                                           region.half_width_mm, cell_cx_mm, cell_cy_mm,
                                           half_cell_mm);
        case RegionShape::k_polygon: {
            std::vector<RegionPoint> const poly(
                points.begin() + region.first_point,
                points.begin() + region.first_point + region.point_count);
            return polygonOverlapsSquareExact(poly, cell_cx_mm, cell_cy_mm, half_cell_mm);
        }
    }
    return false;
}

/// \brief True iff `map.region_index_offsets`/`region_index_ids` form a
/// well-formed CSR structure over `map`'s layer-0 grid: sized `cells + 1`,
/// a non-decreasing prefix sum, every id within `[0, map.regions.size())`,
/// and ids strictly ascending within each cell's range.
/// \detail Returns true (vacuously) for a map with no layers, checking only
/// that `region_index_offsets` has at most one entry in that case.
[[nodiscard]] inline bool regionIndexStructureIsWellFormed(GameMap const& map) {
    if (map.layers.empty()) return map.region_index_offsets.size() <= 1;
    MapLayer const& grid = map.layers.at(0);
    std::size_t const cells = static_cast<std::size_t>(grid.grid_width) * grid.grid_height;
    if (map.region_index_offsets.size() != cells + 1) return false;
    for (std::size_t c = 0; c < cells; ++c) {
        if (map.region_index_offsets[c] > map.region_index_offsets[c + 1]) return false;
    }
    if (map.region_index_offsets.back() != map.region_index_ids.size()) return false;
    for (std::size_t c = 0; c < cells; ++c) {
        std::uint32_t const begin = map.region_index_offsets[c];
        std::uint32_t const end = map.region_index_offsets[c + 1];
        for (std::uint32_t k = begin; k < end; ++k) {
            if (map.region_index_ids[k] >= map.regions.size()) return false;
            if (k > begin && map.region_index_ids[k] <= map.region_index_ids[k - 1]) return false;
        }
    }
    return true;
}

/// \brief True iff `map`'s baked region index (`buildRegionIndex`) is a safe
/// superset of the exact overlap: for every layer-0 cell and every region
/// whose exact plan-view shape (shapeOverlapsSquareExact) overlaps that
/// cell's square, the region's id is present in that cell's index range.
/// \detail Checks regionIndexStructureIsWellFormed first and fails fast if
/// that does not hold. A region present in a cell's list without exact
/// overlap (the bake's conservative AABB approximation) is a wasted lookup,
/// not a bug, and is deliberately NOT checked here; only a missing id (a
/// false negative, the bug class that lets a body tunnel through an
/// unindexed region) fails this. Returns true (vacuously) for a map with no
/// layers.
[[nodiscard]] inline bool regionIndexIsSupersetOfExactOverlap(GameMap const& map) {
    if (!regionIndexStructureIsWellFormed(map)) return false;
    if (map.layers.empty()) return true;
    MapLayer const& grid = map.layers.at(0);
    double const half_cell_mm = map.cell_size_m * 1000.0 / 2.0;
    double const width_mm = map.width_m * 1000.0;
    double const depth_mm = map.depth_m * 1000.0;

    for (std::uint32_t iy = 0; iy < grid.grid_height; ++iy) {
        double const cy = static_cast<double>(iy) * map.cell_size_m * 1000.0 - depth_mm / 2.0;
        for (std::uint32_t ix = 0; ix < grid.grid_width; ++ix) {
            double const cx = static_cast<double>(ix) * map.cell_size_m * 1000.0 - width_mm / 2.0;
            std::size_t const cell = static_cast<std::size_t>(iy) * grid.grid_width + ix;
            std::uint32_t const begin = map.region_index_offsets[cell];
            std::uint32_t const end = map.region_index_offsets[cell + 1];

            for (std::uint32_t r_idx = 0; r_idx < map.regions.size(); ++r_idx) {
                if (!shapeOverlapsSquareExact(map.regions[r_idx], map.region_points, cx, cy,
                                              half_cell_mm)) {
                    continue;
                }
                bool found = false;
                for (std::uint32_t k = begin; k < end; ++k) {
                    if (map.region_index_ids[k] == r_idx) {
                        found = true;
                        break;
                    }
                }
                if (!found) return false;
            }
        }
    }
    return true;
}

/// \brief The x of `sliceWarsValidMap`'s team 2 spawn zones by default (team 1's sit at the
///   negative), mm: well clear of `k_flag_grab_radius_mm` (1500 mm) from either flag stand, so an
///   ordinary respawn at an end slice never auto-grabs a flag, and clear of the protector turret's
///   footprint (3000 mm from the stand toward that same spawn point).
inline constexpr double k_slice_wars_fixture_spawn_x_mm = 5000.0;

/// \brief A minimal 3-slice slice-wars-legal map on `flatFloor()` (x and y each span
///   [-8000, 8000] mm). `zones[0]`/`[1]`/`[2]` are 2500 mm-radius capture circles named
///   "zone0".."zone2", centered at y = -6000 / 0 / 6000 mm (x = 0): team 1's end, the front, team
///   2's end. Team 1's flag stand sits at `zones[0]`'s center and team 2's at `zones[2]`'s (z = 0).
///   Every zone has one linked 400 mm-radius spawn circle per team, at x = -`spawn_x_mm` (team 1)
///   and +`spawn_x_mm` (team 2), the same y as its zone; `spawn_zones` is ordered [zone0/team1,
///   zone0/team2, zone1/team1, zone1/team2, zone2/team1, zone2/team2].
/// \pre `0 < spawn_x_mm <= 7600` (the spawn circles stay on the floor).
/// \detail Satisfies every rule `sliceWarsLayoutError` checks.
[[nodiscard]] inline GameMap sliceWarsValidMap(
    double spawn_x_mm = k_slice_wars_fixture_spawn_x_mm) {
    GameMap map = flatFloor();
    double const rows_mm[3] = {-6000.0, 0.0, 6000.0};
    for (std::size_t i = 0; i < 3; ++i) {
        MapZone zone;
        zone.kind = MapZoneKind::k_capture;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = 0.0;
        zone.footprint.center_y_mm = rows_mm[i];
        zone.footprint.radius_mm = 2500.0;
        zone.name = "zone" + std::to_string(i);
        map.zones.push_back(zone);

        SpawnZone team1;
        team1.footprint.shape = RegionShape::k_circle;
        team1.footprint.center_x_mm = -spawn_x_mm;
        team1.footprint.center_y_mm = rows_mm[i];
        team1.footprint.radius_mm = 400.0;
        team1.team_id = 1;
        team1.zone_index = static_cast<std::int32_t>(i);
        map.spawn_zones.push_back(team1);

        SpawnZone team2 = team1;
        team2.footprint.center_x_mm = spawn_x_mm;
        team2.team_id = 2;
        map.spawn_zones.push_back(team2);
    }

    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.x_mm = 0.0;
    stand1.y_mm = rows_mm[0];
    stand1.z_mm = 0.0;
    map.objectives.push_back(stand1);

    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.y_mm = rows_mm[2];
    map.objectives.push_back(stand2);

    return map;
}

}  // namespace unbound
