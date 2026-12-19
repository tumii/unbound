/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The support elbow hint (hand_target.hpp's detail::supportElbowHint) and the left hint rule of
// human_arm_pose.hpp's detail::solvedHoldArms on settled targets (detail::settledHoldTargets): a
// steady or support left arm bends toward supportElbowHint, a laser left arm toward
// -K.right - K.up, and the right arm does not read the left hold. The constants are not pinned.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <string>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

constexpr double k_deg = std::numbers::pi / 180.0;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr InventorySlot k_side_slot = InventorySlot::k_weapon_1;
constexpr InventorySlot k_small_slot = InventorySlot::k_weapon_2;

// --- detail::supportElbowHint ---

Vec3<double> formula(BoneFrame const& chest) {
    double const d = detail::k_support_elbow_down_deg * k_deg;
    double const f = detail::k_support_elbow_forward_deg * k_deg;
    return chest.right * (-std::cos(d) * std::cos(f)) - chest.up * std::sin(d) +
           chest.forward * (std::cos(d) * std::sin(f));
}

BoneFrame identityChest() {
    BoneFrame c;
    c.right = {1.0, 0.0, 0.0};
    c.forward = {0.0, 1.0, 0.0};
    c.up = {0.0, 0.0, 1.0};
    return c;
}

// The identity chest turned `yaw` about up, then tilted `pitch` about its right axis.
BoneFrame turnedChest(double yaw, double pitch) {
    Vec3<double> const right{std::cos(yaw), -std::sin(yaw), 0.0};
    Vec3<double> const fwd{std::sin(yaw), std::cos(yaw), 0.0};
    Vec3<double> const up{0.0, 0.0, 1.0};
    BoneFrame c;
    c.right = right;
    c.forward = fwd * std::cos(pitch) + up * std::sin(pitch);
    c.up = up * std::cos(pitch) - fwd * std::sin(pitch);
    c.origin = Vec3<Length>{120.0 * mm, -40.0 * mm, 1300.0 * mm};
    return c;
}

std::array<BoneFrame, 3> chests() {
    return {identityChest(), turnedChest(0.7, 0.3), turnedChest(-2.1, -0.5)};
}

TEST(SupportElbowHintTest, IsTheDocumentedFormula) {
    for (BoneFrame const& c : chests()) {
        Vec3<double> const got = detail::supportElbowHint(c);
        Vec3<double> const want = formula(c);
        EXPECT_NEAR(want.x, got.x, 1e-12);
        EXPECT_NEAR(want.y, got.y, 1e-12);
        EXPECT_NEAR(want.z, got.z, 1e-12);
    }
}

TEST(SupportElbowHintTest, IsUnitOnAnOrthonormalChest) {
    for (BoneFrame const& c : chests()) {
        EXPECT_NEAR(1.0, magnitude(detail::supportElbowHint(c)), 1e-12);
    }
}

TEST(SupportElbowHintTest, PointsOutDownAndForward) {
    for (BoneFrame const& c : chests()) {
        Vec3<double> const h = detail::supportElbowHint(c);
        EXPECT_LT(dot(h, c.right), 0.0);
        EXPECT_LT(dot(h, c.up), 0.0);
        EXPECT_GT(dot(h, c.forward), 0.0);
    }
}

// --- detail::solvedHoldArms on settled targets ---

// `suit` with the pistol on its side arm, its default small gun in weapon 2, `current` held,
// standing at view yaw 0 and `pitch_deg`, the laser shown or not.
PlayerState holding(suit::SuitType suit, InventorySlot current, double pitch_deg, bool laser) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.live.body.grounded = true;
    state.spawn.loadout.weapons = game::defaultLoadout(suit).weapons;
    state.spawn.loadout.weapons.fill(weapon::WeaponType::k_none);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_sword;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_side_slot)] =
        weapon::WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_small_slot)] =
        game::defaultLoadout(suit).weapons[static_cast<std::size_t>(k_small_slot)];
    state.live.slots.current = static_cast<std::uint8_t>(current);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * k_deg);
    if (laser) {
        state.live.look.laser_on = true;
        state.live.look.laser_warmup_ns = k_laser_warmup_ns;
    }
    return state;
}

struct Settled {
    PlayerState state;
    SkeletonPose torso;
    BoneFrame chest;
    HumanArmPose ready_left;
    detail::HoldTargets targets;
};

Settled settledAt(suit::SuitType suit, InventorySlot slot, double pitch_deg, bool laser) {
    Settled s;
    s.state = holding(suit, slot, pitch_deg, laser);
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * k_deg);
    WeaponAim const aim = weaponAim(s.state, eyePoint(s.state) + view * (10'000.0 * mm), view);
    weapon::WeaponType const gun = s.state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponBoxPose const held = firingWeaponPose(s.state, aim, slot);
    s.torso = torsoSkeletonPose(s.state, aim.frame, BodyMotion{});
    s.chest = s.torso.bones[toUnderlying(Bone::k_chest)];
    s.ready_left = detail::readyArmPose(s.torso, BodySide::k_left);
    Vec3<Length> const pole = holdElbowPole(
        s.state, aim.frame, holdClassForSlot(suit, slot, s.state.spawn.loadout.weapons));
    s.targets = detail::settledHoldTargets(s.state, aim, held, s.torso,
                                           steadyPitchInterval(suit, gun), pole);
    return s;
}

// The left arm solvedHoldArms' Doxygen gives for a non-reload hold whose hint, when the targets
// carry none, is `fallback`.
HumanArmPose expectedLeft(Settled const& s, Vec3<double> const& fallback) {
    Vec3<double> const h = s.targets.left_hint.value_or(fallback);
    Vec3<double> hint = h;
    if (s.targets.left_ready_share > 0.0) {
        Vec3<double> const hu = normalized(h);
        hint = detail::blendedHint(detail::readyElbowHint(s.ready_left, hu), hu,
                                   1.0 - std::min(s.targets.left_ready_share, 1.0));
    }
    return detail::solvedArmPose(s.state, s.ready_left, s.targets.left, hint, s.targets.left_hold,
                                 s.chest.right);
}

HumanArmPose solvedLeft(Settled const& s) {
    return detail::solvedHoldArms(s.state, s.torso, s.targets, {0.0, 0.0, 1.0}, 0.0).left;
}

void expectExactPoints(HumanArmPose const& want, HumanArmPose const& got) {
    EXPECT_EQ(want.hold, got.hold);
    for (auto const& [a, b] :
         {std::pair{want.shoulder, got.shoulder}, std::pair{want.elbow, got.elbow},
          std::pair{want.wrist, got.wrist}}) {
        EXPECT_EQ(a.x, b.x);
        EXPECT_EQ(a.y, b.y);
        EXPECT_EQ(a.z, b.z);
    }
}

bool rowHoldsLevel(suit::SuitType suit, weapon::WeaponType gun) {
    SteadyPitchInterval const row = steadyPitchInterval(suit, gun);
    return row.min_deg <= 0 && row.max_deg >= 0;
}

TEST(SupportElbowSolveTest, ASteadyLeftArmAtLevelAimBendsTowardTheSupportHint) {
    int seen = 0;
    for (suit::SuitType const suit : k_suits) {
        Settled const s = settledAt(suit, k_small_slot, 0.0, false);
        weapon::WeaponType const gun =
            s.state.spawn.loadout.weapons[static_cast<std::size_t>(k_small_slot)];
        if (!rowHoldsLevel(suit, gun)) continue;
        SCOPED_TRACE(std::string(suit::name(suit)));
        ASSERT_EQ(s.targets.left_hold, HandHold::k_steady);
        ++seen;
        expectExactPoints(expectedLeft(s, detail::supportElbowHint(s.chest)), solvedLeft(s));
    }
    EXPECT_GT(seen, 0);
}

TEST(SupportElbowSolveTest, ASupportLeftArmOnThePistolAtLevelAimBendsTowardTheSupportHint) {
    int seen = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!rowHoldsLevel(suit, weapon::WeaponType::k_pistol)) continue;
        SCOPED_TRACE(std::string(suit::name(suit)));
        Settled const s = settledAt(suit, k_side_slot, 0.0, false);
        ASSERT_EQ(s.targets.left_hold, HandHold::k_support);
        ++seen;
        expectExactPoints(expectedLeft(s, detail::supportElbowHint(s.chest)), solvedLeft(s));
    }
    EXPECT_GT(seen, 0);
}

TEST(SupportElbowSolveTest, ALaserLeftArmKeepsTheOutAndDownHint) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : {k_side_slot, k_small_slot}) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                         std::to_string(toUnderlying(slot)));
            Settled const s = settledAt(suit, slot, 0.0, true);
            ASSERT_EQ(s.targets.left_hold, HandHold::k_laser);
            EXPECT_EQ(s.targets.left_ready_share, 0.0);
            expectExactPoints(expectedLeft(s, -s.chest.right - s.chest.up), solvedLeft(s));
        }
    }
}

TEST(SupportElbowSolveTest, TheRightArmDoesNotReadTheLeftHold) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : {k_side_slot, k_small_slot}) {
            for (bool const laser : {false, true}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " slot " +
                             std::to_string(toUnderlying(slot)) + " laser " +
                             std::to_string(laser));
                Settled const s = settledAt(suit, slot, 0.0, laser);
                detail::HoldTargets ready_left = s.targets;
                ready_left.left_hold = HandHold::k_ready;
                ready_left.left_eased = false;
                ready_left.left_hint.reset();
                ready_left.left_ready_share = 1.0;
                HumanArmPose const want =
                    detail::solvedHoldArms(s.state, s.torso, ready_left, {0.0, 0.0, 1.0}, 0.0)
                        .right;
                HumanArmPose const got =
                    detail::solvedHoldArms(s.state, s.torso, s.targets, {0.0, 0.0, 1.0}, 0.0).right;
                expectExactPoints(want, got);
                EXPECT_EQ(want.open_share, got.open_share);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
