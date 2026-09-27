#include "src/unbound/physics/flag_pose.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <numbers>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_pose.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/arm.hpp"

// PLAN-flag: physics/flag_pose.hpp's pure geometry -- flagPoseAt (standing/settled) and
// heldFlagPose (carried). See the plan's Test contract.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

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

// heldFlagPose's own doc (PLAN-flag-physics, draft ctf-stuff "attach pole ... to the arm"): at
// idle (no charge, no cooldown) the pole's foot equals the throwing arm's own hand exactly.
TEST(HeldFlagPoseTest, IdleFootEqualsTheArmsHandExactly) {
    PlayerState holder;
    holder.body.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    holder.suit_type = suit::SuitType::k_medium;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};  // level, world +x

    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const hand = armPose(holder, aim_dir, k_now).hand;

    EXPECT_NEAR(pose.pole_bottom.x, hand.x.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.y, hand.y.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.z, hand.z.numerical_value_in(mm), 1e-6);
}

// The lean is computed in the YAW-ONLY frame (draft ctf-stuff "decouple from view port"): two
// holders identical except view_pitch must lean identically, even though their own
// aimDirFromViewAngles differ.
TEST(HeldFlagPoseTest, LeanDirectionIsIndependentOfViewPitch) {
    PlayerState level;
    PlayerState pitched = level;
    pitched.look.view_pitch = 8000;

    Vec3<double> const level_aim = aimDirFromViewAngles(level);
    Vec3<double> const pitched_aim = aimDirFromViewAngles(pitched);
    ASSERT_NE(level_aim.z, pitched_aim.z) << "the two holders must actually aim differently";

    FlagPose const level_pose = heldFlagPose(level, level_aim, k_now);
    FlagPose const pitched_pose = heldFlagPose(pitched, pitched_aim, k_now);

    Vec3<double> const level_lean = normalized(level_pose.pole_top - level_pose.pole_bottom);
    Vec3<double> const pitched_lean = normalized(pitched_pose.pole_top - pitched_pose.pole_bottom);
    EXPECT_NEAR(level_lean.x, pitched_lean.x, 1e-9);
    EXPECT_NEAR(level_lean.y, pitched_lean.y, 1e-9);
    EXPECT_NEAR(level_lean.z, pitched_lean.z, 1e-9);
}

// Windup pulls the foot straight back from the hand, along the holder's own horizontal heading,
// scaled by the windup progress -- draft ctf-stuff "while charging the throw, flag should move
// back".
TEST(HeldFlagPoseTest, WindupPullsTheFootBackFromTheHandByThePullbackTimesProgress) {
    PlayerState holder;
    holder.arm.charge_ns = k_arm_spinup_ns / 2;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const hand = armPose(holder, aim_dir, k_now).hand;
    Vec3<double> const offset{pose.pole_bottom.x - hand.x.numerical_value_in(mm),
                              pose.pole_bottom.y - hand.y.numerical_value_in(mm),
                              pose.pole_bottom.z - hand.z.numerical_value_in(mm)};
    EXPECT_NEAR(magnitude3(offset), toMillimetersF64(k_flag_charge_pullback_mm) * 0.5, 1.0);
}

// No charge, no cooldown: no pullback at all.
TEST(HeldFlagPoseTest, NoChargeMeansNoPullback) {
    PlayerState holder;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const hand = armPose(holder, aim_dir, k_now).hand;
    EXPECT_NEAR(pose.pole_bottom.x, hand.x.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.y, hand.y.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.z, hand.z.numerical_value_in(mm), 1e-6);
}

// A positive cooldown (throw/return phase) is not a windup: no pullback either, even though
// arm.cooldown_remaining is positive.
TEST(HeldFlagPoseTest, CooldownPhasesHaveNoPullback) {
    PlayerState holder;
    holder.arm.item = ArmItem::k_flag;
    holder.arm.cooldown_remaining = armFireCooldownNs(holder.arm.item) / 2;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const hand = armPose(holder, aim_dir, k_now).hand;
    EXPECT_NEAR(pose.pole_bottom.x, hand.x.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.y, hand.y.numerical_value_in(mm), 1e-6);
    EXPECT_NEAR(pose.pole_bottom.z, hand.z.numerical_value_in(mm), 1e-6);
}

TEST(HeldFlagPoseTest, PoleSpansExactlyThePoleHeightFromBottomToTop) {
    PlayerState holder;
    Vec3<double> const aim_dir{0.0, 1.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);

    double const dx = pose.pole_top.x - pose.pole_bottom.x;
    double const dy = pose.pole_top.y - pose.pole_bottom.y;
    double const dz = pose.pole_top.z - pose.pole_bottom.z;
    EXPECT_NEAR(std::sqrt(dx * dx + dy * dy + dz * dz), toMillimetersF64(k_flag_pole_height_mm),
                1e-6);
    EXPECT_GT(dz, 0.0) << "the pole leans upward from the shoulder";
}

TEST(HeldFlagPoseTest, TbarAxisIsTheYawOnlyFramesHorizontalRightUnitAndPerpendicularToItsForward) {
    PlayerState holder;  // default view_yaw == 0, i.e. yaw_forward == world +x
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};  // level aim, consistent with the default view_yaw
    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);

    EXPECT_NEAR(magnitude3(pose.tbar_axis), 1.0, 1e-9);
    EXPECT_NEAR(pose.tbar_axis.z, 0.0, 1e-9) << "the T-bar stays horizontal";
    EXPECT_NEAR(dot(pose.tbar_axis, aim_dir), 0.0, 1e-9)
        << "the T-bar is perpendicular to the yaw-only frame's own forward";
}

// The patch is centered on the pole (fix (a)): its center carries no offset along tbar_axis
// relative to pole_top, only the half-patch drop along world up.
TEST(HeldFlagPoseTest, PatchCenterIsCenteredOnThePoleTop) {
    PlayerState holder;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);

    Vec3<double> const pole_to_patch{pose.patch_center.x - pose.pole_top.x,
                                     pose.patch_center.y - pose.pole_top.y,
                                     pose.patch_center.z - pose.pole_top.z};
    EXPECT_NEAR(dot(pole_to_patch, pose.tbar_axis), 0.0, 1e-9);
    EXPECT_NEAR(pole_to_patch.z, -toMillimetersF64(k_flag_patch_mm) / 2.0, 1e-6);
}

// --- projectedPatchFraction (PLAN-weapon-presentation) ---

// A synthetic patch straight ahead (yaw/pitch 0, aim +x), sized and placed so its four corners
// project to exactly (+-0.5, +-0.5) in normalized device space: with fov_h_deg = 90 (tan(45) == 1)
// and aspect == 1 (so tan_half_v == tan_half_h == 1), a patch at distance D with half-patch H
// projects to +-H/D on each axis, so H/D == 0.5 spans exactly half the [-1, 1] frame on both axes
// -- area 1 out of the frame's own 4, i.e. exactly a quarter of the frame.
TEST(ProjectedPatchFractionTest, PatchFillingHalfTheFrameWidthAndHeightYieldsAQuarterFraction) {
    double const half_patch_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    double const distance_mm = half_patch_mm / 0.5;  // H/D == 0.5
    FlagPose pose{};
    pose.patch_center = Vec3<double>{distance_mm, 0.0, 0.0};
    pose.tbar_axis = Vec3<double>{0.0, 1.0, 0.0};

    double const fraction =
        projectedPatchFraction(pose, Vec3<double>{0.0, 0.0, 0.0}, 0.0, 0.0, 90.0, 1.0);
    EXPECT_NEAR(fraction, 0.25, 1e-9);
}

// "0 when the clip leaves fewer than 3 points (e.g. the whole patch behind the camera)".
TEST(ProjectedPatchFractionTest, PatchEntirelyBehindTheCameraYieldsZero) {
    double const half_patch_mm = toMillimetersF64(k_flag_patch_mm) / 2.0;
    FlagPose pose{};
    pose.patch_center = Vec3<double>{-2.0 * half_patch_mm, 0.0, 0.0};  // behind the eye, aim +x
    pose.tbar_axis = Vec3<double>{0.0, 1.0, 0.0};

    double const fraction =
        projectedPatchFraction(pose, Vec3<double>{0.0, 0.0, 0.0}, 0.0, 0.0, 90.0, 1.0);
    EXPECT_DOUBLE_EQ(fraction, 0.0);
}

// Design "Flag framing": the retuned lean weights hit ~5% (+-1%) of a level, 90-degree, 16:9 frame
// on the medium suit -- the plan's own pinned acceptance number (Numbers table), not an incidental
// implementation detail.
TEST(ProjectedPatchFractionTest,
     MediumLevelNinetyDegreeSixteenByNineFrameIsFivePercentPlusMinusOne) {
    PlayerState holder;
    holder.suit_type = suit::SuitType::k_medium;
    holder.arm.item = ArmItem::k_flag;  // heldFlagPose's own \pre: the flag's dedicated carry hand.
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const eye_length = eyePoint(holder);
    Vec3<double> const eye_mm{eye_length.x.numerical_value_in(mm),
                              eye_length.y.numerical_value_in(mm),
                              eye_length.z.numerical_value_in(mm)};

    double const fraction = projectedPatchFraction(pose, eye_mm, 0.0, 0.0, 90.0, 16.0 / 9.0);
    EXPECT_GE(fraction, 0.04);
    EXPECT_LE(fraction, 0.06);
}

// "pitch +30 -> >= 0.06" / "pitch -30 -> <= 0.03": the pose never depends on pitch, so this is the
// camera sweeping over the fixed patch computed above -- more of it comes into frame looking up,
// less looking down.
TEST(ProjectedPatchFractionTest, PitchingUpThirtyDegreesGrowsCoverageAndPitchingDownShrinksIt) {
    PlayerState holder;
    holder.suit_type = suit::SuitType::k_medium;
    holder.arm.item = ArmItem::k_flag;  // heldFlagPose's own \pre: the flag's dedicated carry hand.
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
    Vec3<Length> const eye_length = eyePoint(holder);
    Vec3<double> const eye_mm{eye_length.x.numerical_value_in(mm),
                              eye_length.y.numerical_value_in(mm),
                              eye_length.z.numerical_value_in(mm)};
    double const thirty_deg_rad = 30.0 * std::numbers::pi_v<double> / 180.0;

    double const up_fraction =
        projectedPatchFraction(pose, eye_mm, 0.0, thirty_deg_rad, 90.0, 16.0 / 9.0);
    double const down_fraction =
        projectedPatchFraction(pose, eye_mm, 0.0, -thirty_deg_rad, 90.0, 16.0 / 9.0);
    EXPECT_GE(up_fraction, 0.06);
    EXPECT_LE(down_fraction, 0.03);
}

// Design "Flag framing": "light and heavy within 0.03-0.08 at pitch 0" -- the same level/90/16:9
// frame as the medium's own pinned figure, on the two other suits.
TEST(ProjectedPatchFractionTest, LightAndHeavyStayWithinTheDesignsBandAtLevelPitch) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    for (suit::SuitType suit : {suit::SuitType::k_light, suit::SuitType::k_heavy}) {
        PlayerState holder;
        holder.suit_type = suit;
        holder.arm.item = ArmItem::k_flag;  // heldFlagPose's own \pre: the flag's own carry hand.
        FlagPose const pose = heldFlagPose(holder, aim_dir, k_now);
        Vec3<Length> const eye_length = eyePoint(holder);
        Vec3<double> const eye_mm{eye_length.x.numerical_value_in(mm),
                                  eye_length.y.numerical_value_in(mm),
                                  eye_length.z.numerical_value_in(mm)};

        double const fraction = projectedPatchFraction(pose, eye_mm, 0.0, 0.0, 90.0, 16.0 / 9.0);
        EXPECT_GE(fraction, 0.03) << static_cast<int>(suit);
        EXPECT_LE(fraction, 0.08) << static_cast<int>(suit);
    }
}

}  // namespace
}  // namespace unbound
