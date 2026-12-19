/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The ceiling cutaway of the top views (cutaway.hpp) and its cut floor (buildCutawayChunks): which
// ground layer a map is cut down to, when a frame cuts, which structures, features and region
// walls the cut hides, and that the cut floor closes where the ceiling met the ground. Synthetic
// maps for every rule, plus the baked maps the cutaway is for. Triangle areas are read per cell;
// counts and tuning values are never pinned.
#include "src/unbound/render/cutaway.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_feature.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::render3d {
namespace {

using HeightFn = std::function<double(double, double)>;

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;

// Three layers: ground, ceiling, slab top. Where `met(x)` holds, the ceiling lies on the ground
// (rock from the ground up to the slab top); elsewhere a 3 m cave lies under a 1 m slab.
GameMap caveWithMetWhere(std::function<bool(double)> const& met) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [met](double x, double) { return met(x) ? 0.0 : 3000.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                         [](double, double) { return 4000.0; }));
    buildRegionIndex(&map);
    return map;
}

GameMap openCave() {
    return caveWithMetWhere([](double) { return false; });
}
GameMap metEverywhere() {
    return caveWithMetWhere([](double) { return true; });
}
// Met in the central band |x| <= 2000 mm, open elsewhere.
GameMap metCentre() {
    return caveWithMetWhere([](double x) { return std::abs(x) <= 2000.0 + 1.0; });
}
// Open in the central band, met where |x| >= 4000 mm.
GameMap metOutside() {
    return caveWithMetWhere([](double x) { return std::abs(x) >= 4000.0 - 1.0; });
}

SpawnZone circleZone(double x, double y, double r) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_circle;
    z.footprint.center_x_mm = x;
    z.footprint.center_y_mm = y;
    z.footprint.radius_mm = r;
    return z;
}

SpawnZone wallZone(double ax, double ay, double bx, double by) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_wall;
    z.footprint.ax_mm = ax;
    z.footprint.ay_mm = ay;
    z.footprint.bx_mm = bx;
    z.footprint.by_mm = by;
    z.footprint.half_width_mm = 500.0;
    return z;
}

// A polygon zone whose vertices are appended to map->region_points.
SpawnZone polygonZone(GameMap* map, std::vector<RegionPoint> const& points) {
    SpawnZone z;
    z.footprint.shape = RegionShape::k_polygon;
    z.footprint.first_point = static_cast<std::uint32_t>(map->region_points.size());
    z.footprint.point_count = static_cast<std::uint32_t>(points.size());
    for (RegionPoint const& p : points) map->region_points.push_back(p);
    return z;
}

// A square of side 2 * 6000 mm around the origin: its vertices lie in the outer bands, their
// average at the origin.
std::vector<RegionPoint> outerSquare() {
    return {{-6000.0, -6000.0}, {6000.0, -6000.0}, {6000.0, 6000.0}, {-6000.0, 6000.0}};
}

// --- cutawayLayer --------------------------------------------------------------------------------

TEST(CutawayLayer, ASingleLayerMapHasNoCutaway) {
    EXPECT_EQ(cutawayLayer(flatFloor()), std::nullopt);
}

TEST(CutawayLayer, AMapWithoutLayersHasNoCutaway) {
    EXPECT_EQ(cutawayLayer(GameMap{}), std::nullopt);
}

TEST(CutawayLayer, WithoutZonesAnAbsentSpawnLayerCutsToTheGround) {
    GameMap map = openCave();
    ASSERT_FALSE(map.spawn_layer.has_value());
    EXPECT_EQ(cutawayLayer(map), std::optional<std::size_t>{0});
}

TEST(CutawayLayer, WithoutZonesTheUpmostSpawnLayerHasNoCutaway) {
    GameMap map = openCave();
    map.spawn_layer = 2;
    EXPECT_EQ(cutawayLayer(map), std::nullopt);
}

TEST(CutawayLayer, AZoneOverOpenCaveFloorCutsToTheGround) {
    GameMap map = openCave();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 1000.0));
    EXPECT_EQ(cutawayLayer(map), std::optional<std::size_t>{0});
}

TEST(CutawayLayer, AZoneWhereTheCeilingMetTheGroundSpawnsOnTopAndHasNoCutaway) {
    GameMap map = metEverywhere();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 1000.0));
    EXPECT_EQ(cutawayLayer(map), std::nullopt);
}

TEST(CutawayLayer, TheHighestZoneDecides) {
    GameMap map = metCentre();
    map.spawn_zones.push_back(circleZone(-6000.0, 0.0, 1000.0));  // open floor: layer 0
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 1000.0));      // met: climbs to layer 2
    EXPECT_EQ(cutawayLayer(map), std::nullopt);
}

TEST(CutawayLayer, ACircleSamplesItsCentre) {
    {
        GameMap map = metCentre();  // centre met, most of the disc open
        map.spawn_zones.push_back(circleZone(0.0, 0.0, 7000.0));
        EXPECT_EQ(cutawayLayer(map), std::nullopt);
    }
    {
        GameMap map = metOutside();  // centre open, the rim met
        map.spawn_zones.push_back(circleZone(0.0, 0.0, 7000.0));
        EXPECT_EQ(cutawayLayer(map), std::optional<std::size_t>{0});
    }
}

TEST(CutawayLayer, AWallSamplesItsSegmentMidpoint) {
    {
        GameMap map = metCentre();  // midpoint met, both ends open
        map.spawn_zones.push_back(wallZone(-6000.0, 0.0, 6000.0, 0.0));
        EXPECT_EQ(cutawayLayer(map), std::nullopt);
    }
    {
        GameMap map = metOutside();  // midpoint open, both ends met
        map.spawn_zones.push_back(wallZone(-6000.0, 0.0, 6000.0, 0.0));
        EXPECT_EQ(cutawayLayer(map), std::optional<std::size_t>{0});
    }
}

TEST(CutawayLayer, APolygonSamplesItsVertexAverage) {
    {
        GameMap map = metCentre();  // average met, every vertex open
        map.spawn_zones.push_back(polygonZone(&map, outerSquare()));
        EXPECT_EQ(cutawayLayer(map), std::nullopt);
    }
    {
        GameMap map = metOutside();  // average open, every vertex met
        map.spawn_zones.push_back(polygonZone(&map, outerSquare()));
        EXPECT_EQ(cutawayLayer(map), std::optional<std::size_t>{0});
    }
}

// --- cutawayActive -------------------------------------------------------------------------------

TEST(CutawayActive, MapSelectAlwaysCuts) {
    constexpr double k_top = 50'000.0;
    EXPECT_TRUE(cutawayActive(true, std::nullopt, k_top));
    EXPECT_TRUE(cutawayActive(true, k_top - 1.0, k_top));
    EXPECT_TRUE(cutawayActive(true, k_top, k_top));
    EXPECT_TRUE(cutawayActive(true, k_top + 1.0, k_top));
}

TEST(CutawayActive, ThePlayersOwnCameraNeverCuts) {
    EXPECT_FALSE(cutawayActive(false, std::nullopt, 50'000.0));
    EXPECT_FALSE(cutawayActive(false, std::nullopt, -1.0e9));
}

TEST(CutawayActive, AFreeCameraCutsOnlyStrictlyAboveTheTerrainTop) {
    constexpr double k_top = 50'000.0;
    EXPECT_TRUE(cutawayActive(false, k_top + 1.0, k_top));
    EXPECT_FALSE(cutawayActive(false, k_top, k_top));
    EXPECT_FALSE(cutawayActive(false, k_top - 1.0, k_top));
}

// --- structuresHiddenInCutaway: flat ground at 0, cell 1 m --------------------------------------

constexpr std::uint32_t k_sn = 21;
constexpr double k_scell_mm = 1000.0;

GameMap groundWithRoof(HeightFn const& ground) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_sn, k_sn, k_scell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_sn, k_sn, k_scell_mm, ground));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_sn, k_sn, k_scell_mm,
                                                         [](double, double) { return 20'000.0; }));
    buildRegionIndex(&map);
    return map;
}

GameMap flatGround() {
    return groundWithRoof([](double, double) { return 0.0; });
}

// A 1 m x 1 m x 1 m box over (x, y) whose structureBounds bottom lies at `bounds_min_z_mm`.
StructurePrimitive boxWithBoundsBottomAt(double x, double y, double bounds_min_z_mm) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = x;
    s.center_y_mm = y;
    s.half_x_mm = 500.0;
    s.half_y_mm = 500.0;
    s.half_z_mm = 500.0;
    s.center_z_mm = 0.0;
    s.center_z_mm += bounds_min_z_mm - structureBounds(s).min_mm.z;
    return s;
}

TEST(StructuresHiddenInCutaway, ABoxStandingOnTheGroundIsKept) {
    GameMap map = flatGround();
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.half_x_mm = s.half_y_mm = s.half_z_mm = 500.0;
    s.center_z_mm = 500.0;  // bottom face on the ground
    map.structures.push_back(s);
    std::vector<bool> const hidden = structuresHiddenInCutaway(map, 0);
    ASSERT_EQ(hidden.size(), 1u);
    EXPECT_FALSE(hidden[0]);
}

TEST(StructuresHiddenInCutaway, ABoxFloatingJustBeyondTheTouchToleranceIsHidden) {
    GameMap map = flatGround();
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, k_cutaway_touch_mm + 1.0));
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), std::vector<bool>{true});
}

TEST(StructuresHiddenInCutaway, ABoxJustWithinTheTouchToleranceIsKept) {
    GameMap map = flatGround();
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, k_cutaway_touch_mm - 1.0));
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), std::vector<bool>{false});
}

TEST(StructuresHiddenInCutaway, ABoxHangingFromTheRoofIsHidden) {
    GameMap map = flatGround();
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, 15'000.0));
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), std::vector<bool>{true});
}

// Ground rising along +x at slope 1: a box over x in [0, 2000] whose bottom lies well above the
// ground at its west edge and centre but below the ground at its east edge reaches into the slope.
TEST(StructuresHiddenInCutaway, ABoxReachingIntoASlopeUnderItsBoundsIsKept) {
    GameMap map = groundWithRoof([](double x, double) { return std::max(0.0, x); });
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = 1000.0;
    s.half_x_mm = 1000.0;
    s.half_y_mm = 500.0;
    s.half_z_mm = 500.0;
    s.center_z_mm = 1500.0 + 500.0;  // bottom face at 1500 mm: ground 0 to 2000 mm beneath
    map.structures.push_back(s);
    // Control: the same box lifted clear of the slope's top is hidden.
    StructurePrimitive lifted = s;
    lifted.center_z_mm += 2000.0;
    map.structures.push_back(lifted);
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), (std::vector<bool>{false, true}));
}

TEST(StructuresHiddenInCutaway, TheResultHasOneEntryPerStructureInOrder) {
    GameMap map = flatGround();
    EXPECT_TRUE(structuresHiddenInCutaway(map, 0).empty());
    map.structures.push_back(boxWithBoundsBottomAt(-3000.0, 0.0, 0.0));
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, 10'000.0));
    map.structures.push_back(boxWithBoundsBottomAt(3000.0, 0.0, -200.0));
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), (std::vector<bool>{false, true, false}));
}

TEST(StructuresHiddenInCutaway, TheGroundOfTheGivenLayerDecides) {
    // Layer 2 a slab top at 6 m: a box resting on it is hidden at layer 0 and kept at layer 2.
    GameMap map = flatGround();
    map.layers[1] = map_fixtures_detail::buildLayer(k_sn, k_sn, k_scell_mm,
                                                    [](double, double) { return 5000.0; });
    map.layers.push_back(map_fixtures_detail::buildLayer(k_sn, k_sn, k_scell_mm,
                                                         [](double, double) { return 6000.0; }));
    buildRegionIndex(&map);
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, 6000.0));
    EXPECT_EQ(structuresHiddenInCutaway(map, 0), std::vector<bool>{true});
    EXPECT_EQ(structuresHiddenInCutaway(map, 2), std::vector<bool>{false});
}

// --- featuresHiddenInCutaway ---------------------------------------------------------------------

MapFeature run(std::uint32_t first, std::uint32_t count) {
    MapFeature f;
    f.first_structure = first;
    f.structure_count = count;
    return f;
}

TEST(FeaturesHiddenInCutaway, AFeatureIsHiddenOnlyWhenEveryStructureOfItsRunIs) {
    GameMap map = flatGround();
    map.structures.resize(5);
    map.features = {run(0, 2), run(2, 3)};
    std::vector<bool> const structures_hidden{true, true, true, false, true};
    EXPECT_EQ(featuresHiddenInCutaway(map, structures_hidden), (std::vector<bool>{true, false}));
}

TEST(FeaturesHiddenInCutaway, AFeatureWithAnEmptyRunIsKept) {
    GameMap map = flatGround();
    map.structures.resize(2);
    map.features = {run(0, 0), run(0, 2)};
    EXPECT_EQ(featuresHiddenInCutaway(map, {true, true}), (std::vector<bool>{false, true}));
}

TEST(FeaturesHiddenInCutaway, NoFeaturesGivesEmpty) {
    GameMap map = flatGround();
    map.structures.resize(1);
    EXPECT_TRUE(featuresHiddenInCutaway(map, {true}).empty());
}

// --- cutawayWallMap ------------------------------------------------------------------------------

Region circleRegion(RegionSign sign, RegionExtent extent, std::uint32_t base, double x) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = base;
    r.center_x_mm = x;
    r.radius_mm = 1500.0;
    r.z_min_mm = 500.0;
    r.z_max_mm = 1500.0;
    return r;
}

bool sameRegion(Region const& a, Region const& b) {
    return a.shape == b.shape && a.sign == b.sign && a.extent == b.extent &&
           a.base_layer == b.base_layer && a.center_x_mm == b.center_x_mm &&
           a.center_y_mm == b.center_y_mm && a.radius_mm == b.radius_mm &&
           a.first_point == b.first_point && a.point_count == b.point_count;
}

bool samePoints(std::vector<RegionPoint> const& a, std::vector<RegionPoint> const& b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (a[i].x_mm != b[i].x_mm || a[i].y_mm != b[i].y_mm) return false;
    }
    return true;
}

// Regions: [0] void gap base 1 (a skylight), [1] solid gap base 0, [2] z-span base 1, [3] offset
// base 0, [4] offset base 1, [5] polygon void gap base 0, [6] z-span base 2.
GameMap regionMix() {
    GameMap map = openCave();
    map.regions.push_back(circleRegion(RegionSign::k_void, RegionExtent::k_layer_gap, 1, -6000.0));
    map.regions.push_back(circleRegion(RegionSign::k_solid, RegionExtent::k_layer_gap, 0, -3000.0));
    map.regions.push_back(circleRegion(RegionSign::k_void, RegionExtent::k_z_span, 1, 0.0));
    map.regions.push_back(
        circleRegion(RegionSign::k_solid, RegionExtent::k_layer_offset, 0, 3000.0));
    map.regions.push_back(
        circleRegion(RegionSign::k_solid, RegionExtent::k_layer_offset, 1, 6000.0));
    Region poly;
    poly.shape = RegionShape::k_polygon;
    poly.sign = RegionSign::k_void;
    poly.extent = RegionExtent::k_layer_gap;
    poly.base_layer = 0;
    poly.first_point = 0;
    poly.point_count = 3;
    map.region_points = {{0.0, 4000.0}, {2000.0, 6000.0}, {-2000.0, 6000.0}};
    map.regions.push_back(poly);
    map.regions.push_back(circleRegion(RegionSign::k_void, RegionExtent::k_z_span, 2, 0.0));
    buildRegionIndex(&map);
    return map;
}

TEST(CutawayWallMap, DropsTheRegionsWhollyAboveTheLayerAndKeepsTheRestInOrder) {
    GameMap const map = regionMix();
    GameMap const cut = cutawayWallMap(map, 0);
    ASSERT_EQ(cut.regions.size(), 5u);
    EXPECT_TRUE(sameRegion(cut.regions[0], map.regions[1]));  // solid gap, base 0
    EXPECT_TRUE(sameRegion(cut.regions[1], map.regions[2]));  // z-span, base 1
    EXPECT_TRUE(sameRegion(cut.regions[2], map.regions[3]));  // offset, base 0
    EXPECT_TRUE(sameRegion(cut.regions[3], map.regions[5]));  // polygon, base 0
    EXPECT_TRUE(sameRegion(cut.regions[4], map.regions[6]));  // z-span, base 2
}

TEST(CutawayWallMap, KeepsTheRegionPointsAndRebuildsTheIndex) {
    GameMap const map = regionMix();
    GameMap const cut = cutawayWallMap(map, 0);
    EXPECT_TRUE(samePoints(cut.region_points, map.region_points));
    EXPECT_TRUE(regionIndexIsSupersetOfExactOverlap(cut));
    // The index lists no id past the shorter region list.
    for (std::uint32_t id : cut.region_index_ids) EXPECT_LT(id, cut.regions.size());
}

TEST(CutawayWallMap, DropsNothingAtTheUpmostLayer) {
    GameMap const map = regionMix();
    GameMap const cut = cutawayWallMap(map, map.layers.size() - 1);
    ASSERT_EQ(cut.regions.size(), map.regions.size());
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        EXPECT_TRUE(sameRegion(cut.regions[i], map.regions[i])) << i;
    }
}

TEST(CutawayWallMap, LeavesTheTerrainAndStructuresAlone) {
    GameMap map = regionMix();
    map.structures.push_back(boxWithBoundsBottomAt(0.0, 0.0, 0.0));
    GameMap const cut = cutawayWallMap(map, 0);
    ASSERT_EQ(cut.layers.size(), map.layers.size());
    EXPECT_EQ(cut.layers[1].heights_m, map.layers[1].heights_m);
    EXPECT_EQ(cut.structures.size(), map.structures.size());
}

// --- buildCutawayChunks --------------------------------------------------------------------------

// Plan area of layer `layer`'s triangles per cell (by centroid), [iy][ix] over an n x n grid.
std::vector<std::vector<double>> cellAreas(std::vector<TerrainChunk> const& chunks,
                                           std::size_t layer, std::uint32_t n, double cell_mm) {
    double const half = (n - 1) * cell_mm / 2.0;
    std::vector<std::vector<double>> area(n - 1, std::vector<double>(n - 1, 0.0));
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != layer) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            auto const& a = chunk.vertices[chunk.indices[t]].position;
            auto const& b = chunk.vertices[chunk.indices[t + 1]].position;
            auto const& c = chunk.vertices[chunk.indices[t + 2]].position;
            double const cx = (static_cast<double>(a[0]) + b[0] + c[0]) / 3.0;
            double const cy = (static_cast<double>(a[1]) + b[1] + c[1]) / 3.0;
            auto const ix = static_cast<int>(std::floor((cx + half) / cell_mm));
            auto const iy = static_cast<int>(std::floor((cy + half) / cell_mm));
            if (ix < 0 || iy < 0 || ix >= static_cast<int>(n - 1) || iy >= static_cast<int>(n - 1))
                continue;
            double const twice = (static_cast<double>(b[0]) - a[0]) * (c[1] - a[1]) -
                                 (static_cast<double>(b[1]) - a[1]) * (c[0] - a[0]);
            area[iy][ix] += std::abs(twice) / 2.0;
        }
    }
    return area;
}

double totalArea(std::vector<std::vector<double>> const& area) {
    double sum = 0.0;
    for (auto const& row : area)
        for (double a : row) sum += a;
    return sum;
}

std::vector<TerrainChunk> layerChunks(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<TerrainChunk> out;
    for (TerrainChunk const& c : chunks)
        if (c.layer == layer) out.push_back(c);
    return out;
}

void expectSameChunks(std::vector<TerrainChunk> const& a, std::vector<TerrainChunk> const& b) {
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        SCOPED_TRACE(i);
        EXPECT_EQ(a[i].layer, b[i].layer);
        EXPECT_EQ(a[i].indices, b[i].indices);
        ASSERT_EQ(a[i].vertices.size(), b[i].vertices.size());
        for (std::size_t v = 0; v < a[i].vertices.size(); ++v) {
            EXPECT_EQ(a[i].vertices[v].position, b[i].vertices[v].position);
            EXPECT_EQ(a[i].vertices[v].normal, b[i].vertices[v].normal);
        }
        EXPECT_EQ(a[i].min_x_mm, b[i].min_x_mm);
        EXPECT_EQ(a[i].max_x_mm, b[i].max_x_mm);
        EXPECT_EQ(a[i].min_y_mm, b[i].min_y_mm);
        EXPECT_EQ(a[i].max_y_mm, b[i].max_y_mm);
    }
}

TEST(CutawayChunks, OnASingleLayerMapEqualsTheTerrainChunks) {
    GameMap const map = flatFloor();
    expectSameChunks(buildCutawayChunks(map, 0, 4), buildTerrainChunks(map, 4));
}

TEST(CutawayChunks, OnTheUpmostLayerEqualsTheTerrainChunksOfThatLayer) {
    GameMap const map = twoStackedGaps();
    std::size_t const top = map.layers.size() - 1;
    expectSameChunks(buildCutawayChunks(map, top, 4), layerChunks(buildTerrainChunks(map, 4), top));
}

TEST(CutawayChunks, WhereTheCeilingMetTheGroundTheCutFloorCoversEveryCell) {
    GameMap const map = metEverywhere();
    double const full = (k_n - 1) * k_cell_mm * (k_n - 1) * k_cell_mm;
    EXPECT_EQ(totalArea(cellAreas(buildTerrainChunks(map, 4), 0, k_n, k_cell_mm)), 0.0);
    auto const cut = cellAreas(buildCutawayChunks(map, 0, 4), 0, k_n, k_cell_mm);
    EXPECT_NEAR(totalArea(cut), full, full * 1e-5);
    for (std::uint32_t iy = 0; iy + 1 < k_n; ++iy)
        for (std::uint32_t ix = 0; ix + 1 < k_n; ++ix)
            EXPECT_NEAR(cut[iy][ix], k_cell_mm * k_cell_mm, 1.0) << ix << "," << iy;
}

TEST(CutawayChunks, OverOpenCaveFloorDrawsWhatTheTerrainChunksDraw) {
    GameMap const map = openCave();
    auto const cut = cellAreas(buildCutawayChunks(map, 0, 4), 0, k_n, k_cell_mm);
    auto const full = cellAreas(buildTerrainChunks(map, 4), 0, k_n, k_cell_mm);
    for (std::uint32_t iy = 0; iy + 1 < k_n; ++iy)
        for (std::uint32_t ix = 0; ix + 1 < k_n; ++ix)
            EXPECT_NEAR(cut[iy][ix], full[iy][ix], 1.0) << ix << "," << iy;
    EXPECT_GT(totalArea(cut), 0.0);
}

TEST(CutawayChunks, AMixedMapKeepsTheCaveAndClosesTheMetBand) {
    GameMap const map = metCentre();
    auto const cut = cellAreas(buildCutawayChunks(map, 0, 4), 0, k_n, k_cell_mm);
    auto const full = cellAreas(buildTerrainChunks(map, 4), 0, k_n, k_cell_mm);
    // Cells 3 and 4 of a row lie wholly in the met band; cell 0 wholly in the cave.
    EXPECT_EQ(full[4][3], 0.0);
    EXPECT_NEAR(cut[4][3], k_cell_mm * k_cell_mm, 1.0);
    EXPECT_NEAR(cut[4][4], k_cell_mm * k_cell_mm, 1.0);
    EXPECT_NEAR(cut[4][0], full[4][0], 1.0);
    EXPECT_GT(cut[4][0], 0.0);
}

TEST(CutawayChunks, ALayerOutOfRangeGivesNothing) {
    GameMap const map = openCave();
    EXPECT_TRUE(buildCutawayChunks(map, map.layers.size(), 4).empty());
    EXPECT_TRUE(buildCutawayChunks(map, map.layers.size() + 5, 4).empty());
    EXPECT_TRUE(buildCutawayChunks(GameMap{}, 0, 4).empty());
}

TEST(CutawayChunks, EveryChunkIsOfTheRequestedLayer) {
    GameMap const map = twoStackedGaps();
    for (std::size_t layer = 0; layer < map.layers.size(); ++layer) {
        SCOPED_TRACE(layer);
        std::vector<TerrainChunk> const chunks = buildCutawayChunks(map, layer, 4);
        EXPECT_FALSE(chunks.empty());
        for (TerrainChunk const& c : chunks) EXPECT_EQ(c.layer, layer);
    }
}

// --- the baked maps ------------------------------------------------------------------------------

GameMap loadIndexed(std::string const& name) {
    GameMap map = loadMap("maps/" + name + ".map.ubd");
    buildRegionIndex(&map);
    return map;
}

TEST(CutawayBakedMaps, CaveMapsWhoseTeamsSpawnUnderACeilingCutToTheGround) {
    for (char const* name :
         {"ubd_stalactite", "ubd_stalactite_s", "ubdev_cave_stress", "ubdev_testbed"}) {
        SCOPED_TRACE(name);
        EXPECT_EQ(cutawayLayer(loadIndexed(name)), std::optional<std::size_t>{0});
    }
    // ubd_cave's floor is layer 2, above a twin deep floor.
    EXPECT_EQ(cutawayLayer(loadIndexed("ubd_cave")), std::optional<std::size_t>{2});
}

TEST(CutawayBakedMaps, MapsWhoseTeamsSpawnOnTheUpmostLayerNeverCut) {
    for (char const* name : {"ubd_rabbit_hole", "ubd_skatepark", "ubd_tutorial"}) {
        SCOPED_TRACE(name);
        EXPECT_EQ(cutawayLayer(loadIndexed(name)), std::nullopt);
    }
}

TEST(CutawayBakedMaps, CaveSkylightShaftsLoseTheirWallsAndTheFloorRegionsStay) {
    GameMap const map = loadIndexed("ubdev_cave_fixture");
    GameMap const cut = cutawayWallMap(map, 0);
    std::size_t shafts = 0;
    std::size_t floor_regions = 0;
    std::size_t kept = 0;
    for (Region const& r : map.regions) {
        bool const above = r.extent != RegionExtent::k_z_span && r.base_layer > 0;
        if (r.extent == RegionExtent::k_layer_gap && r.sign == RegionSign::k_void &&
            r.base_layer == 1)
            ++shafts;
        if (r.base_layer == 0) ++floor_regions;
        if (!above) ++kept;
    }
    ASSERT_GT(shafts, 0u);
    ASSERT_GT(floor_regions, 0u);
    EXPECT_EQ(cut.regions.size(), kept);
    for (Region const& r : cut.regions) {
        EXPECT_FALSE(r.extent == RegionExtent::k_layer_gap && r.base_layer == 1);
    }
    std::size_t cut_floor_regions = 0;
    for (Region const& r : cut.regions)
        if (r.base_layer == 0) ++cut_floor_regions;
    EXPECT_EQ(cut_floor_regions, floor_regions);
}

}  // namespace
}  // namespace unbound::render3d
