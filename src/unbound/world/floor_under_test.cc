/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// floorUnder's contract (world/floor_under.hpp): of the column's solid runs that begin at or below
// the query height, the top of the highest bounded one; case by case as its Doxygen lists them.

#include "src/unbound/world/floor_under.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_eps_mm = 1e-6;

std::optional<IntervalBound> floorAt(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    return floorUnder(map, milliMetersF64(x_mm), milliMetersF64(y_mm), milliMetersF64(z_mm));
}

/// \brief Expects `f` to exist with height `height_mm` (1e-6 mm).
void expectFloorAt(std::optional<IntervalBound> const& f, double height_mm) {
    ASSERT_TRUE(f.has_value());
    EXPECT_QUANTITY_NEAR(milliMetersF64(height_mm), f->height_mm, milliMetersF64(k_eps_mm));
}

/// \brief Expects `f` to equal `sampleGround` at the column: height and normalized normal.
void expectSampleGround(std::optional<IntervalBound> const& f, GameMap const& map, double x_mm,
                        double y_mm) {
    GroundSample const g = sampleGround(map, milliMetersF64(x_mm), milliMetersF64(y_mm));
    ASSERT_TRUE(f.has_value());
    EXPECT_QUANTITY_NEAR(g.height_mm, f->height_mm, milliMetersF64(k_eps_mm));
    double const gl = std::hypot(g.normal_x, g.normal_y, g.normal_z);
    double const fl = std::hypot(f->normal_x, f->normal_y, f->normal_z);
    ASSERT_GT(fl, 0.0);
    EXPECT_NEAR(f->normal_x / fl, g.normal_x / gl, 1e-6);
    EXPECT_NEAR(f->normal_y / fl, g.normal_y / gl, 1e-6);
    EXPECT_NEAR(f->normal_z / fl, g.normal_z / gl, 1e-6);
}

/// \brief One tilted layer (slope 0.3 along x, 0.1 along y) with its analytic normal baked.
GameMap tiltedSingleLayer() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_n, k_n, k_cell, 0.3, 0.1, [](double x, double y) { return 0.3 * x + 0.1 * y; }));
    buildRegionIndex(&map);
    return map;
}

TEST(FloorUnderTest, OnASingleLayerItIsSampleGroundAboveOnAndBelowTheSurface) {
    GameMap const flat = flatFloor();
    GameMap const tilted = tiltedSingleLayer();
    for (GameMap const* map : {&flat, &tilted}) {
        for (auto const [x, y] : {std::pair{0.0, 0.0}, std::pair{1300.0, -2700.0}}) {
            double const ground = sampleGround(*map, milliMetersF64(x), milliMetersF64(y))
                                      .height_mm.numerical_value_in(mm);
            for (double const dz : {5000.0, 1.0, 0.0, -1.0, -5000.0}) {
                SCOPED_TRACE(::testing::Message() << "x " << x << " y " << y << " dz " << dz);
                expectSampleGround(floorAt(*map, x, y, ground + dz), *map, x, y);
            }
        }
    }
}

// flatSlabWithShaft: floor at 0, slab [3000, 4000], void shaft of radius 3000 at the origin.
constexpr double k_outside_shaft_x_mm = 5000.0;

TEST(FloorUnderTest, AboveASlabItIsTheSlabTop) {
    GameMap const map = flatSlabWithShaft();
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 4500.0), 4000.0);
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 4000.0), 4000.0);
}

TEST(FloorUnderTest, InsideTheSlabItIsTheSlabTop) {
    GameMap const map = flatSlabWithShaft();
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 3500.0), 4000.0);
}

TEST(FloorUnderTest, OneMillimetreBelowTheUndersideItIsTheCaveFloor) {
    GameMap const map = flatSlabWithShaft();
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 2999.0), 0.0);
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 1000.0), 0.0);
}

TEST(FloorUnderTest, ExactlyAtTheUndersideItIsTheSlabTop) {
    GameMap const map = flatSlabWithShaft();
    expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, 3000.0), 4000.0);
}

TEST(FloorUnderTest, InsideTheShaftEveryHeightGivesTheShaftFloor) {
    GameMap const map = flatSlabWithShaft();
    for (double const z : {-100.0, 0.0, 1000.0, 2999.0, 3000.0, 3500.0, 4000.0, 9000.0}) {
        SCOPED_TRACE(::testing::Message() << "z " << z);
        expectFloorAt(floorAt(map, 0.0, 0.0, z), 0.0);
        expectFloorAt(floorAt(map, 1000.0, -1000.0, z), 0.0);
    }
}

// twoStackedGaps: layers at 0, 3000, 3500, 6500, 7000.
TEST(FloorUnderTest, InTheUpperGapOfTwoStackedGapsItIsTheLowerSlabTop) {
    GameMap const map = twoStackedGaps();
    expectFloorAt(floorAt(map, 0.0, 0.0, 5000.0), 3500.0);
}

TEST(FloorUnderTest, AboveTwoStackedGapsItIsTheUpperSlabTop) {
    GameMap const map = twoStackedGaps();
    expectFloorAt(floorAt(map, 0.0, 0.0, 9000.0), 7000.0);
}

/// \brief A floor at 0 and an unclosed ceiling at 5000 mm: two layers, no regions.
GameMap floorUnderUnclosedCeiling() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 5000.0; }));
    buildRegionIndex(&map);
    return map;
}

TEST(FloorUnderTest, BelowAnUnclosedCeilingItIsTheFloor) {
    GameMap const map = floorUnderUnclosedCeiling();
    expectFloorAt(floorAt(map, 0.0, 0.0, 2000.0), 0.0);
    expectFloorAt(floorAt(map, 0.0, 0.0, 4999.0), 0.0);
}

TEST(FloorUnderTest, AtOrAboveAnUnclosedCeilingTheRunWithoutTopAddsNoFloor) {
    GameMap const map = floorUnderUnclosedCeiling();
    expectFloorAt(floorAt(map, 0.0, 0.0, 5000.0), 0.0);
    expectFloorAt(floorAt(map, 0.0, 0.0, 6000.0), 0.0);
    expectFloorAt(floorAt(map, 0.0, 0.0, 50'000.0), 0.0);
}

/// \brief A floor at 0 and a bounded pair [3000, 4000] whose solid k_layer_gap footprint is a
///   circle of radius 3000 mm at the origin.
GameMap boundedPairSlab() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double const h : {0.0, 3000.0, 4000.0}) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    map.layers[1].pair_bounded = true;
    Region footprint;
    footprint.shape = RegionShape::k_circle;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.center_x_mm = 0.0;
    footprint.center_y_mm = 0.0;
    footprint.radius_mm = 3000.0;
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

TEST(FloorUnderTest, ABoundedPairIsTheFloorInsideItsFootprintAndLayerZeroOutside) {
    GameMap const map = boundedPairSlab();
    expectFloorAt(floorAt(map, 0.0, 0.0, 4500.0), 4000.0);
    expectFloorAt(floorAt(map, 1000.0, 1000.0, 4500.0), 4000.0);
    expectFloorAt(floorAt(map, 6000.0, 0.0, 4500.0), 0.0);
    expectFloorAt(floorAt(map, -6000.0, 5000.0, 4500.0), 0.0);
}

// halfHeightDivider: a solid wall region [0, 2500] mm along y = 0, 200 mm half-width.
TEST(FloorUnderTest, AboveASolidRegionItIsTheRegionTopFacingExactlyUp) {
    GameMap const map = halfHeightDivider();
    std::optional<IntervalBound> const f = floorAt(map, 1000.0, 0.0, 3000.0);
    expectFloorAt(f, 2500.0);
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(f->normal_x, 0.0);
    EXPECT_EQ(f->normal_y, 0.0);
    EXPECT_EQ(f->normal_z, 1.0);
}

TEST(FloorUnderTest, ALedgeBesideTheQueryHeightIsNeverTheFloor) {
    // In the cave under the slab, the slab begins above the query: the cave floor counts.
    GameMap const map = flatSlabWithShaft();
    for (double const z : {0.0, 10.0, 2000.0}) {
        expectFloorAt(floorAt(map, k_outside_shaft_x_mm, 0.0, z), 0.0);
    }
}

TEST(FloorUnderTest, AMapWithoutLayersHasNoFloor) {
    GameMap const map;
    EXPECT_FALSE(floorAt(map, 0.0, 0.0, 0.0).has_value());
    EXPECT_FALSE(floorAt(map, 100.0, -50.0, 1e6).has_value());
}

TEST(FloorUnderTest, IsPure) {
    GameMap const map = twoStackedGaps();
    std::optional<IntervalBound> const a = floorAt(map, 0.0, 0.0, 5000.0);
    std::optional<IntervalBound> const b = floorAt(map, 0.0, 0.0, 5000.0);
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_QUANTITY_EQ(a->height_mm, b->height_mm);
    EXPECT_EQ(a->face, b->face);
}

}  // namespace
}  // namespace unbound
