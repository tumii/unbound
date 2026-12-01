/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/line_fade.hpp"

#include <gtest/gtest.h>

#include <limits>

namespace unbound::render {
namespace {

constexpr float k_end = k_line_fade_end_px;
constexpr float k_start = k_line_fade_start_px;

TEST(LineFadeTest, StartLiesAboveEnd) { EXPECT_GT(k_start, k_end); }

TEST(LineFadeTest, BelowEndIsZero) {
    EXPECT_EQ(lineFade(k_end - 1e-3f), 0.0f);
    EXPECT_EQ(lineFade(k_end * 0.5f), 0.0f);
    EXPECT_EQ(lineFade(0.0f), 0.0f);
}

TEST(LineFadeTest, AtEndIsZero) { EXPECT_EQ(lineFade(k_end), 0.0f); }

TEST(LineFadeTest, JustAboveEndIsSmallButPositive) {
    float const f = lineFade(k_end + 1e-3f);
    EXPECT_GT(f, 0.0f);
    EXPECT_LT(f, 0.001f);
}

TEST(LineFadeTest, JustBelowStartIsAlmostOne) {
    float const f = lineFade(k_start - 1e-3f);
    EXPECT_GT(f, 0.999f);
    EXPECT_LT(f, 1.0f);
}

TEST(LineFadeTest, AtAndAboveStartIsOne) {
    EXPECT_EQ(lineFade(k_start), 1.0f);
    EXPECT_EQ(lineFade(k_start + 1e-3f), 1.0f);
    EXPECT_EQ(lineFade(k_start * 10.0f), 1.0f);
}

TEST(LineFadeTest, MidpointIsOneHalf) {
    EXPECT_NEAR(lineFade((k_start + k_end) * 0.5f), 0.5f, 1e-6f);
}

TEST(LineFadeTest, BetweenIsStrictlyInsideTheUnitInterval) {
    for (int i = 1; i < 10; ++i) {
        float const f = lineFade(k_end + (k_start - k_end) * static_cast<float>(i) / 10.0f);
        EXPECT_GT(f, 0.0f) << i;
        EXPECT_LT(f, 1.0f) << i;
    }
}

TEST(LineFadeTest, IsNonDecreasingOverASweep) {
    float prev = lineFade(-1.0f);
    for (int i = 0; i <= 400; ++i) {
        float const x = -1.0f + (k_start + 2.0f) * static_cast<float>(i) / 400.0f;
        float const f = lineFade(x);
        EXPECT_GE(f, prev) << x;
        prev = f;
    }
}

TEST(LineFadeTest, NegativeAndNanAreZero) {
    EXPECT_EQ(lineFade(-1.0f), 0.0f);
    EXPECT_EQ(lineFade(-std::numeric_limits<float>::infinity()), 0.0f);
    EXPECT_EQ(lineFade(std::numeric_limits<float>::quiet_NaN()), 0.0f);
}

TEST(LineFadeTest, PositiveInfinityIsOne) {
    EXPECT_EQ(lineFade(std::numeric_limits<float>::infinity()), 1.0f);
}

TEST(LineFadeTest, IsUsableInConstantExpressions) {
    static_assert(lineFade(k_start) == 1.0f);
    static_assert(lineFade(k_end) == 0.0f);
}

}  // namespace
}  // namespace unbound::render
