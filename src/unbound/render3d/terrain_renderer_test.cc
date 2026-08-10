#include "src/unbound/render3d/terrain_renderer.hpp"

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

// Sign must pull the biased layer's rasterized depth DOWN: camera3d.hpp's
// convention is near -> 0, far -> 1 with a LESS compare (terrain_renderer.cpp
// pipeline), so a smaller depth wins a tied compare -- see header comment.
TEST(TerrainRendererTest, BiasConstantIsNegative) {
    EXPECT_LT(k_layer_depth_bias_constant_factor, 0.0f);
}

// A zero bias would leave the depth-test tie exactly as ambiguous as before
// the fix -- the whole point is to break it deterministically.
TEST(TerrainRendererTest, BiasConstantIsNonZero) {
    EXPECT_NE(k_layer_depth_bias_constant_factor, 0.0f);
}

}  // namespace
}  // namespace unbound::render3d
