// Hidden faces of the terrain mesh (buildTerrainChunks): of layers that have met in a cell, one
// face is drawn where they bound the solid from one side and none where the solid continues
// through them or they enclose a slab of no thickness; an absent bounded pair is looked through,
// a partial layer ends the group, and outside the rule's domain the directly-below rule decides.
// Cells are read as drawn or not drawn (a triangle centroid in the cell); counts are never pinned.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <limits>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"

namespace unbound::render3d {
namespace {

using Cell = std::pair<int, int>;
using HeightFn = std::function<double(double, double)>;

// The cells layer `layer` draws, by triangle centroid, with their plan area.
struct LayerCells {
    std::vector<std::vector<double>> area;  // [iy][ix]
};

LayerCells drawnCells(std::vector<TerrainChunk> const& chunks, std::size_t layer, std::uint32_t n,
                      double cell_mm) {
    double const half = (n - 1) * cell_mm / 2.0;
    LayerCells out;
    out.area.assign(n - 1, std::vector<double>(n - 1, 0.0));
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
            out.area[iy][ix] += std::abs(twice) / 2.0;
        }
    }
    return out;
}

// --- flat stacks: 9 x 9 samples, 2 m apart -----------------------------------------------------

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;

// Cells 0 and 1 of every row lie west of x = -4000 mm (the "met" side); cell 6 lies east of it.
constexpr Cell k_met_cell{0, 4};
constexpr Cell k_clear_cell{6, 4};

double sampleMm(std::uint32_t i) { return static_cast<double>(i) * k_cell_mm - k_half_mm; }

// One layer per entry: `east[L]` mm everywhere, and `west[L]` mm at samples with x <= -4000 mm.
GameMap stack(std::vector<double> const& east, std::vector<double> const& west) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (std::size_t l = 0; l < east.size(); ++l) {
        double const e = east[l];
        double const w = west[l];
        map.layers.push_back(map_fixtures_detail::buildLayer(
            k_n, k_n, k_cell_mm, [e, w](double x, double) { return x <= -4000.0 + 1.0 ? w : e; }));
    }
    return map;
}

void setSampleMm(GameMap* map, std::size_t layer, std::uint32_t ix, std::uint32_t iy, double mm) {
    map->layers[layer].heights_m[static_cast<std::size_t>(iy) * k_n + ix] =
        static_cast<float>(mm / 1000.0);
}

bool draws(GameMap const& map, std::size_t layer, Cell c) {
    LayerCells const cells = drawnCells(buildTerrainChunks(map, 4), layer, k_n, k_cell_mm);
    return cells.area[c.second][c.first] > 0.0;
}

// Expects, layer by layer, whether `c` is drawn.
void expectDrawn(GameMap const& map, Cell c, std::vector<bool> const& want) {
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map, 4);
    for (std::size_t l = 0; l < want.size(); ++l) {
        LayerCells const cells = drawnCells(chunks, l, k_n, k_cell_mm);
        EXPECT_EQ(cells.area[c.second][c.first] > 0.0, want[l])
            << "layer " << l << " cell " << c.first << "," << c.second;
    }
}

// Every layer draws the clear cell: the rule only acts where layers have met.
void expectClearCellDrawnOnEveryLayer(GameMap const& map) {
    std::vector<bool> const all(map.layers.size(), true);
    expectDrawn(map, k_clear_cell, all);
}

TEST(TerrainHiddenFaces, GroundMetByTheCeilingAboveDrawsNeitherAndTheSlabTopStays) {
    GameMap const map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 4000.0});
    expectDrawn(map, k_met_cell, {false, false, true});
    expectClearCellDrawnOnEveryLayer(map);
}

TEST(TerrainHiddenFaces, CeilingMetByItsSlabTopDrawsNeitherAndTheGroundStays) {
    GameMap const map = stack({0.0, 3000.0, 4000.0}, {0.0, 3000.0, 3000.0});
    expectDrawn(map, k_met_cell, {true, false, false});
    expectClearCellDrawnOnEveryLayer(map);
}

TEST(TerrainHiddenFaces, SlabTopMetByTheNextCeilingDrawsNeither) {
    GameMap const map =
        stack({0.0, 3000.0, 4000.0, 7000.0, 8000.0}, {0.0, 3000.0, 4000.0, 4000.0, 8000.0});
    expectDrawn(map, k_met_cell, {true, true, false, false, true});
    expectClearCellDrawnOnEveryLayer(map);
}

TEST(TerrainHiddenFaces, ThreeMetFromTheGroundDrawOnlyTheGround) {
    GameMap const map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 0.0});
    expectDrawn(map, k_met_cell, {true, false, false});
}

TEST(TerrainHiddenFaces, ThreeMetFromACeilingDrawOnlyThatCeiling) {
    GameMap const map =
        stack({0.0, 3000.0, 4000.0, 7000.0, 8000.0}, {0.0, 3000.0, 3000.0, 3000.0, 8000.0});
    expectDrawn(map, k_met_cell, {true, true, false, false, true});
}

TEST(TerrainHiddenFaces, FiveMetDrawOnlyTheGround) {
    GameMap const map = stack({0.0, 3000.0, 4000.0, 7000.0, 8000.0}, {0.0, 0.0, 0.0, 0.0, 0.0});
    expectDrawn(map, k_met_cell, {true, false, false, false, false});
}

TEST(TerrainHiddenFaces, LastCeilingMetWithTheGroundUnderItDrawsNeither) {
    GameMap const map = stack({0.0, 3000.0}, {0.0, 0.0});
    expectDrawn(map, k_met_cell, {false, false});
    expectClearCellDrawnOnEveryLayer(map);
}

// --- what counts as met --------------------------------------------------------------------------

// Layer 1 on layer 0 over the met side, with sample (1, 4) (a corner of cell (0, 4)) of layer 1
// raised by `raise_mm`; layer 2 well clear.
GameMap metWithOneCornerRaised(double raise_mm) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 4000.0});
    setSampleMm(&map, 1, 1, 4, raise_mm);
    return map;
}

TEST(TerrainHiddenFaces, OneCornerApartByMoreThanATenthOfAMillimetreIsNotMet) {
    expectDrawn(metWithOneCornerRaised(0.11), k_met_cell, {true, true, true});
}

TEST(TerrainHiddenFaces, FourCornersWithinATenthOfAMillimetreAreMet) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.09, 4000.0});
    expectDrawn(map, k_met_cell, {false, false, true});
    expectDrawn(metWithOneCornerRaised(0.09), k_met_cell, {false, false, true});
}

TEST(TerrainHiddenFaces, AHoleCornerOnTheUpperLayerIsNotMet) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 4000.0});
    for (MapLayer& layer : map.layers) layer.kinds.assign(k_n * k_n, CellKind::k_surface);
    map.layers[1].kinds[4 * k_n + 1] = CellKind::k_hole;
    EXPECT_TRUE(draws(map, 0, k_met_cell));   // layer 1 has no surface at a corner
    EXPECT_FALSE(draws(map, 1, k_met_cell));  // a hole corner draws nothing on that layer
    EXPECT_FALSE(draws(map, 0, {0, 0}));      // control: met elsewhere on the same side
}

TEST(TerrainHiddenFaces, ANonFiniteCornerOnTheLowerLayerIsNotMet) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 4000.0});
    map.layers[0].heights_m[4 * k_n + 1] = std::numeric_limits<float>::quiet_NaN();
    EXPECT_FALSE(draws(map, 0, k_met_cell));  // a non-finite corner draws nothing on that layer
    EXPECT_TRUE(draws(map, 1, k_met_cell));   // layer 0 has no finite sample at a corner
    EXPECT_FALSE(draws(map, 1, {0, 0}));      // control: met elsewhere on the same side
}

// rabbit_hole's trench mouth: three corners where layers 0, 1 and 2 are equal and one where only
// 0 and 1 are. Layers 0 and 1 have met (rock through both); layer 2 has not met layer 1 and draws.
TEST(TerrainHiddenFaces, TopLayerMetOnlyAtThreeCornersDrawsAndTheMetPairDoesNot) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 0.0});
    setSampleMm(&map, 2, 1, 4, 500.0);
    expectDrawn(map, k_met_cell, {false, false, true});
}

// --- outside the rule's domain: the directly-below rule ------------------------------------------

// Layer 1 on layer 0 over the met side, layer 2 clear; `region` placed over cell k_met_cell.
GameMap metWithRegion(RegionSign sign, RegionExtent extent) {
    GameMap map = stack({0.0, 3000.0, 4000.0}, {0.0, 0.0, 4000.0});
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = 0;
    r.center_x_mm = sampleMm(static_cast<std::uint32_t>(k_met_cell.first)) + k_cell_mm / 2.0;
    r.center_y_mm = sampleMm(static_cast<std::uint32_t>(k_met_cell.second)) + k_cell_mm / 2.0;
    r.radius_mm = 1500.0;
    r.z_min_mm = 1000.0;
    r.z_max_mm = 2000.0;
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return map;
}

TEST(TerrainHiddenFaces, AVoidRegionThatIsNotLayerGapAtACornerLeavesTheDirectlyBelowRule) {
    for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_offset}) {
        SCOPED_TRACE(static_cast<int>(extent));
        GameMap const map = metWithRegion(RegionSign::k_void, extent);
        expectDrawn(map, k_met_cell, {true, false, true});
        EXPECT_FALSE(draws(map, 0, {0, 0}));  // a cell the region is not listed at: group rule
    }
}

TEST(TerrainHiddenFaces, ASolidRegionOfTheSameKindsKeepsTheGroupRule) {
    for (RegionExtent const extent : {RegionExtent::k_z_span, RegionExtent::k_layer_offset}) {
        SCOPED_TRACE(static_cast<int>(extent));
        expectDrawn(metWithRegion(RegionSign::k_solid, extent), k_met_cell, {false, false, true});
    }
}

TEST(TerrainHiddenFaces, ALayerWithAnotherGridSizeLeavesTheDirectlyBelowRuleEverywhere) {
    GameMap map = stack({0.0, 3000.0}, {0.0, 0.0});
    map.layers.push_back(
        map_fixtures_detail::buildLayer(5, 5, 4000.0, [](double, double) { return 6000.0; }));
    expectDrawn(map, k_met_cell, {true, false});
    expectDrawn(map, k_clear_cell, {true, true});
}

// --- bounded pair: 17 x 17 samples, 2 m apart, footprint [-5000, 5000]^2 -------------------------

constexpr std::uint32_t k_bn = 17;

// The footprint border runs through cells 5 and 10; cells 6..9 lie wholly inside, 0..4 and
// 11..15 wholly outside.
constexpr Cell k_inside{7, 7};
constexpr Cell k_outside{2, 7};
constexpr Cell k_far_outside{0, 7};
constexpr Cell k_border{5, 7};

Region pairRegion(RegionSign sign, double x0, double y0, double x1, double y1, GameMap* map) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 1;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = 4;
    map->region_points.push_back({x0, y0});
    map->region_points.push_back({x1, y0});
    map->region_points.push_back({x1, y1});
    map->region_points.push_back({x0, y1});
    return r;
}

GameMap boundedStack(std::vector<HeightFn> const& layers) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_bn, k_bn, k_cell_mm);
    for (HeightFn const& h : layers)
        map.layers.push_back(map_fixtures_detail::buildLayer(k_bn, k_bn, k_cell_mm, h));
    map.layers[1].pair_bounded = true;
    map.regions.push_back(pairRegion(RegionSign::k_solid, -5000.0, -5000.0, 5000.0, 5000.0, &map));
    buildRegionIndex(&map);
    return map;
}

HeightFn flat(double mm) {
    return [mm](double, double) { return mm; };
}

LayerCells boundedCells(GameMap const& map, std::size_t layer) {
    return drawnCells(buildTerrainChunks(map, 4), layer, k_bn, k_cell_mm);
}

double areaAt(LayerCells const& cells, Cell c) { return cells.area[c.second][c.first]; }

// The pair's underside lies on the ground (merged rock under the hill), its top above.
TEST(TerrainHiddenFacesBounded, GroundUnderMergedRockIsHiddenOnlyInsideTheFootprint) {
    GameMap const map = boundedStack({flat(0.0), flat(0.0), flat(3000.0)});
    LayerCells const ground = boundedCells(map, 0);
    EXPECT_EQ(areaAt(ground, k_inside), 0.0);
    EXPECT_GT(areaAt(ground, k_outside), 0.0);
    // A border cell, where the pair is partial, draws whole.
    EXPECT_NEAR(areaAt(ground, k_border), k_cell_mm * k_cell_mm, 1.0);
    EXPECT_EQ(areaAt(boundedCells(map, 1), k_inside), 0.0);
}

// A pair 3..4 above the bounded pair, its underside 3 on the bounded top 2 at every sample.
// Ground 0 is low under and near the footprint; `ground_far_mm` beyond |x| or |y| > 10 m.
GameMap pairAbove(double ground_far_mm) {
    HeightFn const ground = [ground_far_mm](double x, double y) {
        return std::abs(x) > 10'000.0 + 1.0 || std::abs(y) > 10'000.0 + 1.0 ? ground_far_mm : 0.0;
    };
    return boundedStack({ground, flat(3000.0), flat(4500.0), flat(4500.0), flat(8000.0)});
}

TEST(TerrainHiddenFacesBounded, UndersideMetWithTheBoundedTopIsHiddenInsideTheFootprint) {
    GameMap const map = pairAbove(0.0);
    EXPECT_EQ(areaAt(boundedCells(map, 2), k_inside), 0.0);
    EXPECT_EQ(areaAt(boundedCells(map, 3), k_inside), 0.0);
}

TEST(TerrainHiddenFacesBounded, OutsideTheFootprintTheUndersideLooksThroughTheAbsentPair) {
    // Not met with the ground: the underside of the pair above is a ceiling and draws.
    EXPECT_GT(areaAt(boundedCells(pairAbove(0.0), 3), k_far_outside), 0.0);
    // Met with the ground: rock runs through 0 and 3, neither draws.
    GameMap const merged = pairAbove(4500.0);
    EXPECT_EQ(areaAt(boundedCells(merged, 3), k_far_outside), 0.0);
    EXPECT_EQ(areaAt(boundedCells(merged, 0), k_far_outside), 0.0);
}

TEST(TerrainHiddenFacesBounded, InABorderCellThePartialPairEndsTheGroupAndTheUndersideDraws) {
    EXPECT_GT(areaAt(boundedCells(pairAbove(0.0), 3), k_border), 0.0);
}

TEST(TerrainHiddenFacesBounded, GroundUnderAShaftThroughAPairOnMetGroundDraws) {
    GameMap map = boundedStack({flat(0.0), flat(0.0), flat(3000.0)});
    map.region_points.clear();
    map.regions.clear();
    map.regions.push_back(pairRegion(RegionSign::k_solid, -9000.0, -9000.0, 9000.0, 9000.0, &map));
    // Border through cells 6 and 9; cells 7 and 8 wholly inside the shaft.
    map.regions.push_back(pairRegion(RegionSign::k_void, -3000.0, -3000.0, 3000.0, 3000.0, &map));
    buildRegionIndex(&map);
    LayerCells const ground = boundedCells(map, 0);
    EXPECT_GT(areaAt(ground, {7, 7}), 0.0);
    EXPECT_EQ(areaAt(ground, {4, 4}), 0.0);  // control: footprint, outside the shaft
}

}  // namespace
}  // namespace unbound::render3d
