/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/star_renderer.hpp"

#include <cstddef>

#include "gtest/gtest.h"

namespace unbound::render3d {
namespace {

TEST(StarRendererTest, GeneratesRequestedCount) {
    std::vector<Vec3> const directions = generateStarDirections(k_star_seed, k_star_count);
    EXPECT_EQ(directions.size(), static_cast<std::size_t>(k_star_count));
}

TEST(StarRendererTest, ZeroCountIsEmpty) {
    EXPECT_TRUE(generateStarDirections(k_star_seed, 0).empty());
}

TEST(StarRendererTest, DirectionsAreUnitLength) {
    std::vector<Vec3> const directions = generateStarDirections(k_star_seed, k_star_count);
    for (Vec3 const& d : directions) {
        EXPECT_NEAR(length(d), 1.0, 1e-9);
    }
}

// A little below the horizon is fine (terrain occludes the rest), but not a
// full lower hemisphere -- see generateStarDirections' k_min_z.
TEST(StarRendererTest, MostlyAboveHorizon) {
    std::vector<Vec3> const directions = generateStarDirections(k_star_seed, k_star_count);
    for (Vec3 const& d : directions) {
        EXPECT_GE(d.z, -0.15 - 1e-9);
    }
}

TEST(StarRendererTest, DeterministicAcrossCalls) {
    std::vector<Vec3> const a = generateStarDirections(k_star_seed, k_star_count);
    std::vector<Vec3> const b = generateStarDirections(k_star_seed, k_star_count);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_DOUBLE_EQ(a[i].x, b[i].x);
        EXPECT_DOUBLE_EQ(a[i].y, b[i].y);
        EXPECT_DOUBLE_EQ(a[i].z, b[i].z);
    }
}

}  // namespace
}  // namespace unbound::render3d
