/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// overviewSurfaceHeight's contract: the top of the map's overview layer with everything from the
// ceiling above it cut away, case by case on hand-built maps, and as a relation over every
// shipped map's overview grid.
#include "src/unbound/world/overview_surface.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;

MilliMeterF64 overview(GameMap const& map, double x_mm, double y_mm) {
    return overviewSurfaceHeight(map, milliMetersF64(x_mm), milliMetersF64(y_mm));
}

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

Region solidSpan(double cx, double cy, double radius_mm, double z_min_mm, double z_max_mm) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_z_span;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius_mm;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    return r;
}

// Floor 0, ceiling 3000, top 4000 (the slab), a void shaft through the slab at the origin
// (r = 3000), a solid region standing on the floor at (5000, -5000) and one above the slab at
// (-5000, 5000).
GameMap slabMap() {
    GameMap map = flatSlabWithShaft();
    map.regions.push_back(solidSpan(5000.0, -5000.0, 1500.0, -500.0, 1500.0));
    map.regions.push_back(solidSpan(-5000.0, 5000.0, 1500.0, 5000.0, 6000.0));
    buildRegionIndex(&map);
    return map;
}

// Whether (x, y) lies outside every footprint of the bounded pair whose ceiling is layer c.
bool outsideEveryFootprintOf(GameMap const& map, std::size_t c, double x_mm, double y_mm) {
    for (Region const& region : map.regions) {
        if (isBoundedPairFootprint(map, region) && region.base_layer == c &&
            pointInRegionFootprint(map, region, x_mm, y_mm)) {
            return false;
        }
    }
    return true;
}

// Floor 0, ceiling 3000, top 4000, layer 1 the ceiling of a bounded pair with one footprint circle
// (r = 3000) at the origin.
GameMap boundedPairMap() {
    GameMap map = layeredMap({0.0, 3000.0, 4000.0});
    map.layers[1].pair_bounded = true;
    Region footprint;
    footprint.shape = RegionShape::k_circle;
    footprint.sign = RegionSign::k_solid;
    footprint.extent = RegionExtent::k_layer_gap;
    footprint.base_layer = 1;
    footprint.radius_mm = 3000.0;
    map.regions.push_back(footprint);
    buildRegionIndex(&map);
    return map;
}

struct P {
    double x;
    double y;
};

constexpr P k_open{6000.0, 6000.0};
constexpr P k_shaft{500.0, -1000.0};
constexpr P k_on_floor{5000.0, -5000.0};
constexpr P k_above_slab{-5000.0, 5000.0};

// --- defaultOverviewLayer / overviewSurfaceHeightOnLayer ---

TEST(DefaultOverviewLayer, IsTheOverviewLayerElseTheSpawnLayerElseZero) {
    GameMap map = layeredMap({0.0, 1000.0, 2000.0, 3000.0, 4000.0});
    EXPECT_EQ(defaultOverviewLayer(map), 0u) << "neither";
    map.spawn_layer = 2u;
    EXPECT_EQ(defaultOverviewLayer(map), 2u) << "spawn only";
    map.overview_layer = 4u;
    EXPECT_EQ(defaultOverviewLayer(map), 4u) << "both";
    map.overview_layer = 0u;
    EXPECT_EQ(defaultOverviewLayer(map), 0u) << "overview 0 over spawn 2";
    map.spawn_layer.reset();
    map.overview_layer = 2u;
    EXPECT_EQ(defaultOverviewLayer(map), 2u) << "overview only";
}

TEST(OverviewSurfaceHeightOnLayer, TheDefaultLayerGivesOverviewSurfaceHeight) {
    using Key = std::optional<std::uint32_t>;
    for (Key const key : {Key{}, Key{0u}, Key{2u}}) {
        GameMap map = slabMap();
        map.overview_layer = key;
        for (P const p : {k_open, k_shaft, k_on_floor, k_above_slab}) {
            EXPECT_QUANTITY_EQ(
                overview(map, p.x, p.y),
                overviewSurfaceHeightOnLayer(map, defaultOverviewLayer(map), milliMetersF64(p.x),
                                             milliMetersF64(p.y)))
                << p.x << "," << p.y;
        }
    }
}

TEST(OverviewSurfaceHeightOnLayer, LayerZeroIsTheFloorNotTheRoof) {
    // Floor 0, ceiling 3000, top 4000 apart at the open column; the overview names the upmost
    // layer so that the default and layer 0 differ.
    GameMap map = slabMap();
    map.overview_layer = 2u;
    MilliMeterF64 const x = milliMetersF64(k_open.x);
    MilliMeterF64 const y = milliMetersF64(k_open.y);
    EXPECT_QUANTITY_EQ(ground(map, k_open.x, k_open.y), overviewSurfaceHeightOnLayer(map, 0, x, y));
    EXPECT_QUANTITY_EQ(top(map, k_open.x, k_open.y), overviewSurfaceHeightOnLayer(map, 2, x, y));
    EXPECT_LT(overviewSurfaceHeightOnLayer(map, 0, x, y), overview(map, k_open.x, k_open.y));
}

TEST(OverviewSurfaceHeight, SingleLayerIsSampleGround) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [](double x, double y) { return 0.2 * x - 0.05 * y; }));
    buildRegionIndex(&map);
    for (GameMap const& m : {map, [&] {
                                 GameMap with = map;
                                 with.overview_layer = 0u;
                                 return with;
                             }()}) {
        for (P const p : {P{0.0, 0.0}, P{1234.5, -777.7}, P{-6100.0, 3300.0}}) {
            EXPECT_QUANTITY_EQ(ground(m, p.x, p.y), overview(m, p.x, p.y)) << p.x << "," << p.y;
        }
    }
}

TEST(OverviewSurfaceHeight, WithoutTheFieldItIsTheSpawnLayer) {
    GameMap const map = slabMap();
    ASSERT_FALSE(map.overview_layer.has_value());
    ASSERT_FALSE(map.spawn_layer.has_value());
    GameMap explicit_floor = map;
    explicit_floor.overview_layer = 0u;
    GameMap spawn_top = map;
    spawn_top.spawn_layer = 2u;
    for (P const p : {k_open, k_shaft, k_on_floor, k_above_slab}) {
        EXPECT_QUANTITY_EQ(overview(explicit_floor, p.x, p.y), overview(map, p.x, p.y))
            << p.x << "," << p.y;
        EXPECT_QUANTITY_EQ(top(map, p.x, p.y), overview(spawn_top, p.x, p.y)) << p.x << "," << p.y;
    }
}

TEST(OverviewSurfaceHeight, TheUpmostGroundLayerIsTheTopSurface) {
    GameMap map = slabMap();
    map.overview_layer = 2u;
    for (P const p : {k_open, k_shaft, k_on_floor, k_above_slab}) {
        EXPECT_QUANTITY_EQ(top(map, p.x, p.y), overview(map, p.x, p.y)) << p.x << "," << p.y;
    }
}

TEST(OverviewSurfaceHeight, LayerZeroInAnOpenColumnIsTheFloor) {
    GameMap map = slabMap();
    map.overview_layer = 0u;
    EXPECT_QUANTITY_EQ(ground(map, k_open.x, k_open.y), overview(map, k_open.x, k_open.y));
    EXPECT_QUANTITY_EQ(ground(map, k_shaft.x, k_shaft.y), overview(map, k_shaft.x, k_shaft.y));
    EXPECT_LT(overview(map, k_open.x, k_open.y), top(map, k_open.x, k_open.y));
}

TEST(OverviewSurfaceHeight, LayerZeroWhereTheCeilingMeetsTheFloorIsLayerZerosHeight) {
    // A floor rising with x; the ceiling comes down onto it for x >= 4000, the slab stays on top.
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    auto const floor = [](double x, double) { return 0.1 * x; };
    map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, floor));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm,
        [&](double x, double y) { return floor(x, y) + (x >= 4000.0 ? 0.0 : 3000.0); }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell_mm, [&](double x, double y) { return floor(x, y) + 4000.0; }));
    buildRegionIndex(&map);
    map.overview_layer = 0u;
    for (P const p : {P{6000.0, 1234.0}, P{4000.0, -3000.0}, P{7000.0, 0.0}}) {
        EXPECT_QUANTITY_EQ(ground(map, p.x, p.y), overview(map, p.x, p.y)) << p.x << "," << p.y;
        EXPECT_LT(overview(map, p.x, p.y), top(map, p.x, p.y)) << p.x << "," << p.y;
    }
}

TEST(OverviewSurfaceHeight, LayerZeroWithASolidRegionBelowTheCeilingIsTheRegionTop) {
    GameMap map = slabMap();
    map.overview_layer = 0u;
    EXPECT_QUANTITY_EQ(milliMetersF64(1500.0), overview(map, k_on_floor.x, k_on_floor.y));
}

TEST(OverviewSurfaceHeight, LayerZeroWithASolidRegionReachingAboveTheCeilingIsTheFloor) {
    GameMap map = flatSlabWithShaft();
    map.regions.push_back(solidSpan(5000.0, -5000.0, 1500.0, 1000.0, 3500.0));
    buildRegionIndex(&map);
    map.overview_layer = 0u;
    EXPECT_QUANTITY_EQ(ground(map, 5000.0, -5000.0), overview(map, 5000.0, -5000.0));
}

TEST(OverviewSurfaceHeight, LayerZeroIgnoresARegionAboveTheSlab) {
    GameMap map = slabMap();
    map.overview_layer = 0u;
    EXPECT_QUANTITY_EQ(ground(map, k_above_slab.x, k_above_slab.y),
                       overview(map, k_above_slab.x, k_above_slab.y));
}

TEST(OverviewSurfaceHeight, MiddleGroundLayerOfFiveIsCutAtTheLayerAboveIt) {
    GameMap map = layeredMap({0.0, 3000.0, 4000.0, 7000.0, 8000.0});
    buildRegionIndex(&map);
    map.overview_layer = 2u;
    for (P const p : {P{0.0, 0.0}, P{-4500.0, 3300.0}}) {
        EXPECT_QUANTITY_EQ(milliMetersF64(4000.0), overview(map, p.x, p.y)) << p.x << "," << p.y;
        EXPECT_LT(overview(map, p.x, p.y), top(map, p.x, p.y)) << p.x << "," << p.y;
    }
}

// --- isClosedGroundLayer / foldedGroundLayer / the folding default ---

TEST(IsClosedGroundLayer, ACeilingEqualToItsGroundEverywhereClosesIt) {
    GameMap const map = layeredMap({0.0, 0.0, 1000.0});
    EXPECT_TRUE(isClosedGroundLayer(map, 0));
}

TEST(IsClosedGroundLayer, ACeilingAboveItsGroundLeavesItOpen) {
    GameMap const map = layeredMap({0.0, 1000.0, 2000.0});
    EXPECT_FALSE(isClosedGroundLayer(map, 0));
}

TEST(IsClosedGroundLayer, OneDifferingSampleLeavesItOpen) {
    GameMap map = layeredMap({0.0, 0.0, 1000.0});
    map.layers[1].heights_m.back() += 0.5f;
    EXPECT_FALSE(isClosedGroundLayer(map, 0));
}

// A two-layer map whose ceiling equals its ground is left out: the header's two sentences
// disagree there (reported as a contract gap).
TEST(IsClosedGroundLayer, TheUpmostGroundLayerIsNeverClosed) {
    for (std::vector<double> const& heights :
         {std::vector<double>{0.0}, std::vector<double>{0.0, 0.0, 0.0}}) {
        GameMap const map = layeredMap(heights);
        EXPECT_FALSE(isClosedGroundLayer(map, upmostGroundLayer(map))) << heights.size();
    }
}

TEST(FoldedGroundLayer, AnOpenLayerIsItself) {
    GameMap const map = layeredMap({0.0, 1000.0, 2000.0, 3000.0, 4000.0});
    for (std::uint32_t g : {0u, 2u, 4u}) EXPECT_EQ(foldedGroundLayer(map, g), g);
}

TEST(FoldedGroundLayer, ClosedLayersFoldIntoTheNextOpenLayerAbove) {
    // Layers 0 and 2 closed, 4 upmost.
    GameMap const map = layeredMap({0.0, 0.0, 2000.0, 2000.0, 4000.0});
    EXPECT_EQ(foldedGroundLayer(map, 0), 4u);
    EXPECT_EQ(foldedGroundLayer(map, 2), 4u);
    EXPECT_EQ(foldedGroundLayer(map, 4), 4u);
    // A closed layer under an open middle layer stops there.
    GameMap const mid = layeredMap({0.0, 0.0, 2000.0, 3000.0, 4000.0});
    EXPECT_EQ(foldedGroundLayer(mid, 0), 2u);
}

TEST(DefaultOverviewLayer, FoldsAClosedLayerUpwardWhicheverKeyNamesIt) {
    GameMap map = layeredMap({0.0, 0.0, 1000.0, 2000.0, 3000.0});
    EXPECT_EQ(defaultOverviewLayer(map), 2u) << "neither";
    map.spawn_layer = 0u;
    EXPECT_EQ(defaultOverviewLayer(map), 2u) << "spawn only";
    map.overview_layer = 0u;
    EXPECT_EQ(defaultOverviewLayer(map), 2u) << "overview";
    map.overview_layer = 4u;
    EXPECT_EQ(defaultOverviewLayer(map), 4u) << "open overview";
}

TEST(OverviewSurfaceHeightOnLayer, UsesAClosedLayerAsGivenNotFolded) {
    GameMap map = layeredMap({0.0, 0.0, 1000.0});
    buildRegionIndex(&map);
    MilliMeterF64 const o = milliMetersF64(0.0);
    EXPECT_LT(overviewSurfaceHeightOnLayer(map, 0, o, o),
              overviewSurfaceHeightOnLayer(map, 2, o, o));
}

// --- a bounded pair over the layer ---

TEST(OverviewSurfaceHeightOnLayer, OutsideABoundedPairsFootprintIsTheTopSurface) {
    GameMap const map = boundedPairMap();
    for (P const p : {k_open, P{-7000.0, 1000.0}, P{4000.0, -6000.0}}) {
        ASSERT_TRUE(outsideEveryFootprintOf(map, 1, p.x, p.y));
        EXPECT_QUANTITY_EQ(
            top(map, p.x, p.y),
            overviewSurfaceHeightOnLayer(map, 0, milliMetersF64(p.x), milliMetersF64(p.y)))
            << p.x << "," << p.y;
    }
}

TEST(OverviewSurfaceHeightOnLayer, InsideABoundedPairsFootprintTheCeilingCapsTheLayer) {
    GameMap const map = boundedPairMap();
    for (P const p : {P{0.0, 0.0}, P{1000.0, -1500.0}}) {
        ASSERT_FALSE(outsideEveryFootprintOf(map, 1, p.x, p.y));
        MilliMeterF64 const h =
            overviewSurfaceHeightOnLayer(map, 0, milliMetersF64(p.x), milliMetersF64(p.y));
        EXPECT_QUANTITY_EQ(ground(map, p.x, p.y), h) << p.x << "," << p.y;
        EXPECT_LT(h, top(map, p.x, p.y)) << p.x << "," << p.y;
    }
}

TEST(OverviewSurfaceHeightOnLayer, TutorialFloorOutsideItsBoundedPairIsTheTopSurface) {
    GameMap const map = loadMap("maps/ubd_tutorial.map.ubd");
    ASSERT_GE(map.layers.size(), 3u);
    ASSERT_EQ(boundedPairCeiling(map, 1), std::optional<std::size_t>{1u});
    constexpr int k_cells = 48;
    double const w_mm = map.width_m * 1000.0;
    double const d_mm = map.depth_m * 1000.0;
    int outside = 0;
    for (int r = 0; r < k_cells; ++r) {
        for (int c = 0; c < k_cells; ++c) {
            double const x = -w_mm / 2.0 + (c + 0.5) * (w_mm / k_cells);
            double const y = -d_mm / 2.0 + (r + 0.5) * (d_mm / k_cells);
            if (!outsideEveryFootprintOf(map, 1, x, y)) continue;
            ++outside;
            EXPECT_QUANTITY_EQ(top(map, x, y), overviewSurfaceHeightOnLayer(
                                                   map, 0, milliMetersF64(x), milliMetersF64(y)))
                << x << "," << y;
        }
    }
    EXPECT_GT(outside, 0);
}

// --- shipped maps, on the 48 x 48 overview grid ---

TEST(OverviewSurfaceHeight, OnShippedMapsMatchesTheTopSurfaceOrTheCutFloorAtEveryOverviewCell) {
    std::vector<std::string> const names = {
        "ubd_cave",       "ubdev_cave_stress", "ubdev_rolling_hills",   "ubdev_testbed",
        "ubd_tutorial",   "ubd_drop",          "ubdev_pipe_park",       "ubd_skatepark",
        "ubd_stalactite", "ubd_slice_valley",  "katabatic_t2",          "dangerous_crossing_t2",
        "raindance_t2",   "t2_riverdance",     "raindance_t1",          "dangerous_crossing_t1",
        "katabatic_ta",   "raindance_ta",      "dangerous_crossing_ta", "arx_novena_ta",
        "ta_drydock",     "ubd_rabbit_hole",   "ubd_stalactite_s"};
    constexpr int k_cells = 48;
    for (std::string const& name : names) {
        GameMap const map = loadMap("maps/" + name + ".map.ubd");
        ASSERT_TRUE(map.overview_layer.has_value()) << name;
        bool const upmost = *map.overview_layer == upmostGroundLayer(map);
        std::uint32_t const g = *map.overview_layer;
        double const w_mm = map.width_m * 1000.0;
        double const d_mm = map.depth_m * 1000.0;
        for (int r = 0; r < k_cells; ++r) {
            for (int c = 0; c < k_cells; ++c) {
                double const x = -w_mm / 2.0 + (c + 0.5) * (w_mm / k_cells);
                double const y = -d_mm / 2.0 + (r + 0.5) * (d_mm / k_cells);
                if (upmost) {
                    EXPECT_QUANTITY_EQ(top(map, x, y), overview(map, x, y))
                        << name << " at " << x << "," << y;
                } else if (name == "ubd_stalactite" || name == "ubd_stalactite_s") {
                    EXPECT_QUANTITY_NEAR(ground(map, x, y), overview(map, x, y),
                                         milliMetersF64(0.001))
                        << name << " at " << x << "," << y;
                } else if (boundedPairCeiling(map, g + 1) == std::optional<std::size_t>{g + 1} &&
                           outsideEveryFootprintOf(map, g + 1, x, y)) {
                    EXPECT_QUANTITY_EQ(top(map, x, y), overview(map, x, y))
                        << name << " outside the pair at " << x << "," << y;
                } else {
                    MilliMeterF64 const ceiling =
                        layerSurfaceAt(map, g + 1, milliMetersF64(x), milliMetersF64(y)).height_mm;
                    EXPECT_GE(overview(map, x, y), ground(map, x, y) - milliMetersF64(0.001))
                        << name << " at " << x << "," << y;
                    EXPECT_LE(overview(map, x, y), ceiling + milliMetersF64(0.001))
                        << name << " at " << x << "," << y;
                }
            }
        }
    }
}

}  // namespace
}  // namespace unbound
