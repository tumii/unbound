#include "src/fpsz/physics/movement.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/fpsz/physics/constants.hpp"

namespace fpsz {
namespace {

double length(const Vec3d& v) { return std::sqrt(dot(v, v)); }

}  // namespace

// --- groundModeAccel: walking, standing, stiction ---

TEST(GroundModeAccelTest, NoDirectionFastSpeedIsPlainFriction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{5000, 0, 0};  // 5 m/s, above the stiction threshold

    const Vec3d accel = groundModeAccel(velocity, normal, Vec3d{});

    const Vec3d expected = velocity * (-k_ground_friction_coeff);
    EXPECT_NEAR(accel.m_x, expected.m_x, 1e-6);
    EXPECT_NEAR(accel.m_y, expected.m_y, 1e-6);
    EXPECT_NEAR(accel.m_z, expected.m_z, 1e-6);
}

TEST(GroundModeAccelTest, NoDirectionSlowSpeedAddsStiction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{1000, 0, 0};  // 1 m/s, below the 3 m/s stiction threshold

    const Vec3d accel = groundModeAccel(velocity, normal, Vec3d{});

    const double plain_friction = k_ground_friction_coeff * 1000.0;
    const double extra =
        k_stiction_max_decel_mm_per_second2 * (1.0 - 1000.0 / k_stiction_speed_mm_per_second);
    EXPECT_NEAR(accel.m_x, -(plain_friction + extra), 1e-6);
}

TEST(GroundModeAccelTest, SuppressStictionLeavesOnlyPlainFriction) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{1000, 0, 0};  // 1 m/s, below the stiction threshold

    const Vec3d accel = groundModeAccel(velocity, normal, Vec3d{}, /*suppress_stiction=*/true);

    EXPECT_NEAR(accel.m_x, -k_ground_friction_coeff * 1000.0, 1e-6);
}

TEST(GroundModeAccelTest, DecelerationNeverOvershootsPastZeroInOneTick) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{50, 0, 0};  // tiny residual creep

    const Vec3d accel = groundModeAccel(velocity, normal, Vec3d{});
    const double new_vx = velocity.m_x + accel.m_x * k_physics_tick_seconds;

    EXPECT_GE(new_vx, 0.0) << "decel overshot past zero into the opposite direction";
}

TEST(GroundModeAccelTest, NeverIncludesDriveEvenWithDirectionHeld) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    // At rest, with a direction held: friction has nothing to oppose
    // (tangential_speed is 0) and drive moved out to walkDriveAccel, so
    // this should be exactly zero -- not k_run_accel_mm_per_second2.
    const Vec3d accel = groundModeAccel(Vec3d{}, normal, direction);

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

// --- walkDriveAccel: full strength below k_ski_min_speed_mm_per_second,
// fading to zero by k_run_top_speed_mm_per_second, independent of ground/ski
// friction mode -- see movement.hpp's doc comment for why. ---

TEST(WalkDriveAccelTest, ZeroWhenNoDirectionHeld) {
    const Vec3d normal{0, 0, 1};

    const Vec3d accel = walkDriveAccel(Vec3d{}, normal, Vec3d{});

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

TEST(WalkDriveAccelTest, FullStrengthBelowSkiThreshold) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const Vec3d velocity{k_ski_min_speed_mm_per_second - 1.0, 0, 0};

    const Vec3d accel = walkDriveAccel(velocity, normal, direction);

    EXPECT_NEAR(accel.m_x, k_run_accel_mm_per_second2, 1e-3);
    EXPECT_NEAR(accel.m_y, 0.0, 1e-6);
    EXPECT_NEAR(accel.m_z, 0.0, 1e-6);
}

TEST(WalkDriveAccelTest, FollowsSlopeTangent) {
    // A slope tilted in x: the drive direction should pick up a z-tilt
    // to climb/descend, not stay purely horizontal.
    const Vec3d normal = normalized(Vec3d{-0.3, 0.0, 1.0});
    const Vec3d direction{1, 0, 0};

    const Vec3d accel = walkDriveAccel(Vec3d{}, normal, direction);

    EXPECT_GT(accel.m_x, 0.0);
    EXPECT_GT(accel.m_z, 0.0);                   // climbing uphill in +x
    EXPECT_NEAR(dot(accel, normal), 0.0, 1e-6);  // stays in the tangent plane
}

TEST(WalkDriveAccelTest, RampsLinearlyBetweenThresholds) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const double midpoint = (k_ski_min_speed_mm_per_second + k_run_top_speed_mm_per_second) / 2.0;

    const Vec3d accel = walkDriveAccel(Vec3d{midpoint, 0, 0}, normal, direction);

    EXPECT_NEAR(accel.m_x, k_run_accel_mm_per_second2 / 2.0, 1e-3);
}

TEST(WalkDriveAccelTest, ZeroAtAndAboveTopSpeed) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    const Vec3d accel =
        walkDriveAccel(Vec3d{k_run_top_speed_mm_per_second + 500.0, 0, 0}, normal, direction);

    EXPECT_NEAR(length(accel), 0.0, 1e-9);
}

// --- Ski modes ---

TEST(SkiOmnidirectionalAccelTest, OpposesTangentialVelocityWeakly) {
    const Vec3d normal{0, 0, 1};
    const Vec3d velocity{4000, 3000, 200};  // mostly tangential, small normal component

    const Vec3d accel = skiOmnidirectionalAccel(velocity, normal);

    const Vec3d tangential{4000, 3000, 0};  // normal component (z) excluded
    const Vec3d expected = tangential * (-k_ski_friction_coeff);
    EXPECT_NEAR(accel.m_x, expected.m_x, 1e-6);
    EXPECT_NEAR(accel.m_y, expected.m_y, 1e-6);
    EXPECT_NEAR(accel.m_z, expected.m_z, 1e-6);
}

TEST(SkiDirectionalAccelTest, MatchesOmnidirectionalWhenAlreadyAlongDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    const Vec3d velocity{4000, 0, 0};  // already purely along `direction`

    const Vec3d omni = skiOmnidirectionalAccel(velocity, normal);
    const Vec3d directional = skiDirectionalAccel(velocity, normal, direction);

    EXPECT_NEAR(directional.m_x, omni.m_x, 1e-6);
    EXPECT_NEAR(directional.m_y, omni.m_y, 1e-6);
    EXPECT_NEAR(directional.m_z, omni.m_z, 1e-6);
}

TEST(SkiDirectionalAccelTest, NeverProducesAccelPerpendicularToDirection) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};
    // Velocity with a large component perpendicular to `direction`.
    const Vec3d velocity{1000, 5000, 0};

    const Vec3d accel = skiDirectionalAccel(velocity, normal, direction);

    EXPECT_NEAR(accel.m_y, 0.0, 1e-9);
}

// --- Jump ---

TEST(JumpImpulseTest, NoDirectionIsPurelyPerpendicular) {
    const Vec3d normal{0, 0, 1};

    const Vec3d impulse = jumpImpulse(normal, Vec3d{});

    EXPECT_NEAR(impulse.m_x, 0.0, 1e-9);
    EXPECT_NEAR(impulse.m_y, 0.0, 1e-9);
    EXPECT_NEAR(impulse.m_z, k_jump_impulse_mm_per_second, 1e-6);
}

TEST(JumpImpulseTest, DirectionAddsIndependentHorizontalComponent) {
    const Vec3d normal{0, 0, 1};
    const Vec3d direction{1, 0, 0};

    const Vec3d impulse = jumpImpulse(normal, direction);

    EXPECT_NEAR(impulse.m_x, k_jump_directional_boost_mm_per_second, 1e-6);
    EXPECT_NEAR(impulse.m_z, k_jump_impulse_mm_per_second, 1e-6);
}

TEST(JumpImpulseTest, DirectionMagnitudeDoesNotMatter) {
    const Vec3d normal{0, 0, 1};

    const Vec3d from_unit = jumpImpulse(normal, Vec3d{1, 0, 0});
    const Vec3d from_scaled = jumpImpulse(normal, Vec3d{50.0, 0, 0});

    EXPECT_NEAR(from_unit.m_x, from_scaled.m_x, 1e-6);
    EXPECT_NEAR(from_unit.m_z, from_scaled.m_z, 1e-6);
}

TEST(JumpImpulseTest, OnASlopeForwardJumpGoesFurtherThanBackward) {
    // A slope leaning so its normal has a positive-x lean.
    const Vec3d normal = normalized(Vec3d{0.3, 0.0, 1.0});

    const Vec3d forward = jumpImpulse(normal, Vec3d{1, 0, 0});
    const Vec3d backward = jumpImpulse(normal, Vec3d{-1, 0, 0});

    EXPECT_GT(forward.m_x, backward.m_x);
    EXPECT_GT(length(forward), length(backward));
}

}  // namespace fpsz
