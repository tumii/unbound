#include "src/fpsz/physics/movement.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

double Length(const Vec3d& v) { return std::sqrt(Dot(v, v)); }

}  // namespace

// --- GroundModeAccel: walking, standing, stiction ---

TEST(GroundModeAccelTest, NoDirectionFastSpeedIsPlainFriction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{5000, 0, 0};  // 5 m/s, above the stiction threshold

    const Vec3d accel = GroundModeAccel(velocity, normal, Vec3d{});

    const Vec3d expected = velocity * (-kGroundFrictionCoeff);
    EXPECT_NEAR(accel.x, expected.x, 1e-6);
    EXPECT_NEAR(accel.y, expected.y, 1e-6);
    EXPECT_NEAR(accel.z, expected.z, 1e-6);
}

TEST(GroundModeAccelTest, NoDirectionSlowSpeedAddsStiction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{1000, 0, 0};  // 1 m/s, below the 3 m/s stiction threshold

    const Vec3d accel = GroundModeAccel(velocity, normal, Vec3d{});

    const double plain_friction = kGroundFrictionCoeff * 1000.0;
    const double extra = kStictionMaxDecelMmPerSecond2 * (1.0 - 1000.0 / kStictionSpeedMmPerSecond);
    EXPECT_NEAR(accel.x, -(plain_friction + extra), 1e-6);
}

TEST(GroundModeAccelTest, SuppressStictionLeavesOnlyPlainFriction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{1000, 0, 0};  // 1 m/s, below the stiction threshold

    const Vec3d accel = GroundModeAccel(velocity, normal, Vec3d{}, /*suppress_stiction=*/true);

    EXPECT_NEAR(accel.x, -kGroundFrictionCoeff * 1000.0, 1e-6);
}

TEST(GroundModeAccelTest, DecelerationNeverOvershootsPastZeroInOneTick) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{50, 0, 0};  // tiny residual creep

    const Vec3d accel = GroundModeAccel(velocity, normal, Vec3d{});
    const double new_vx = velocity.x + accel.x * kPhysicsTickSeconds;

    EXPECT_GE(new_vx, 0.0) << "decel overshot past zero into the opposite direction";
}

TEST(GroundModeAccelTest, NeverIncludesDriveEvenWithDirectionHeld) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    // At rest, with a direction held: friction has nothing to oppose
    // (tangential_speed is 0) and drive moved out to WalkDriveAccel, so
    // this should be exactly zero -- not kRunAccelMmPerSecond2.
    const Vec3d accel = GroundModeAccel(Vec3d{}, normal, direction);

    EXPECT_NEAR(Length(accel), 0.0, 1e-9);
}

// --- WalkDriveAccel: full strength below kSkiMinSpeedMmPerSecond,
// fading to zero by kRunTopSpeedMmPerSecond, independent of ground/ski
// friction mode -- see movement.hpp's doc comment for why. ---

TEST(WalkDriveAccelTest, ZeroWhenNoDirectionHeld) {
    const Vec3d normal{0, 0, 1};

    const Vec3d accel = WalkDriveAccel(Vec3d{}, normal, Vec3d{});

    EXPECT_NEAR(Length(accel), 0.0, 1e-9);
}

TEST(WalkDriveAccelTest, FullStrengthBelowSkiThreshold) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const Vec3d velocity{kSkiMinSpeedMmPerSecond - 1.0, 0, 0};

    const Vec3d accel = WalkDriveAccel(velocity, normal, direction);

    EXPECT_NEAR(accel.x, kRunAccelMmPerSecond2, 1e-3);
    EXPECT_NEAR(accel.y, 0.0, 1e-6);
    EXPECT_NEAR(accel.z, 0.0, 1e-6);
}

TEST(WalkDriveAccelTest, FollowsSlopeTangent) {
    // A slope tilted in x: the drive direction should pick up a z-tilt
    // to climb/descend, not stay purely horizontal.
    const Vec3d normal = Normalized(Vec3d{-0.3, 0.0, 1.0});
    const Vec3d direction{1, 0, 0};

    const Vec3d accel = WalkDriveAccel(Vec3d{}, normal, direction);

    EXPECT_GT(accel.x, 0.0);
    EXPECT_GT(accel.z, 0.0);  // climbing uphill in +x
    EXPECT_NEAR(Dot(accel, normal), 0.0, 1e-6);  // stays in the tangent plane
}

TEST(WalkDriveAccelTest, RampsLinearlyBetweenThresholds) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const double midpoint = (kSkiMinSpeedMmPerSecond + kRunTopSpeedMmPerSecond) / 2.0;

    const Vec3d accel = WalkDriveAccel(Vec3d{midpoint, 0, 0}, normal, direction);

    EXPECT_NEAR(accel.x, kRunAccelMmPerSecond2 / 2.0, 1e-3);
}

TEST(WalkDriveAccelTest, ZeroAtAndAboveTopSpeed) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    const Vec3d accel = WalkDriveAccel(Vec3d{kRunTopSpeedMmPerSecond + 500.0, 0, 0}, normal,
                                       direction);

    EXPECT_NEAR(Length(accel), 0.0, 1e-9);
}

// --- Ski modes ---

TEST(SkiOmnidirectionalAccelTest, OpposesTangentialVelocityWeakly) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{4000, 3000, 200};  // mostly tangential, small normal component

    const Vec3d accel = SkiOmnidirectionalAccel(velocity, normal);

    const Vec3d tangential{4000, 3000, 0};  // normal component (z) excluded
    const Vec3d expected = tangential * (-kSkiFrictionCoeff);
    EXPECT_NEAR(accel.x, expected.x, 1e-6);
    EXPECT_NEAR(accel.y, expected.y, 1e-6);
    EXPECT_NEAR(accel.z, expected.z, 1e-6);
}

TEST(SkiDirectionalAccelTest, MatchesOmnidirectionalWhenAlreadyAlongDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const Vec3d velocity{4000, 0, 0};  // already purely along `direction`

    const Vec3d omni = SkiOmnidirectionalAccel(velocity, normal);
    const Vec3d directional = SkiDirectionalAccel(velocity, normal, direction);

    EXPECT_NEAR(directional.x, omni.x, 1e-6);
    EXPECT_NEAR(directional.y, omni.y, 1e-6);
    EXPECT_NEAR(directional.z, omni.z, 1e-6);
}

TEST(SkiDirectionalAccelTest, NeverProducesAccelPerpendicularToDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    // Velocity with a large component perpendicular to `direction`.
    const Vec3d velocity{1000, 5000, 0};

    const Vec3d accel = SkiDirectionalAccel(velocity, normal, direction);

    EXPECT_NEAR(accel.y, 0.0, 1e-9);
}

// --- Jump ---

TEST(JumpImpulseTest, NoDirectionIsPurelyPerpendicular) {
    const Vec3d normal{0, 0, 1};

    const Vec3d impulse = JumpImpulse(normal, Vec3d{});

    EXPECT_NEAR(impulse.x, 0.0, 1e-9);
    EXPECT_NEAR(impulse.y, 0.0, 1e-9);
    EXPECT_NEAR(impulse.z, kJumpImpulseMmPerSecond, 1e-6);
}

TEST(JumpImpulseTest, DirectionAddsIndependentHorizontalComponent) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    const Vec3d impulse = JumpImpulse(normal, direction);

    EXPECT_NEAR(impulse.x, kJumpDirectionalBoostMmPerSecond, 1e-6);
    EXPECT_NEAR(impulse.z, kJumpImpulseMmPerSecond, 1e-6);
}

TEST(JumpImpulseTest, DirectionMagnitudeDoesNotMatter) {
    const Vec3d normal{0, 0, 1};

    const Vec3d from_unit = JumpImpulse(normal, Vec3d{1, 0, 0});
    const Vec3d from_scaled = JumpImpulse(normal, Vec3d{50.0, 0, 0});

    EXPECT_NEAR(from_unit.x, from_scaled.x, 1e-6);
    EXPECT_NEAR(from_unit.z, from_scaled.z, 1e-6);
}

TEST(JumpImpulseTest, OnASlopeForwardJumpGoesFurtherThanBackward) {
    // A slope leaning so its normal has a positive-x lean.
    const Vec3d normal = Normalized(Vec3d{0.3, 0.0, 1.0});

    const Vec3d forward = JumpImpulse(normal, Vec3d{1, 0, 0});
    const Vec3d backward = JumpImpulse(normal, Vec3d{-1, 0, 0});

    EXPECT_GT(forward.x, backward.x);
    EXPECT_GT(Length(forward), Length(backward));
}

}  // namespace fpsz
