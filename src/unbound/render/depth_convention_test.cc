/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/depth_convention.hpp"

#include <gtest/gtest.h>

// depth_convention.hpp against its Doxygen: a 32-bit float depth, the GREATER compare of reversed
// Z and the clear to the far plane, 0.
namespace unbound::render3d {
namespace {

static_assert(k_depth_format == SDL_GPU_TEXTUREFORMAT_D32_FLOAT);
static_assert(k_depth_compare_op == SDL_GPU_COMPAREOP_GREATER);
static_assert(k_depth_clear == 0.0f);

TEST(DepthConventionTest, ANearerFragmentPassesOverTheClearedFarPlane) {
    float const nearer = 0.5f;
    EXPECT_GT(nearer, k_depth_clear);
}

}  // namespace
}  // namespace unbound::render3d
