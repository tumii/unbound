/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/common/color.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdlib>

namespace unbound {
namespace {

constexpr Color k_base{10, 200, 60, 128};
constexpr Color k_over{250, 20, 60, 7};

bool between(int v, int a, int b) { return v >= std::min(a, b) && v <= std::max(a, b); }

TEST(MixPercentTest, ZeroReturnsBaseExactly) { EXPECT_EQ(mixPercent(k_base, k_over, 0), k_base); }

TEST(MixPercentTest, HundredReturnsOverRgbWithBaseAlpha) {
    EXPECT_EQ(mixPercent(k_base, k_over, 100), (Color{k_over.r, k_over.g, k_over.b, k_base.a}));
}

TEST(MixPercentTest, InteriorChannelsLieBetweenAndAreMonotoneInPercent) {
    Color prev = mixPercent(k_base, k_over, 0);
    for (int p = 1; p <= 100; ++p) {
        Color const c = mixPercent(k_base, k_over, p);
        EXPECT_TRUE(between(c.r, k_base.r, k_over.r)) << p;
        EXPECT_TRUE(between(c.g, k_base.g, k_over.g)) << p;
        EXPECT_EQ(c.b, k_base.b) << p;
        EXPECT_EQ(c.a, k_base.a) << p;
        EXPECT_GE(c.r, prev.r) << p;  // base.r < over.r
        EXPECT_LE(c.g, prev.g) << p;  // base.g > over.g
        prev = c;
    }
}

TEST(MixPercentTest, OutOfRangePercentBehavesAsClamped) {
    EXPECT_EQ(mixPercent(k_base, k_over, -1), mixPercent(k_base, k_over, 0));
    EXPECT_EQ(mixPercent(k_base, k_over, -500), mixPercent(k_base, k_over, 0));
    EXPECT_EQ(mixPercent(k_base, k_over, 101), mixPercent(k_base, k_over, 100));
    EXPECT_EQ(mixPercent(k_base, k_over, 9999), mixPercent(k_base, k_over, 100));
}

TEST(MixPercentTest, SwappingInputsAndComplementingPercentAgreesWithinOne) {
    for (int p = 0; p <= 100; ++p) {
        Color const a = mixPercent(k_base, k_over, p);
        Color const b = mixPercent(k_over, k_base, 100 - p);
        EXPECT_LE(std::abs(a.r - b.r), 1) << p;
        EXPECT_LE(std::abs(a.g - b.g), 1) << p;
        EXPECT_LE(std::abs(a.b - b.b), 1) << p;
    }
}

TEST(MixPercentTest, IdenticalInputsReturnTheInputForAnyPercent) {
    for (int p : {-10, 0, 1, 33, 50, 99, 100, 200}) {
        EXPECT_EQ(mixPercent(k_base, k_base, p), k_base) << p;
    }
}

}  // namespace
}  // namespace unbound
