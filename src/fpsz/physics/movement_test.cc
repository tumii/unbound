#include "src/fpsz/physics/movement.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {
namespace {

double length(Vec3d const& v) { return std::sqrt(dot(v, v)); }

}  // namespace

// All tests here exercise LightSuit -- its numbers are exactly this
// prototype's original (pre-suit-refactor) ego constants, so the
// expected values below are unchanged from before suits existed.

// --- groundModeAccel: walking, standing, stiction ---

TEST(GroundModeAccelTest, NoDirectionFastSpeedIsPlainFriction) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const velocity{5000, 0, 0};  // 5 m/s, above the stiction threshold

    Vec3d const accel = groundModeAccel(suit, velocity, normal, Vec3d{});

    Vec3d const expected = velocity * (-suit.groundFrictionCoeff());
    EXPECT_NEAR(accel.x, expected.x, 1e-6);
    EXPECT_NEAR(accel.y, expected.y, 1e-6);
    EXPECT_NEAR(accel.z, expected.z, 1e-6);
}

TEST(GroundModeAccelTest, NoDirectionSlowSpeedAddsStiction) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const velocity{1000, 0, 0};  // 1 m/s, below the 3 m/s stiction threshold

    Vec3d const accel = groundModeAccel(suit, velocity, normal, Vec3d{});

    double const plain_friction = suit.groundFrictionCoeff() * 1000.0;
    double const extra =
        k_stiction_max_decel_mm_per_second2 * (1.0 - 1000.0 / k_stiction_speed_mm_per_second);
    EXPECT_NEAR(accel.x, -(plain_friction + extra), 1e-6);
}

TEST(GroundModeAccelTest, SuppressStictionLeavesOnlyPlainFriction) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const velocity{1000, 0, 0};  // 1 m/s, below the stiction threshold

    Vec3d const accel =
        groundModeAccel(suit, velocity, normal, Vec3d{}, /*suppress_stiction=*/true);

    EXPECT_NEAR(accel.x, -suit.groundFrictionCoeff() * 1000.0, 1e-6);
}

TEST(GroundModeAccelTest, DecelerationNeverOvershootsPastZeroInOneTick) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const velocity{50, 0, 0};  // tiny residual creep

    Vec3d const accel = groundModeAccel(suit, velocity, normal, Vec3d{});
    double const new_vx = velocity.x + accel.x * k_physics_tick_seconds.numerical_value_in(s);

    EXPECT_GE(new_vx, 0.0) << "decel overshot past zero into the opposite direction";
}

TEST(GroundModeAccelTest, NeverIncludesDriveEvenWithDirectionHeld) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};

    // At rest, with a direction held: friction has nothing to oppose
    // (tangential_speed is 0) and drive moved out to walkDriveAccel, so
    // this should be exactly zero -- not suit.runAccelMmPerSecond2().
    Vec3d const accel = groundModeAccel(suit, Vec3d{}, normal, direction);

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

// --- walkDriveAccel: full strength below suit.skiMinSpeed(),
// fading to zero by suit.runTopSpeed(), independent of
// ground/ski friction mode -- see movement.hpp's doc comment for why. ---

TEST(WalkDriveAccelTest, ZeroWhenNoDirectionHeld) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};

    Vec3d const accel = walkDriveAccel(suit, Vec3d{}, normal, Vec3d{});

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

TEST(WalkDriveAccelTest, FullStrengthBelowSkiThreshold) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};
    Vec3d const velocity{suit.skiMinSpeed().numerical_value_in(mm / s) - 1.0, 0, 0};

    Vec3d const accel = walkDriveAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(accel.x, suit.runAccelMmPerSecond2(), 1e-3);
    EXPECT_NEAR(accel.y, 0.0, 1e-6);
    EXPECT_NEAR(accel.z, 0.0, 1e-6);
}

TEST(WalkDriveAccelTest, FollowsSlopeTangent) {
    LightSuit const suit;
    // A slope tilted in x: the drive direction should pick up a z-tilt
    // to climb/descend, not stay purely horizontal.
    Vec3d const normal = normalized(Vec3d{-0.3, 0.0, 1.0});
    Vec3d const direction{1, 0, 0};

    Vec3d const accel = walkDriveAccel(suit, Vec3d{}, normal, direction);

    EXPECT_GT(accel.x, 0.0);
    EXPECT_GT(accel.z, 0.0);                     // climbing uphill in +x
    EXPECT_NEAR(dot(accel, normal), 0.0, 1e-6);  // stays in the tangent plane
}

TEST(WalkDriveAccelTest, RampsLinearlyBetweenThresholds) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};
    double const midpoint =
        ((suit.skiMinSpeed() + suit.runTopSpeed()) / 2.0).numerical_value_in(mm / s);

    Vec3d const accel = walkDriveAccel(suit, Vec3d{midpoint, 0, 0}, normal, direction);

    EXPECT_NEAR(accel.x, suit.runAccelMmPerSecond2() / 2.0, 1e-3);
}

TEST(WalkDriveAccelTest, ZeroAtAndAboveTopSpeed) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};

    Vec3d const accel =
        walkDriveAccel(suit, Vec3d{suit.runTopSpeed().numerical_value_in(mm / s) + 500.0, 0, 0},
                       normal, direction);

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

// --- Ski modes ---

TEST(SkiOmnidirectionalAccelTest, OpposesTangentialVelocityWeakly) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const velocity{4000, 3000, 200};  // mostly tangential, small normal component

    Vec3d const accel = skiOmnidirectionalAccel(suit, velocity, normal);

    Vec3d const tangential{4000, 3000, 0};  // normal component (z) excluded
    Vec3d const expected = tangential * (-suit.skiFrictionCoeff());
    EXPECT_NEAR(accel.x, expected.x, 1e-6);
    EXPECT_NEAR(accel.y, expected.y, 1e-6);
    EXPECT_NEAR(accel.z, expected.z, 1e-6);
}

TEST(SkiDirectionalAccelTest, MatchesOmnidirectionalWhenAlreadyAlongDirection) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};
    Vec3d const velocity{4000, 0, 0};  // already purely along `direction`

    Vec3d const omni = skiOmnidirectionalAccel(suit, velocity, normal);
    Vec3d const directional = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(directional.x, omni.x, 1e-6);
    EXPECT_NEAR(directional.y, omni.y, 1e-6);
    EXPECT_NEAR(directional.z, omni.z, 1e-6);
}

TEST(SkiDirectionalAccelTest, NeverProducesAccelPerpendicularToDirection) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};
    // Velocity with a large component perpendicular to `direction`.
    Vec3d const velocity{1000, 5000, 0};

    Vec3d const accel = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(accel.y, 0.0, 1e-9);
}

// --- Jump ---

TEST(JumpImpulseTest, NoDirectionIsPurelyPerpendicular) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};

    Vec3d const impulse = jumpImpulse(suit, normal, Vec3d{});

    EXPECT_NEAR(impulse.x, 0.0, 1e-9);
    EXPECT_NEAR(impulse.y, 0.0, 1e-9);
    EXPECT_NEAR(impulse.z, suit.jumpImpulseMmPerSecond(), 1e-6);
}

TEST(JumpImpulseTest, DirectionAddsIndependentHorizontalComponent) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};
    Vec3d const direction{1, 0, 0};

    Vec3d const impulse = jumpImpulse(suit, normal, direction);

    EXPECT_NEAR(impulse.x, suit.jumpDirectionalBoostMmPerSecond(), 1e-6);
    EXPECT_NEAR(impulse.z, suit.jumpImpulseMmPerSecond(), 1e-6);
}

TEST(JumpImpulseTest, DirectionMagnitudeDoesNotMatter) {
    LightSuit const suit;
    Vec3d const normal{0, 0, 1};

    Vec3d const from_unit = jumpImpulse(suit, normal, Vec3d{1, 0, 0});
    Vec3d const from_scaled = jumpImpulse(suit, normal, Vec3d{50.0, 0, 0});

    EXPECT_NEAR(from_unit.x, from_scaled.x, 1e-6);
    EXPECT_NEAR(from_unit.z, from_scaled.z, 1e-6);
}

TEST(JumpImpulseTest, OnASlopeForwardJumpGoesFurtherThanBackward) {
    LightSuit const suit;
    // A slope leaning so its normal has a positive-x lean.
    Vec3d const normal = normalized(Vec3d{0.3, 0.0, 1.0});

    Vec3d const forward = jumpImpulse(suit, normal, Vec3d{1, 0, 0});
    Vec3d const backward = jumpImpulse(suit, normal, Vec3d{-1, 0, 0});

    EXPECT_GT(forward.x, backward.x);
    EXPECT_GT(length(forward), length(backward));
}

}  // namespace fpsz
