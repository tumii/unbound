/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/distance_fog.hpp"

#include <limits>

#include "gtest/gtest.h"

namespace unbound::render {
namespace {

constexpr float k_mid_mm = 0.5f * (k_fog_clear_start_mm + k_fog_clear_end_mm);

TEST(DistanceFogWeightTest, AtOrBelowTheClearStartIsFullFog) {
    EXPECT_EQ(distanceFogWeight(k_fog_clear_start_mm), 1.0f);
    EXPECT_EQ(distanceFogWeight(0.0f), 1.0f);
    EXPECT_EQ(distanceFogWeight(k_fog_clear_start_mm - 1.0f), 1.0f);
}

TEST(DistanceFogWeightTest, AtOrAboveTheClearEndIsNoFog) {
    EXPECT_EQ(distanceFogWeight(k_fog_clear_end_mm), 0.0f);
    EXPECT_EQ(distanceFogWeight(k_fog_clear_end_mm + 1.0f), 0.0f);
    EXPECT_EQ(distanceFogWeight(10.0f * k_fog_clear_end_mm), 0.0f);
}

TEST(DistanceFogWeightTest, InsideTheOpenIntervalIsStrictlyBetweenZeroAndOne) {
    for (float const frac : {0.01f, 0.25f, 0.5f, 0.75f, 0.99f}) {
        float const h = k_fog_clear_start_mm + frac * (k_fog_clear_end_mm - k_fog_clear_start_mm);
        float const w = distanceFogWeight(h);
        EXPECT_GT(w, 0.0f) << "h = " << h;
        EXPECT_LT(w, 1.0f) << "h = " << h;
    }
}

TEST(DistanceFogWeightTest, OneMetreInsideEitherEndIsStrictlyBetweenZeroAndOne) {
    float const just_above_start = distanceFogWeight(k_fog_clear_start_mm + 1000.0f);
    float const just_below_end = distanceFogWeight(k_fog_clear_end_mm - 1000.0f);
    EXPECT_LT(just_above_start, 1.0f);
    EXPECT_GT(just_above_start, 0.0f);
    EXPECT_GT(just_below_end, 0.0f);
    EXPECT_LT(just_below_end, 1.0f);
}

TEST(DistanceFogWeightTest, NegativeHeightsMinusInfinityAndNanAreFullFog) {
    EXPECT_EQ(distanceFogWeight(-1.0f), 1.0f);
    EXPECT_EQ(distanceFogWeight(-1.0e9f), 1.0f);
    EXPECT_EQ(distanceFogWeight(-std::numeric_limits<float>::infinity()), 1.0f);
    EXPECT_EQ(distanceFogWeight(std::numeric_limits<float>::quiet_NaN()), 1.0f);
}

TEST(DistanceFogWeightTest, PlusInfinityIsNoFog) {
    EXPECT_EQ(distanceFogWeight(std::numeric_limits<float>::infinity()), 0.0f);
}

TEST(DistanceFogWeightTest, NonIncreasingAcrossTheInterval) {
    constexpr int k_steps = 1000;
    float const lo = k_fog_clear_start_mm - 10000.0f;
    float const hi = k_fog_clear_end_mm + 10000.0f;
    float previous = distanceFogWeight(lo);
    for (int i = 1; i <= k_steps; ++i) {
        float const h = lo + (hi - lo) * static_cast<float>(i) / static_cast<float>(k_steps);
        float const w = distanceFogWeight(h);
        EXPECT_LE(w, previous) << "h = " << h;
        previous = w;
    }
}

TEST(DistanceFogWeightTest, ContinuousAtBothEnds) {
    EXPECT_NEAR(distanceFogWeight(k_fog_clear_start_mm - 1.0f), 1.0f, 1e-3f);
    EXPECT_NEAR(distanceFogWeight(k_fog_clear_start_mm + 1.0f), 1.0f, 1e-3f);
    EXPECT_NEAR(distanceFogWeight(k_fog_clear_end_mm - 1.0f), 0.0f, 1e-3f);
    EXPECT_NEAR(distanceFogWeight(k_fog_clear_end_mm + 1.0f), 0.0f, 1e-3f);
}

TEST(DistanceFogWeightTest, MidpointIsOneHalf) {
    EXPECT_NEAR(distanceFogWeight(k_mid_mm), 0.5f, 1e-6f);
}

TEST(DistanceFogWeightTest, IsUsableInAConstantExpression) {
    static_assert(distanceFogWeight(k_fog_clear_start_mm) == 1.0f);
    static_assert(distanceFogWeight(k_fog_clear_end_mm) == 0.0f);
    static_assert(distanceFogWeight(k_mid_mm) > 0.0f && distanceFogWeight(k_mid_mm) < 1.0f);
    SUCCEED();
}

}  // namespace
}  // namespace unbound::render
