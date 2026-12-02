/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/world_state.hpp"

#include <gtest/gtest.h>

#include "unbound/common/types.hpp"
#include "unbound/kinematics/constraint.hpp"
#include "unbound/state/rules.hpp"

namespace unbound {
namespace {

TEST(EffectiveConstraintTest, ClampedWorldIsClampedToTheWorldsSliceNotTheStoredPlane) {
    WorldState world;
    world.rules.slice = Slice{Vec3d{100.0, -50.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    world.rules.constraint = clampedTo(Slice{Vec3d{9.0, 9.0, 0.0}, Vec3d{1.0, 0.0, 0.0}});
    MovementConstraint const effective = effectiveConstraint(world);
    ASSERT_TRUE(effective.clamped());
    EXPECT_EQ(effective.slice().origin.x, 100.0);
    EXPECT_EQ(effective.slice().origin.y, -50.0);
    EXPECT_EQ(effective.slice().direction.x, 0.0);
    EXPECT_EQ(effective.slice().direction.y, 1.0);
}

TEST(EffectiveConstraintTest, FreeHeadingWorldIsFreeHeading) {
    WorldState world;
    world.rules.slice = Slice{Vec3d{100.0, -50.0, 0.0}, Vec3d{0.0, 1.0, 0.0}};
    world.rules.constraint = freeHeading();
    EXPECT_FALSE(effectiveConstraint(world).clamped());
}

}  // namespace
}  // namespace unbound
