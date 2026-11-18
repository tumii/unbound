#include "src/unbound/render/structure_renderer.hpp"

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

// --- makeStructureFragUniforms: the host-side packing pinned against the GLSL layout ----------

TEST(MakeStructureFragUniformsTest, StructSizeMatchesTheFiveVec4Layout) {
    EXPECT_EQ(sizeof(StructureFragUniforms), 128u);
}

TEST(MakeStructureFragUniformsTest, OverviewFlagLandsInCameraPosW) {
    StructureStyle const style;
    StructureFragUniforms const on = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    StructureFragUniforms const off = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(on.camera_pos_mm[3], 1.0f);
    EXPECT_FLOAT_EQ(off.camera_pos_mm[3], 0.0f);
}

TEST(MakeStructureFragUniformsTest, PacksCameraPositionAndHeightRange) {
    HeightRangeMm const range{-500.0f, 1500.0f};
    StructureFragUniforms const u =
        makeStructureFragUniforms(1000.0f, -2000.0f, 3000.0f, false, range, StructureStyle{},
                                  unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 3000.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[0], -500.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[1], 1500.0f);
}

TEST(MakeStructureFragUniformsTest, PacksTheStylesThreeColoursInOrder) {
    StructureStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.outline_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);

    EXPECT_FLOAT_EQ(u.fill_color[0], 1.0f);
    EXPECT_FLOAT_EQ(u.fill_color[1], 2.0f);
    EXPECT_FLOAT_EQ(u.fill_color[2], 3.0f);
    EXPECT_FLOAT_EQ(u.fill_color[3], 4.0f);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 8.0f);
    EXPECT_FLOAT_EQ(u.outline_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.outline_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.outline_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.outline_color[3], 12.0f);
}

TEST(MakeStructureFragUniformsTest, OverviewZeroesGridAlphaButLeavesOutlineAlphaAlone) {
    StructureStyle style;
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.outline_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 0.0f);
    EXPECT_FLOAT_EQ(u.outline_color[3], 12.0f);
}

// A style with no authored outline (alpha 0, every stock map's default) must still show a crease
// edge on the map-select camera -- the fill darkened by the documented rim-darken factor, alpha 1,
// not the authored (invisible) outline.
TEST(MakeStructureFragUniformsTest, OverviewSubstitutesAFillDerivedRimWhenNoOutlineIsAuthored) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.80f, 0.60f, 0.40f, 1.0f};
    style.outline_color = LayerRgba{0.0f, 0.0f, 0.0f, 0.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_NEAR(u.outline_color[0], 0.80f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(u.outline_color[1], 0.60f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_NEAR(u.outline_color[2], 0.40f * unbound::k_overview_structure_rim_darken, 1e-6);
    EXPECT_FLOAT_EQ(u.outline_color[3], 1.0f);
}

// The same style, NOT in overview: the authored (zero-alpha) outline is copied verbatim, since
// the substitution is an overview-camera-only fallback.
TEST(MakeStructureFragUniformsTest, NonOverviewLeavesAZeroAlphaOutlineAlone) {
    StructureStyle style;
    style.fill_color = LayerRgba{0.80f, 0.60f, 0.40f, 1.0f};
    style.outline_color = LayerRgba{0.0f, 0.0f, 0.0f, 0.0f};
    StructureFragUniforms const u = makeStructureFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(u.outline_color[3], 0.0f);
}

// --- mergeStructureBatches ----------------------------------------------------------------

StructureBatch batch(std::uint32_t first_index, std::uint32_t index_count, LayerRgba fill) {
    StructureBatch b;
    b.first_index = first_index;
    b.index_count = index_count;
    b.style.fill_color = fill;
    return b;
}

TEST(MergeStructureBatchesTest, EmptyYieldsEmpty) {
    EXPECT_TRUE(mergeStructureBatches({}).empty());
}

TEST(MergeStructureBatchesTest, ConsecutiveEqualStyleBatchesMergeAndDifferentStyleDoesNot) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    LayerRgba const style_b{0.0f, 1.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 12, style_a),
        batch(18, 6, style_b),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 2u);
    EXPECT_EQ(merged[0].first_index, 0u);
    EXPECT_EQ(merged[0].index_count, 18u);
    EXPECT_EQ(merged[0].style.fill_color, style_a);
    EXPECT_EQ(merged[1].first_index, 18u);
    EXPECT_EQ(merged[1].index_count, 6u);
    EXPECT_EQ(merged[1].style.fill_color, style_b);
}

TEST(MergeStructureBatchesTest, EmptyBatchBetweenTwoOfTheSameStyleStillMerges) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 0, style_a),
        batch(6, 12, style_a),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 1u);
    EXPECT_EQ(merged[0].first_index, 0u);
    EXPECT_EQ(merged[0].index_count, 18u);
}

TEST(MergeStructureBatchesTest, ASingleEmptyBatchYieldsEmpty) {
    EXPECT_TRUE(mergeStructureBatches({batch(0, 0, LayerRgba{})}).empty());
}

TEST(MergeStructureBatchesTest, TwoEqualStylesSeparatedByADifferentOneDoNotMerge) {
    LayerRgba const style_a{1.0f, 0.0f, 0.0f, 1.0f};
    LayerRgba const style_b{0.0f, 1.0f, 0.0f, 1.0f};
    std::vector<StructureBatch> const batches = {
        batch(0, 6, style_a),
        batch(6, 6, style_b),
        batch(12, 6, style_a),
    };
    std::vector<StructureBatch> const merged = mergeStructureBatches(batches);
    ASSERT_EQ(merged.size(), 3u);
    EXPECT_EQ(merged[0].style.fill_color, style_a);
    EXPECT_EQ(merged[1].style.fill_color, style_b);
    EXPECT_EQ(merged[2].style.fill_color, style_a);
}

}  // namespace
}  // namespace unbound::render3d
