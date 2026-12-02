/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/game/shock.hpp"

#include <gtest/gtest.h>

// Test contract for shockHitpoints: 1000/1.0 -> 250;
// 1000/0.5 -> 125; 0 -> 0; negative energy -> 0; rounding half away from zero. These are the
// documented quantization rule itself (shockHitpoints' own \detail), not a private tuning value,
// so the literal outputs are pinned directly -- unlike explosion_test.cc/projectile_test.cc, which
// call shockHitpoints() rather than repeat these numbers.
namespace unbound {
namespace {

TEST(ShockHitpointsTest, FullEnergyFullFractionRemovesAQuarterAsHitpoints) {
    EXPECT_EQ(shockHitpoints(1000, 1.0), 250);
}

TEST(ShockHitpointsTest, FullEnergyHalfFractionRemovesHalfOfThat) {
    EXPECT_EQ(shockHitpoints(1000, 0.5), 125);
}

TEST(ShockHitpointsTest, ZeroFractionRemovesNothingRegardlessOfEnergy) {
    EXPECT_EQ(shockHitpoints(1000, 0.0), 0);
    EXPECT_EQ(shockHitpoints(4000, 0.0), 0);
}

TEST(ShockHitpointsTest, ZeroEnergyRemovesNothingRegardlessOfFraction) {
    EXPECT_EQ(shockHitpoints(0, 1.0), 0);
    EXPECT_EQ(shockHitpoints(0, 0.5), 0);
}

TEST(ShockHitpointsTest, NegativeEnergyRemovesNothing) {
    EXPECT_EQ(shockHitpoints(-1, 1.0), 0);
    EXPECT_EQ(shockHitpoints(-1000, 1.0), 0);
}

// A full heavy suit (4000 energy) takes 1000 hp at fraction 1 -- the plan's own engineering
// worked example ("a full heavy (4000) takes 1000").
TEST(ShockHitpointsTest, FullHeavyEnergyAtFullFractionRemovesOneThousand) {
    EXPECT_EQ(shockHitpoints(4000, 1.0), 1000);
}

// Monotonic in both energy and fraction -- the relation every downstream caller (explosion.cpp's
// falloff, resolveProjectileCollisions' direct hit) actually depends on, independent of the exact
// percent constant.
TEST(ShockHitpointsTest, MonotonicInEnergyAndInFraction) {
    EXPECT_LT(shockHitpoints(500, 1.0), shockHitpoints(1000, 1.0));
    EXPECT_LT(shockHitpoints(1000, 0.25), shockHitpoints(1000, 0.75));
}

// Rounding half away from zero (matching llround): a value landing exactly on a half-hitpoint
// boundary rounds outward, not down.
TEST(ShockHitpointsTest, RoundsHalfAwayFromZero) {
    // 25% of 999 * 0.5 fraction = 124.875 -> rounds up to 125? Use a case landing exactly at .5:
    // energy 2 at fraction 1 -> 2 * 25/100 = 0.5, rounds away from zero to 1.
    EXPECT_EQ(shockHitpoints(2, 1.0), 1);
    // energy 6 at fraction 1 -> 1.5, rounds away from zero to 2.
    EXPECT_EQ(shockHitpoints(6, 1.0), 2);
}

}  // namespace
}  // namespace unbound
