/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ISSUE 26-11-14-18 Terrain refinement leftovers: authored samples of the shipped maps are not
// checked against their 16-bit source.
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <string>

#include "src/unbound/world/map_data.hpp"

// The shipped maps whose manifests refine their grid: each bakes at 1 m cells into a finite,
// single-layer surface.
namespace unbound {
namespace {

class RefinedMapsTest : public ::testing::TestWithParam<std::string> {};

TEST_P(RefinedMapsTest, BakesAtOneMetreCellsWithAFiniteSurface) {
    GameMap const map = loadMap("maps/" + GetParam() + ".ubdmap");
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

}  // namespace
}  // namespace unbound
