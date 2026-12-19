/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The settled hold's right arm against the female breasts: for every suit and every full held
// case, the right arm of settledHoldArms lies within k_held_bust_overlap_mm, and
// heldArmPoseViolations reports no k_bust finding for it.
#include <gtest/gtest.h>

#include <array>
#include <cstring>
#include <fstream>
#include <iterator>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_bust.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/held_arm_model.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/joint_limits.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

namespace unbound {
namespace {

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

JointLimitTable bakedTable(suit::SuitType suit) {
    std::string const path =
        "src/unbound/animation/joint_limits_" + std::string(suit::name(suit)) + ".jlt";
    std::ifstream in(path, std::ios::binary);
    EXPECT_TRUE(in.good()) << path;
    std::vector<char> chars((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    std::vector<std::byte> bytes(chars.size());
    std::memcpy(bytes.data(), chars.data(), chars.size());
    std::optional<JointLimitTable> t = parseJointLimitTable(std::span<std::byte const>(bytes));
    EXPECT_TRUE(t.has_value()) << path;
    return *t;
}

TEST(ArmBustSmokeTest, EverySettledRightArmIsWithinTheAllowance) {
    for (suit::SuitType const suit : k_suits) {
        JointLimitTable const table = bakedTable(suit);
        for (HeldArmCase const& c : heldCases(suit, HeldCaseSet::k_full)) {
            DrivenMotion const& d = c.driven;
            std::string const where = std::string(suit::name(suit)) + " " +
                                      std::string(weapon::name(c.weapon)) + " carrier " +
                                      std::to_string(static_cast<int>(c.carrier)) + " " + d.label +
                                      (c.laser ? " laser" : "");
            InventorySlot const slot = placedOn(suit, c.weapon, c.carrier).second;
            WeaponBoxPose const held = firingWeaponPose(d.state, d.aim, slot);
            HumanArmPoses const arms = settledHoldArms(d.state, d.aim, held, d.motion);
            SkeletonPose const torso = torsoSkeletonPose(d.state, d.aim.frame, d.motion);
            double const depth = heldArmBustDepthMm(suit, arms.right, torso);
            EXPECT_LE(depth, k_held_bust_overlap_mm) << where;
            for (HeldArmPoseFinding const& f : heldArmPoseViolations(
                     table, d.state, d.aim, d.motion, arms, held, c.weapon, c.carrier)) {
                EXPECT_FALSE(f.arm == BodySide::k_right && f.kind == HeldArmViolationKind::k_bust)
                    << where << " depth " << f.depth_mm;
            }
        }
    }
}

}  // namespace
}  // namespace unbound
