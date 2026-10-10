#include "src/unbound/world/region.hpp"

#include <cstdint>
#include <cstdlib>
#include <string>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

std::string tempPath(char const* name) {
    char const* dir = std::getenv("TEST_TMPDIR");
    return std::string(dir != nullptr ? dir : ".") + "/" + name;
}

// A small flat map -- 5x5, 2 layers -- with one region of every shape,
// extent, and sign, plus a populated point pool and a built index.
GameMap makeAllShapesMap() {
    GameMap map;
    map.width_m = 8.0;
    map.depth_m = 8.0;
    map.cell_size_m = 2.0;
    for (int li = 0; li < 2; ++li) {
        MapLayer layer;
        layer.grid_width = 5;
        layer.grid_height = 5;
        layer.heights_m.assign(25, static_cast<float>(li * 3));
        layer.normals_xyz_m.assign(75, 0.0f);
        for (std::size_t i = 0; i < 25; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        map.layers.push_back(std::move(layer));
    }

    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.sign = RegionSign::k_void;
    circle.extent = RegionExtent::k_layer_gap;
    circle.base_layer = 0;
    circle.center_x_mm = 500.0;
    circle.center_y_mm = -500.0;
    circle.radius_mm = 1200.0;
    map.regions.push_back(circle);

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_layer_offset;
    wall.base_layer = 0;
    wall.z_min_mm = 100.0;
    wall.z_max_mm = 2000.0;
    wall.ax_mm = -3000.0;
    wall.ay_mm = 0.0;
    wall.bx_mm = 3000.0;
    wall.by_mm = 0.0;
    wall.half_width_mm = 250.0;
    map.regions.push_back(wall);

    Region polygon;
    polygon.shape = RegionShape::k_polygon;
    polygon.sign = RegionSign::k_solid;
    polygon.extent = RegionExtent::k_z_span;
    polygon.z_min_mm = -500.0;
    polygon.z_max_mm = 500.0;
    polygon.first_point = static_cast<std::uint32_t>(map.region_points.size());
    polygon.point_count = 4;
    map.region_points.push_back({1000.0, 1000.0});
    map.region_points.push_back({3000.0, 1000.0});
    map.region_points.push_back({3000.0, 3000.0});
    map.region_points.push_back({1000.0, 3000.0});
    map.regions.push_back(polygon);

    buildRegionIndex(&map);
    return map;
}

TEST(RegionRoundTrip, AllShapesExtentsSignsAndIndexSurviveSaveLoad) {
    GameMap const map = makeAllShapesMap();
    std::string const path = tempPath("regions_roundtrip.fpsmap");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);

    ASSERT_EQ(loaded.regions.size(), 3u);
    ASSERT_EQ(loaded.region_points.size(), 4u);

    Region const& circle = loaded.regions[0];
    EXPECT_EQ(circle.shape, RegionShape::k_circle);
    EXPECT_EQ(circle.sign, RegionSign::k_void);
    EXPECT_EQ(circle.extent, RegionExtent::k_layer_gap);
    EXPECT_EQ(circle.base_layer, 0u);
    EXPECT_DOUBLE_EQ(circle.center_x_mm, 500.0);
    EXPECT_DOUBLE_EQ(circle.center_y_mm, -500.0);
    EXPECT_DOUBLE_EQ(circle.radius_mm, 1200.0);

    Region const& wall = loaded.regions[1];
    EXPECT_EQ(wall.shape, RegionShape::k_wall);
    EXPECT_EQ(wall.sign, RegionSign::k_solid);
    EXPECT_EQ(wall.extent, RegionExtent::k_layer_offset);
    EXPECT_DOUBLE_EQ(wall.z_min_mm, 100.0);
    EXPECT_DOUBLE_EQ(wall.z_max_mm, 2000.0);
    EXPECT_DOUBLE_EQ(wall.ax_mm, -3000.0);
    EXPECT_DOUBLE_EQ(wall.bx_mm, 3000.0);
    EXPECT_DOUBLE_EQ(wall.half_width_mm, 250.0);

    Region const& polygon = loaded.regions[2];
    EXPECT_EQ(polygon.shape, RegionShape::k_polygon);
    EXPECT_EQ(polygon.extent, RegionExtent::k_z_span);
    EXPECT_DOUBLE_EQ(polygon.z_min_mm, -500.0);
    EXPECT_DOUBLE_EQ(polygon.z_max_mm, 500.0);
    ASSERT_EQ(polygon.point_count, 4u);
    for (std::uint32_t i = 0; i < 4; ++i) {
        EXPECT_DOUBLE_EQ(loaded.region_points[polygon.first_point + i].x_mm,
                         map.region_points[polygon.first_point + i].x_mm);
        EXPECT_DOUBLE_EQ(loaded.region_points[polygon.first_point + i].y_mm,
                         map.region_points[polygon.first_point + i].y_mm);
    }

    EXPECT_EQ(loaded.region_index_offsets, map.region_index_offsets);
    EXPECT_EQ(loaded.region_index_ids, map.region_index_ids);
}

TEST(RegionRoundTrip, EmptyRegionsRoundTrip) {
    GameMap map;
    map.width_m = 4.0;
    map.depth_m = 4.0;
    map.cell_size_m = 2.0;
    MapLayer layer;
    layer.grid_width = 3;
    layer.grid_height = 3;
    layer.heights_m.assign(9, 0.0f);
    layer.normals_xyz_m.assign(27, 0.0f);
    for (std::size_t i = 0; i < 9; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(layer);
    buildRegionIndex(&map);

    std::string const path = tempPath("regions_empty.fpsmap");
    saveMap(map, path);
    GameMap const loaded = loadMap(path);
    EXPECT_TRUE(loaded.regions.empty());
    EXPECT_TRUE(loaded.region_points.empty());
    ASSERT_EQ(loaded.region_index_offsets.size(), 10u);
    for (std::uint32_t v : loaded.region_index_offsets) EXPECT_EQ(v, 0u);
    EXPECT_TRUE(loaded.region_index_ids.empty());
}

// --- region index: the no-false-negative safety property --------------------
//
// The index is a conservative superset of exact overlap (buildRegionIndex
// uses AABB-vs-square, not the true shape) -- callers may rely on every
// exact-overlapping region being indexed, never on the list being tight.

TEST(RegionIndex, SupersetHoldsOnAllShapesFixture) {
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(makeAllShapesMap()));
}

TEST(RegionIndex, EveryFixtureBuilderHasASupersetIndex) {
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(flatSlabWithShaft()));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(hillyGroundWithRoundShaft()));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(convergingGap()));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(halfHeightDivider()));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(twoStackedGaps()));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(verticalSideCavern()));
}

// Proves the strengthened checker can actually fail: drop an id that a truly
// overlapping cell needs, then assert the checker rejects the corrupted index.
TEST(RegionIndex, DetectsAMissingIdAsAFalseNegative) {
    GameMap map = flatSlabWithShaft();
    ASSERT_TRUE(regionIndexIsSupersetOfExactOverlap(map));

    // The shaft (center (0,0), radius 3000mm) truly overlaps the map-center
    // cell; find that cell's id list and drop the entry.
    MapLayer const& grid = map.layers.at(0);
    std::size_t const center_cell =
        static_cast<std::size_t>(grid.grid_height / 2) * grid.grid_width + grid.grid_width / 2;
    std::uint32_t const begin = map.region_index_offsets[center_cell];
    std::uint32_t const end = map.region_index_offsets[center_cell + 1];
    ASSERT_GT(end, begin) << "fixture assumption: shaft indexes the center cell";
    map.region_index_ids.erase(map.region_index_ids.begin() + begin);
    for (std::size_t c = center_cell + 1; c < map.region_index_offsets.size(); ++c) {
        --map.region_index_offsets[c];
    }

    EXPECT_FALSE(regionIndexIsSupersetOfExactOverlap(map));
}

// Rebuilding against an artificially shrunk AABB (regionAabbMm() returning a
// box smaller than the true shape) is the exact bug class this property
// guards against; simulate it directly rather than mutating the index by hand.
TEST(RegionIndex, DetectsAnUndersizedAabbUsedToBuildTheIndex) {
    GameMap map;
    map.width_m = 10.0;
    map.depth_m = 10.0;
    map.cell_size_m = 2.0;
    MapLayer layer;
    layer.grid_width = 6;
    layer.grid_height = 6;
    layer.heights_m.assign(36, 0.0f);
    layer.normals_xyz_m.assign(108, 0.0f);
    for (std::size_t i = 0; i < 36; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(layer);

    Region tiny;
    tiny.shape = RegionShape::k_circle;
    tiny.sign = RegionSign::k_void;
    tiny.extent = RegionExtent::k_layer_gap;
    tiny.center_x_mm = 0.0;
    tiny.center_y_mm = 0.0;
    tiny.radius_mm = 500.0;  // indexes only the center cell
    map.regions.push_back(tiny);
    buildRegionIndex(&map);
    ASSERT_TRUE(regionIndexIsSupersetOfExactOverlap(map));

    // Grow the region after the index was built against its (correct at the
    // time, now stale) smaller extent -- as if regionAabbMm() had under-reported
    // the true footprint at bake time. The index does not cover every cell
    // the (larger) circle truly overlaps.
    map.regions[0].radius_mm = 3000.0;
    EXPECT_FALSE(regionIndexIsSupersetOfExactOverlap(map));
}

// --- exact vs. AABB overlap: cases that separate the two predicates ---------
//
// A cell square whose AABB test says "overlap" (the box touches the cell's
// bounding box near a corner) while the true shape does not reach the cell --
// the class of case a too-small-AABB bug would otherwise hide.

TEST(RegionGeometry, CircleAabbTouchesCellCornerButCircleDoesNotReachIt) {
    // Cell square centered at (0,0), half-extent 1000mm (spans [-1000,1000]^2).
    // Circle center (2000,2000), radius 1000: its AABB is [1000,3000]^2, which
    // touches the cell square at exactly (1000,1000) -- an AABB-overlap. The
    // true circle's closest point on the square is that same corner, at
    // distance sqrt(1000^2+1000^2) ~= 1414mm, farther than the radius.
    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.center_x_mm = 2000.0;
    circle.center_y_mm = 2000.0;
    circle.radius_mm = 1000.0;

    RegionAabbMm const box = regionAabbMm(circle, {});
    bool const aabb_overlap = box.min_x_mm <= 1000.0 && box.max_x_mm >= -1000.0 &&
                              box.min_y_mm <= 1000.0 && box.max_y_mm >= -1000.0;
    ASSERT_TRUE(aabb_overlap);
    EXPECT_FALSE(circleOverlapsSquareExact(circle.center_x_mm, circle.center_y_mm, circle.radius_mm,
                                           0.0, 0.0, 1000.0));
}

TEST(RegionGeometry, DiagonalWallAabbTouchesCellCornerButCapsuleDoesNotReachIt) {
    // A diagonal wall segment from (2000,2000) to (2500,2500) (along y=x),
    // half_width 1000mm: AABB is [1000,3500]^2, touching the cell square
    // [-1000,1000]^2 at exactly (1000,1000) -- an AABB-overlap. The segment's
    // closest point to that corner is its own endpoint (2000,2000), at
    // distance sqrt(1000^2+1000^2) ~= 1414mm, farther than half_width.
    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.ax_mm = 2000.0;
    wall.ay_mm = 2000.0;
    wall.bx_mm = 2500.0;
    wall.by_mm = 2500.0;
    wall.half_width_mm = 1000.0;

    RegionAabbMm const box = regionAabbMm(wall, {});
    bool const aabb_overlap = box.min_x_mm <= 1000.0 && box.max_x_mm >= -1000.0 &&
                              box.min_y_mm <= 1000.0 && box.max_y_mm >= -1000.0;
    ASSERT_TRUE(aabb_overlap);
    EXPECT_FALSE(wallOverlapsSquareExact(wall.ax_mm, wall.ay_mm, wall.bx_mm, wall.by_mm,
                                         wall.half_width_mm, 0.0, 0.0, 1000.0));
}

TEST(RegionIndex, ShapeEntirelyInsideOneCellIndexesOnlyThatCell) {
    GameMap map;
    map.width_m = 10.0;
    map.depth_m = 10.0;
    map.cell_size_m = 2.0;
    MapLayer layer;
    layer.grid_width = 6;
    layer.grid_height = 6;
    layer.heights_m.assign(36, 0.0f);
    layer.normals_xyz_m.assign(108, 0.0f);
    for (std::size_t i = 0; i < 36; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(layer);

    Region tiny;
    tiny.shape = RegionShape::k_circle;
    tiny.sign = RegionSign::k_void;
    tiny.extent = RegionExtent::k_layer_gap;
    tiny.center_x_mm = -4900.0;  // near the grid's far corner, well within one cell
    tiny.center_y_mm = -4900.0;
    tiny.radius_mm = 50.0;
    map.regions.push_back(tiny);
    buildRegionIndex(&map);

    ASSERT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
    std::size_t hit_cells = 0;
    for (std::size_t c = 0; c < 36; ++c) {
        if (map.region_index_offsets[c + 1] > map.region_index_offsets[c]) ++hit_cells;
    }
    EXPECT_EQ(hit_cells, 1u);
}

TEST(RegionIndex, ShapeSpanningMultipleCellsIndexesEachOverlappedCell) {
    GameMap map;
    map.width_m = 10.0;
    map.depth_m = 10.0;
    map.cell_size_m = 2.0;
    MapLayer layer;
    layer.grid_width = 6;
    layer.grid_height = 6;
    layer.heights_m.assign(36, 0.0f);
    layer.normals_xyz_m.assign(108, 0.0f);
    for (std::size_t i = 0; i < 36; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(layer);

    Region wide;
    wide.shape = RegionShape::k_circle;
    wide.sign = RegionSign::k_void;
    wide.extent = RegionExtent::k_layer_gap;
    wide.center_x_mm = 0.0;
    wide.center_y_mm = 0.0;
    wide.radius_mm = 3000.0;  // spans several cells around the map center
    map.regions.push_back(wide);
    buildRegionIndex(&map);

    ASSERT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
    std::size_t hit_cells = 0;
    for (std::size_t c = 0; c < 36; ++c) {
        if (map.region_index_offsets[c + 1] > map.region_index_offsets[c]) ++hit_cells;
    }
    EXPECT_GT(hit_cells, 1u);
}

}  // namespace
}  // namespace unbound
