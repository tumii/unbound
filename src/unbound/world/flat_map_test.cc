/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/flat_map.hpp"

#include <gtest/gtest.h>

#include <cstddef>

// world/flat_map.hpp: the neutral stage -- 16 m x 16 m centred on the origin, one flat layer at
// z = 0 mm with straight-up normals, nothing else.
namespace unbound {
namespace {

TEST(FlatGroundMapTest, ExtentIsSixteenMetresCentredOnTheOrigin) {
    GameMap const map = flatGroundMap();
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    EXPECT_DOUBLE_EQ(bounds.min_x_mm, -8000.0);
    EXPECT_DOUBLE_EQ(bounds.max_x_mm, 8000.0);
    EXPECT_DOUBLE_EQ(bounds.min_y_mm, -8000.0);
    EXPECT_DOUBLE_EQ(bounds.max_y_mm, 8000.0);
}

TEST(FlatGroundMapTest, OneLayerOfNineByNinePointsNoStructuresNoRegions) {
    GameMap const map = flatGroundMap();
    ASSERT_EQ(map.layers.size(), 1U);
    EXPECT_EQ(map.layers[0].grid_width, 9U);
    EXPECT_EQ(map.layers[0].grid_height, 9U);
    EXPECT_TRUE(map.structures.empty());
    EXPECT_TRUE(map.regions.empty());
    EXPECT_FALSE(map.region_index_offsets.empty());
}

TEST(FlatGroundMapTest, HeightIsZeroAtTheOriginAndTheCornersWithUpNormals) {
    MapLayer const layer = flatGroundMap().layers.at(0);
    ASSERT_EQ(layer.heights_m.size(), 81U);
    ASSERT_EQ(layer.normals_xyz_m.size(), 3U * 81U);
    for (std::size_t const i :
         {std::size_t{40}, std::size_t{0}, std::size_t{8}, std::size_t{72}, std::size_t{80}}) {
        EXPECT_EQ(layer.heights_m[i], 0.0F) << "grid point " << i;
    }
    for (std::size_t i = 0; i < 81; ++i) {
        EXPECT_EQ(layer.heights_m[i], 0.0F) << "grid point " << i;
        EXPECT_EQ(layer.normals_xyz_m[3 * i + 0], 0.0F) << "grid point " << i;
        EXPECT_EQ(layer.normals_xyz_m[3 * i + 1], 0.0F) << "grid point " << i;
        EXPECT_EQ(layer.normals_xyz_m[3 * i + 2], 1.0F) << "grid point " << i;
    }
}

TEST(FlatGroundMapTest, ALargerHalfCellCountExtendsTheFloorAtTheSameCellSizeAndHeight) {
    int const half_cells = 10;
    GameMap const map = flatGroundMap(half_cells);
    double const half_extent_mm = half_cells * 2000.0;
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    EXPECT_DOUBLE_EQ(bounds.min_x_mm, -half_extent_mm);
    EXPECT_DOUBLE_EQ(bounds.max_x_mm, half_extent_mm);
    EXPECT_DOUBLE_EQ(bounds.min_y_mm, -half_extent_mm);
    EXPECT_DOUBLE_EQ(bounds.max_y_mm, half_extent_mm);

    ASSERT_EQ(map.layers.size(), 1U);
    MapLayer const& layer = map.layers[0];
    EXPECT_EQ(layer.grid_width, 2U * half_cells + 1U);
    EXPECT_EQ(layer.grid_height, 2U * half_cells + 1U);
    ASSERT_EQ(layer.heights_m.size(), std::size_t{layer.grid_width} * layer.grid_height);
    for (float const height : layer.heights_m) {
        EXPECT_EQ(height, 0.0F);
    }
    EXPECT_TRUE(map.structures.empty());
    EXPECT_TRUE(map.regions.empty());
    EXPECT_FALSE(map.region_index_offsets.empty());
}

TEST(FlatGroundMapTest, TheDefaultIsFourHalfCells) {
    GameMap const fallback = flatGroundMap();
    GameMap const explicit_four = flatGroundMap(4);
    EXPECT_DOUBLE_EQ(fallback.width_m, explicit_four.width_m);
    EXPECT_EQ(fallback.layers.at(0).grid_width, explicit_four.layers.at(0).grid_width);
}

}  // namespace
}  // namespace unbound
