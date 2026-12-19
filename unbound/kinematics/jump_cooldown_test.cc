/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/jump_cooldown.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr NanosecondI64 k_tick = k_physics_tick_ns * ns;
constexpr NanosecondI64 k_one_ns = std::int64_t{1} * ns;

// Both are usable in constant expressions.
static_assert(decayedJumpCooldown(0 * ns) == 0 * ns);
static_assert(jumpCooldownOpen(k_tick));
static_assert(!jumpCooldownOpen(k_tick + k_one_ns));

TEST(DecayedJumpCooldownTest, IsRemainingMinusOneTickClampedAtZero) {
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(-k_tick), 0 * ns);
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(0 * ns), 0 * ns);
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(k_tick - k_one_ns), 0 * ns);
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(k_tick), 0 * ns);
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(k_tick + k_one_ns), k_one_ns);
    EXPECT_QUANTITY_EQ(decayedJumpCooldown(k_jump_min_interval), k_jump_min_interval - k_tick);
}

TEST(JumpCooldownOpenTest, OpenExactlyWhenRemainingIsAtMostOneTick) {
    EXPECT_TRUE(jumpCooldownOpen(-k_tick));
    EXPECT_TRUE(jumpCooldownOpen(0 * ns));
    EXPECT_TRUE(jumpCooldownOpen(k_tick - k_one_ns));
    EXPECT_TRUE(jumpCooldownOpen(k_tick));
    EXPECT_FALSE(jumpCooldownOpen(k_tick + k_one_ns));
    EXPECT_FALSE(jumpCooldownOpen(k_jump_min_interval));
}

}  // namespace
}  // namespace unbound
