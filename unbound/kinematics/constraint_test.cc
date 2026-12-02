/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/constraint.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(EffectiveConstraintTest, ClampedRulesClampToTheRulesSlice) {
    WorldState world;
    world.rules.slice.origin = Vec3d{5.0, -3.0, 0.0};
    world.rules.slice.direction = Vec3d{0.0, 1.0, 0.0};
    Slice other;
    other.origin = Vec3d{-9.0, 9.0, 0.0};
    world.rules.constraint = clampedTo(other);
    MovementConstraint const c = effectiveConstraint(world);
    ASSERT_TRUE(c.clamped());
    EXPECT_EQ(c.slice().origin.x, world.rules.slice.origin.x);
    EXPECT_EQ(c.slice().origin.y, world.rules.slice.origin.y);
    EXPECT_EQ(c.slice().direction.x, world.rules.slice.direction.x);
    EXPECT_EQ(c.slice().direction.y, world.rules.slice.direction.y);
}

TEST(EffectiveConstraintTest, FreeRulesGiveFreeHeading) {
    WorldState world;
    world.rules.constraint = freeHeading();
    EXPECT_FALSE(effectiveConstraint(world).clamped());
}

}  // namespace
}  // namespace unbound
