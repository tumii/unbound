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
    EXPECT_FALSE(map.region_index_offsets.empty());  // the region index is built
}

TEST(FlatGroundMapTest, HeightIsZeroAtTheOriginAndTheCornersWithUpNormals) {
    MapLayer const layer = flatGroundMap().layers.at(0);
    ASSERT_EQ(layer.heights_m.size(), 81U);
    ASSERT_EQ(layer.normals_xyz_m.size(), 3U * 81U);
    // Centre (the origin) and the four corners of the 9x9 grid.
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

}  // namespace
}  // namespace unbound
