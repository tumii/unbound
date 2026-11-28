// topSurfaceHeight's contract: the upper bound of the highest bounded interval of solidIntervals,
// case by case as its Doxygen lists them, and as a relation over every shipped map.

#include "src/unbound/world/top_surface.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;

MilliMeterF64 top(GameMap const& map, double x_mm, double y_mm) {
    return topSurfaceHeight(map, milliMetersF64(x_mm), milliMetersF64(y_mm));
}

MilliMeterF64 ground(GameMap const& map, double x_mm, double y_mm) {
    return sampleGround(map, milliMetersF64(x_mm), milliMetersF64(y_mm)).height_mm;
}

GameMap layeredMap(std::vector<double> const& flat_heights_mm) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (double h : flat_heights_mm) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    return map;
}

GameMap undulatingSingleLayer() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, [](double x, double y) {
            return 400.0 * std::sin(x / 2300.0) + 300.0 * std::cos(y / 1700.0);
        }));
    buildRegionIndex(&map);
    return map;
}

// A floor rising with x, so a k_layer_offset region's span depends on the column.
GameMap slopedFloorWith(Region const& region) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                         [](double x, double) { return 0.1 * x; }));
    map.regions.push_back(region);
    buildRegionIndex(&map);
    return map;
}

Region circleRegion(RegionSign sign, RegionExtent extent, double radius_mm) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = extent;
    r.center_x_mm = 0.0;
    r.center_y_mm = 0.0;
    r.radius_mm = radius_mm;
    return r;
}

TEST(TopSurfaceHeight, SingleLayerWithoutRegionsIsExactlySampleGround) {
    for (GameMap const& map : {flatFloor(), undulatingSingleLayer()}) {
        // Lattice points, cell interiors on both sides of a diagonal, and outside the extent.
        for (double const x :
             {-8000.0, -2000.0, 0.0, 4000.0, -3100.0, 1234.5, 5321.0, -9500.0, 12000.0}) {
            for (double const y : {-6000.0, 0.0, 2000.0, 777.7, -4321.0, 9100.0, -20000.0}) {
                EXPECT_QUANTITY_EQ(ground(map, x, y), top(map, x, y)) << x << "," << y;
            }
        }
    }
}

TEST(TopSurfaceHeight, StructuresAreNotPartOfIt) {
    GameMap map = flatFloor();
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.half_x_mm = 2000.0;
    box.half_y_mm = 2000.0;
    box.half_z_mm = 1000.0;
    box.center_z_mm = 1000.0;
    map.structures.push_back(box);
    EXPECT_QUANTITY_EQ(ground(map, 0.0, 0.0), top(map, 0.0, 0.0));
}

TEST(TopSurfaceHeight, SlabOverAFloorGivesTheSlabTop) {
    GameMap const map = flatSlabWithShaft();  // floor 0, slab [3000, 4000], shaft r = 3000 at 0
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, 6000.0, 6000.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, -5000.0, 1000.0));
}

TEST(TopSurfaceHeight, InsideAShaftThroughTheSlabGivesTheFloor) {
    GameMap const map = flatSlabWithShaft();
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 0.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 1500.0, -1000.0));
}

TEST(TopSurfaceHeight, ShaftBorderSwitchesWithinOneMillimetre) {
    GameMap const map = flatSlabWithShaft();
    constexpr double k_radius_mm = 3000.0;
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, k_radius_mm - 1.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, k_radius_mm + 1.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 0.0, -(k_radius_mm - 1.0)));
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, 0.0, -(k_radius_mm + 1.0)));
}

TEST(TopSurfaceHeight, OffCentreShaftOnHillyGroundGivesTheFloorUnderIt) {
    GameMap const map = hillyGroundWithRoundShaft();  // shaft r = 2500 at (2000, -1000)
    EXPECT_QUANTITY_EQ(ground(map, 2000.0, -1000.0), top(map, 2000.0, -1000.0));
    // Outside the shaft the slab top lies above layer 0.
    EXPECT_GT(top(map, -6000.0, 6000.0), ground(map, -6000.0, 6000.0));
}

TEST(TopSurfaceHeight, TwoStackedSlabsGiveTheUpperSlabTop) {
    GameMap const map = twoStackedGaps();  // layers 0, 3000, 3500, 6500, 7000
    EXPECT_QUANTITY_EQ(milliMetersF64(7000.0), top(map, 0.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(7000.0), top(map, -4500.0, 3300.0));
}

TEST(TopSurfaceHeight, LoneCeilingWithRockAboveGivesTheFloorBelowIt) {
    GameMap map = layeredMap({0.0, 5000.0});  // floor + unclosed ceiling: rock to +infinity
    buildRegionIndex(&map);
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 1000.0, -3000.0));
}

TEST(TopSurfaceHeight, LoneCeilingAboveASlabGivesTheSlabTopBelowIt) {
    // (-inf, 0], [2000, 3000], [6000, +inf): the highest bounded surface is the slab top.
    GameMap map = layeredMap({0.0, 2000.0, 3000.0, 6000.0});
    buildRegionIndex(&map);
    EXPECT_QUANTITY_EQ(milliMetersF64(3000.0), top(map, 0.0, 0.0));
}

TEST(TopSurfaceHeight, SolidZSpanRegionAboveTheGroundGivesItsTop) {
    Region r = circleRegion(RegionSign::k_solid, RegionExtent::k_z_span, 2000.0);
    r.z_min_mm = 2000.0;
    r.z_max_mm = 5000.0;
    GameMap const map = slopedFloorWith(r);
    EXPECT_QUANTITY_EQ(milliMetersF64(5000.0), top(map, 0.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(5000.0), top(map, 1000.0, 1000.0));
    EXPECT_QUANTITY_EQ(ground(map, 4000.0, 0.0), top(map, 4000.0, 0.0));  // outside it
}

TEST(TopSurfaceHeight, SolidZSpanRegionBuriedInTheGroundGivesTheGround) {
    Region r = circleRegion(RegionSign::k_solid, RegionExtent::k_z_span, 2000.0);
    r.z_min_mm = -3000.0;
    r.z_max_mm = -1000.0;
    GameMap const map = slopedFloorWith(r);
    EXPECT_QUANTITY_EQ(ground(map, 500.0, 0.0), top(map, 500.0, 0.0));
}

TEST(TopSurfaceHeight, LayerOffsetRegionGivesTheBaseSurfacePlusItsTop) {
    Region r = circleRegion(RegionSign::k_solid, RegionExtent::k_layer_offset, 3000.0);
    r.base_layer = 0;
    r.z_min_mm = 0.0;
    r.z_max_mm = 2500.0;
    GameMap const map = slopedFloorWith(r);
    for (double const x : {-2000.0, 0.0, 1500.0}) {
        EXPECT_QUANTITY_NEAR(ground(map, x, 0.0) + milliMetersF64(2500.0), top(map, x, 0.0),
                             milliMetersF64(1e-6))
            << x;
    }
}

TEST(TopSurfaceHeight, VoidPitInPlainGroundGivesThePitBottom) {
    Region r = circleRegion(RegionSign::k_void, RegionExtent::k_z_span, 2000.0);
    r.z_min_mm = -4000.0;
    r.z_max_mm = 1000.0;  // above the ground at every column inside it
    GameMap const map = slopedFloorWith(r);
    EXPECT_QUANTITY_EQ(milliMetersF64(-4000.0), top(map, 0.0, 0.0));
    EXPECT_LT(top(map, 0.0, 0.0), ground(map, 0.0, 0.0));
}

// The pair's slab is authored everywhere but exists only inside its footprint region.
GameMap boundedPair() {
    GameMap map = layeredMap({0.0, 3000.0, 4000.0});
    map.layers[1].pair_bounded = true;
    Region footprint = circleRegion(RegionSign::k_solid, RegionExtent::k_layer_gap, 3000.0);
    footprint.base_layer = 1;
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

TEST(TopSurfaceHeight, BoundedPairGivesItsTopInsideTheFootprintAndLayerZeroOutside) {
    GameMap const map = boundedPair();
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, 0.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), top(map, 2999.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 3001.0, 0.0));
    EXPECT_QUANTITY_EQ(milliMetersF64(0.0), top(map, 6000.0, -6000.0));
}

TEST(TopSurfaceHeight, IsTheHighestBoundedIntervalTopOnEveryShippedMap) {
    std::vector<std::string> const names = {"ubd_cave",
                                            "ubdev_cave_stress",
                                            "ubdev_rolling_hills",
                                            "ubdev_testbed",
                                            "ubd_tutorial",
                                            "ubd_drop",
                                            "ubdev_pipe_park",
                                            "ubd_skatepark",
                                            "ubd_slice_valley",
                                            "katabatic_t2",
                                            "dangerous_crossing_t2",
                                            "raindance_t2",
                                            "t2_riverdance",
                                            "raindance_t1",
                                            "dangerous_crossing_t1",
                                            "katabatic_ta",
                                            "raindance_ta",
                                            "dangerous_crossing_ta",
                                            "arx_novena_ta",
                                            "ta_drydock",
                                            "ubd_rabbit_hole"};
    constexpr int k_steps = 24;
    for (std::string const& name : names) {
        GameMap const map = loadMap("maps/" + name + ".ubdmap");
        double const w_mm = map.width_m * 1000.0;
        double const d_mm = map.depth_m * 1000.0;
        for (int iy = 0; iy < k_steps; ++iy) {
            for (int ix = 0; ix < k_steps; ++ix) {
                double const x = -w_mm / 2.0 + (ix + 0.37) * w_mm / k_steps;
                double const y = -d_mm / 2.0 + (iy + 0.61) * d_mm / k_steps;
                MilliMeterF64 const h = top(map, x, y);
                std::vector<SolidInterval> const intervals =
                    solidIntervals(map, milliMetersF64(x), milliMetersF64(y));
                bool is_some_top = false;
                bool any_upper = false;
                for (SolidInterval const& iv : intervals) {
                    if (!iv.upper) continue;
                    any_upper = true;
                    if (iv.upper->height_mm == h) is_some_top = true;
                    EXPECT_LE(iv.upper->height_mm, h) << name << " at " << x << "," << y;
                }
                if (any_upper) {
                    EXPECT_TRUE(is_some_top) << name << " at " << x << "," << y;
                } else {
                    EXPECT_QUANTITY_EQ(ground(map, x, y), h) << name << " at " << x << "," << y;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
