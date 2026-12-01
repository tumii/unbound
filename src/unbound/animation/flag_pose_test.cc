/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/flag_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// animation/flag_pose.hpp's carried-flag geometry (heldFlagPose) and the
// patch projection. The standing pose (flagPoseAt, unbound/kinematics/flag_standing_pose.hpp) is
// tested in physics/flag_standing_pose_test.cc.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// An aim along `dir` from `state`'s eye: `frame == dir` exactly, the target 1 km out along it (the
// aim of an agent without an aim point).
WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

double magnitude3(Vec3<double> const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// --- heldFlagPose ---

// A carrier of a flag: `holder` carries `flag` (k_carried, holder id), arm item k_flag.
struct Carrier {
    PlayerState holder;
    FlagState flag;
    FlagPresentation presentation;
};

Carrier makeCarrier(suit::SuitType suit) {
    Carrier carrier;
    carrier.holder.spawn.suit_type = suit;
    carrier.holder.spawn.agent_id = 4;
    carrier.holder.live.arm.item = ArmItem::k_flag;
    carrier.holder.live.body.position = Vec3Point<ExactLength>{500 * mm, -250 * mm, 0 * mm};
    carrier.flag.live.phase = FlagPhase::k_carried;
    carrier.flag.live.holder = 4;
    return carrier;
}

// heldFlagPose's own doc: the pole hangs from the arm's effector, gripped there
// (flagGripPoint(result) == the effector).
TEST(HeldFlagPoseTest, GripIsTheArmsEffector) {
    Carrier const carrier = makeCarrier(suit::SuitType::k_medium);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FlagPose const pose =
        heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now);
    ArmPose const arm = armPose(carrier.holder, along(carrier.holder, aim_dir), k_now,
                                std::span<FlagState const>(&carrier.flag, 1));
    Vec3<Length> const hand = arm.joint[arm.segment_count];
    Vec3<double> const grip = flagGripPoint(pose);

    EXPECT_NEAR(grip.x, hand.x.numerical_value_in(mm), 1e-9);
    EXPECT_NEAR(grip.y, hand.y.numerical_value_in(mm), 1e-9);
    EXPECT_NEAR(grip.z, hand.z.numerical_value_in(mm), 1e-9);
}

TEST(HeldFlagPoseTest, PoleIsVerticalAndSpansExactlyThePoleHeight) {
    Carrier const carrier = makeCarrier(suit::SuitType::k_light);
    Vec3<double> const aim_dir{0.0, 1.0, 0.0};
    FlagPose const pose =
        heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now);

    EXPECT_NEAR(pose.pole_top.x, pose.pole_bottom.x, 1e-9);
    EXPECT_NEAR(pose.pole_top.y, pose.pole_bottom.y, 1e-9);
    EXPECT_NEAR(pose.pole_top.z - pose.pole_bottom.z, toMillimetersF64(k_flag_pole_height_mm),
                1e-6);
}

TEST(HeldFlagPoseTest, TbarAxisIsTheHeadingsHorizontalRight) {
    Carrier const carrier = makeCarrier(suit::SuitType::k_heavy);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.5, 0.3});
    FlagPose const pose =
        heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now);
    Vec3<double> const right = detail::headingBasis(aim_dir).right;

    EXPECT_NEAR(magnitude3(pose.tbar_axis), 1.0, 1e-9);
    EXPECT_NEAR(pose.tbar_axis.x, right.x, 1e-12);
    EXPECT_NEAR(pose.tbar_axis.y, right.y, 1e-12);
    EXPECT_NEAR(pose.tbar_axis.z, 0.0, 1e-12) << "the T-bar stays horizontal";
}

// The patch is centered on the pole: its center carries no offset along tbar_axis relative to
// pole_top, only the half-patch drop along world up.
TEST(HeldFlagPoseTest, PatchCenterIsCenteredOnThePoleTop) {
    Carrier const carrier = makeCarrier(suit::SuitType::k_medium);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    FlagPose const pose =
        heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now);

    Vec3<double> const pole_to_patch{pose.patch_center.x - pose.pole_top.x,
                                     pose.patch_center.y - pose.pole_top.y,
                                     pose.patch_center.z - pose.pole_top.z};
    EXPECT_NEAR(dot(pole_to_patch, pose.tbar_axis), 0.0, 1e-9);
    EXPECT_NEAR(pole_to_patch.z, -toMillimetersF64(k_flag_patch_mm) / 2.0, 1e-6);
}

void expectSameFlagPose(FlagPose const& expected, FlagPose const& actual, double tol_mm) {
    auto const near = [tol_mm](Vec3<double> const& e, Vec3<double> const& a, char const* what) {
        EXPECT_NEAR(e.x, a.x, tol_mm) << what;
        EXPECT_NEAR(e.y, a.y, tol_mm) << what;
        EXPECT_NEAR(e.z, a.z, tol_mm) << what;
    };
    near(expected.pole_bottom, actual.pole_bottom, "pole_bottom");
    near(expected.pole_top, actual.pole_top, "pole_top");
    near(expected.tbar_axis, actual.tbar_axis, "tbar_axis");
    near(expected.patch_center, actual.patch_center, "patch_center");
    near(expected.patch_normal, actual.patch_normal, "patch_normal");
}

Carrier pullingIn(suit::SuitType suit, std::int64_t grabbed_ns_ago) {
    Carrier carrier = makeCarrier(suit);
    carrier.presentation.grabbed_at = k_now - grabbed_ns_ago * ns;
    carrier.presentation.grabbed_from = Vec3Point<ExactLength>{1500 * mm, 300 * mm, 0 * mm};
    return carrier;
}

Vec3<double> grabbedFromMm(FlagPresentation const& flag) {
    Vec3<Length> const p = toLength(flag.grabbed_from);
    return Vec3<double>{p.x.numerical_value_in(mm), p.y.numerical_value_in(mm),
                        p.z.numerical_value_in(mm)};
}

// During the pull-in the pole hangs from flagPullInGrip, vertical.
TEST(HeldFlagPoseTest, DuringThePullInTheGripIsThePullInGrip) {
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Carrier const carrier = pullingIn(suit, toNanos(k_flag_pull_in_ns) / 3);
        Vec3<double> const aim_dir = normalized(Vec3<double>{0.4, -1.0, 0.2});

        FlagPose const pose =
            heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now);
        std::optional<Vec3<Length>> const expected =
            flagPullInGrip(carrier.holder, along(carrier.holder, aim_dir), k_now, carrier.flag,
                           carrier.presentation);
        ASSERT_TRUE(expected.has_value());
        Vec3<double> const grip = flagGripPoint(pose);
        EXPECT_NEAR(grip.x, expected->x.numerical_value_in(mm), 1e-9);
        EXPECT_NEAR(grip.y, expected->y.numerical_value_in(mm), 1e-9);
        EXPECT_NEAR(grip.z, expected->z.numerical_value_in(mm), 1e-9);
        EXPECT_NEAR(pose.pole_top.x, pose.pole_bottom.x, 1e-9);
        EXPECT_NEAR(pose.pole_top.y, pose.pole_bottom.y, 1e-9);
    }
}

// At and before the grab tick the carried flag is drawn exactly as it stood at grabbed_from.
TEST(HeldFlagPoseTest, AtAndBeforeTheGrabThePoseIsTheStandingPoseAtGrabbedFrom) {
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (std::int64_t const ago : {std::int64_t{0}, std::int64_t{-10'000'000}}) {
            Carrier const carrier = pullingIn(suit, ago);
            Vec3<double> const aim_dir = normalized(Vec3<double>{-0.3, 1.0, -0.1});
            SCOPED_TRACE(ago);
            expectSameFlagPose(
                flagPoseAt(grabbedFromMm(carrier.presentation)),
                heldFlagPose(carrier.holder, carrier.flag, carrier.presentation, aim_dir, k_now),
                1e-9);
        }
    }
}

// The pull-in reaches the carry pose without a jump: the pose just before k_flag_pull_in_ns is the
// pose at it (a carry, grip on the arm's hand, T-bar along the heading's right), and consecutive
// samples through the pull-in move the grip by a bounded step.
TEST(HeldFlagPoseTest, ThePullInEndsInTheCarryPoseWithoutAJump) {
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Vec3<double> const aim_dir{0.0, -1.0, 0.0};
        std::int64_t const end = toNanos(k_flag_pull_in_ns);
        Carrier const at_end = pullingIn(suit, end);
        FlagPose const carry =
            heldFlagPose(at_end.holder, at_end.flag, at_end.presentation, aim_dir, k_now);
        Carrier const plain = makeCarrier(suit);
        expectSameFlagPose(
            heldFlagPose(plain.holder, plain.flag, plain.presentation, aim_dir, k_now), carry,
            1e-6);
        Carrier const just_before = pullingIn(suit, end - 1);
        expectSameFlagPose(carry,
                           heldFlagPose(just_before.holder, just_before.flag,
                                        just_before.presentation, aim_dir, k_now),
                           0.01);

        Vec3<double> const start = flagGripPoint(flagPoseAt(grabbedFromMm(at_end.presentation)));
        Vec3<double> previous = start;
        std::vector<double> steps;
        for (int i = 1; i <= 50; ++i) {
            Carrier const c = pullingIn(suit, end * i / 50);
            Vec3<double> const grip =
                flagGripPoint(heldFlagPose(c.holder, c.flag, c.presentation, aim_dir, k_now));
            steps.push_back(magnitude3(grip - previous));
            previous = grip;
        }
        std::vector<double> sorted = steps;
        std::ranges::sort(sorted);
        double const typical = sorted[sorted.size() / 2];
        for (std::size_t i = 0; i < steps.size(); ++i) {
            EXPECT_LE(steps[i], typical * (1.0 + 1e-6) + 1e-6) << "i " << i;
        }
    }
}

// --- flagGripPoint ---

// The grip lies on the pole, the patch height plus the grip gap below the pole top, for a
// standing pole and for a tilted one.
TEST(FlagGripPointTest, IsThePatchPlusTheGripGapDownThePoleFromItsTop) {
    double const below =
        toMillimetersF64(k_flag_patch_mm) + toMillimetersF64(k_flag_grip_below_patch_mm);
    FlagPose standing = flagPoseAt(Vec3<double>{300.0, -200.0, 50.0});
    FlagPose tilted = standing;
    tilted.pole_bottom = Vec3<double>{tilted.pole_top.x + 800.0, tilted.pole_top.y - 300.0,
                                      tilted.pole_top.z - 2000.0};
    for (FlagPose const& pose : {standing, tilted}) {
        Vec3<double> const grip = flagGripPoint(pose);
        Vec3<double> const down = normalized(pose.pole_bottom - pose.pole_top);
        Vec3<double> const from_top = grip - pose.pole_top;
        EXPECT_NEAR(dot(from_top, down), below, 1e-9);
        EXPECT_NEAR(magnitude3(from_top - down * dot(from_top, down)), 0.0, 1e-9);
    }
}

// --- projectedPatchFraction ---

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

// the carried idle flag (behind the head, patch above the
// hand) covers none of a 90-degree, 16:9 first-person frame at pitches -45..+45 degrees, on
// every suit.
TEST(ProjectedPatchFractionTest, TheCarriedIdleFlagIsOutOfTheFirstPersonFrame) {
    for (suit::SuitType suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        Carrier const carrier = makeCarrier(suit);
        Vec3<Length> const eye_length = eyePoint(carrier.holder);
        Vec3<double> const eye_mm{eye_length.x.numerical_value_in(mm),
                                  eye_length.y.numerical_value_in(mm),
                                  eye_length.z.numerical_value_in(mm)};
        for (double pitch_deg = -45.0; pitch_deg <= 45.0; pitch_deg += 15.0) {
            double const pitch_rad = pitch_deg * std::numbers::pi_v<double> / 180.0;
            FlagPose const pose = heldFlagPose(carrier.holder, carrier.flag, carrier.presentation,
                                               aimDirFromYawPitch(0.0, pitch_rad), k_now);
            EXPECT_EQ(projectedPatchFraction(pose, eye_mm, 0.0, pitch_rad, 90.0, 16.0 / 9.0), 0.0)
                << static_cast<int>(suit) << " pitch " << pitch_deg;
        }
    }
}

}  // namespace
}  // namespace unbound
