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

// --- heldFlagPose ---

// heldFlagPose's own doc (developer finding 2026-09-13: held from the back over the right
// shoulder, held by the arm): `pole_bottom = eyePoint(holder) - suitOffsetScale(suit) * (forward *
// k_flag_held_anchor_behind_mm - right * k_flag_held_anchor_right_mm + up *
// k_flag_held_anchor_down_mm)` in the aim frame. For a LEVEL aim_dir the aim frame's own `up` is
// exactly world up and both `forward`/`right` are horizontal (aimBasis's own doc), which lets this
// check the three components without depending on `right`'s sign convention: the vertical offset
// from the eye is exactly `-down_mm * scale`, the offset's component along `aim_dir` is exactly
// `-behind_mm * scale`, and the offset's horizontal magnitude is exactly the behind/right pair's
// combined (orthogonal) length, scaled by `suitOffsetScale` -- unlike the old absolute anchor this
// replaces, the anchor now DOES grow with the holder's suit (checked here on k_medium, scale
// 5/3).
TEST(HeldFlagPoseTest, PoleBottomIsTheDocumentedSuitScaledShoulderAnchorForALevelAim) {
    PlayerState holder;
    holder.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    holder.suit_type = SuitType::k_medium;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};  // level, world +x

    FlagPose const pose = heldFlagPose(holder, aim_dir);
    Vec3<Length> const eye = eyePoint(holder);
    double const scale = suitOffsetScale(holder.suit_type);

    Vec3<double> const offset{pose.pole_bottom.x - eye.x.numerical_value_in(mm),
                              pose.pole_bottom.y - eye.y.numerical_value_in(mm),
                              pose.pole_bottom.z - eye.z.numerical_value_in(mm)};

    EXPECT_NEAR(offset.z, -scale * toMillimetersF64(k_flag_held_anchor_down_mm), 1e-6);
    double const along_aim = offset.x * aim_dir.x + offset.y * aim_dir.y + offset.z * aim_dir.z;
    EXPECT_NEAR(along_aim, -scale * toMillimetersF64(k_flag_held_anchor_behind_mm), 1e-6);
    double const horizontal_len = std::sqrt(offset.x * offset.x + offset.y * offset.y);
    double const expected_horizontal_len =
        scale * std::hypot(toMillimetersF64(k_flag_held_anchor_behind_mm),
                           toMillimetersF64(k_flag_held_anchor_right_mm));
    EXPECT_NEAR(horizontal_len, expected_horizontal_len, 1e-6);
}

// The same anchor formula, on the DEFAULT (light) suit (scale 1) -- strictly smaller in magnitude
// than the medium-suit anchor above (a lighter suit's shoulder sits closer to the eye).
TEST(HeldFlagPoseTest, AnchorIsSmallerOnALightSuitThanOnAMediumSuit) {
    PlayerState light;  // default suit_type is k_light
    PlayerState medium;
    medium.suit_type = SuitType::k_medium;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const light_pose = heldFlagPose(light, aim_dir);
    FlagPose const medium_pose = heldFlagPose(medium, aim_dir);
    Vec3<Length> const light_eye = eyePoint(light);
    Vec3<Length> const medium_eye = eyePoint(medium);

    double const light_offset_z = light_pose.pole_bottom.z - light_eye.z.numerical_value_in(mm);
    double const medium_offset_z = medium_pose.pole_bottom.z - medium_eye.z.numerical_value_in(mm);
    EXPECT_LT(std::abs(light_offset_z), std::abs(medium_offset_z));
}

TEST(HeldFlagPoseTest, PoleSpansExactlyThePoleHeightFromBottomToTop) {
    PlayerState holder;
    Vec3<double> const aim_dir{0.0, 1.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir);

    double const dx = pose.pole_top.x - pose.pole_bottom.x;
    double const dy = pose.pole_top.y - pose.pole_bottom.y;
    double const dz = pose.pole_top.z - pose.pole_bottom.z;
    EXPECT_NEAR(std::sqrt(dx * dx + dy * dy + dz * dz), toMillimetersF64(k_flag_pole_height_mm),
                1e-6);
    EXPECT_GT(dz, 0.0) << "the pole leans upward from the shoulder";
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

// The patch is centered on the pole (fix (a)): its center carries no offset along tbar_axis
// relative to pole_top, only the half-patch drop along world up.
TEST(HeldFlagPoseTest, PatchCenterIsCenteredOnThePoleTop) {
    PlayerState holder;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir);

    Vec3<double> const pole_to_patch{pose.patch_center.x - pose.pole_top.x,
                                     pose.patch_center.y - pose.pole_top.y,
                                     pose.patch_center.z - pose.pole_top.z};
    EXPECT_NEAR(dot(pole_to_patch, pose.tbar_axis), 0.0, 1e-9);
    EXPECT_NEAR(pole_to_patch.z, -toMillimetersF64(k_flag_patch_mm) / 2.0, 1e-6);
}

// The design's own visibility contract (developer finding 2026-09-13, "barely (but still always)
// visible"): at a level aim, in the aim frame, the patch's near (lower-left, closest to the
// crosshair) corner sits strictly inside a 90 degree horizontal FOV's frustum (tangent ratios
// strictly between 0 and 1 horizontally, 0 and tan(vfov/2) vertically at a 16:9 aspect) and to the
// right of and above the crosshair, for every suit -- see k_flag_held_lean_forward_weight's own
// doc for the exact numbers this pins.
TEST(HeldFlagPoseTest, PatchNearCornerStaysInsideTheFrustumsUpperRightQuadrantOnEverySuit) {
    double const half_hfov_tan = 1.0;     // tan(45 deg), 90 deg horizontal FOV
    double const half_vfov_tan = 0.5625;  // tan(vfov / 2) at 1280x720, 90 deg hfov
    for (SuitType suit : {SuitType::k_light, SuitType::k_medium, SuitType::k_heavy}) {
        PlayerState holder;
        holder.suit_type = suit;
        Vec3<double> const aim_dir{1.0, 0.0, 0.0};
        FlagPose const pose = heldFlagPose(holder, aim_dir);
        Vec3<Length> const eye = eyePoint(holder);

        double const half_patch = toMillimetersF64(k_flag_patch_mm) / 2.0;
        Vec3<double> const near_corner{pose.patch_center.x - pose.tbar_axis.x * half_patch,
                                       pose.patch_center.y - pose.tbar_axis.y * half_patch,
                                       pose.patch_center.z - half_patch};
        Vec3<double> const offset{near_corner.x - eye.x.numerical_value_in(mm),
                                  near_corner.y - eye.y.numerical_value_in(mm),
                                  near_corner.z - eye.z.numerical_value_in(mm)};
        double const forward = dot(offset, aim_dir);
        double const right = dot(offset, pose.tbar_axis);
        double const up = offset.z;

        ASSERT_GT(forward, 0.0) << "the near corner is in front of the eye";
        EXPECT_GT(right, 0.0) << "clear of the crosshair, to the right";
        EXPECT_GT(up, 0.0) << "above the crosshair";
        EXPECT_LT(right / forward, half_hfov_tan);
        EXPECT_LT(up / forward, half_vfov_tan);
    }
}

}  // namespace
}  // namespace unbound
