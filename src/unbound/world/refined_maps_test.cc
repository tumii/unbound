/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

// The shipped single-layer maps whose manifests refine their grid: each bakes at 1 m cells into a
// finite, single-layer surface, and every authored grid point keeps the height its 16-bit source
// decodes to.
namespace unbound {
namespace {

class RefinedMapsTest : public ::testing::TestWithParam<std::string> {};

TEST_P(RefinedMapsTest, BakesAtOneMetreCellsWithAFiniteSurface) {
    GameMap const map = loadMap("maps/" + GetParam() + ".map.ubd");
    EXPECT_DOUBLE_EQ(map.cell_size_m, 1.0);
    ASSERT_EQ(map.layers.size(), 1u);
    MapLayer const& layer = map.layers[0];
    ASSERT_EQ(layer.heights_m.size(),
              static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    // The grid spans the extent at the baked cell.
    EXPECT_DOUBLE_EQ((layer.grid_width - 1) * map.cell_size_m, map.width_m);
    EXPECT_DOUBLE_EQ((layer.grid_height - 1) * map.cell_size_m, map.depth_m);
    for (float h : layer.heights_m) ASSERT_TRUE(std::isfinite(h));
}

INSTANTIATE_TEST_SUITE_P(Shipped, RefinedMapsTest,
                         ::testing::Values("ubdev_carve_slope", "dangerous_crossing_t1",
                                           "dangerous_crossing_t2", "katabatic_t2", "raindance_t1",
                                           "raindance_t2", "ubdev_rolling_hills",
                                           "ubd_slice_valley"));

class RefinedSourceTest : public ::testing::TestWithParam<std::string> {};

TEST_P(RefinedSourceTest, AuthoredGridPointsKeepTheirDecodedHeights) {
    std::string const& name = GetParam();
    GameMap const shipped = loadMap("maps/" + name + ".map.ubd");
    GameMap const coarse = compileMap("maps/" + name + "_source/" + name + ".json", 1);
    ASSERT_EQ(shipped.layers.size(), 1u);
    ASSERT_EQ(coarse.layers.size(), 1u);
    double const refine = coarse.cell_size_m / shipped.cell_size_m;
    ASSERT_GT(refine, 1.0) << name << " does not refine";
    auto const n = static_cast<std::uint32_t>(std::lround(refine));
    ASSERT_DOUBLE_EQ(refine, static_cast<double>(n));
    MapLayer const& c = coarse.layers[0];
    MapLayer const& r = shipped.layers[0];
    ASSERT_EQ(r.grid_width, (c.grid_width - 1) * n + 1);
    ASSERT_EQ(r.grid_height, (c.grid_height - 1) * n + 1);
    for (std::uint32_t y = 0; y < c.grid_height; ++y) {
        for (std::uint32_t x = 0; x < c.grid_width; ++x) {
            ASSERT_EQ(r.heights_m[static_cast<std::size_t>(y * n) * r.grid_width + x * n],
                      c.heights_m[static_cast<std::size_t>(y) * c.grid_width + x])
                << name << " at " << x << "," << y;
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Shipped, RefinedSourceTest,
                         ::testing::Values("arx_novena_ta", "dangerous_crossing_t1",
                                           "dangerous_crossing_t2", "dangerous_crossing_ta",
                                           "katabatic_t2", "katabatic_ta", "raindance_t1",
                                           "raindance_t2", "raindance_ta", "ubd_slice_valley",
                                           "ubdev_carve_slope", "ubdev_rolling_hills"));

}  // namespace
}  // namespace unbound
