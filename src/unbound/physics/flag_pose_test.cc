#include "src/unbound/physics/flag_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

// PLAN-flag: physics/flag_pose.hpp's pure geometry -- flagPoseAt (standing/settled) and
// heldFlagPose (carried). See the plan's Test contract.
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

TEST(FlagPoseAtTest, PatchCenterHangsFromTheTbarsPlusAxisHalf) {
    Vec3<double> const base{0.0, 0.0, 0.0};
    FlagPose const pose = flagPoseAt(base);
    double const half_tbar = toMillimetersF64(k_flag_tbar_width_mm) / 2.0;
    double const half_patch = toMillimetersF64(k_flag_patch_mm) / 2.0;

    EXPECT_DOUBLE_EQ(pose.patch_center.x, pose.pole_top.x + half_tbar);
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

// --- heldFlagPose ---

// heldFlagPose's own doc (2026-09-12 art-critic fix: the anchor is ABSOLUTE, never suit-scaled,
// so the patch's on-screen size/framing never changes with the holder's suit): `pole_top =
// eyePoint(holder) + forward * k_flag_held_forward_mm + right * k_flag_held_right_mm + up *
// k_flag_held_up_mm` in the aim frame. For a LEVEL aim_dir the aim frame's own `up` is exactly
// world up and both `forward`/`right` are horizontal (aimBasis's own doc), which lets this check
// the three components (forward, the combined horizontal magnitude, vertical) without depending
// on `right`'s sign convention: the vertical offset from the eye is exactly the up term, the
// offset's component along aim_dir is exactly the forward term, and the offset's horizontal
// magnitude is exactly the forward/right pair's combined (orthogonal) length -- identically for
// every suit (checked here on a suit other than the default, k_medium).
TEST(HeldFlagPoseTest, PoleTopIsTheDocumentedEyeAnchoredAbsoluteOffsetForALevelAim) {
    PlayerState holder;
    holder.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    holder.suit_type = SuitType::k_medium;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};  // level, world +x

    FlagPose const pose = heldFlagPose(holder, aim_dir);
    Vec3<Length> const eye = eyePoint(holder);

    Vec3<double> const offset{pose.pole_top.x - eye.x.numerical_value_in(mm),
                              pose.pole_top.y - eye.y.numerical_value_in(mm),
                              pose.pole_top.z - eye.z.numerical_value_in(mm)};

    EXPECT_NEAR(offset.z, toMillimetersF64(k_flag_held_up_mm), 1e-6);
    double const along_aim = offset.x * aim_dir.x + offset.y * aim_dir.y + offset.z * aim_dir.z;
    EXPECT_NEAR(along_aim, toMillimetersF64(k_flag_held_forward_mm), 1e-6);
    double const horizontal_len = std::sqrt(offset.x * offset.x + offset.y * offset.y);
    double const expected_horizontal_len = std::hypot(toMillimetersF64(k_flag_held_forward_mm),
                                                      toMillimetersF64(k_flag_held_right_mm));
    EXPECT_NEAR(horizontal_len, expected_horizontal_len, 1e-6);
}

// The same absolute anchor, on the DEFAULT (light) suit -- must be numerically identical to the
// medium-suit case above (no suit scaling at all), and its pole tip stays at or above a light
// suit's own feet.
TEST(HeldFlagPoseTest, AbsoluteOffsetIsIdenticalOnALightSuitAndTheTipClearsTheFeet) {
    PlayerState holder;  // default suit_type is k_light
    holder.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const pose = heldFlagPose(holder, aim_dir);
    Vec3<Length> const eye = eyePoint(holder);
    double const offset_z = pose.pole_top.z - eye.z.numerical_value_in(mm);

    EXPECT_NEAR(offset_z, toMillimetersF64(k_flag_held_up_mm), 1e-6);
    EXPECT_GE(pose.pole_bottom.z, static_cast<double>(holder.position.z.numerical_value_in(mm)))
        << "the pole tip stays at or above the light suit's own feet";
}

TEST(HeldFlagPoseTest, PoleRunsStraightDownFromTheTopByThePoleHeight) {
    PlayerState holder;
    Vec3<double> const aim_dir{0.0, 1.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir);

    EXPECT_DOUBLE_EQ(pose.pole_top.x - pose.pole_bottom.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.pole_top.y - pose.pole_bottom.y, 0.0);
    EXPECT_NEAR(pose.pole_top.z - pose.pole_bottom.z, toMillimetersF64(k_flag_pole_height_mm),
                1e-6);
}

TEST(HeldFlagPoseTest, TbarAxisIsTheAimFramesHorizontalRightUnitAndPerpendicularToAim) {
    PlayerState holder;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};  // level aim: right should be world +y or -y
    FlagPose const pose = heldFlagPose(holder, aim_dir);

    EXPECT_NEAR(magnitude3(pose.tbar_axis), 1.0, 1e-9);
    EXPECT_NEAR(pose.tbar_axis.z, 0.0, 1e-9) << "the T-bar stays horizontal";
    EXPECT_NEAR(dot(pose.tbar_axis, aim_dir), 0.0, 1e-9)
        << "the T-bar is perpendicular to the aim's own horizontal forward";
}

// The patch hangs on the T-bar's own +axis half, so its center sits on the same side as
// tbar_axis itself relative to the pole -- what puts the patch on the right of the aim in
// first person (positive dot with the aim frame's right, which tbar_axis IS here).
TEST(HeldFlagPoseTest, PatchCenterSitsOnThePositiveTbarAxisSideOfThePole) {
    PlayerState holder;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir);

    Vec3<double> const pole_to_patch{pose.patch_center.x - pose.pole_top.x,
                                     pose.patch_center.y - pose.pole_top.y,
                                     pose.patch_center.z - pose.pole_top.z};
    EXPECT_GT(dot(pole_to_patch, pose.tbar_axis), 0.0);
}

}  // namespace
}  // namespace unbound
