/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/flag_standing_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"

// The standing/settled flag pose (flagPoseAt), moved from animation/flag_pose_test.cc.
namespace unbound {
namespace {

double magnitude3(Vec3<double> const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// --- flagPoseAt ---

TEST(FlagPoseAtTest, PoleSpansExactlyThePoleHeightAlongWorldUp) {
    Vec3<double> const base{1000.0, -2000.0, 300.0};
    FlagPose const pose = flagPoseAt(base);

    EXPECT_DOUBLE_EQ(pose.pole_bottom.x, base.x);
    EXPECT_DOUBLE_EQ(pose.pole_bottom.y, base.y);
    EXPECT_DOUBLE_EQ(pose.pole_bottom.z, base.z);
    EXPECT_DOUBLE_EQ(pose.pole_top.x - pose.pole_bottom.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.pole_top.y - pose.pole_bottom.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.pole_top.z - pose.pole_bottom.z, toMillimetersF64(k_flag_pole_height_mm));
}

TEST(FlagPoseAtTest, TbarAxisIsWorldPlusX) {
    FlagPose const pose = flagPoseAt(Vec3<double>{0.0, 0.0, 0.0});
    EXPECT_DOUBLE_EQ(pose.tbar_axis.x, 1.0);
    EXPECT_DOUBLE_EQ(pose.tbar_axis.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.tbar_axis.z, 0.0);
}

TEST(FlagPoseAtTest, PatchCenterIsCenteredOnThePoleHalfAPatchBelowTheTop) {
    Vec3<double> const base{0.0, 0.0, 0.0};
    FlagPose const pose = flagPoseAt(base);
    double const half_patch = toMillimetersF64(k_flag_patch_mm) / 2.0;

    EXPECT_DOUBLE_EQ(pose.patch_center.x, pose.pole_top.x);
    EXPECT_DOUBLE_EQ(pose.patch_center.y, pose.pole_top.y);
    EXPECT_DOUBLE_EQ(pose.patch_center.z, pose.pole_top.z - half_patch);
}

TEST(FlagPoseAtTest, PatchNormalIsUnitAndPerpendicularToTbarAxisAndUp) {
    FlagPose const pose = flagPoseAt(Vec3<double>{0.0, 0.0, 0.0});
    EXPECT_NEAR(magnitude3(pose.patch_normal), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.patch_normal, pose.tbar_axis), 0.0, 1e-9);
    Vec3<double> const up{0.0, 0.0, 1.0};
    EXPECT_NEAR(dot(pose.patch_normal, up), 0.0, 1e-9);
}

}  // namespace
}  // namespace unbound
