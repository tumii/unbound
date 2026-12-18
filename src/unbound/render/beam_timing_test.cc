/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/beam_timing.hpp"

#include <gtest/gtest.h>

#include <cstdint>

// beamFadeLevel: the one beam visibility rule the drawn beam and its hum share.
namespace unbound {
namespace {

constexpr std::int64_t k_hold = k_beam_hold_ns;
constexpr std::int64_t k_fade = k_beam_fade_ns;

TEST(BeamFadeLevelTest, IsFullAtAndBeforeTheEndOfTheHold) {
    EXPECT_DOUBLE_EQ(beamFadeLevel(-1), 1.0);
    EXPECT_DOUBLE_EQ(beamFadeLevel(0), 1.0);
    EXPECT_DOUBLE_EQ(beamFadeLevel(k_hold), 1.0);
}

TEST(BeamFadeLevelTest, DropsBelowFullJustAfterTheHold) {
    double const level = beamFadeLevel(k_hold + 1);
    EXPECT_LT(level, 1.0);
    EXPECT_GT(level, 0.99);
}

TEST(BeamFadeLevelTest, IsHalfAtTheMiddleOfTheFade) {
    EXPECT_NEAR(beamFadeLevel(k_hold + k_fade / 2), 0.5, 1e-9);
}

TEST(BeamFadeLevelTest, IsJustAboveZeroOneNanosecondBeforeTheFadeEnds) {
    double const level = beamFadeLevel(k_hold + k_fade - 1);
    EXPECT_GT(level, 0.0);
    EXPECT_LT(level, 0.01);
}

TEST(BeamFadeLevelTest, IsExactlyZeroAtAndBeyondTheEndOfTheFade) {
    EXPECT_EQ(beamFadeLevel(k_hold + k_fade), 0.0);
    EXPECT_EQ(beamFadeLevel(k_hold + k_fade + 1), 0.0);
    EXPECT_EQ(beamFadeLevel(10 * (k_hold + k_fade)), 0.0);
}

TEST(BeamFadeLevelTest, NeverRisesOnASweepAndStaysWithinZeroToOne) {
    double previous = beamFadeLevel(-k_fade);
    for (std::int64_t age = -k_fade; age <= k_hold + 2 * k_fade; age += k_fade / 50) {
        double const level = beamFadeLevel(age);
        EXPECT_LE(level, previous) << age;
        EXPECT_GE(level, 0.0) << age;
        EXPECT_LE(level, 1.0) << age;
        previous = level;
    }
}

TEST(BeamFadeLevelTest, IsUsableAtCompileTime) {
    static_assert(beamFadeLevel(0) == 1.0);
    static_assert(beamFadeLevel(k_hold + k_fade) == 0.0);
    SUCCEED();
}

}  // namespace
}  // namespace unbound
