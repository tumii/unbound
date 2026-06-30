#include "src/fpsz/physics/movement.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {
namespace {

// The movement helpers are fully dimensioned now (velocity -> Vec3<Speed>,
// normals/directions -> Vec3<double>, accelerations -> Vec3<Acceleration>),
// so these tiny builders/unwrappers keep the assertions readable: construct
// typed inputs from raw mm-based numbers, and read typed results back out in
// the same mm/s, mm/s^2, 1/s units the expectations are written in.
Vec3<Speed> vel(double x, double y, double z) { return {x * mm / s, y * mm / s, z * mm / s}; }
Vec3<double> dir(double x, double y, double z) { return {x, y, z}; }
double inMmPerS(Speed v) { return v.numerical_value_in(mm / s); }
double inMmPerS2(Acceleration a) { return a.numerical_value_in(mm / (s * s)); }
double perSecond(PerSecondF64 c) { return c.numerical_value_in(mp_units::one / s); }
double accelLen(Vec3<Acceleration> const& a) {
    return magnitude(a).numerical_value_in(mm / (s * s));
}
double speedLen(Vec3<Speed> const& v) { return magnitude(v).numerical_value_in(mm / s); }

}  // namespace

// All tests here exercise LightSuit -- its numbers are exactly this
// prototype's original (pre-suit-refactor) ego constants, so the
// expected values below are unchanged from before suits existed.

// --- groundModeAccel: walking, standing, stiction ---

TEST(GroundModeAccelTest, NoDirectionFastSpeedIsPlainFriction) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(5000, 0, 0);  // 5 m/s, above the stiction threshold

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});

    double const coeff = perSecond(suit.groundFrictionCoeff());
    EXPECT_NEAR(inMmPerS2(accel.x), 5000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.y), 0.0, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.z), 0.0, 1e-6);
}

TEST(GroundModeAccelTest, NoDirectionSlowSpeedAddsStiction) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(1000, 0, 0);  // 1 m/s, below the 3 m/s stiction threshold

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});

    double const plain_friction = perSecond(suit.groundFrictionCoeff()) * 1000.0;
    double const extra = k_stiction_max_decel_mm_per_second2.numerical_value_in(mm / (s * s)) *
                         (1.0 - 1000.0 / k_stiction_speed_mm_per_second.numerical_value_in(mm / s));
    EXPECT_NEAR(inMmPerS2(accel.x), -(plain_friction + extra), 1e-6);
}

TEST(GroundModeAccelTest, SuppressStictionLeavesOnlyPlainFriction) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(1000, 0, 0);  // 1 m/s, below the stiction threshold

    Vec3<Acceleration> const accel =
        groundModeAccel(suit, velocity, normal, Vec3<double>{}, /*suppress_stiction=*/true);

    EXPECT_NEAR(inMmPerS2(accel.x), -perSecond(suit.groundFrictionCoeff()) * 1000.0, 1e-6);
}

TEST(GroundModeAccelTest, DecelerationNeverOvershootsPastZeroInOneTick) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(50, 0, 0);  // tiny residual creep

    Vec3<Acceleration> const accel = groundModeAccel(suit, velocity, normal, Vec3<double>{});
    double const new_vx = 50.0 + inMmPerS2(accel.x) * k_physics_tick_seconds.numerical_value_in(s);

    EXPECT_GE(new_vx, 0.0) << "decel overshot past zero into the opposite direction";
}

TEST(GroundModeAccelTest, NeverIncludesDriveEvenWithDirectionHeld) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    // At rest, with a direction held: friction has nothing to oppose
    // (tangential_speed is 0) and drive moved out to walkDriveAccel, so
    // this should be exactly zero -- not suit.runAccelMmPerSecond2().
    Vec3<Acceleration> const accel = groundModeAccel(suit, Vec3<Speed>{}, normal, direction);

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

// --- walkDriveAccel: full strength below suit.skiMinSpeed(),
// fading to zero by suit.runTopSpeed(), independent of
// ground/ski friction mode -- see movement.hpp's doc comment for why. ---

TEST(WalkDriveAccelTest, ZeroWhenNoDirectionHeld) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, Vec3<Speed>{}, normal, Vec3<double>{});

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

TEST(WalkDriveAccelTest, FullStrengthBelowSkiThreshold) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(suit.skiMinSpeed().numerical_value_in(mm / s) - 1.0, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS2(accel.x), suit.runAccelMmPerSecond2().numerical_value_in(mm / (s * s)),
                1e-3);
    EXPECT_NEAR(inMmPerS2(accel.y), 0.0, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.z), 0.0, 1e-6);
}

TEST(WalkDriveAccelTest, FollowsSlopeTangent) {
    LightSuit const suit;
    // A slope tilted in x: the drive direction should pick up a z-tilt
    // to climb/descend, not stay purely horizontal.
    Vec3<double> const normal = normalized(Vec3<double>{-0.3, 0.0, 1.0});
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, Vec3<Speed>{}, normal, direction);

    EXPECT_GT(inMmPerS2(accel.x), 0.0);
    EXPECT_GT(inMmPerS2(accel.z), 0.0);  // climbing uphill in +x
    EXPECT_NEAR(dot(accel, normal).numerical_value_in(mm / (s * s)), 0.0,
                1e-6);  // stays in the tangent plane
}

TEST(WalkDriveAccelTest, RampsLinearlyBetweenThresholds) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    double const midpoint =
        ((suit.skiMinSpeed() + suit.runTopSpeed()) / 2.0).numerical_value_in(mm / s);

    Vec3<Acceleration> const accel = walkDriveAccel(suit, vel(midpoint, 0, 0), normal, direction);

    EXPECT_NEAR(inMmPerS2(accel.x),
                suit.runAccelMmPerSecond2().numerical_value_in(mm / (s * s)) / 2.0, 1e-3);
}

TEST(WalkDriveAccelTest, ZeroAtAndAboveTopSpeed) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Acceleration> const accel = walkDriveAccel(
        suit, vel(suit.runTopSpeed().numerical_value_in(mm / s) + 500.0, 0, 0), normal, direction);

    EXPECT_NEAR(accelLen(accel), 0.0, 1e-9);
}

// --- Ski modes ---

TEST(SkiOmnidirectionalAccelTest, OpposesTangentialVelocityWeakly) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<Speed> const velocity = vel(4000, 3000, 200);  // mostly tangential, small normal component

    Vec3<Acceleration> const accel = skiOmnidirectionalAccel(suit, velocity, normal);

    double const coeff = perSecond(suit.skiFrictionCoeff());  // normal component (z) excluded
    EXPECT_NEAR(inMmPerS2(accel.x), 4000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.y), 3000.0 * -coeff, 1e-6);
    EXPECT_NEAR(inMmPerS2(accel.z), 0.0, 1e-6);
}

TEST(SkiDirectionalAccelTest, MatchesOmnidirectionalWhenAlreadyAlongDirection) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    Vec3<Speed> const velocity = vel(4000, 0, 0);  // already purely along `direction`

    Vec3<Acceleration> const omni = skiOmnidirectionalAccel(suit, velocity, normal);
    Vec3<Acceleration> const directional = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS2(directional.x), inMmPerS2(omni.x), 1e-6);
    EXPECT_NEAR(inMmPerS2(directional.y), inMmPerS2(omni.y), 1e-6);
    EXPECT_NEAR(inMmPerS2(directional.z), inMmPerS2(omni.z), 1e-6);
}

TEST(SkiDirectionalAccelTest, NeverProducesAccelPerpendicularToDirection) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);
    // Velocity with a large component perpendicular to `direction`.
    Vec3<Speed> const velocity = vel(1000, 5000, 0);

    Vec3<Acceleration> const accel = skiDirectionalAccel(suit, velocity, normal, direction);

    EXPECT_NEAR(inMmPerS2(accel.y), 0.0, 1e-9);
}

// --- Jump ---

TEST(JumpImpulseTest, NoDirectionIsPurelyPerpendicular) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Speed> const impulse = jumpImpulse(suit, normal, Vec3<double>{});

    EXPECT_NEAR(inMmPerS(impulse.x), 0.0, 1e-9);
    EXPECT_NEAR(inMmPerS(impulse.y), 0.0, 1e-9);
    EXPECT_NEAR(inMmPerS(impulse.z), suit.jumpImpulseMmPerSecond().numerical_value_in(mm / s),
                1e-6);
}

TEST(JumpImpulseTest, DirectionAddsIndependentHorizontalComponent) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);
    Vec3<double> const direction = dir(1, 0, 0);

    Vec3<Speed> const impulse = jumpImpulse(suit, normal, direction);

    EXPECT_NEAR(inMmPerS(impulse.x),
                suit.jumpDirectionalBoostMmPerSecond().numerical_value_in(mm / s), 1e-6);
    EXPECT_NEAR(inMmPerS(impulse.z), suit.jumpImpulseMmPerSecond().numerical_value_in(mm / s),
                1e-6);
}

TEST(JumpImpulseTest, DirectionMagnitudeDoesNotMatter) {
    LightSuit const suit;
    Vec3<double> const normal = dir(0, 0, 1);

    Vec3<Speed> const from_unit = jumpImpulse(suit, normal, dir(1, 0, 0));
    Vec3<Speed> const from_scaled = jumpImpulse(suit, normal, dir(50.0, 0, 0));

    EXPECT_NEAR(inMmPerS(from_unit.x), inMmPerS(from_scaled.x), 1e-6);
    EXPECT_NEAR(inMmPerS(from_unit.z), inMmPerS(from_scaled.z), 1e-6);
}

TEST(JumpImpulseTest, OnASlopeForwardJumpGoesFurtherThanBackward) {
    LightSuit const suit;
    // A slope leaning so its normal has a positive-x lean.
    Vec3<double> const normal = normalized(Vec3<double>{0.3, 0.0, 1.0});

    Vec3<Speed> const forward = jumpImpulse(suit, normal, dir(1, 0, 0));
    Vec3<Speed> const backward = jumpImpulse(suit, normal, dir(-1, 0, 0));

    EXPECT_GT(inMmPerS(forward.x), inMmPerS(backward.x));
    EXPECT_GT(speedLen(forward), speedLen(backward));
}

}  // namespace fpsz
