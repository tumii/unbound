/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/overview/overview_structures.hpp"

#include <gtest/gtest.h>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_style.hpp"

// buildOverviewStructures's own contract: visibility from above by
// comparing the footprint's top to the ground sample at the structure's centre, the documented
// fill/rim rule, and map order.
namespace unbound {
namespace {

StructurePrimitive boxAt(double cx, double cy, double cz, double half_z) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = 500.0;
    s.half_y_mm = 500.0;
    s.half_z_mm = half_z;
    return s;
}

TEST(BuildOverviewStructuresTest, EmptyMapYieldsEmptyVector) {
    GameMap const map = flatFloor();
    EXPECT_TRUE(buildOverviewStructures(map).empty());
}

TEST(BuildOverviewStructuresTest, BoxAboveGroundIsListed) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, 500.0));  // top = 1500, ground = 0
    OverviewStructures const structures = buildOverviewStructures(map);
    ASSERT_EQ(structures.size(), 1u);
}

TEST(BuildOverviewStructuresTest, BuriedBoxIsAbsent) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, -1000.0, 0.0));  // top = -1000, below ground (0)
    EXPECT_TRUE(buildOverviewStructures(map).empty());
}

TEST(BuildOverviewStructuresTest, TopExactlyAtGroundIsListedBoundary) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, -500.0, 500.0));  // top = 0 == ground
    EXPECT_EQ(buildOverviewStructures(map).size(), 1u);
}

TEST(BuildOverviewStructuresTest, RimIgnoresOutlineAndDarkensFill) {
    GameMap map = flatFloor();
    StructurePrimitive s = boxAt(0.0, 0.0, 1000.0, 500.0);
    s.style.fill_color = {0.2f, 0.3f, 0.4f, 1.0f};
    s.style.outline_color = {1.0f, 1.0f, 1.0f, 1.0f};
    map.structures.push_back(s);

    OverviewStructures const structures = buildOverviewStructures(map);
    ASSERT_EQ(structures.size(), 1u);
    EXPECT_EQ(structures[0].fill, s.style.fill_color);
    EXPECT_EQ(structures[0].rim,
              (LayerRgba{s.style.fill_color.r * k_overview_structure_rim_darken,
                         s.style.fill_color.g * k_overview_structure_rim_darken,
                         s.style.fill_color.b * k_overview_structure_rim_darken, 1.0f}));
}

TEST(BuildOverviewStructuresTest, RimDarkensFillWhenNoOutline) {
    GameMap map = flatFloor();
    StructurePrimitive s = boxAt(0.0, 0.0, 1000.0, 500.0);
    s.style.fill_color = {0.2f, 0.4f, 0.6f, 1.0f};
    s.style.outline_color = {0.0f, 0.0f, 0.0f, 0.0f};
    map.structures.push_back(s);

    OverviewStructures const structures = buildOverviewStructures(map);
    ASSERT_EQ(structures.size(), 1u);
    EXPECT_NEAR(structures[0].rim.r, 0.2f * k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(structures[0].rim.g, 0.4f * k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(structures[0].rim.b, 0.6f * k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(structures[0].rim.a, 1.0f, 1e-6);
}

TEST(BuildOverviewStructuresTest, TransparentFillGivesBlackOpaqueRim) {
    GameMap map = flatFloor();
    StructurePrimitive s = boxAt(0.0, 0.0, 1000.0, 500.0);
    s.style.fill_color = {0.0f, 0.0f, 0.0f, 0.0f};
    s.style.outline_color = {1.0f, 1.0f, 1.0f, 1.0f};
    map.structures.push_back(s);

    OverviewStructures const structures = buildOverviewStructures(map);
    ASSERT_EQ(structures.size(), 1u);
    EXPECT_EQ(structures[0].fill, s.style.fill_color);
    EXPECT_EQ(structures[0].rim, (LayerRgba{0.0f, 0.0f, 0.0f, 1.0f}));
}

TEST(BuildOverviewStructuresTest, OrderMatchesMapOrder) {
    GameMap map = flatFloor();
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, 500.0));
    map.structures.push_back(boxAt(2000.0, 0.0, 1000.0, 500.0));
    OverviewStructures const structures = buildOverviewStructures(map);
    ASSERT_EQ(structures.size(), 2u);
    EXPECT_NEAR(structures[0].corners[0].x_mm, 500.0, 1e-6);
    EXPECT_NEAR(structures[1].corners[0].x_mm, 2500.0, 1e-6);
}

TEST(SliceStructureColorsTest, FillIsTheStyleFill) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 0.4f};
    style.outline_color = LayerRgba{0.9f, 0.8f, 0.7f, 1.0f};
    EXPECT_EQ(sliceStructureColors(style).fill, style.fill_color);
}

TEST(SliceStructureColorsTest, AuthoredOutlineIsKept) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.1f, 0.2f, 0.3f, 1.0f};
    style.outline_color = LayerRgba{0.62f, 0.2f, 0.95f, 0.5f};
    EXPECT_EQ(sliceStructureColors(style).outline, style.outline_color);
}

TEST(SliceStructureColorsTest, NoOutlineFallsBackToTheDarkenedFill) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.5f, 0.25f, 1.0f, 0.3f};
    style.outline_color = LayerRgba{0.9f, 0.9f, 0.9f, 0.0f};
    LayerRgba const outline = sliceStructureColors(style).outline;
    EXPECT_FLOAT_EQ(outline.r, 0.5f * k_overview_structure_rim_darken);
    EXPECT_FLOAT_EQ(outline.g, 0.25f * k_overview_structure_rim_darken);
    EXPECT_FLOAT_EQ(outline.b, 1.0f * k_overview_structure_rim_darken);
    EXPECT_FLOAT_EQ(outline.a, 1.0f);
}

}  // namespace
}  // namespace unbound
