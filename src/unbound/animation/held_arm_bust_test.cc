/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// held_arm_model.hpp's heldArmBustDepthMm: a ready left arm is clear of the female breasts, an
// arm inside the right breast lies at least its elbow radius deep, and the measure is even in the
// chest's right axis. No depth is pinned.
#include <gtest/gtest.h>

#include <array>
#include <numbers>
#include <string>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/gender.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/female_body.hpp"
#include "unbound/modelling/suit/female_bust.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr double k_deg = std::numbers::pi / 180.0;

// The torso of `suit` standing at view yaw 0 and pitch `pitch_deg`, no body motion.
SkeletonPose standingTorso(suit::SuitType suit, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    WeaponAim const aim = weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
    return torsoSkeletonPose(state, aim.frame, BodyMotion{});
}

// The world point of the body-frame point `b` (mm) through `pose`'s chest bone, the inverse of
// the map heldArmBustDepthMm documents.
Vec3<Length> worldOf(suit::SuitType suit, SkeletonPose const& pose, std::array<double, 3> b) {
    BoneFrame const& k = pose.bones[toUnderlying(Bone::k_chest)];
    FrameOffsetMm const j = suitSkeleton(suit).joint[toUnderlying(Bone::k_chest)];
    Length const r = b[0] * mm - MilliMeterF64{j.right};
    Length const f = b[1] * mm - MilliMeterF64{j.forward};
    Length const u = b[2] * mm - MilliMeterF64{j.up};
    return k.origin + k.right * r + k.forward * f + k.up * u;
}

// `w` mirrored in the plane through the chest origin normal to the chest's right axis.
Vec3<Length> mirrored(SkeletonPose const& pose, Vec3<Length> const& w) {
    BoneFrame const& k = pose.bones[toUnderlying(Bone::k_chest)];
    Length const side = dot(w - k.origin, k.right);
    return w - k.right * (2.0 * side);
}

HumanArmPose mirroredArm(SkeletonPose const& pose, HumanArmPose arm) {
    arm.shoulder = mirrored(pose, arm.shoulder);
    arm.elbow = mirrored(pose, arm.elbow);
    arm.wrist = mirrored(pose, arm.wrist);
    return arm;
}

HumanArmPose armAt(Vec3<Length> const& p) {
    HumanArmPose arm;
    arm.shoulder = p;
    arm.elbow = p;
    arm.wrist = p;
    arm.hand_forward = {0.0, 1.0, 0.0};
    arm.hand_up = {0.0, 0.0, 1.0};
    return arm;
}

TEST(HeldArmBustDepthTest, TheReadyLeftArmIsWithinTheAllowance) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        SkeletonPose const torso = standingTorso(suit, 0.0);
        HumanArmPose const ready = detail::readyArmPose(torso, BodySide::k_left);
        EXPECT_LT(heldArmBustDepthMm(suit, ready, torso), k_held_bust_overlap_mm);
    }
}

TEST(HeldArmBustDepthTest, AnArmAtTheBreastCentreIsAtLeastItsElbowRadiusDeep) {
    for (suit::SuitType const suit : k_suits) {
        SCOPED_TRACE(std::string(suit::name(suit)));
        SkeletonPose const torso = standingTorso(suit, 0.0);
        HumanArmPose const arm = armAt(worldOf(suit, torso, bustForm(suit).center));
        BodyProportions const& p = genderProportions(suit, Gender::k_female);
        EXPECT_GE(heldArmBustDepthMm(suit, arm, torso) * mm, MilliMeterF64{p.elbow_joint_radius});
    }
}

TEST(HeldArmBustDepthTest, MirroringTheArmInTheChestsRightAxisKeepsTheDepth) {
    for (suit::SuitType const suit : k_suits) {
        for (double const pitch : {-30.0, 0.0, 30.0}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " + std::to_string(pitch));
            SkeletonPose const torso = standingTorso(suit, pitch);
            std::array<double, 3> c = bustForm(suit).center;
            HumanArmPose through = detail::readyArmPose(torso, BodySide::k_right);
            through.elbow = worldOf(suit, torso, c);
            c[1] += 40.0;
            through.wrist = worldOf(suit, torso, c);
            for (HumanArmPose const& arm :
                 {detail::readyArmPose(torso, BodySide::k_left),
                  detail::readyArmPose(torso, BodySide::k_right), through}) {
                EXPECT_NEAR(heldArmBustDepthMm(suit, arm, torso),
                            heldArmBustDepthMm(suit, mirroredArm(torso, arm), torso), 1e-9);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
