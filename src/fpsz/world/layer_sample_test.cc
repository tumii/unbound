#include "src/fpsz/world/layer_sample.hpp"

#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

#include "gtest/gtest.h"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz {
namespace {

// 5x5 grid of 4 m cells: cell column 0 sits at world x = -8000 mm, column 4 at
// +8000 mm, and the centre cell (index 12) at world (0, 0). Row 0 is south (-y).
constexpr std::uint32_t k_grid = 5;
constexpr std::size_t k_cells = k_grid * k_grid;
constexpr double k_cell_size_m = 4.0;

MapLayer makeLayer(float height_m) {
    MapLayer layer;
    layer.grid_width = k_grid;
    layer.grid_height = k_grid;
    layer.heights_m.assign(k_cells, height_m);
    layer.kinds.assign(k_cells, CellKind::k_surface);
    layer.normals_xyz_m.assign(k_cells * 3, 0.0f);
    for (std::size_t i = 0; i < k_cells; ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    return layer;
}

void punchHole(MapLayer& layer, std::size_t cell) {
    layer.kinds[cell] = CellKind::k_hole;
    layer.heights_m[cell] = std::numeric_limits<float>::quiet_NaN();
}

// Records must land sorted by cell, so callers add them in ascending order.
void makeWall(MapLayer& layer, std::size_t cell, float bottom_m, float top_m, float nx, float ny) {
    WallCell wall;
    wall.cell = static_cast<std::uint32_t>(cell);
    wall.bottom_m = bottom_m;
    wall.top_m = top_m;
    wall.normal_x = nx;
    wall.normal_y = ny;
    wall.normal_z = 0.0f;
    layer.walls.push_back(wall);
}

GameMap makeMap(std::vector<MapLayer> layers) {
    GameMap map;
    map.cell_size_m = k_cell_size_m;
    map.width_m = (k_grid - 1) * k_cell_size_m;
    map.depth_m = (k_grid - 1) * k_cell_size_m;
    map.layers = std::move(layers);
    return map;
}

// Varied heights and tilted normals, so a bilinear blend is distinguishable from
// any nearest-cell or reordered arithmetic.
GameMap makeTerrainMap() {
    MapLayer layer = makeLayer(0.0f);
    for (std::size_t i = 0; i < k_cells; ++i) {
        layer.heights_m[i] =
            static_cast<float>(0.37 * static_cast<double>(i) - 0.11 * static_cast<double>(i % 3));
        double const nx = 0.13 * static_cast<double>(i % 5) - 0.26;
        double const ny = 0.07 * static_cast<double>(i % 7) - 0.21;
        double const len = std::sqrt(nx * nx + ny * ny + 1.0);
        layer.normals_xyz_m[i * 3 + 0] = static_cast<float>(nx / len);
        layer.normals_xyz_m[i * 3 + 1] = static_cast<float>(ny / len);
        layer.normals_xyz_m[i * 3 + 2] = static_cast<float>(1.0 / len);
    }
    return makeMap({std::move(layer)});
}

// The cave shape the compiler bakes: floor, a ceiling holed by a shaft, and a
// slab top with the matching hole. The ceiling owns the rim's wall records,
// each spanning up to the slab top; the rim cells themselves stay surfaces.
GameMap makeShaftMap() {
    MapLayer floor = makeLayer(1.0f);
    MapLayer ceiling = makeLayer(5.0f);
    MapLayer top = makeLayer(6.0f);
    punchHole(ceiling, 12);
    punchHole(top, 12);
    // Rim cell (col 2, row 1) is south of the shaft, so its wall faces +y; the
    // opposite rim (col 2, row 3) faces -y.
    makeWall(ceiling, 7, 5.0f, 6.0f, 0.0f, 1.0f);
    makeWall(ceiling, 17, 5.0f, 6.0f, 0.0f, -1.0f);
    return makeMap({std::move(floor), std::move(ceiling), std::move(top)});
}

// A representative sweep: cell centres, off-grid fractions, the exact edges and
// well past them (clamping).
std::vector<double> sweepAxisMm() {
    return {-40'000.0, -8000.0, -7999.9, -6000.0, -4000.0, -3777.5, -1.0,    0.0,
            0.5,       1234.5,  4000.0,  5333.25, 7999.5,  8000.0,  40'000.0};
}

TEST(LayerSampleTerrain, MatchesSampleGroundBitExact) {
    GameMap const map = makeTerrainMap();
    for (double const x : sweepAxisMm()) {
        for (double const y : sweepAxisMm()) {
            GroundSample const ground = sampleGround(map, x * mm, y * mm);
            std::optional<LayerFace> const face = sampleLayerFace(map, 0, x * mm, y * mm);
            ASSERT_TRUE(face.has_value()) << x << ", " << y;
            EXPECT_EQ(face->layer, 0u);
            EXPECT_EQ(face->height_mm.numerical_value_in(mm),
                      ground.height_mm.numerical_value_in(mm))
                << x << ", " << y;
            EXPECT_EQ(face->normal_x, ground.normal_x) << x << ", " << y;
            EXPECT_EQ(face->normal_y, ground.normal_y) << x << ", " << y;
            EXPECT_EQ(face->normal_z, ground.normal_z) << x << ", " << y;
        }
    }
}

// One layer presents one face, so it is the bearing face from every side and
// there is never a second one to close over it -- above it, exactly on it, and
// under it, where it is what the body is penetrating.
TEST(LayerSampleTerrain, ColumnOnSingleLayerIsAlwaysThatOneFaceAndNeverACeiling) {
    GameMap const map = makeTerrainMap();
    MilliMeterF64 const ground = sampleGround(map, 1234.5 * mm, -3777.5 * mm).height_mm;

    for (double const dz : {2000.0, 0.0, -2000.0}) {
        ColumnSample const column = sampleColumn(map, 1234.5 * mm, -3777.5 * mm, ground + dz * mm);
        ASSERT_TRUE(column.support.has_value()) << "dz " << dz;
        EXPECT_EQ(column.support->height_mm.numerical_value_in(mm), ground.numerical_value_in(mm))
            << "dz " << dz;
        EXPECT_FALSE(column.ceiling.has_value()) << "dz " << dz;
        EXPECT_FALSE(column.wall.has_value()) << "dz " << dz;
    }
}

TEST(LayerSampleStack, SelectsNearestSurfaceBelowAndAbove) {
    GameMap const map = makeShaftMap();
    // A solid column (no hole, no wall): floor 1 m, ceiling 5 m, slab top 6 m.
    MilliMeterF64 const x = -8000.0 * mm;
    MilliMeterF64 const y = -8000.0 * mm;

    ColumnSample const in_cave = sampleColumn(map, x, y, 2000.0 * mm);
    ASSERT_TRUE(in_cave.support.has_value());
    EXPECT_EQ(in_cave.support->layer, 0u);
    EXPECT_DOUBLE_EQ(in_cave.support->height_mm.numerical_value_in(mm), 1000.0);
    ASSERT_TRUE(in_cave.ceiling.has_value());
    EXPECT_EQ(in_cave.ceiling->layer, 1u);
    EXPECT_DOUBLE_EQ(in_cave.ceiling->height_mm.numerical_value_in(mm), 5000.0);

    ColumnSample const in_slab = sampleColumn(map, x, y, 5500.0 * mm);
    ASSERT_TRUE(in_slab.support.has_value());
    EXPECT_EQ(in_slab.support->layer, 1u);
    ASSERT_TRUE(in_slab.ceiling.has_value());
    EXPECT_EQ(in_slab.ceiling->layer, 2u);

    ColumnSample const on_top = sampleColumn(map, x, y, 9000.0 * mm);
    ASSERT_TRUE(on_top.support.has_value());
    EXPECT_EQ(on_top.support->layer, 2u);
    EXPECT_DOUBLE_EQ(on_top.support->height_mm.numerical_value_in(mm), 6000.0);
    EXPECT_FALSE(on_top.ceiling.has_value());
}

TEST(LayerSampleHole, ShaftColumnHasNoFaceAboveTheFloor) {
    GameMap const map = makeShaftMap();
    EXPECT_FALSE(sampleLayerFace(map, 1, 0.0 * mm, 0.0 * mm).has_value());
    EXPECT_FALSE(sampleLayerFace(map, 2, 0.0 * mm, 0.0 * mm).has_value());
    ASSERT_TRUE(sampleLayerFace(map, 0, 0.0 * mm, 0.0 * mm).has_value());

    // Nothing to stop a body rising through the shaft.
    ColumnSample const column = sampleColumn(map, 0.0 * mm, 0.0 * mm, 2000.0 * mm);
    ASSERT_TRUE(column.support.has_value());
    EXPECT_EQ(column.support->layer, 0u);
    EXPECT_FALSE(column.ceiling.has_value());
    EXPECT_FALSE(column.wall.has_value());
}

TEST(LayerSampleWall, ReportsSpanAndBakedHorizontalNormalOnce) {
    GameMap const map = makeShaftMap();
    // Centre of rim cell 7 (col 2, row 1): world (0, -4000).
    MilliMeterF64 const x = 0.0 * mm;
    MilliMeterF64 const y = -4000.0 * mm;

    std::optional<WallFace> const wall = sampleLayerWall(map, 1, x, y);
    ASSERT_TRUE(wall.has_value());
    EXPECT_EQ(wall->layer, 1u);
    EXPECT_DOUBLE_EQ(wall->bottom_mm.numerical_value_in(mm), 5000.0);
    EXPECT_DOUBLE_EQ(wall->top_mm.numerical_value_in(mm), 6000.0);
    EXPECT_DOUBLE_EQ(wall->normal_x, 0.0);
    EXPECT_DOUBLE_EQ(wall->normal_y, 1.0);
    EXPECT_DOUBLE_EQ(wall->normal_z, 0.0);

    // One record, so the face is reported once: the layer it rises to has none.
    EXPECT_FALSE(sampleLayerWall(map, 2, x, y).has_value());

    ColumnSample const inside = sampleColumn(map, x, y, 5500.0 * mm);
    ASSERT_TRUE(inside.wall.has_value());
    EXPECT_EQ(inside.wall->layer, 1u);
    EXPECT_DOUBLE_EQ(inside.wall->normal_y, 1.0);

    EXPECT_FALSE(sampleColumn(map, x, y, 2000.0 * mm).wall.has_value());
    EXPECT_FALSE(sampleColumn(map, x, y, 9000.0 * mm).wall.has_value());
    // The span is closed at both ends.
    EXPECT_TRUE(sampleColumn(map, x, y, 5000.0 * mm).wall.has_value());
    EXPECT_TRUE(sampleColumn(map, x, y, 6000.0 * mm).wall.has_value());
}

// The defect records exist to delete: a rim column carries a wall AND the
// walkable top the wall rises to, so a body at the shaft edge is supported by
// the slab rather than dropped to the floor far below.
TEST(LayerSampleWall, RimColumnReportsBothItsWalkableTopAndItsWall) {
    GameMap const map = makeShaftMap();
    MilliMeterF64 const x = 0.0 * mm;
    MilliMeterF64 const y = -4000.0 * mm;

    // Both layers bounding the wall present their own horizontal surface.
    std::optional<LayerFace> const underside = sampleLayerFace(map, 1, x, y);
    ASSERT_TRUE(underside.has_value());
    EXPECT_DOUBLE_EQ(underside->height_mm.numerical_value_in(mm), 5000.0);
    EXPECT_DOUBLE_EQ(underside->normal_z, 1.0);

    std::optional<LayerFace> const slab_top = sampleLayerFace(map, 2, x, y);
    ASSERT_TRUE(slab_top.has_value());
    EXPECT_DOUBLE_EQ(slab_top->height_mm.numerical_value_in(mm), 6000.0);
    EXPECT_DOUBLE_EQ(slab_top->normal_z, 1.0);

    // Standing on the rim: the slab top holds it up, and the wall is still
    // there to be found in the same column.
    ColumnSample const on_rim = sampleColumn(map, x, y, 6000.0 * mm);
    ASSERT_TRUE(on_rim.support.has_value());
    EXPECT_EQ(on_rim.support->layer, 2u);
    EXPECT_DOUBLE_EQ(on_rim.support->height_mm.numerical_value_in(mm), 6000.0);
    ASSERT_TRUE(on_rim.wall.has_value());
    EXPECT_EQ(on_rim.wall->layer, 1u);
    EXPECT_DOUBLE_EQ(on_rim.wall->normal_y, 1.0);
}

TEST(LayerSampleWall, StackedRecordsSpanTwoSegments) {
    MapLayer floor = makeLayer(0.0f);
    MapLayer lower = makeLayer(2.0f);
    MapLayer middle = makeLayer(4.0f);
    MapLayer upper = makeLayer(6.0f);
    punchHole(lower, 12);
    punchHole(middle, 12);
    punchHole(upper, 12);
    makeWall(lower, 7, 2.0f, 4.0f, 0.0f, 1.0f);
    makeWall(middle, 7, 4.0f, 6.0f, 0.0f, 1.0f);
    GameMap const map =
        makeMap({std::move(floor), std::move(lower), std::move(middle), std::move(upper)});

    MilliMeterF64 const x = 0.0 * mm;
    MilliMeterF64 const y = -4000.0 * mm;
    std::optional<WallFace> const low = sampleLayerWall(map, 1, x, y);
    ASSERT_TRUE(low.has_value());
    EXPECT_DOUBLE_EQ(low->bottom_mm.numerical_value_in(mm), 2000.0);
    EXPECT_DOUBLE_EQ(low->top_mm.numerical_value_in(mm), 4000.0);

    std::optional<WallFace> const high = sampleLayerWall(map, 2, x, y);
    ASSERT_TRUE(high.has_value());
    EXPECT_DOUBLE_EQ(high->bottom_mm.numerical_value_in(mm), 4000.0);
    EXPECT_DOUBLE_EQ(high->top_mm.numerical_value_in(mm), 6000.0);

    EXPECT_FALSE(sampleLayerWall(map, 3, x, y).has_value());

    ColumnSample const in_low = sampleColumn(map, x, y, 3000.0 * mm);
    ASSERT_TRUE(in_low.wall.has_value());
    EXPECT_EQ(in_low.wall->layer, 1u);
    ColumnSample const in_high = sampleColumn(map, x, y, 5000.0 * mm);
    ASSERT_TRUE(in_high.wall.has_value());
    EXPECT_EQ(in_high.wall->layer, 2u);
    // Where the two segments meet, the lower one wins.
    ColumnSample const at_seam = sampleColumn(map, x, y, 4000.0 * mm);
    ASSERT_TRUE(at_seam.wall.has_value());
    EXPECT_EQ(at_seam.wall->layer, 1u);
}

TEST(LayerSampleQuad, MixedNeighboursTakeTheNearestCellUnblended) {
    GameMap map = makeShaftMap();
    // Give the ceiling distinct per-cell heights: a blend across the quad would
    // land between them, the nearest-cell rule lands exactly on one.
    for (std::size_t i = 0; i < k_cells; ++i) {
        if (map.layers[1].kinds[i] == CellKind::k_surface) {
            map.layers[1].heights_m[i] = 5.0f + 0.25f * static_cast<float>(i);
        }
    }

    // Cell 6 (col 1, row 1) is a plain surface; its quad toward the centre holds
    // the shaft's hole and rim, so the sample is that cell's own height.
    std::optional<LayerFace> const near_rim = sampleLayerFace(map, 1, -3000.0 * mm, -3000.0 * mm);
    ASSERT_TRUE(near_rim.has_value());
    EXPECT_DOUBLE_EQ(near_rim->height_mm.numerical_value_in(mm), 5000.0 + 0.25 * 6.0 * 1000.0);

    // Past the half-cell line the nearest cell is the hole: no surface at all.
    EXPECT_FALSE(sampleLayerFace(map, 1, -1000.0 * mm, -1000.0 * mm).has_value());

    // An all-surface quad far from the shaft still blends: halfway between
    // cells 0 (5.00 m) and 1 (5.25 m).
    std::optional<LayerFace> const blended = sampleLayerFace(map, 1, -6000.0 * mm, -8000.0 * mm);
    ASSERT_TRUE(blended.has_value());
    EXPECT_DOUBLE_EQ(blended->height_mm.numerical_value_in(mm), 5125.0);
}

TEST(LayerSampleNan, NeverEscapesAnywhereOverAShaft) {
    GameMap const map = makeShaftMap();
    for (double x = -9000.0; x <= 9000.0; x += 250.0) {
        for (double y = -9000.0; y <= 9000.0; y += 250.0) {
            for (std::size_t li = 0; li < map.layers.size(); ++li) {
                std::optional<LayerFace> const face = sampleLayerFace(map, li, x * mm, y * mm);
                if (!face.has_value()) continue;
                ASSERT_TRUE(std::isfinite(face->height_mm.numerical_value_in(mm)))
                    << x << ", " << y << ", layer " << li;
                ASSERT_TRUE(std::isfinite(face->normal_x));
                ASSERT_TRUE(std::isfinite(face->normal_y));
                ASSERT_TRUE(std::isfinite(face->normal_z));
            }
            ColumnSample const column = sampleColumn(map, x * mm, y * mm, 5500.0 * mm);
            if (column.support.has_value()) {
                ASSERT_TRUE(std::isfinite(column.support->height_mm.numerical_value_in(mm)));
            }
            if (column.ceiling.has_value()) {
                ASSERT_TRUE(std::isfinite(column.ceiling->height_mm.numerical_value_in(mm)));
            }
            if (column.wall.has_value()) {
                ASSERT_TRUE(std::isfinite(column.wall->top_mm.numerical_value_in(mm)));
            }
        }
    }
}

TEST(LayerSampleRange, OutOfRangeClampsAndMissingLayerIsNoFace) {
    GameMap const map = makeShaftMap();
    // Far outside the map: the edge cell, on every layer.
    std::optional<LayerFace> const edge = sampleLayerFace(map, 2, -500'000.0 * mm, 500'000.0 * mm);
    ASSERT_TRUE(edge.has_value());
    EXPECT_DOUBLE_EQ(edge->height_mm.numerical_value_in(mm), 6000.0);
    EXPECT_FALSE(sampleLayerFace(map, 3, 0.0 * mm, 0.0 * mm).has_value());

    GameMap const empty;
    EXPECT_FALSE(sampleLayerFace(empty, 0, 0.0 * mm, 0.0 * mm).has_value());
    ColumnSample const column = sampleColumn(empty, 0.0 * mm, 0.0 * mm, 0.0 * mm);
    EXPECT_FALSE(column.support.has_value());
    EXPECT_FALSE(column.ceiling.has_value());
    EXPECT_FALSE(column.wall.has_value());
}

TEST(LayerSampleFootprint, ReachesBothRimWallsFromCenterOfTheShaft) {
    GameMap const map = makeShaftMap();
    // Centered on the hole (world 0,0); a 3000 mm radius overlaps the south
    // rim (row 1, world y=-4000) and north rim (row 3, world y=+4000) columns
    // even though neither is under the body's own column.
    std::vector<FootprintWallHit> const hits =
        sampleFootprintWalls(map, 0.0 * mm, 0.0 * mm, 3000.0 * mm, 5200.0 * mm, 5800.0 * mm);

    ASSERT_EQ(hits.size(), 2u);
    EXPECT_EQ(hits[0].face.layer, 1u);
    EXPECT_DOUBLE_EQ(hits[0].column_x_mm.numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(hits[0].column_y_mm.numerical_value_in(mm), -4000.0);
    EXPECT_DOUBLE_EQ(hits[0].face.normal_y, 1.0);

    EXPECT_EQ(hits[1].face.layer, 1u);
    EXPECT_DOUBLE_EQ(hits[1].column_x_mm.numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(hits[1].column_y_mm.numerical_value_in(mm), 4000.0);
    EXPECT_DOUBLE_EQ(hits[1].face.normal_y, -1.0);
}

TEST(LayerSampleFootprint, TooFarAwayReachesNoWalls) {
    GameMap const map = makeShaftMap();
    // A 1000 mm radius from the hole's center stays inside the hole column's
    // own footprint square (half-cell = 2000 mm) -- neither rim wall is close
    // enough to be a candidate.
    std::vector<FootprintWallHit> const hits =
        sampleFootprintWalls(map, 0.0 * mm, 0.0 * mm, 1000.0 * mm, 5200.0 * mm, 5800.0 * mm);
    EXPECT_TRUE(hits.empty());
}

TEST(LayerSampleFootprint, DistinctRimColumnsOfOneWallEachReportOnceNotMerged) {
    // A two-cell-wide south rim: row 1, columns 1 and 2 (world x=-4000, 0) each
    // carry a record with the same normal -- one straight physical wall run
    // spread across two grid columns.
    MapLayer floor = makeLayer(1.0f);
    MapLayer ceiling = makeLayer(5.0f);
    MapLayer top = makeLayer(6.0f);
    punchHole(ceiling, 11);
    punchHole(ceiling, 12);
    punchHole(top, 11);
    punchHole(top, 12);
    makeWall(ceiling, 6, 5.0f, 6.0f, 0.0f, 1.0f);
    makeWall(ceiling, 7, 5.0f, 6.0f, 0.0f, 1.0f);
    GameMap const map = makeMap({std::move(floor), std::move(ceiling), std::move(top)});

    // Footprint centered between the two rim columns, wide enough to overlap
    // both but not any others.
    std::vector<FootprintWallHit> const hits = sampleFootprintWalls(
        map, -2000.0 * mm, -4000.0 * mm, 2500.0 * mm, 5200.0 * mm, 5800.0 * mm);

    ASSERT_EQ(hits.size(), 2u);
    EXPECT_DOUBLE_EQ(hits[0].column_x_mm.numerical_value_in(mm), -4000.0);
    EXPECT_DOUBLE_EQ(hits[0].column_y_mm.numerical_value_in(mm), -4000.0);
    EXPECT_DOUBLE_EQ(hits[1].column_x_mm.numerical_value_in(mm), 0.0);
    EXPECT_DOUBLE_EQ(hits[1].column_y_mm.numerical_value_in(mm), -4000.0);
    // Neither column reported twice even though the AABB overlaps both from
    // every direction.
    EXPECT_NE(hits[0].column_x_mm.numerical_value_in(mm),
              hits[1].column_x_mm.numerical_value_in(mm));
}

TEST(LayerSampleFootprint, ZSpanMustOverlapTheWallClosedAtBothEnds) {
    GameMap const map = makeShaftMap();
    // Exactly on the south rim column (radius 0): the wall spans [5000, 6000].
    MilliMeterF64 const x = 0.0 * mm;
    MilliMeterF64 const y = -4000.0 * mm;

    EXPECT_EQ(sampleFootprintWalls(map, x, y, 0.0 * mm, 5500.0 * mm, 5700.0 * mm).size(), 1u);
    // Touching only the closed upper end still counts as overlap.
    EXPECT_EQ(sampleFootprintWalls(map, x, y, 0.0 * mm, 6000.0 * mm, 6500.0 * mm).size(), 1u);
    // Touching only the closed lower end still counts as overlap.
    EXPECT_EQ(sampleFootprintWalls(map, x, y, 0.0 * mm, 4500.0 * mm, 5000.0 * mm).size(), 1u);
    // Entirely above the span: no overlap.
    EXPECT_TRUE(sampleFootprintWalls(map, x, y, 0.0 * mm, 6500.0 * mm, 7000.0 * mm).empty());
    // Entirely below the span: no overlap.
    EXPECT_TRUE(sampleFootprintWalls(map, x, y, 0.0 * mm, 4000.0 * mm, 4999.0 * mm).empty());
}

TEST(LayerSampleFootprint, StackedWallBothSegmentsReportedAcrossTheSeam) {
    // Same stacked-shaft shape as LayerSampleWall.StackedRecordsSpanTwoSegments:
    // [2000, 4000] on layer 1 then [4000, 6000] on layer 2, at one column.
    MapLayer floor = makeLayer(0.0f);
    MapLayer lower = makeLayer(2.0f);
    MapLayer middle = makeLayer(4.0f);
    MapLayer upper = makeLayer(6.0f);
    punchHole(lower, 12);
    punchHole(middle, 12);
    punchHole(upper, 12);
    makeWall(lower, 7, 2.0f, 4.0f, 0.0f, 1.0f);
    makeWall(middle, 7, 4.0f, 6.0f, 0.0f, 1.0f);
    GameMap const map =
        makeMap({std::move(floor), std::move(lower), std::move(middle), std::move(upper)});

    // A z-span crossing the 4000 mm seam overlaps both stacked segments; both
    // are geometrically real contacts for a tall-enough capsule, so both are
    // reported (unlike sampleColumn's single nearest-wins pick for one z point).
    std::vector<FootprintWallHit> const hits =
        sampleFootprintWalls(map, 0.0 * mm, -4000.0 * mm, 0.0 * mm, 2500.0 * mm, 5500.0 * mm);

    ASSERT_EQ(hits.size(), 2u);
    EXPECT_EQ(hits[0].face.layer, 1u);
    EXPECT_DOUBLE_EQ(hits[0].face.bottom_mm.numerical_value_in(mm), 2000.0);
    EXPECT_DOUBLE_EQ(hits[0].face.top_mm.numerical_value_in(mm), 4000.0);

    EXPECT_EQ(hits[1].face.layer, 2u);
    EXPECT_DOUBLE_EQ(hits[1].face.bottom_mm.numerical_value_in(mm), 4000.0);
    EXPECT_DOUBLE_EQ(hits[1].face.top_mm.numerical_value_in(mm), 6000.0);
}

TEST(LayerSampleFootprint, ZeroRadiusDegeneratesToTheSingleNearestColumn) {
    GameMap const map = makeShaftMap();

    // Exactly on the south rim column: the one wall there, nothing else.
    std::vector<FootprintWallHit> const on_rim =
        sampleFootprintWalls(map, 0.0 * mm, -4000.0 * mm, 0.0 * mm, 5000.0 * mm, 6000.0 * mm);
    ASSERT_EQ(on_rim.size(), 1u);
    EXPECT_DOUBLE_EQ(on_rim[0].column_y_mm.numerical_value_in(mm), -4000.0);

    // Exactly on the hole column: no wall there at all, radius or not.
    std::vector<FootprintWallHit> const on_hole =
        sampleFootprintWalls(map, 0.0 * mm, 0.0 * mm, 0.0 * mm, 5000.0 * mm, 6000.0 * mm);
    EXPECT_TRUE(on_hole.empty());
}

}  // namespace
}  // namespace fpsz
