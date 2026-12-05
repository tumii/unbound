/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/speed_class.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <limits>

// speedClassOf at each documented mm/s boundary.
namespace unbound {
namespace {

TEST(SpeedClassTest, ZeroIsStill) { EXPECT_EQ(speedClassOf(0), SpeedClass::k_still); }

TEST(SpeedClassTest, SlowStartsAtTwentyKmh) {
    EXPECT_EQ(speedClassOf(5555), SpeedClass::k_still);
    EXPECT_EQ(speedClassOf(5556), SpeedClass::k_slow);
}

TEST(SpeedClassTest, FastStartsAboveOneHundredKmh) {
    EXPECT_EQ(speedClassOf(27777), SpeedClass::k_slow);
    EXPECT_EQ(speedClassOf(27778), SpeedClass::k_fast);
}

TEST(SpeedClassTest, VeryFastStartsAboveTwoHundredKmh) {
    EXPECT_EQ(speedClassOf(55555), SpeedClass::k_fast);
    EXPECT_EQ(speedClassOf(55556), SpeedClass::k_very_fast);
}

TEST(SpeedClassTest, LudicrousStartsAboveThreeHundredKmh) {
    EXPECT_EQ(speedClassOf(83333), SpeedClass::k_very_fast);
    EXPECT_EQ(speedClassOf(83334), SpeedClass::k_ludicrous);
}

TEST(SpeedClassTest, AVeryLargeSpeedIsLudicrous) {
    EXPECT_EQ(speedClassOf(1'000'000'000), SpeedClass::k_ludicrous);
    EXPECT_EQ(speedClassOf(std::numeric_limits<std::int64_t>::max()), SpeedClass::k_ludicrous);
}

TEST(SpeedClassTest, IsUsableAtCompileTime) {
    static_assert(speedClassOf(0) == SpeedClass::k_still);
    static_assert(speedClassOf(83334) == SpeedClass::k_ludicrous);
}

}  // namespace
}  // namespace unbound
