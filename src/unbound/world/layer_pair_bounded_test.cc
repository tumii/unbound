/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A bounded layer pair (MapLayer::pair_bounded) seen through the volume queries: outside every
// footprint region of the pair the column reads as if the pair's two layers were gone, inside one
// it reads as the unbounded pair, and pointInSolidColumn, nearestBoundaries and sweepBoundaries
// agree with that.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

// --- fixture -----------------------------------------------------------------
//
// 17x17 samples 2 m apart (+-16 m). Flat ground at 0. Inside the authored square (|x|, |y| <=
// 8 m, which holds every footprint below and the ring of cells their borders cross) the slab
// between layers 1 and 2 is hollow on the west (underside 3 m, top 4 m) and solid on the east
// (underside on the ground). Beyond that the pair's samples are deliberately wrong (a low
// underside and a very high top), so a column that still counted the pair would be visibly solid.
// Footprint borders sit at 7.3 m from the centre, off the 2 m lattice.

constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;
constexpr double k_authored_mm = 8000.0;
constexpr double k_border_mm = 7300.0;
constexpr double k_hollow_underside_mm = 3000.0;
constexpr double k_slab_top_mm = 4000.0;
constexpr double k_wrong_underside_mm = 500.0;
constexpr double k_wrong_top_mm = 20'000.0;

bool authored(double x_mm, double y_mm) {
    return std::abs(x_mm) <= k_authored_mm && std::abs(y_mm) <= k_authored_mm;
}

double undersideMm(double x_mm, double y_mm) {
    if (!authored(x_mm, y_mm)) return k_wrong_underside_mm;
    if (x_mm <= -2000.0) return k_hollow_underside_mm;
    if (x_mm >= 0.0) return 0.0;
    return k_hollow_underside_mm * (-x_mm / 2000.0);
}

double topMm(double x_mm, double y_mm) {
    return authored(x_mm, y_mm) ? k_slab_top_mm : k_wrong_top_mm;
}

MapLayer layerOf(std::function<double(double, double)> const& height_mm) {
    return map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, height_mm);
}

GameMap emptyMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    return map;
}

enum class Shape { k_polygon, k_circle, k_wall };

// A k_solid k_layer_gap region on `base_layer`: the pair's footprint.
Region footprintRegion(GameMap* map, Shape shape, std::uint32_t base_layer) {
    Region r;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    switch (shape) {
        case Shape::k_polygon:
            r.shape = RegionShape::k_polygon;
            r.first_point = static_cast<std::uint32_t>(map->region_points.size());
            r.point_count = 4;
            map->region_points.push_back({-k_border_mm, -k_border_mm});
            map->region_points.push_back({k_border_mm, -k_border_mm});
            map->region_points.push_back({k_border_mm, k_border_mm});
            map->region_points.push_back({-k_border_mm, k_border_mm});
            break;
        case Shape::k_circle:
            r.shape = RegionShape::k_circle;
            r.radius_mm = k_border_mm;
            break;
        case Shape::k_wall:
            r.shape = RegionShape::k_wall;
            r.ax_mm = -4000.0;
            r.bx_mm = 4000.0;
            r.half_width_mm = k_border_mm - 4000.0;
            break;
    }
    return r;
}

Region polygonRegion(GameMap* map, double x0, double y0, double x1, double y1,
                     std::uint32_t base_layer) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = 4;
    map->region_points.push_back({x0, y0});
    map->region_points.push_back({x1, y0});
    map->region_points.push_back({x1, y1});
    map->region_points.push_back({x0, y1});
    return r;
}

Region circleRegion(double cx, double cy, double radius, RegionSign sign, RegionExtent extent,
                    std::uint32_t base_layer) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = base_layer;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    return r;
}

// Ground plus the hollow/solid pair 1..2, flag set as given, one footprint of `shape`.
GameMap singlePair(Shape shape, bool flagged = true, bool with_footprint = true) {
    GameMap map = emptyMap();
    map.layers.push_back(layerOf([](double, double) { return 0.0; }));
    map.layers.push_back(layerOf(undersideMm));
    map.layers.push_back(layerOf(topMm));
    map.layers[1].pair_bounded = flagged;
    if (with_footprint) map.regions.push_back(footprintRegion(&map, shape, 1));
    buildRegionIndex(&map);
    return map;
}

// Ground, pair 1..2 as singlePair, and a second pair 3..4 above it (7 m to 8 m inside, wrong
// beyond); pair 1..2 has a polygon footprint and pair 3..4 a circle of radius 4 m.
GameMap stackedPairs(bool upper_flagged) {
    GameMap map = emptyMap();
    map.layers.push_back(layerOf([](double, double) { return 0.0; }));
    map.layers.push_back(layerOf(undersideMm));
    map.layers.push_back(layerOf(topMm));
    map.layers.push_back(
        layerOf([](double x, double y) { return authored(x, y) ? 7000.0 : 21'000.0; }));
    map.layers.push_back(
        layerOf([](double x, double y) { return authored(x, y) ? 8000.0 : 30'000.0; }));
    map.layers[1].pair_bounded = true;
    map.layers[3].pair_bounded = upper_flagged;
    map.regions.push_back(footprintRegion(&map, Shape::k_polygon, 1));
    if (upper_flagged) {
        map.regions.push_back(
            circleRegion(0.0, 0.0, 4000.0, RegionSign::k_solid, RegionExtent::k_layer_gap, 3));
    }
    buildRegionIndex(&map);
    return map;
}

// --- the reference maps the acceptance relations compare against --------------

bool isFootprintOf(Region const& r, std::uint32_t layer) {
    return r.sign == RegionSign::k_solid && r.extent == RegionExtent::k_layer_gap &&
           r.base_layer == layer;
}

bool effectiveBounded(GameMap const& map, std::size_t i) {
    return i % 2 == 1 && i + 1 < map.layers.size() && map.layers[i].pair_bounded;
}

bool insideAFootprintOf(GameMap const& map, std::uint32_t layer, double x_mm, double y_mm) {
    for (Region const& r : map.regions) {
        if (isFootprintOf(r, layer) && pointInRegionFootprint(map, r, x_mm, y_mm)) return true;
    }
    return false;
}

// The map with pair `layer`..`layer + 1` removed: both layers and its footprint regions gone,
// regions on layers above it re-indexed.
GameMap withoutPair(GameMap map, std::uint32_t layer) {
    map.layers.erase(map.layers.begin() + layer, map.layers.begin() + layer + 2);
    std::vector<Region> kept;
    for (Region r : map.regions) {
        if (isFootprintOf(r, layer)) continue;
        if (r.extent != RegionExtent::k_z_span && r.base_layer > layer) r.base_layer -= 2;
        kept.push_back(r);
    }
    map.regions = kept;
    buildRegionIndex(&map);
    return map;
}

// The map with pair `layer`'s flag off and its footprint regions removed.
GameMap unboundedWithoutFootprints(GameMap map, std::uint32_t layer) {
    map.layers[layer].pair_bounded = false;
    std::vector<Region> kept;
    for (Region const& r : map.regions) {
        if (!isFootprintOf(r, layer)) kept.push_back(r);
    }
    map.regions = kept;
    buildRegionIndex(&map);
    return map;
}

// What the acceptance criteria say the column at (x, y) must equal: for each bounded pair (top
// down, so indices below stay valid), inside one of its footprints the unbounded pair without
// footprints, outside them the map without the pair.
GameMap referenceAt(GameMap const& map, double x_mm, double y_mm) {
    GameMap ref = map;
    for (std::size_t i = map.layers.size(); i-- > 0;) {
        if (!effectiveBounded(map, i)) continue;
        auto const layer = static_cast<std::uint32_t>(i);
        ref = insideAFootprintOf(map, layer, x_mm, y_mm) ? unboundedWithoutFootprints(ref, layer)
                                                         : withoutPair(ref, layer);
    }
    return ref;
}

// --- comparison ---------------------------------------------------------------

std::string describe(std::vector<SolidInterval> const& v) {
    std::string out;
    for (SolidInterval const& iv : v) {
        out += "[";
        out += iv.lower ? std::to_string(iv.lower->height_mm.numerical_value_in(mm)) : "-inf";
        out += ", ";
        out += iv.upper ? std::to_string(iv.upper->height_mm.numerical_value_in(mm)) : "+inf";
        out += "] ";
    }
    return out;
}

// Same intervals: same count, same bounded ends, heights equal; faces too when `faces`.
::testing::AssertionResult sameIntervals(std::vector<SolidInterval> const& a,
                                         std::vector<SolidInterval> const& b, bool faces) {
    auto fail = [&] {
        return ::testing::AssertionFailure() << describe(a) << " vs " << describe(b);
    };
    if (a.size() != b.size()) return fail();
    for (std::size_t i = 0; i < a.size(); ++i) {
        for (auto const [x, y] :
             {std::pair{&a[i].lower, &b[i].lower}, std::pair{&a[i].upper, &b[i].upper}}) {
            if (x->has_value() != y->has_value()) return fail();
            if (!x->has_value()) continue;
            if (std::abs(((*x)->height_mm - (*y)->height_mm).numerical_value_in(mm)) > 1e-6) {
                return fail();
            }
            if (faces && !((*x)->face == (*y)->face)) return fail();
        }
    }
    return ::testing::AssertionSuccess();
}

bool contains(std::vector<SolidInterval> const& v, double z_mm) {
    for (SolidInterval const& iv : v) {
        bool const above = !iv.lower || iv.lower->height_mm.numerical_value_in(mm) <= z_mm;
        bool const below = !iv.upper || z_mm <= iv.upper->height_mm.numerical_value_in(mm);
        if (above && below) return true;
    }
    return false;
}

std::vector<SolidInterval> at(GameMap const& map, double x_mm, double y_mm) {
    return solidIntervals(map, x_mm * mm, y_mm * mm);
}

// Columns over the whole map, off the lattice, so every footprint's border cells are hit from
// both sides.
std::vector<std::pair<double, double>> sweepColumns() {
    std::vector<std::pair<double, double>> out;
    for (double x = -15'300.0; x <= 15'300.0; x += 900.0) {
        for (double y = -15'300.0; y <= 15'300.0; y += 900.0) out.emplace_back(x, y);
    }
    return out;
}

// Points either side of the border at (+-7.3 m, 0), inside the 2 m cell it crosses.
std::vector<std::pair<double, double>> borderColumns() {
    std::vector<std::pair<double, double>> out;
    for (double const side : {-1.0, 1.0}) {
        for (double const d : {-600.0, -50.0, -1.0, 1.0, 50.0, 600.0}) {
            out.emplace_back(side * (k_border_mm + d), 0.0);
        }
    }
    return out;
}

// Both acceptance relations, and pointInSolidColumn agreeing with solidIntervals, at `columns`.
void expectRelationsAndAgreement(GameMap const& map,
                                 std::vector<std::pair<double, double>> const& columns,
                                 char const* what) {
    for (auto const& [x, y] : columns) {
        std::vector<SolidInterval> const got = at(map, x, y);
        EXPECT_TRUE(sameIntervals(got, at(referenceAt(map, x, y), x, y), false))
            << what << " at (" << x << ", " << y << ")";
        for (double z = -733.0; z <= 31'000.0; z += 377.0) {
            EXPECT_EQ(pointInSolidColumn(map, x * mm, y * mm, z * mm), contains(got, z))
                << what << " at (" << x << ", " << y << ", " << z << ")";
        }
    }
}

// --- solidIntervals / pointInSolidColumn: classes of map ------------------------

TEST(LayerPairBounded, EachFootprintShapeHoldsTheRelationsEverywhereAndAtTheBorder) {
    for (auto const [shape, name] :
         {std::pair{Shape::k_polygon, "polygon"}, std::pair{Shape::k_circle, "circle"},
          std::pair{Shape::k_wall, "wall"}}) {
        GameMap const map = singlePair(shape);
        ASSERT_TRUE(pointInRegionFootprint(map, map.regions[0], k_border_mm - 50.0, 0.0)) << name;
        ASSERT_FALSE(pointInRegionFootprint(map, map.regions[0], k_border_mm + 50.0, 0.0)) << name;
        expectRelationsAndAgreement(map, sweepColumns(), name);
        expectRelationsAndAgreement(map, borderColumns(), name);
    }
}

TEST(LayerPairBounded, OutsideTheFootprintTheColumnIsJustTheGround) {
    GameMap const map = singlePair(Shape::k_polygon);
    for (auto const& [x, y] : {std::pair{-12'000.0, 0.0}, std::pair{12'000.0, 5000.0},
                               std::pair{k_border_mm + 50.0, 0.0}}) {
        std::vector<SolidInterval> const v = at(map, x, y);
        ASSERT_EQ(v.size(), 1U) << describe(v);
        EXPECT_FALSE(v[0].lower.has_value());
        ASSERT_TRUE(v[0].upper.has_value());
        EXPECT_EQ(v[0].upper->face, (FaceId{FaceOrigin::k_layer, 0}));
        EXPECT_FALSE(pointInSolidColumn(map, x * mm, y * mm, 1000.0 * mm));
    }
}

TEST(LayerPairBounded, InsideTheBoundsOfTheSlabAreTheLayersOwnFaces) {
    GameMap const map = singlePair(Shape::k_polygon);
    std::vector<SolidInterval> const hollow = at(map, -5000.0, 0.0);
    ASSERT_EQ(hollow.size(), 2U) << describe(hollow);
    ASSERT_TRUE(hollow[1].lower.has_value());
    ASSERT_TRUE(hollow[1].upper.has_value());
    EXPECT_EQ(hollow[1].lower->face, (FaceId{FaceOrigin::k_layer, 1}));
    EXPECT_EQ(hollow[1].upper->face, (FaceId{FaceOrigin::k_layer, 2}));
    EXPECT_LT(hollow[1].lower->normal_z, 0.0);
    EXPECT_GT(hollow[1].upper->normal_z, 0.0);

    std::vector<SolidInterval> const solid = at(map, 5000.0, 0.0);
    ASSERT_EQ(solid.size(), 1U) << describe(solid);
    ASSERT_TRUE(solid[0].upper.has_value());
    EXPECT_EQ(solid[0].upper->face, (FaceId{FaceOrigin::k_layer, 2}));
}

TEST(LayerPairBounded, InsideTheBoundedResultMatchesTheUnboundedOneFaceForFace) {
    GameMap const map = singlePair(Shape::k_circle);
    GameMap const reference = unboundedWithoutFootprints(map, 1);
    for (auto const& [x, y] : {std::pair{-5000.0, 0.0}, std::pair{-1000.0, 1000.0},
                               std::pair{5000.0, -2000.0}, std::pair{k_border_mm - 1.0, 0.0}}) {
        EXPECT_TRUE(sameIntervals(at(map, x, y), at(reference, x, y), true))
            << "(" << x << ", " << y << ")";
    }
}

TEST(LayerPairBounded, FlagOffASolidLayerGapRegionOnThePairChangesNothing) {
    GameMap const with_region = singlePair(Shape::k_polygon, false, true);
    GameMap const without = singlePair(Shape::k_polygon, false, false);
    for (auto const& [x, y] : sweepColumns()) {
        EXPECT_TRUE(sameIntervals(at(with_region, x, y), at(without, x, y), false))
            << "(" << x << ", " << y << ")";
    }
}

TEST(LayerPairBounded, FlagOnWithoutAnyFootprintRegionThePairExistsNowhere) {
    GameMap const map = singlePair(Shape::k_polygon, true, false);
    GameMap const ground_only = withoutPair(map, 1);
    for (auto const& [x, y] : sweepColumns()) {
        EXPECT_TRUE(sameIntervals(at(map, x, y), at(ground_only, x, y), true))
            << "(" << x << ", " << y << ")";
    }
    expectRelationsAndAgreement(map, sweepColumns(), "no footprint");
}

TEST(LayerPairBounded, OverlappingFootprintsAreInsideWhereverEitherCovers) {
    GameMap map = emptyMap();
    map.layers.push_back(layerOf([](double, double) { return 0.0; }));
    map.layers.push_back(layerOf(undersideMm));
    map.layers.push_back(layerOf(topMm));
    map.layers[1].pair_bounded = true;
    map.regions.push_back(polygonRegion(&map, -k_border_mm, -3300.0, -1300.0, 3300.0, 1));
    map.regions.push_back(
        circleRegion(1300.0, 0.0, 3300.0, RegionSign::k_solid, RegionExtent::k_layer_gap, 1));
    buildRegionIndex(&map);
    GameMap const unbounded = unboundedWithoutFootprints(map, 1);
    // A only, both, B only: the slab is there in each.
    for (double const x : {-5000.0, -1700.0, 3000.0}) {
        EXPECT_TRUE(sameIntervals(at(map, x, 0.0), at(unbounded, x, 0.0), true)) << x;
    }
    EXPECT_TRUE(pointInSolidColumn(map, -5000.0 * mm, 0.0 * mm, 3500.0 * mm));
    expectRelationsAndAgreement(map, sweepColumns(), "overlapping");
    expectRelationsAndAgreement(map, borderColumns(), "overlapping");
}

TEST(LayerPairBounded, TheSecondOfTwoDisjointFootprintsCountsToo) {
    GameMap map = emptyMap();
    map.layers.push_back(layerOf([](double, double) { return 0.0; }));
    map.layers.push_back(layerOf(undersideMm));
    map.layers.push_back(layerOf(topMm));
    map.layers[1].pair_bounded = true;
    map.regions.push_back(polygonRegion(&map, -k_border_mm, -3300.0, -3300.0, 3300.0, 1));
    map.regions.push_back(
        circleRegion(4000.0, 0.0, 3000.0, RegionSign::k_solid, RegionExtent::k_layer_gap, 1));
    buildRegionIndex(&map);
    EXPECT_TRUE(sameIntervals(at(map, 4000.0, 0.0),
                              at(unboundedWithoutFootprints(map, 1), 4000.0, 0.0), true));
    EXPECT_TRUE(pointInSolidColumn(map, 4000.0 * mm, 0.0 * mm, 2000.0 * mm));
    // Between the two: the pair is absent.
    EXPECT_TRUE(sameIntervals(at(map, -1000.0, 0.0), at(withoutPair(map, 1), -1000.0, 0.0), true));
    expectRelationsAndAgreement(map, sweepColumns(), "disjoint");
}

TEST(LayerPairBounded, TwoStackedBoundedPairsEachFollowTheirOwnFootprints) {
    GameMap const map = stackedPairs(true);
    expectRelationsAndAgreement(map, sweepColumns(), "stacked");
    // Inside the lower footprint, outside the upper one: the upper pair is gone.
    EXPECT_FALSE(pointInSolidColumn(map, 6000.0 * mm, 0.0 * mm, 7500.0 * mm));
    EXPECT_TRUE(pointInSolidColumn(map, 0.0 * mm, 0.0 * mm, 7500.0 * mm));
}

TEST(LayerPairBounded, ATotalPairAboveABoundedOneIsUnaffectedOutside) {
    GameMap const map = stackedPairs(false);
    expectRelationsAndAgreement(map, sweepColumns(), "under total");
    for (auto const& [x, y] : {std::pair{-12'000.0, 0.0}, std::pair{0.0, 12'000.0}}) {
        std::vector<SolidInterval> const v = at(map, x, y);
        ASSERT_EQ(v.size(), 2U) << describe(v);
        ASSERT_TRUE(v[1].lower.has_value());
        ASSERT_TRUE(v[1].upper.has_value());
        EXPECT_EQ(v[1].lower->face, (FaceId{FaceOrigin::k_layer, 3}));
        EXPECT_EQ(v[1].upper->face, (FaceId{FaceOrigin::k_layer, 4}));
    }
}

TEST(LayerPairBounded, AVoidShaftCarvesTheSlabWhetherStoredBeforeOrAfterTheFootprint) {
    Region const shaft =
        circleRegion(-5000.0, 0.0, 1000.0, RegionSign::k_void, RegionExtent::k_layer_gap, 1);
    GameMap before = singlePair(Shape::k_polygon, true, false);
    before.regions.push_back(shaft);
    before.regions.push_back(footprintRegion(&before, Shape::k_polygon, 1));
    buildRegionIndex(&before);
    GameMap after = singlePair(Shape::k_polygon, true, true);
    after.regions.push_back(shaft);
    buildRegionIndex(&after);

    for (GameMap const* map : {&before, &after}) {
        EXPECT_FALSE(pointInSolidColumn(*map, -5000.0 * mm, 0.0 * mm, 3500.0 * mm));
        EXPECT_FALSE(contains(at(*map, -5000.0, 0.0), 3500.0));
        // Beside the shaft, still inside the footprint, the slab stands.
        EXPECT_TRUE(pointInSolidColumn(*map, -3000.0 * mm, 0.0 * mm, 3500.0 * mm));
    }
    for (auto const& [x, y] : sweepColumns()) {
        EXPECT_TRUE(sameIntervals(at(before, x, y), at(after, x, y), false))
            << "(" << x << ", " << y << ")";
    }
    expectRelationsAndAgreement(before, sweepColumns(), "shaft before");
    expectRelationsAndAgreement(after, sweepColumns(), "shaft after");
}

TEST(LayerPairBounded, ASolidZSpanRegionOutsideTheFootprintStandsAlone) {
    GameMap map = singlePair(Shape::k_polygon);
    Region block =
        circleRegion(12'000.0, 0.0, 1000.0, RegionSign::k_solid, RegionExtent::k_z_span, 0);
    block.z_min_mm = 1000.0;
    block.z_max_mm = 2000.0;
    map.regions.push_back(block);
    buildRegionIndex(&map);

    EXPECT_TRUE(pointInSolidColumn(map, 12'000.0 * mm, 0.0 * mm, 1500.0 * mm));
    // Where the pair's wrong samples would have made solid, there is air above the block.
    EXPECT_FALSE(pointInSolidColumn(map, 12'000.0 * mm, 0.0 * mm, 2500.0 * mm));
    std::vector<SolidInterval> const v = at(map, 12'000.0, 0.0);
    ASSERT_EQ(v.size(), 2U) << describe(v);
    ASSERT_TRUE(v[1].lower.has_value());
    EXPECT_EQ(v[1].lower->face.origin, FaceOrigin::k_region);
    expectRelationsAndAgreement(map, sweepColumns(), "z span");
}

// --- ignored flag ----------------------------------------------------------------

void expectFlagIgnored(GameMap flagged, std::size_t layer, char const* what) {
    GameMap plain = flagged;
    flagged.layers[layer].pair_bounded = true;
    plain.layers[layer].pair_bounded = false;
    for (auto const& [x, y] : sweepColumns()) {
        EXPECT_TRUE(sameIntervals(at(flagged, x, y), at(plain, x, y), true))
            << what << " at (" << x << ", " << y << ")";
        for (double z = -733.0; z <= 21'000.0; z += 1013.0) {
            EXPECT_EQ(pointInSolidColumn(flagged, x * mm, y * mm, z * mm),
                      pointInSolidColumn(plain, x * mm, y * mm, z * mm))
                << what << " at (" << x << ", " << y << ", " << z << ")";
        }
    }
}

// The pair under test plus solid layer-gap regions on layers 0 and 2, shaped like footprints.
GameMap ignoredFlagBase() {
    GameMap base = singlePair(Shape::k_polygon, false, false);
    base.regions.push_back(footprintRegion(&base, Shape::k_polygon, 0));
    base.regions.push_back(footprintRegion(&base, Shape::k_circle, 2));
    buildRegionIndex(&base);
    return base;
}

TEST(LayerPairBounded, TheFlagIsIgnoredOnLayerZero) {
    expectFlagIgnored(ignoredFlagBase(), 0, "layer 0");
}

// Four layers, so layer 2 has a layer 3 above it and its solid layer-gap region fills [h2, h3]:
// flagging the even layer must leave that region and every column unchanged.
TEST(LayerPairBounded, TheFlagIsIgnoredOnAnEvenLayer) {
    GameMap map = ignoredFlagBase();
    map.layers.push_back(
        layerOf([](double x, double y) { return authored(x, y) ? 6000.0 : 25'000.0; }));
    buildRegionIndex(&map);
    ASSERT_TRUE(pointInSolidColumn(map, 0.0 * mm, 0.0 * mm, 5000.0 * mm));
    expectFlagIgnored(map, 2, "even layer");
}

TEST(LayerPairBounded, TheFlagIsIgnoredOnTheTopLayerOfAnEvenCountStack) {
    GameMap even_count = ignoredFlagBase();
    even_count.layers.push_back(
        layerOf([](double x, double y) { return authored(x, y) ? 6000.0 : 25'000.0; }));
    even_count.regions.push_back(footprintRegion(&even_count, Shape::k_circle, 3));
    buildRegionIndex(&even_count);
    expectFlagIgnored(even_count, 3, "top of an even-count stack");
}

// Beyond the east edge (x = 16 m) the column reads the nearest border column's heights and
// candidate footprints, and the point itself is tested against their shapes. `footprint_east_mm`
// is where a footprint over the border column (16 m, 0) ends.
GameMap edgeFootprint(double footprint_east_mm) {
    GameMap map = singlePair(Shape::k_polygon, true, false);
    map.regions.push_back(polygonRegion(&map, 10'000.0, -2000.0, footprint_east_mm, 2000.0, 1));
    buildRegionIndex(&map);
    return map;
}

constexpr double k_beyond_x_mm = 19'000.0;
constexpr double k_border_column_x_mm = 16'000.0;

TEST(LayerPairBounded, BeyondTheExtentInsideAFootprintAtTheBorderColumnThePairIsPresent) {
    GameMap const map = edgeFootprint(22'000.0);
    ASSERT_TRUE(pointInRegionFootprint(map, map.regions[0], k_border_column_x_mm - 1.0, 0.0));
    ASSERT_TRUE(pointInRegionFootprint(map, map.regions[0], k_beyond_x_mm, 0.0));
    std::vector<SolidInterval> const border = at(map, k_border_column_x_mm - 1.0, 0.0);
    ASSERT_GT(border.size(), 1U) << describe(border);
    EXPECT_TRUE(sameIntervals(at(map, k_beyond_x_mm, 0.0), border, true));
    for (double z = -733.0; z <= 31'000.0; z += 377.0) {
        EXPECT_EQ(pointInSolidColumn(map, k_beyond_x_mm * mm, 0.0 * mm, z * mm),
                  contains(border, z))
            << z;
    }
}

TEST(LayerPairBounded, BeyondTheExtentOutsideEveryFootprintShapeThePairIsAbsent) {
    GameMap const map = edgeFootprint(17'000.0);
    ASSERT_TRUE(pointInRegionFootprint(map, map.regions[0], k_border_column_x_mm - 1.0, 0.0));
    ASSERT_FALSE(pointInRegionFootprint(map, map.regions[0], k_beyond_x_mm, 0.0));
    ASSERT_GT(at(map, k_border_column_x_mm - 1.0, 0.0).size(), 1U);
    std::vector<SolidInterval> const beyond = at(map, k_beyond_x_mm, 0.0);
    EXPECT_TRUE(sameIntervals(beyond, at(withoutPair(map, 1), k_beyond_x_mm, 0.0), true))
        << describe(beyond);
    for (double z = -733.0; z <= 31'000.0; z += 377.0) {
        EXPECT_EQ(pointInSolidColumn(map, k_beyond_x_mm * mm, 0.0 * mm, z * mm),
                  contains(beyond, z))
            << z;
    }
}

// A footprint region's boundary loop comes from the raw samples, so the flag does not change it.
TEST(LayerPairBounded, AFootprintsBoundaryLoopIsTheSameWithTheFlagOnAndOff) {
    for (Shape const shape : {Shape::k_polygon, Shape::k_circle, Shape::k_wall}) {
        GameMap const on = singlePair(shape, true);
        GameMap const off = singlePair(shape, false);
        std::vector<BoundaryLoopVertex> const a = regionBoundaryLoop(on, on.regions[0], 500.0);
        std::vector<BoundaryLoopVertex> const b = regionBoundaryLoop(off, off.regions[0], 500.0);
        ASSERT_FALSE(a.empty());
        ASSERT_EQ(a.size(), b.size());
        for (std::size_t i = 0; i < a.size(); ++i) {
            EXPECT_EQ(a[i].x_mm, b[i].x_mm) << i;
            EXPECT_EQ(a[i].y_mm, b[i].y_mm) << i;
            EXPECT_EQ(a[i].normal_x, b[i].normal_x) << i;
            EXPECT_EQ(a[i].normal_y, b[i].normal_y) << i;
            EXPECT_EQ(a[i].z_bottom_mm, b[i].z_bottom_mm) << i;
            EXPECT_EQ(a[i].z_top_mm, b[i].z_top_mm) << i;
        }
    }
}

// --- nearestBoundaries / sweepBoundaries ------------------------------------------

std::optional<BoundaryContact> footprintContact(GameMap const& map, FootprintCylinder const& c) {
    for (BoundaryContact const& b : nearestBoundaries(map, c)) {
        if (b.face == FaceId{FaceOrigin::k_region, 0}) return b;
    }
    return std::nullopt;
}

TEST(LayerPairBounded, ACylinderBesideTheCliffTouchesTheBorderWithAnOutwardNormal) {
    GameMap const map = singlePair(Shape::k_polygon);
    FootprintCylinder const c{(k_border_mm + 200.0) * mm, 0.0 * mm, 400.0 * mm, 1000.0 * mm,
                              2500.0 * mm};
    std::optional<BoundaryContact> const contact = footprintContact(map, c);
    ASSERT_TRUE(contact.has_value());
    EXPECT_GT(contact->normal_x, 0.99);
    EXPECT_LT(contact->signed_distance_mm, 0.0 * mm);
}

TEST(LayerPairBounded, ACylinderUnderTheSlabsUndersideGetsNoBorderContact) {
    GameMap const map = singlePair(Shape::k_polygon);
    FootprintCylinder const c{-(k_border_mm + 200.0) * mm, 0.0 * mm, 400.0 * mm, 0.0 * mm,
                              (k_hollow_underside_mm - 1200.0) * mm};
    EXPECT_FALSE(footprintContact(map, c).has_value());
}

TEST(LayerPairBounded, ASweepIntoTheFootprintHitsAtSlabHeightAndPassesUnderIt) {
    GameMap const map = singlePair(Shape::k_polygon);
    FootprintCylinder const at_slab{-9000.0 * mm, 0.0 * mm, 400.0 * mm, 3200.0 * mm, 3800.0 * mm};
    BoundarySweep const hit = sweepBoundaries(map, at_slab, -5000.0 * mm, 0.0 * mm);
    EXPECT_TRUE(hit.hit);
    EXPECT_GT(hit.travel, 0.0);
    EXPECT_LT(hit.travel, 1.0);

    FootprintCylinder const under{-9000.0 * mm, 0.0 * mm, 400.0 * mm, 0.0 * mm, 1800.0 * mm};
    EXPECT_FALSE(sweepBoundaries(map, under, -5000.0 * mm, 0.0 * mm).hit);
}

}  // namespace
}  // namespace unbound
