/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/look_at.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

namespace {

using unbound::CameraPose;
using unbound::k_camera_pitch_limit_rad;
using unbound::Vec3d;
using unbound::render::bodyFramePoint;
using unbound::render::lookAtCameraPose;

constexpr double k_eps = 1e-9;
constexpr double k_pi = std::numbers::pi;

void expectVecNear(Vec3d const& expected, Vec3d const& actual) {
    EXPECT_NEAR(expected.x, actual.x, k_eps);
    EXPECT_NEAR(expected.y, actual.y, k_eps);
    EXPECT_NEAR(expected.z, actual.z, k_eps);
}

Vec3d const k_origin{100.0, -200.0, 300.0};

// -- bodyFramePoint --------------------------------------------------------------------------

TEST(BodyFramePointTest, AtYawZeroRightIsMinusYForwardIsPlusXUpIsPlusZ) {
    expectVecNear(k_origin + Vec3d{0.0, -1.0, 0.0}, bodyFramePoint(k_origin, 0.0, {1.0, 0.0, 0.0}));
    expectVecNear(k_origin + Vec3d{1.0, 0.0, 0.0}, bodyFramePoint(k_origin, 0.0, {0.0, 1.0, 0.0}));
    expectVecNear(k_origin + Vec3d{0.0, 0.0, 1.0}, bodyFramePoint(k_origin, 0.0, {0.0, 0.0, 1.0}));
}

TEST(BodyFramePointTest, AtYawHalfPiRightIsPlusXForwardIsPlusY) {
    double const yaw = k_pi / 2.0;
    expectVecNear(k_origin + Vec3d{1.0, 0.0, 0.0}, bodyFramePoint(k_origin, yaw, {1.0, 0.0, 0.0}));
    expectVecNear(k_origin + Vec3d{0.0, 1.0, 0.0}, bodyFramePoint(k_origin, yaw, {0.0, 1.0, 0.0}));
    expectVecNear(k_origin + Vec3d{0.0, 0.0, 1.0}, bodyFramePoint(k_origin, yaw, {0.0, 0.0, 1.0}));
}

TEST(BodyFramePointTest, AGeneralYawKeepsRightAndForwardOrthonormalAndLevel) {
    for (double const yaw : {0.3, 1.7, -2.4, 7.0}) {
        Vec3d const right = bodyFramePoint(k_origin, yaw, {1.0, 0.0, 0.0}) - k_origin;
        Vec3d const forward = bodyFramePoint(k_origin, yaw, {0.0, 1.0, 0.0}) - k_origin;
        EXPECT_NEAR(dot(right, right), 1.0, k_eps) << yaw;
        EXPECT_NEAR(dot(forward, forward), 1.0, k_eps) << yaw;
        EXPECT_NEAR(dot(right, forward), 0.0, k_eps) << yaw;
        EXPECT_NEAR(right.z, 0.0, k_eps) << yaw;
        EXPECT_NEAR(forward.z, 0.0, k_eps) << yaw;
        EXPECT_NEAR(forward.x, std::cos(yaw), k_eps) << yaw;
        EXPECT_NEAR(forward.y, std::sin(yaw), k_eps) << yaw;
    }
}

TEST(BodyFramePointTest, UpNeverDependsOnYaw) {
    for (double const yaw : {0.0, 0.9, k_pi, -1.3}) {
        expectVecNear(k_origin + Vec3d{0.0, 0.0, 250.0},
                      bodyFramePoint(k_origin, yaw, {0.0, 0.0, 250.0}));
    }
}

TEST(BodyFramePointTest, AZeroOffsetReturnsTheOrigin) {
    for (double const yaw : {0.0, 1.1, -3.0}) {
        expectVecNear(k_origin, bodyFramePoint(k_origin, yaw, {0.0, 0.0, 0.0}));
    }
}

// -- lookAtCameraPose ------------------------------------------------------------------------

TEST(LookAtCameraPoseTest, TargetStraightAheadAlongPlusXIsYawZeroPitchZero) {
    std::optional<CameraPose> const pose = lookAtCameraPose(k_origin, k_origin + Vec3d{500, 0, 0});
    ASSERT_TRUE(pose.has_value());
    expectVecNear(k_origin, pose->position_mm);
    EXPECT_NEAR(pose->yaw_rad, 0.0, k_eps);
    EXPECT_NEAR(pose->pitch_rad, 0.0, k_eps);
}

TEST(LookAtCameraPoseTest, TargetAlongPlusYIsYawHalfPi) {
    std::optional<CameraPose> const pose = lookAtCameraPose(k_origin, k_origin + Vec3d{0, 500, 0});
    ASSERT_TRUE(pose.has_value());
    EXPECT_NEAR(pose->yaw_rad, k_pi / 2.0, k_eps);
    EXPECT_NEAR(pose->pitch_rad, 0.0, k_eps);
}

TEST(LookAtCameraPoseTest, TargetBehindIsYawPlusOrMinusPi) {
    std::optional<CameraPose> const pose = lookAtCameraPose(k_origin, k_origin + Vec3d{-500, 0, 0});
    ASSERT_TRUE(pose.has_value());
    EXPECT_NEAR(std::abs(pose->yaw_rad), k_pi, k_eps);
    EXPECT_NEAR(pose->pitch_rad, 0.0, k_eps);
}

TEST(LookAtCameraPoseTest, TargetAboveAheadPitchesUpByTheElevationAngle) {
    std::optional<CameraPose> const pose =
        lookAtCameraPose(k_origin, k_origin + Vec3d{300, 400, 200});
    ASSERT_TRUE(pose.has_value());
    EXPECT_NEAR(pose->yaw_rad, std::atan2(400.0, 300.0), k_eps);
    EXPECT_NEAR(pose->pitch_rad, std::atan2(200.0, 500.0), k_eps);
}

TEST(LookAtCameraPoseTest, StraightUpAndDownGiveYawZeroAndTheClampedPitch) {
    std::optional<CameraPose> const up = lookAtCameraPose(k_origin, k_origin + Vec3d{0, 0, 800});
    ASSERT_TRUE(up.has_value());
    EXPECT_NEAR(up->yaw_rad, 0.0, k_eps);
    EXPECT_NEAR(up->pitch_rad, k_camera_pitch_limit_rad, k_eps);
    std::optional<CameraPose> const down = lookAtCameraPose(k_origin, k_origin + Vec3d{0, 0, -800});
    ASSERT_TRUE(down.has_value());
    EXPECT_NEAR(down->yaw_rad, 0.0, k_eps);
    EXPECT_NEAR(down->pitch_rad, -k_camera_pitch_limit_rad, k_eps);
}

TEST(LookAtCameraPoseTest, PointsLessThanOneMillimetreApartHaveNoPose) {
    EXPECT_FALSE(lookAtCameraPose(k_origin, k_origin).has_value());
    EXPECT_FALSE(lookAtCameraPose(k_origin, k_origin + Vec3d{0.5, 0.5, 0.5}).has_value());
}

TEST(LookAtCameraPoseTest, PointsExactlyOneMillimetreApartHaveAPose) {
    EXPECT_TRUE(lookAtCameraPose(k_origin, k_origin + Vec3d{1.0, 0.0, 0.0}).has_value());
    EXPECT_TRUE(lookAtCameraPose(k_origin, k_origin + Vec3d{0.0, 0.0, -1.0}).has_value());
}

}  // namespace
