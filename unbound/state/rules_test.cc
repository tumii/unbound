/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/state/rules.hpp"

#include <gtest/gtest.h>

namespace unbound {
namespace {

TEST(RulesTest, DefaultConstraintIsClampedToDefaultSlice) {
    MovementConstraint const constraint;
    ASSERT_TRUE(constraint.clamped());
    Slice const fallback;
    EXPECT_EQ(constraint.slice().origin.x, fallback.origin.x);
    EXPECT_EQ(constraint.slice().origin.y, fallback.origin.y);
    EXPECT_EQ(constraint.slice().direction.x, fallback.direction.x);
    EXPECT_EQ(constraint.slice().direction.y, fallback.direction.y);
}

TEST(RulesTest, ClampedToKeepsThePlane) {
    Slice plane;
    plane.origin = Vec3d{3.0, -2.0, 0.0};
    plane.direction = Vec3d{0.0, 1.0, 0.0};
    MovementConstraint const constraint = clampedTo(plane);
    ASSERT_TRUE(constraint.clamped());
    EXPECT_EQ(constraint.slice().origin.x, plane.origin.x);
    EXPECT_EQ(constraint.slice().origin.y, plane.origin.y);
    EXPECT_EQ(constraint.slice().direction.x, plane.direction.x);
    EXPECT_EQ(constraint.slice().direction.y, plane.direction.y);
}

TEST(RulesTest, ImplicitSliceConversionMatchesClampedTo) {
    Slice plane;
    plane.origin = Vec3d{1.0, 4.0, 0.0};
    MovementConstraint const implicit = plane;
    ASSERT_TRUE(implicit.clamped());
    EXPECT_EQ(implicit.slice().origin.x, clampedTo(plane).slice().origin.x);
    EXPECT_EQ(implicit.slice().origin.y, clampedTo(plane).slice().origin.y);
}

TEST(RulesTest, FreeHeadingIsUnclamped) {
    EXPECT_FALSE(freeHeading().clamped());
    EXPECT_FALSE(MovementConstraint{std::nullopt}.clamped());
}

TEST(RulesTest, SessionRulesDefaultToClampedNoFriendlyFireDefaultFlagReturn) {
    SessionRules const rules;
    EXPECT_TRUE(rules.constraint.clamped());
    EXPECT_FALSE(rules.friendly_fire);
    EXPECT_EQ(rules.flag_return_ns, k_flag_return_default_ns);
}

}  // namespace
}  // namespace unbound
