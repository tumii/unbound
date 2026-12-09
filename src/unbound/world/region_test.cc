/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/region.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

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
    std::string const path = tempPath("regions_roundtrip.map.ubd");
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

    std::string const path = tempPath("regions_empty.map.ubd");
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

// --- region index: exact-shape tightness at interior vertices ----------------
//
// buildRegionIndex's contract: an interior lattice vertex lists a region only where its plan shape
// reaches the vertex's square grown by 1 mm; a border vertex lists every region whose AABB
// overlaps its square; the list is always a superset of the exact overlap, ids ascending.

struct VertexSquare {
    double cx_mm = 0.0;
    double cy_mm = 0.0;
    double half_mm = 0.0;
    bool interior = false;
};

VertexSquare vertexSquare(GameMap const& map, std::uint32_t ix, std::uint32_t iy) {
    MapLayer const& grid = map.layers.at(0);
    double const cell_mm = map.cell_size_m * 1000.0;
    return VertexSquare{
        .cx_mm = static_cast<double>(ix) * cell_mm - map.width_m * 500.0,
        .cy_mm = static_cast<double>(iy) * cell_mm - map.depth_m * 500.0,
        .half_mm = cell_mm / 2.0,
        .interior = ix > 0 && iy > 0 && ix + 1 < grid.grid_width && iy + 1 < grid.grid_height,
    };
}

std::vector<std::uint32_t> listedAt(GameMap const& map, std::uint32_t ix, std::uint32_t iy) {
    std::size_t const v = static_cast<std::size_t>(iy) * map.layers.at(0).grid_width + ix;
    return {map.region_index_ids.begin() + map.region_index_offsets[v],
            map.region_index_ids.begin() + map.region_index_offsets[v + 1]};
}

bool isListed(GameMap const& map, std::uint32_t ix, std::uint32_t iy, std::uint32_t id) {
    for (std::uint32_t listed : listedAt(map, ix, iy)) {
        if (listed == id) return true;
    }
    return false;
}

// The number of (interior vertex, region) pairs the index lists whose shape misses the vertex's
// square grown by 1 mm (the first few reported in full).
int countLooseInteriorEntries(GameMap const& map) {
    int loose = 0;
    MapLayer const& grid = map.layers.at(0);
    for (std::uint32_t iy = 0; iy < grid.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < grid.grid_width; ++ix) {
            VertexSquare const sq = vertexSquare(map, ix, iy);
            if (!sq.interior) continue;
            for (std::uint32_t id : listedAt(map, ix, iy)) {
                if (!shapeOverlapsSquareExact(map.regions.at(id), map.region_points, sq.cx_mm,
                                              sq.cy_mm, sq.half_mm + 1.0)) {
                    if (++loose <= 5) {
                        ADD_FAILURE() << "vertex (" << ix << ", " << iy << ") lists region " << id
                                      << " whose shape misses its grown square";
                    }
                }
            }
        }
    }
    return loose;
}

// The number of border vertices whose list is not exactly the bounding-box rule's: every region
// whose AABB overlaps the vertex's square (faces inclusive), ids ascending. A region whose AABB
// lies within 1e-6 mm of touching the square may go either way (the vertex centre is a rounded
// product); the first few mismatches are reported in full.
int countBorderVerticesBreakingTheBoundingBoxRule(GameMap const& map) {
    int broken = 0;
    MapLayer const& grid = map.layers.at(0);
    for (std::uint32_t iy = 0; iy < grid.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < grid.grid_width; ++ix) {
            VertexSquare const sq = vertexSquare(map, ix, iy);
            if (sq.interior) continue;
            std::vector<std::uint32_t> const listed = listedAt(map, ix, iy);
            bool ok = std::is_sorted(listed.begin(), listed.end()) &&
                      std::adjacent_find(listed.begin(), listed.end()) == listed.end();
            for (std::uint32_t id = 0; id < map.regions.size(); ++id) {
                RegionAabbMm const box = regionAabbMm(map.regions[id], map.region_points);
                double const gap_mm = std::max({box.min_x_mm - (sq.cx_mm + sq.half_mm),
                                                (sq.cx_mm - sq.half_mm) - box.max_x_mm,
                                                box.min_y_mm - (sq.cy_mm + sq.half_mm),
                                                (sq.cy_mm - sq.half_mm) - box.max_y_mm});
                if (std::abs(gap_mm) <= 1e-6) continue;
                bool const overlaps = gap_mm < 0.0;
                if (overlaps != isListed(map, ix, iy, id)) ok = false;
            }
            if (!ok && ++broken <= 5) {
                ADD_FAILURE() << "border vertex (" << ix << ", " << iy
                              << ") does not list exactly the regions whose AABB overlaps it";
            }
        }
    }
    return broken;
}

std::vector<GameMap> everyRegionFixture() {
    return {makeAllShapesMap(),
            flatSlabWithShaft(),
            thickSlabWithShaft(),
            hillyGroundWithRoundShaft(),
            convergingGap(),
            halfHeightDivider(),
            twoStackedGaps(),
            verticalSideCavern(),
            curvedFloorVerticalWall(),
            curvedFloorHalfHeightDivider(),
            tiltedSlabWithSolidGapWall()};
}

TEST(RegionIndex, InteriorVerticesOfEveryFixtureListOnlyShapesReachingTheirSquare) {
    for (GameMap const& map : everyRegionFixture()) {
        EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
        EXPECT_EQ(countLooseInteriorEntries(map), 0);
    }
}

TEST(RegionIndex, BorderVerticesOfEveryFixtureAndRealMapListExactlyTheBoundingBoxRule) {
    for (GameMap const& map : everyRegionFixture()) {
        EXPECT_EQ(countBorderVerticesBreakingTheBoundingBoxRule(map), 0);
    }
    for (char const* path : {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        EXPECT_EQ(countBorderVerticesBreakingTheBoundingBoxRule(map), 0);
        buildRegionIndex(&map);
        EXPECT_EQ(countBorderVerticesBreakingTheBoundingBoxRule(map), 0);
    }
}

TEST(RegionIndex, RealMapsFileIndexAndRebuiltIndexAreTightSupersets) {
    for (char const* path : {"maps/ubd_skatepark.map.ubd", "maps/ubd_cave.map.ubd"}) {
        SCOPED_TRACE(path);
        GameMap map = loadMap(path);
        ASSERT_FALSE(map.layers.empty());
        ASSERT_FALSE(map.regions.empty());
        EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
        EXPECT_EQ(countLooseInteriorEntries(map), 0);
        buildRegionIndex(&map);
        EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
        EXPECT_EQ(countLooseInteriorEntries(map), 0);
    }
}

// Two flat layers on 4 m cells, 13 x 13 vertices (48 m square on the origin).
GameMap flatFourMetreGrid() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, 13, 13, 4000.0);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(13, 13, 4000.0, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(13, 13, 4000.0, [](double, double) { return 3000.0; }));
    return map;
}

Region polygonRegion(GameMap* map, std::vector<RegionPoint> const& pts) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_layer_gap;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(pts.size());
    map->region_points.insert(map->region_points.end(), pts.begin(), pts.end());
    return r;
}

TEST(RegionIndex, RingPolygonIsNotListedDeepInsideItsHoleButIsOnTheRing) {
    GameMap map = flatFourMetreGrid();
    // Outer square +-10 m, hole +-6 m, joined by a 100 mm slit on the west side at y = 0.
    map.regions.push_back(polygonRegion(&map, {{-10000.0, -10000.0},
                                               {10000.0, -10000.0},
                                               {10000.0, 10000.0},
                                               {-10000.0, 10000.0},
                                               {-10000.0, 50.0},
                                               {-6000.0, 50.0},
                                               {-6000.0, 6000.0},
                                               {6000.0, 6000.0},
                                               {6000.0, -6000.0},
                                               {-6000.0, -6000.0},
                                               {-6000.0, -50.0},
                                               {-10000.0, -50.0}}));
    buildRegionIndex(&map);
    ASSERT_TRUE(regionIndexIsSupersetOfExactOverlap(map));

    // Vertex (6, 6) is the origin: its square [-2, 2] m lies more than a cell inside the hole.
    ASSERT_TRUE(vertexSquare(map, 6, 6).interior);
    EXPECT_TRUE(listedAt(map, 6, 6).empty());
    // On the ring: x or y at +-8 m (vertex 4 or 8).
    for (auto const& [ix, iy] : {std::pair{8u, 6u}, std::pair{4u, 6u}, std::pair{6u, 8u},
                                 std::pair{6u, 4u}, std::pair{4u, 4u}, std::pair{8u, 8u}}) {
        EXPECT_TRUE(isListed(map, ix, iy, 0)) << ix << ", " << iy;
    }
    EXPECT_EQ(countLooseInteriorEntries(map), 0);
}

// A circle, a wall and a triangle whose bounding boxes overlap the square of the vertex at
// (vx, vy) on flatFourMetreGrid (half side 2 m) while each shape misses it by well over 1 mm.
void addNearMisses(GameMap* map, double vx, double vy) {
    Region circle;
    circle.shape = RegionShape::k_circle;
    circle.center_x_mm = vx + 3500.0;  // the square's corner is ~2121 mm away
    circle.center_y_mm = vy + 3500.0;
    circle.radius_mm = 2000.0;
    map->regions.push_back(circle);

    Region wall;
    wall.shape = RegionShape::k_wall;
    wall.sign = RegionSign::k_solid;
    wall.extent = RegionExtent::k_z_span;
    wall.z_min_mm = 500.0;
    wall.z_max_mm = 1500.0;
    wall.ax_mm = vx + 3500.0;
    wall.ay_mm = vy + 3500.0;
    wall.bx_mm = vx + 5000.0;
    wall.by_mm = vy + 5000.0;
    wall.half_width_mm = 2000.0;
    map->regions.push_back(wall);

    // The hypotenuse x + y = 7000 (relative) passes ~2121 mm beyond the square's corner.
    map->regions.push_back(polygonRegion(
        map, {{vx + 1000.0, vy + 6000.0}, {vx + 6000.0, vy + 1000.0}, {vx + 6000.0, vy + 6000.0}}));
}

// Each region's AABB overlaps the vertex's square while its shape misses even the square grown
// by 50 mm.
void expectNearMissPremise(GameMap const& map, std::uint32_t ix, std::uint32_t iy) {
    VertexSquare const sq = vertexSquare(map, ix, iy);
    for (Region const& r : map.regions) {
        RegionAabbMm const box = regionAabbMm(r, map.region_points);
        EXPECT_TRUE(box.min_x_mm <= sq.cx_mm + sq.half_mm &&
                    box.max_x_mm >= sq.cx_mm - sq.half_mm &&
                    box.min_y_mm <= sq.cy_mm + sq.half_mm && box.max_y_mm >= sq.cy_mm - sq.half_mm);
        EXPECT_FALSE(
            shapeOverlapsSquareExact(r, map.region_points, sq.cx_mm, sq.cy_mm, sq.half_mm + 50.0));
    }
}

TEST(RegionIndex, ShapesMissingAnInteriorVertexSquareAreNotListedThere) {
    GameMap map = flatFourMetreGrid();
    addNearMisses(&map, 0.0, 0.0);  // vertex (6, 6)
    buildRegionIndex(&map);
    ASSERT_TRUE(vertexSquare(map, 6, 6).interior);
    expectNearMissPremise(map, 6, 6);
    EXPECT_TRUE(listedAt(map, 6, 6).empty());
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
    EXPECT_EQ(countLooseInteriorEntries(map), 0);
}

TEST(RegionIndex, ShapesMissingABorderVertexSquareAreListedThereByTheirBoundingBox) {
    // A corner vertex and an edge vertex.
    for (auto const& [ix, iy] : {std::pair{0u, 0u}, std::pair{0u, 6u}}) {
        GameMap map = flatFourMetreGrid();
        VertexSquare const sq = vertexSquare(map, ix, iy);
        ASSERT_FALSE(sq.interior);
        addNearMisses(&map, sq.cx_mm, sq.cy_mm);
        buildRegionIndex(&map);
        expectNearMissPremise(map, ix, iy);
        EXPECT_EQ(listedAt(map, ix, iy), (std::vector<std::uint32_t>{0, 1, 2}));
        EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
    }
}

TEST(RegionIndex, ShapesReachingAnInteriorVertexSquareAreListedThereAscending) {
    GameMap map = flatFourMetreGrid();
    addNearMisses(&map, 0.0, 0.0);
    // Pull each shape onto the vertex (6, 6) square.
    map.regions[0].radius_mm = 2200.0;
    map.regions[1].half_width_mm = 2200.0;
    map.region_points[map.regions[2].first_point].x_mm = 1500.0;
    map.region_points[map.regions[2].first_point].y_mm = 1500.0;
    buildRegionIndex(&map);
    EXPECT_EQ(listedAt(map, 6, 6), (std::vector<std::uint32_t>{0, 1, 2}));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(map));
}

}  // namespace
}  // namespace unbound
