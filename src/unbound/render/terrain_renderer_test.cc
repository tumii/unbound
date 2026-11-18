#include "src/unbound/render/terrain_renderer.hpp"

#include <cstddef>
#include <limits>

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

TEST(TerrainRendererTest, Layer0DoesNotNeedTheBiasedPipeline) {
    EXPECT_FALSE(needsDepthBiasPipeline(0));
}

TEST(TerrainRendererTest, EveryLayerAboveZeroNeedsTheBiasedPipeline) {
    EXPECT_TRUE(needsDepthBiasPipeline(1));
    EXPECT_TRUE(needsDepthBiasPipeline(2));
    EXPECT_TRUE(needsDepthBiasPipeline(7));
}

TEST(TerrainRendererTest, LayerZeroAndEvenLayersDoNotCullTheUpperSide) {
    for (std::size_t layer = 0; layer <= 64; layer += 2) {
        EXPECT_FALSE(cullsUpperSide(layer)) << "layer " << layer;
    }
}

TEST(TerrainRendererTest, OddLayersAreCeilingsThatCullTheUpperSide) {
    for (std::size_t layer = 1; layer <= 65; layer += 2) {
        EXPECT_TRUE(cullsUpperSide(layer)) << "layer " << layer;
    }
}

TEST(TerrainRendererTest, EveryCeilingLayerAlsoNeedsTheBiasedPipeline) {
    for (std::size_t layer = 0; layer <= 65; ++layer) {
        if (cullsUpperSide(layer)) EXPECT_TRUE(needsDepthBiasPipeline(layer)) << "layer " << layer;
    }
}

// Sign must pull the biased layer's rasterized depth UP: camera3d.hpp's
// convention is reversed Z, near -> 1, far -> 0 with a GREATER compare
// (gpu_context.hpp), so a larger depth wins a tied compare -- see header comment.
TEST(TerrainRendererTest, BiasConstantIsPositive) {
    EXPECT_GT(k_layer_depth_bias_constant_factor, 0.0f);
}

// A zero bias would leave the depth-test tie exactly as ambiguous as without a bias -- the whole
// point is to break it deterministically.
TEST(TerrainRendererTest, BiasConstantIsNonZero) {
    EXPECT_NE(k_layer_depth_bias_constant_factor, 0.0f);
}

// --- layerDepthBiasConstantFactor: three classes over a range of layers -------------------------

// Small indices plus the top of the std::size_t range (every value is valid input).
std::size_t const k_bias_layers[] = {0,
                                     1,
                                     2,
                                     3,
                                     4,
                                     5,
                                     6,
                                     7,
                                     8,
                                     9,
                                     10,
                                     11,
                                     1000,
                                     1001,
                                     std::numeric_limits<std::size_t>::max() - 1,
                                     std::numeric_limits<std::size_t>::max()};

TEST(LayerDepthBiasConstantFactorTest, Layer0IsExactlyZero) {
    EXPECT_EQ(layerDepthBiasConstantFactor(0), 0.0f);
}

TEST(LayerDepthBiasConstantFactorTest, EvenLayersAboveZeroUseThePositiveConstant) {
    for (std::size_t layer : k_bias_layers) {
        if (layer == 0 || layer % 2 != 0) continue;
        EXPECT_EQ(layerDepthBiasConstantFactor(layer), k_layer_depth_bias_constant_factor)
            << "layer " << layer;
        EXPECT_GT(layerDepthBiasConstantFactor(layer), 0.0f) << "layer " << layer;
    }
}

TEST(LayerDepthBiasConstantFactorTest, OddLayersUseTheNegativeNegationOfTheConstant) {
    for (std::size_t layer : k_bias_layers) {
        if (layer % 2 != 1) continue;
        EXPECT_EQ(layerDepthBiasConstantFactor(layer), -k_layer_depth_bias_constant_factor)
            << "layer " << layer;
        EXPECT_LT(layerDepthBiasConstantFactor(layer), 0.0f) << "layer " << layer;
    }
}

TEST(LayerDepthBiasConstantFactorTest, NonZeroExactlyWhenTheBiasedPipelineIsNeeded) {
    for (std::size_t layer : k_bias_layers)
        EXPECT_EQ(layerDepthBiasConstantFactor(layer) != 0.0f, needsDepthBiasPipeline(layer))
            << "layer " << layer;
}

TEST(LayerDepthBiasConstantFactorTest, NegativeExactlyForCeilingLayers) {
    for (std::size_t layer : k_bias_layers)
        EXPECT_EQ(layerDepthBiasConstantFactor(layer) < 0.0f, cullsUpperSide(layer))
            << "layer " << layer;
}

// A ceiling loses a depth tie against layer 0, which loses against ground above 0.
TEST(LayerDepthBiasConstantFactorTest, CeilingBelowFloorBelowGroundOrdering) {
    for (std::size_t ceiling : {std::size_t{1}, std::size_t{3}, std::size_t{9}})
        for (std::size_t ground : {std::size_t{2}, std::size_t{4}, std::size_t{10}}) {
            EXPECT_LT(layerDepthBiasConstantFactor(ceiling), layerDepthBiasConstantFactor(0));
            EXPECT_LT(layerDepthBiasConstantFactor(0), layerDepthBiasConstantFactor(ground));
        }
}

TEST(LayerDepthBiasConstantFactorTest, IsUsableInAConstantExpression) {
    static_assert(layerDepthBiasConstantFactor(0) == 0.0f);
    static_assert(layerDepthBiasConstantFactor(1) < 0.0f);
    static_assert(layerDepthBiasConstantFactor(2) > 0.0f);
}

// --- makeTerrainFragUniforms: the host-side packing pinned against the GLSL layout ------------

TEST(MakeTerrainFragUniformsTest, StructSizeMatchesTheFiveVec4Layout) {
    EXPECT_EQ(sizeof(TerrainFragUniforms), 128u);
}

TEST(MakeTerrainFragUniformsTest, OverviewFlagLandsInCameraPosW) {
    LayerStyle const style;
    TerrainFragUniforms const on = makeTerrainFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    TerrainFragUniforms const off = makeTerrainFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(on.camera_pos_mm[3], 1.0f);
    EXPECT_FLOAT_EQ(off.camera_pos_mm[3], 0.0f);
}

TEST(MakeTerrainFragUniformsTest, PacksCameraPositionAndHeightRange) {
    HeightRangeMm const range{-500.0f, 1500.0f};
    TerrainFragUniforms const u =
        makeTerrainFragUniforms(1000.0f, -2000.0f, 3000.0f, false, range, LayerStyle{},
                                unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[0], 1000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[1], -2000.0f);
    EXPECT_FLOAT_EQ(u.camera_pos_mm[2], 3000.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[0], -500.0f);
    EXPECT_FLOAT_EQ(u.height_range_mm[1], 1500.0f);
}

TEST(MakeTerrainFragUniformsTest, OverviewZeroesGridAndHeightLineAlphaButKeepsRgb) {
    LayerStyle style;
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    TerrainFragUniforms const u = makeTerrainFragUniforms(
        0.0f, 0.0f, 0.0f, true, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 0.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[3], 0.0f);
}

TEST(MakeTerrainFragUniformsTest, PacksTheStylesThreeColoursInOrder) {
    LayerStyle style;
    style.fill_color = LayerRgba{1.0f, 2.0f, 3.0f, 4.0f};
    style.grid_color = LayerRgba{5.0f, 6.0f, 7.0f, 8.0f};
    style.height_line_color = LayerRgba{9.0f, 10.0f, 11.0f, 12.0f};
    TerrainFragUniforms const u = makeTerrainFragUniforms(
        0.0f, 0.0f, 0.0f, false, HeightRangeMm{}, style, unbound::render::k_neutral_scene_light);

    EXPECT_FLOAT_EQ(u.fill_color[0], 1.0f);
    EXPECT_FLOAT_EQ(u.fill_color[1], 2.0f);
    EXPECT_FLOAT_EQ(u.fill_color[2], 3.0f);
    EXPECT_FLOAT_EQ(u.fill_color[3], 4.0f);
    EXPECT_FLOAT_EQ(u.grid_color[0], 5.0f);
    EXPECT_FLOAT_EQ(u.grid_color[1], 6.0f);
    EXPECT_FLOAT_EQ(u.grid_color[2], 7.0f);
    EXPECT_FLOAT_EQ(u.grid_color[3], 8.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[0], 9.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[1], 10.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[2], 11.0f);
    EXPECT_FLOAT_EQ(u.height_line_color[3], 12.0f);
}

}  // namespace
}  // namespace unbound::render3d
