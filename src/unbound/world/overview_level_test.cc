/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// overview_level.hpp's contract: one grid per level (count, default level, the default grid equal
// to buildOverviewTerrain), the boundary between two levels, and the level a viewer is on with and
// without a held level, on hand-built flat maps and on the baked cave fixture.
#include "src/unbound/world/overview_level.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using Held = std::optional<std::uint32_t>;

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;

// `count` flat layers at the given heights (mm), region index built.
GameMap flatLayers(std::vector<double> const& heights_mm) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (double h : heights_mm) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

// The plan's flat 3-layer map: floor 0 m, ceiling 20 m, roof 60 m (boundary 40 m).
GameMap floorCeilingRoof() { return flatLayers({0.0, 20'000.0, 60'000.0}); }

std::uint32_t levelAt(GameMap const& map, double feet_mm, Held held, double x_mm = 0.0,
                      double y_mm = 0.0) {
    return overviewLevelAt(map, milliMetersF64(x_mm), milliMetersF64(y_mm), milliMetersF64(feet_mm),
                           held);
}

void expectSameGrid(OverviewTerrain const& a, OverviewTerrain const& b, char const* what) {
    EXPECT_EQ(a.cols, b.cols) << what;
    EXPECT_EQ(a.rows, b.rows) << what;
    EXPECT_EQ(a.map_width_mm, b.map_width_mm) << what;
    EXPECT_EQ(a.map_depth_mm, b.map_depth_mm) << what;
    EXPECT_EQ(a.shade, b.shade) << what;
}

// Ground 0 open (ceiling 1000), ground 2 closed (its ceiling equals it), ground 4 open (ceiling
// 5000), ground 6 upmost: levels on layers 0, 4 and 6.
GameMap foldedMiddle() { return flatLayers({0.0, 1000.0, 2000.0, 2000.0, 4000.0, 5000.0, 6000.0}); }

using Layers = std::vector<std::uint32_t>;

constexpr double k_points[][2] = {{0.0, 0.0}, {3100.0, -2700.0}, {-7000.0, 6500.0}};

// --- buildOverviewLevels ---

TEST(BuildOverviewLevels, OneGridPerGroundLayerPair) {
    struct Case {
        std::size_t layers;
        std::size_t grids;
    };
    for (Case const c : {Case{1, 1}, Case{2, 1}, Case{3, 2}, Case{5, 3}}) {
        std::vector<double> heights;
        for (std::size_t i = 0; i < c.layers; ++i) heights.push_back(1000.0 * i);
        OverviewLevels const levels = buildOverviewLevels(flatLayers(heights), 4, 3);
        EXPECT_EQ(levels.terrains.size(), c.grids) << c.layers << " layers";
    }
}

TEST(BuildOverviewLevels, DefaultLevelFollowsTheSpawnLayerWithoutAnOverviewLayer) {
    GameMap map = flatLayers({0.0, 1000.0, 2000.0, 3000.0, 4000.0});
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, 0u) << "neither key";
    map.spawn_layer = 2u;
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, 1u) << "spawn 2";
    map.spawn_layer = 4u;
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, 2u) << "spawn 4";
}

TEST(BuildOverviewLevels, DefaultLevelIsTheOverviewLayersLevelWhenSet) {
    GameMap map = flatLayers({0.0, 1000.0, 2000.0, 3000.0, 4000.0});
    map.spawn_layer = 2u;
    map.overview_layer = 0u;
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, 0u);
    map.overview_layer = upmostGroundLayer(map);
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, upmostGroundLayer(map) / 2);
}

TEST(BuildOverviewLevels, EachGridIsItsLayersOverviewAndTheDefaultOneIsBuildOverviewTerrain) {
    for (Held const overview : {Held{}, Held{0u}, Held{2u}}) {
        GameMap map = hillyGroundWithRoundShaft();
        map.overview_layer = overview;
        OverviewLevels const levels = buildOverviewLevels(map, 12, 7);
        ASSERT_EQ(levels.terrains.size(), 2u);
        for (std::uint32_t k = 0; k < levels.terrains.size(); ++k) {
            expectSameGrid(levels.terrains[k], buildOverviewTerrainOnLayer(map, 2 * k, 12, 7),
                           "per layer");
            EXPECT_EQ(&levels.at(k), &levels.terrains[k]);
        }
        expectSameGrid(levels.at(levels.default_level), buildOverviewTerrain(map, 12, 7),
                       "default");
    }
}

// --- overviewLevelLayers / OverviewLevels::layers ---

TEST(OverviewLevelLayers, WithoutClosedLayersEveryGroundLayerIsALevel) {
    EXPECT_EQ(overviewLevelLayers(flatLayers({0.0})), Layers{0u});
    EXPECT_EQ(overviewLevelLayers(flatLayers({0.0, 1000.0})), Layers{0u});
    EXPECT_EQ(overviewLevelLayers(flatLayers({0.0, 1000.0, 2000.0, 3000.0, 4000.0})),
              (Layers{0u, 2u, 4u}));
}

TEST(OverviewLevelLayers, AClosedGroundLayerIsNoLevel) {
    EXPECT_EQ(overviewLevelLayers(flatLayers({0.0, 0.0, 1000.0})), Layers{2u});
    EXPECT_EQ(overviewLevelLayers(flatLayers({0.0, 0.0, 1000.0, 2000.0, 3000.0})),
              (Layers{2u, 4u}));
    EXPECT_EQ(overviewLevelLayers(foldedMiddle()), (Layers{0u, 4u, 6u}));
}

TEST(OverviewLevelLayers, EveryEntryIsAnOpenGroundLayerAndTheLastIsTheUpmost) {
    for (GameMap const& map : {foldedMiddle(), flatLayers({0.0, 0.0, 1000.0, 1000.0, 3000.0}),
                               hillyGroundWithRoundShaft()}) {
        Layers const layers = overviewLevelLayers(map);
        ASSERT_FALSE(layers.empty());
        EXPECT_EQ(layers.back(), upmostGroundLayer(map));
        for (std::size_t k = 0; k < layers.size(); ++k) {
            EXPECT_EQ(layers[k] % 2, 0u);
            EXPECT_FALSE(isClosedGroundLayer(map, layers[k])) << layers[k];
            if (k > 0) EXPECT_LT(layers[k - 1], layers[k]);
        }
    }
}

TEST(BuildOverviewLevels, LayersAreTheLevelLayersWithOneGridEachOnItsLayer) {
    GameMap const map = foldedMiddle();
    OverviewLevels const levels = buildOverviewLevels(map, 4, 3);
    EXPECT_EQ(levels.layers, overviewLevelLayers(map));
    ASSERT_EQ(levels.terrains.size(), levels.layers.size());
    for (std::uint32_t k = 0; k < levels.terrains.size(); ++k) {
        expectSameGrid(levels.terrains[k], buildOverviewTerrainOnLayer(map, levels.layers[k], 4, 3),
                       "per level");
    }
}

TEST(BuildOverviewLevels, TheDefaultLevelIsTheOneOnTheFoldedDefaultLayer) {
    GameMap map = foldedMiddle();
    for (Held const spawn : {Held{}, Held{0u}, Held{2u}, Held{4u}, Held{6u}}) {
        map.spawn_layer = spawn;
        OverviewLevels const levels = buildOverviewLevels(map, 4, 3);
        ASSERT_LT(levels.default_level, levels.layers.size());
        EXPECT_EQ(levels.layers[levels.default_level], defaultOverviewLayer(map));
        expectSameGrid(levels.at(levels.default_level), buildOverviewTerrain(map, 4, 3), "default");
    }
    map.spawn_layer = 2u;  // closed: folds into the level on layer 4
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).default_level, 1u);
}

// --- overviewLevelBoundary ---

TEST(OverviewLevelBoundary, BetweenFoldedLevelsIsTheMiddleOfTheLowerCeilingAndTheUpperGround) {
    // Levels on layers 0, 4, 6: boundary 0 between layer 1 (1000) and layer 4 (4000), boundary 1
    // between layer 5 (5000) and layer 6 (6000).
    GameMap const map = foldedMiddle();
    for (auto const& p : k_points) {
        MilliMeterF64 const x = milliMetersF64(p[0]);
        MilliMeterF64 const y = milliMetersF64(p[1]);
        EXPECT_QUANTITY_EQ(milliMetersF64(2500.0), overviewLevelBoundary(map, 0, x, y));
        EXPECT_QUANTITY_EQ(milliMetersF64(5500.0), overviewLevelBoundary(map, 1, x, y));
    }
}

TEST(OverviewLevelAt, OnFoldedLevelsPicksEachLevelInItsOwnBand) {
    GameMap const map = foldedMiddle();
    // Boundaries 2500 and 5500, compared against the probe above the feet.
    double const probe = k_overview_level_probe_mm;
    EXPECT_EQ(levelAt(map, 0.0, Held{}), 0u);
    EXPECT_EQ(levelAt(map, 2400.0 - probe, Held{}), 0u);
    EXPECT_EQ(levelAt(map, 2500.0 - probe, Held{}), 1u);
    EXPECT_EQ(levelAt(map, 5400.0 - probe, Held{}), 1u);
    EXPECT_EQ(levelAt(map, 5500.0 - probe, Held{}), 2u);
    EXPECT_EQ(levelAt(map, 6000.0, Held{}), 2u);
    EXPECT_EQ(levelAt(map, 4000.0 - probe, Held{3u}), 1u) << "a held level at the count is ignored";
}

TEST(OverviewLevels, ATwoLayerMapWithACoincidentCeilingHasOneLevelOnLayerZero) {
    GameMap const map = flatLayers({0.0, 0.0});
    EXPECT_FALSE(isClosedGroundLayer(map, 0));
    EXPECT_EQ(foldedGroundLayer(map, 0), 0u);
    EXPECT_EQ(overviewLevelLayers(map), Layers{0u});
    for (double z : {-1000.0, 0.0, 50'000.0}) EXPECT_EQ(levelAt(map, z, Held{}), 0u) << z;
    EXPECT_EQ(buildOverviewLevels(map, 4, 3).terrains.size(), 1u);
}

TEST(OverviewLevelOverloads, WithTheMapsLevelListTheyEqualTheComputingOnes) {
    for (GameMap const& map :
         {foldedMiddle(), flatLayers({0.0, 0.0, 1000.0, 2000.0, 3000.0}), floorCeilingRoof(),
          flatLayers({0.0, 1000.0, 2000.0, 3000.0, 4000.0}), hillyGroundWithRoundShaft()}) {
        Layers const layers = overviewLevelLayers(map);
        for (auto const& p : k_points) {
            MilliMeterF64 const x = milliMetersF64(p[0]);
            MilliMeterF64 const y = milliMetersF64(p[1]);
            for (std::uint32_t k = 0; k + 1 < layers.size(); ++k) {
                EXPECT_QUANTITY_EQ(overviewLevelBoundary(map, k, x, y),
                                   overviewLevelBoundary(map, layers, k, x, y));
            }
            for (double z = -2000.0; z <= 70'000.0; z += 250.0) {
                for (Held const held : {Held{}, Held{0u}, Held{1u}, Held{2u}, Held{7u}}) {
                    EXPECT_EQ(overviewLevelAt(map, x, y, milliMetersF64(z), held),
                              overviewLevelAt(map, layers, x, y, milliMetersF64(z), held))
                        << z;
                }
            }
        }
    }
}

TEST(OverviewLevelAt, AMapWhoseOnlyOpenLayerIsTheTopHasOneLevel) {
    GameMap const map = flatLayers({0.0, 0.0, 1000.0});
    for (double z : {-5000.0, 0.0, 500.0, 50'000.0}) EXPECT_EQ(levelAt(map, z, Held{}), 0u) << z;
}

TEST(OverviewLevelBoundary, IsTheMiddleOfTheSlabBetweenCeilingAndNextGround) {
    GameMap const map = floorCeilingRoof();
    for (auto const& p : k_points) {
        EXPECT_QUANTITY_EQ(
            milliMetersF64(40'000.0),
            overviewLevelBoundary(map, 0, milliMetersF64(p[0]), milliMetersF64(p[1])));
    }
}

TEST(OverviewLevelBoundary, TouchingCeilingAndNextGroundGiveTheirCommonHeight) {
    GameMap const map = flatLayers({0.0, 20'000.0, 20'000.0});
    for (auto const& p : k_points) {
        EXPECT_QUANTITY_EQ(
            milliMetersF64(20'000.0),
            overviewLevelBoundary(map, 0, milliMetersF64(p[0]), milliMetersF64(p[1])));
    }
}

TEST(OverviewLevelBoundary, AShaftThroughTheSlabDoesNotMoveIt) {
    // flatSlabWithShaft: floor 0, ceiling 3000, top 4000, a void shaft at the origin.
    GameMap const map = flatSlabWithShaft();
    EXPECT_QUANTITY_EQ(
        overviewLevelBoundary(map, 0, milliMetersF64(7000.0), milliMetersF64(7000.0)),
        overviewLevelBoundary(map, 0, milliMetersF64(0.0), milliMetersF64(0.0)));
}

TEST(OverviewLevelBoundary, NeverDecreasesWithTheLevel) {
    GameMap const map = twoStackedGaps();
    for (auto const& p : k_points) {
        EXPECT_LE(overviewLevelBoundary(map, 0, milliMetersF64(p[0]), milliMetersF64(p[1])),
                  overviewLevelBoundary(map, 1, milliMetersF64(p[0]), milliMetersF64(p[1])));
    }
}

// --- overviewLevelAt on floor 0 m / ceiling 20 m / roof 60 m (boundary 40 m) ---

TEST(OverviewLevelAt, WithoutAHeldLevelTheProbeAboveTheFeetPicksTheLevel) {
    GameMap const map = floorCeilingRoof();
    EXPECT_EQ(levelAt(map, 10'000.0, Held{}), 0u);
    EXPECT_EQ(levelAt(map, 70'000.0, Held{}), 1u);
    EXPECT_EQ(levelAt(map, 38'900.0, Held{}), 0u);
}

TEST(OverviewLevelAt, AProbeExactlyOnTheBoundaryIsOnTheLevelAbove) {
    EXPECT_EQ(levelAt(floorCeilingRoof(), 40'000.0 - k_overview_level_probe_mm, Held{}), 1u);
}

TEST(OverviewLevelAt, HeldLowerLevelIsKeptUpToHalfTheHysteresisBandAbove) {
    GameMap const map = floorCeilingRoof();
    EXPECT_EQ(levelAt(map, 39'400.0, Held{0u}), 0u);  // probe 40.4 m < 40.5 m
    EXPECT_EQ(levelAt(map, 39'500.0, Held{0u}), 1u);  // probe 40.5 m
}

TEST(OverviewLevelAt, HeldUpperLevelIsKeptDownToHalfTheHysteresisBandBelow) {
    GameMap const map = floorCeilingRoof();
    EXPECT_EQ(levelAt(map, 38'500.0, Held{1u}), 1u);  // probe 39.5 m >= 39.5 m
    EXPECT_EQ(levelAt(map, 38'400.0, Held{1u}), 0u);  // probe 39.4 m
}

TEST(OverviewLevelAt, AHeldLevelOutOfRangeIsIgnored) {
    GameMap const map = floorCeilingRoof();
    for (double feet = 0.0; feet <= 80'000.0; feet += 100.0) {
        EXPECT_EQ(levelAt(map, feet, Held{5u}), levelAt(map, feet, Held{})) << feet;
    }
}

TEST(OverviewLevelAt, AOneLevelMapIsAlwaysLevelZero) {
    for (GameMap const& map : {flatLayers({0.0}), flatLayers({0.0, 5000.0})}) {
        for (double const feet : {-50'000.0, 0.0, 4000.0, 1'000'000.0}) {
            for (Held const held : {Held{}, Held{0u}, Held{3u}}) {
                EXPECT_EQ(levelAt(map, feet, held), 0u) << feet;
            }
        }
    }
}

TEST(OverviewLevelAt, AFiveLayerMapPicksEachOfItsThreeLevelsInItsOwnBand) {
    // Levels at ground 0, 20 m and 40 m; boundaries 15 m and 35 m.
    GameMap const map = flatLayers({0.0, 10'000.0, 20'000.0, 30'000.0, 40'000.0});
    EXPECT_EQ(levelAt(map, 0.0, Held{}), 0u);
    EXPECT_EQ(levelAt(map, 20'000.0, Held{}), 1u);
    EXPECT_EQ(levelAt(map, 40'000.0, Held{}), 2u);
    std::uint32_t last = 0;
    for (double feet = -5000.0; feet <= 60'000.0; feet += 250.0) {
        std::uint32_t const level = levelAt(map, feet, Held{});
        EXPECT_GE(level, last) << feet;
        last = level;
    }
    EXPECT_EQ(last, 2u);
}

TEST(OverviewLevelAt, AMonotoneClimbWithTheHeldLevelSwitchesOnceEachWay) {
    GameMap const map = floorCeilingRoof();
    Held held;
    int switches = 0;
    for (double feet = 0.0; feet <= 80'000.0; feet += 100.0) {
        std::uint32_t const level = levelAt(map, feet, held);
        if (held.has_value() && *held != level) ++switches;
        held = level;
    }
    EXPECT_EQ(switches, 1) << "up";
    switches = 0;
    for (double feet = 80'000.0; feet >= 0.0; feet -= 100.0) {
        std::uint32_t const level = levelAt(map, feet, held);
        if (*held != level) ++switches;
        held = level;
    }
    EXPECT_EQ(switches, 1) << "down";
    EXPECT_EQ(*held, 0u);
}

// --- the baked cave fixture ---

class OverviewLevelCave : public ::testing::Test {
   protected:
    static void SetUpTestSuite() {
        s_map = new GameMap(loadMap("maps/ubdev_cave_fixture.map.ubd"));
    }
    static void TearDownTestSuite() {
        delete s_map;
        s_map = nullptr;
    }
    static GameMap const& map() { return *s_map; }

    static GameMap* s_map;
};

GameMap* OverviewLevelCave::s_map = nullptr;

TEST_F(OverviewLevelCave, HasTwoLevelsAndShowsTheFloorWithoutAViewer) {
    OverviewLevels const levels = buildOverviewLevels(map(), 8, 8);
    EXPECT_EQ(levels.terrains.size(), 2u);
    EXPECT_EQ(levels.default_level, 0u);
}

TEST_F(OverviewLevelCave, FeetOnTheCaveFloorAreLevelZero) {
    for (double r = 0.0; r <= 100'000.0; r += 20'000.0) {
        for (int a = 0; a < 8; ++a) {
            double const x = r * std::cos(a * 0.785398);
            double const y = r * std::sin(a * 0.785398);
            double const feet = layerSurfaceAt(map(), 0, milliMetersF64(x), milliMetersF64(y))
                                    .height_mm.numerical_value_in(mm);
            EXPECT_EQ(levelAt(map(), feet, Held{}, x, y), 0u) << x << "," << y;
        }
    }
}

TEST_F(OverviewLevelCave, FeetOnTheMountainTopAreLevelOne) {
    double const half = map().width_m * 500.0 * 0.95;
    for (double x = -half; x <= half; x += half / 5.0) {
        for (double y = -half; y <= half; y += half / 5.0) {
            double const feet = layerSurfaceAt(map(), 2, milliMetersF64(x), milliMetersF64(y))
                                    .height_mm.numerical_value_in(mm);
            EXPECT_EQ(levelAt(map(), feet, Held{}, x, y), 1u) << x << "," << y;
        }
    }
}

TEST_F(OverviewLevelCave, AtTheShaftCentreTheLevelChangesWhereTheProbeCrossesTheBoundary) {
    double const boundary =
        overviewLevelBoundary(map(), 0, milliMetersF64(0.0), milliMetersF64(0.0))
            .numerical_value_in(mm);
    double const floor = layerSurfaceAt(map(), 0, milliMetersF64(0.0), milliMetersF64(0.0))
                             .height_mm.numerical_value_in(mm);
    double const top = layerSurfaceAt(map(), 2, milliMetersF64(0.0), milliMetersF64(0.0))
                           .height_mm.numerical_value_in(mm);
    ASSERT_LT(floor + k_overview_level_probe_mm, boundary);
    ASSERT_LT(boundary, top);
    EXPECT_EQ(levelAt(map(), boundary - k_overview_level_probe_mm - 1000.0, Held{}), 0u);
    EXPECT_EQ(levelAt(map(), boundary - k_overview_level_probe_mm + 1000.0, Held{}), 1u);
}

// The baked skatepark: its floor is closed, so it has two levels, the upper on the upmost layer,
// and its default grid is not constant.
TEST(OverviewLevelsSkatepark, TwoLevelsAboveAClosedFloorWithAShadedDefault) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    EXPECT_TRUE(isClosedGroundLayer(map, 0));
    OverviewLevels const levels =
        buildOverviewLevels(map, k_overview_terrain_cells, k_overview_terrain_cells);
    ASSERT_EQ(levels.layers.size(), 2u);
    EXPECT_GT(levels.layers.front(), 0u);
    EXPECT_EQ(levels.layers.back(), upmostGroundLayer(map));
    OverviewTerrain const& grid = levels.at(levels.default_level);
    EXPECT_FALSE(std::all_of(grid.shade.begin(), grid.shade.end(),
                             [&](std::uint8_t s) { return s == grid.shade.front(); }));
}

// A viewer standing on the lower level's ground where it lies below the boundary (a pit under the
// upper level) is on level 0.
TEST(OverviewLevelsSkatepark, AViewerInAPitIsOnLevelZero) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    Layers const layers = overviewLevelLayers(map);
    ASSERT_EQ(layers.size(), 2u);
    constexpr int k_cells = 48;
    double const w_mm = map.width_m * 1000.0;
    double const d_mm = map.depth_m * 1000.0;
    int pits = 0;
    for (int r = 0; r < k_cells; ++r) {
        for (int c = 0; c < k_cells; ++c) {
            MilliMeterF64 const x = milliMetersF64(-w_mm / 2.0 + (c + 0.5) * (w_mm / k_cells));
            MilliMeterF64 const y = milliMetersF64(-d_mm / 2.0 + (r + 0.5) * (d_mm / k_cells));
            MilliMeterF64 const feet = layerSurfaceAt(map, layers[0], x, y).height_mm;
            if (feet + milliMetersF64(k_overview_level_probe_mm) >=
                overviewLevelBoundary(map, 0, x, y)) {
                continue;
            }
            ++pits;
            EXPECT_EQ(overviewLevelAt(map, x, y, feet, Held{}), 0u) << c << "," << r;
            EXPECT_EQ(overviewLevelAt(map, layers, x, y, feet, Held{}), 0u) << c << "," << r;
        }
    }
    EXPECT_GT(pits, 0);
}

}  // namespace
}  // namespace unbound
