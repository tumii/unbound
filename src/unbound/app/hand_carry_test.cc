/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// animation/hand_carry.hpp (carriedHandSlot, drawnFromCarry, carryPutAwaySlot, handPutAwayProgress,
// handCarryPose, handCarryBox), tubeOutgoingPoseOn's start, and the
// hand carry as weaponBoxPoses, tubeSwitchPoses, tubeCurves, tubeLiftWeight, humanArmPoses,
// sidearmHandShare and weaponOpenFraction show it, plus the stepWorld smoke of a heavy switching
// slot 2 -> arm -> large -> 2 and of a medium putting its kept gun away from the carry. Never
// asserts the carry constants' values or a pose's numbers.
#include "src/unbound/animation/hand_carry.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_layout.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_motion.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "src/unbound/physics/world_state.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/magazine.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/presentation_fold.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/tube_arms.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using W = weapon::WeaponType;
using Slot = InventorySlot;

constexpr TickPoint k_now = tickFromNanos(1'000'000'000);
constexpr std::int64_t k_ms = 1'000'000;
constexpr double k_deg = std::numbers::pi / 180.0;
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;
inline constexpr MilliMeterF64 k_on_target = 0.01 * mm;
constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<double, 9> k_band_pitches = {-60, -45, -30, -15, 0, 15, 30, 45, 60};

// One loadout per suit with every hand carrier it has and the railgun on the arm; the heavy's is
// the plan's smoke loadout (the mortar on the large carrier).
SlotWeapons loadoutOf(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return {W::k_sword, W::k_pistol, W::k_disc_launcher_s,
                    W::k_none,  W::k_none,   W::k_railgun};
        case suit::SuitType::k_medium:
            return {W::k_sword,           W::k_pistol, W::k_chaingun_s,
                    W::k_disc_launcher_m, W::k_none,   W::k_railgun};
        default:
            return {W::k_sword,  W::k_chaingun_s, W::k_impaler_m,
                    W::k_pistol, W::k_mortar,     W::k_railgun};
    }
}

std::string nameOf(suit::SuitType suit) { return std::string(suit::name(suit)); }

PlayerState stateOf(suit::SuitType suit, SlotWeapons const& weapons, Slot current) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -700 * mm, 300 * mm};
    state.live.body.prev_position = state.live.body.position;
    state.spawn.loadout.weapons = weapons;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    if (weapons[static_cast<std::size_t>(Slot::k_arm)] != W::k_none) {
        state.live.arm.item = ArmItem::k_weapon;
    }
    return state;
}

// The numbered in-hand slots and the robot-carried slots of `weapons` for `suit`.
std::vector<Slot> handSlots(suit::SuitType suit, SlotWeapons const& weapons) {
    std::vector<Slot> out;
    for (std::size_t i = 1; i <= 4; ++i) {
        if (isHandSlot(suit, weapons, static_cast<Slot>(i))) out.push_back(static_cast<Slot>(i));
    }
    return out;
}
std::vector<Slot> robotSlots(suit::SuitType suit, SlotWeapons const& weapons) {
    std::vector<Slot> out;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        if (robotCarried(suit, weapons, static_cast<Slot>(i))) out.push_back(static_cast<Slot>(i));
    }
    return out;
}

// A state and its presentation, built the way the app builds them: `foldPresentation` over the
// state before and after each slot change.
struct Agent {
    PlayerState state;
    AgentPresentation presentation;
};

Agent settledOn(suit::SuitType suit, SlotWeapons const& weapons, Slot current) {
    return Agent{stateOf(suit, weapons, current), AgentPresentation{}};
}

Agent switchedTo(Agent const& from, Slot to, TickPoint at = k_now) {
    PlayerState after = from.state;
    after.live.slots.current = static_cast<std::uint8_t>(to);
    after.live.slots.switched_at = at;
    return Agent{after, foldPresentation(from.presentation, from.state, after, nullptr, at)};
}

TickPoint at(std::int64_t ns_since_switch) { return k_now + ns_since_switch * ns; }

std::int64_t stowNs(Agent const& a) {
    // The put-away clock of a hand-held previous slot: the suit's slot_switch_duration.
    return toNanos(suit::describe(a.state.spawn.suit_type).slot_switch_duration);
}
std::int64_t drawNs(Agent const& a) {
    return toNanos(slotSwitchDuration(a.state.spawn.suit_type, a.state.spawn.loadout.weapons,
                                      static_cast<Slot>(a.state.live.slots.current)));
}

WeaponAim aimOf(PlayerState const& state, double yaw_deg, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(yaw_deg * k_deg, pitch_deg * k_deg);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

void expectVecNear(Vec3<Length> const& want, Vec3<Length> const& got, Length tol) {
    EXPECT_QUANTITY_NEAR(want.x, got.x, tol);
    EXPECT_QUANTITY_NEAR(want.y, got.y, tol);
    EXPECT_QUANTITY_NEAR(want.z, got.z, tol);
}
void expectDirNear(Vec3<double> const& want, Vec3<double> const& got, double tol) {
    EXPECT_NEAR(want.x, got.x, tol);
    EXPECT_NEAR(want.y, got.y, tol);
    EXPECT_NEAR(want.z, got.z, tol);
}
void expectBoxNear(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectVecNear(want.center, got.center, k_tol);
    expectVecNear(want.half_extents, got.half_extents, k_tol);
    expectDirNear(want.forward, got.forward, 1e-9);
    expectDirNear(want.right, got.right, 1e-9);
    expectDirNear(want.up, got.up, 1e-9);
}
bool sameVec(Vec3<Length> const& a, Vec3<Length> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool sameDir(Vec3<double> const& a, Vec3<double> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}
bool sameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    return sameVec(a.center, b.center) && sameVec(a.half_extents, b.half_extents) &&
           sameDir(a.forward, b.forward) && sameDir(a.right, b.right) && sameDir(a.up, b.up);
}
bool sameArm(HumanArmPose const& a, HumanArmPose const& b) {
    return a.hold == b.hold && a.grip == b.grip && sameVec(a.shoulder, b.shoulder) &&
           sameVec(a.elbow, b.elbow) && sameVec(a.wrist, b.wrist) &&
           sameDir(a.hand_forward, b.hand_forward) && sameDir(a.hand_up, b.hand_up);
}

// The presentation with the carry disengaged: the hands' slot the melee slot.
AgentPresentation meleeHanded(AgentPresentation p) {
    p.hand_slot = static_cast<std::uint8_t>(Slot::k_melee);
    return p;
}

Vec3<double> rotated(Vec3<double> const& v, Vec3<double> const& axis, double angle_rad) {
    return v * std::cos(angle_rad) + cross(axis, v) * std::sin(angle_rad) +
           axis * (dot(axis, v) * (1.0 - std::cos(angle_rad)));
}

BoneFrame chestOf(SkeletonPose const& pose) {
    return pose.bones[static_cast<std::size_t>(Bone::k_chest)];
}

W weaponIn(PlayerState const& s, Slot slot) {
    return s.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
}

// --- carriedHandSlot ---

TEST(CarriedHandSlotTest, IsNulloptWhileAnInHandSlotIsCurrent) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            Agent const settled = settledOn(suit, weapons, x);
            EXPECT_FALSE(carriedHandSlot(settled.state, settled.presentation).has_value());
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const back = switchedTo(switchedTo(settled, r), x, at(2'000 * k_ms));
                EXPECT_FALSE(carriedHandSlot(back.state, back.presentation).has_value())
                    << nameOf(suit) << " " << static_cast<int>(x);
            }
        }
    }
}

TEST(CarriedHandSlotTest, ARobotCarriedSlotCurrentKeepsTheSlotSwitchedFrom) {
    int large = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const a = switchedTo(settledOn(suit, weapons, x), r);
                EXPECT_EQ(carriedHandSlot(a.state, a.presentation), x)
                    << nameOf(suit) << " " << static_cast<int>(x) << " -> " << static_cast<int>(r);
                if (r != Slot::k_arm) ++large;
            }
        }
    }
    EXPECT_GT(large, 0);  // the heavy's large slot is covered
}

TEST(CarriedHandSlotTest, ASwitchBetweenRobotCarriedSlotsKeepsTheHandSlot) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    SlotWeapons const weapons = loadoutOf(suit);
    for (Slot const x : handSlots(suit, weapons)) {
        Agent const a = switchedTo(switchedTo(settledOn(suit, weapons, x), Slot::k_arm),
                                   Slot::k_weapon_4, at(1'000 * k_ms));
        EXPECT_EQ(carriedHandSlot(a.state, a.presentation), x);
        Agent const b = switchedTo(switchedTo(settledOn(suit, weapons, x), Slot::k_weapon_4),
                                   Slot::k_arm, at(1'000 * k_ms));
        EXPECT_EQ(carriedHandSlot(b.state, b.presentation), x);
    }
}

TEST(CarriedHandSlotTest, WithNoRecordedHandSlotIsTheNumberedFallback) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::uint8_t const fallback = fallbackHandSlot(suit, weapons);
        ASSERT_NE(fallback, static_cast<std::uint8_t>(Slot::k_melee));
        for (Slot const r : robotSlots(suit, weapons)) {
            Agent const a = settledOn(suit, weapons, r);
            EXPECT_EQ(carriedHandSlot(a.state, a.presentation), static_cast<Slot>(fallback))
                << nameOf(suit);
        }
    }
}

TEST(CarriedHandSlotTest, IsNulloptWhenTheHandsSlotIsTheMeleeSlot) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const r : robotSlots(suit, weapons)) {
            Agent const a = switchedTo(settledOn(suit, weapons, Slot::k_melee), r);
            EXPECT_FALSE(carriedHandSlot(a.state, a.presentation).has_value()) << nameOf(suit);
        }
    }
    // The fallback melee: the only in-hand weapon is the melee one.
    SlotWeapons const only_melee = {W::k_sword, W::k_none, W::k_none,
                                    W::k_none,  W::k_none, W::k_railgun};
    Agent const a = settledOn(suit::SuitType::k_light, only_melee, Slot::k_arm);
    EXPECT_FALSE(carriedHandSlot(a.state, a.presentation).has_value());
}

TEST(CarriedHandSlotTest, ARecordedSlotNowRobotCarriedOrEmptyGivesTheFallback) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    SlotWeapons const weapons = loadoutOf(heavy);
    ASSERT_TRUE(robotCarried(heavy, weapons, Slot::k_weapon_4));
    Agent a = settledOn(heavy, weapons, Slot::k_arm);
    a.presentation.hand_slot = static_cast<std::uint8_t>(Slot::k_weapon_4);
    EXPECT_EQ(carriedHandSlot(a.state, a.presentation),
              static_cast<Slot>(fallbackHandSlot(heavy, weapons)));

    suit::SuitType const light = suit::SuitType::k_light;
    SlotWeapons const light_weapons = loadoutOf(light);
    ASSERT_EQ(light_weapons[3], W::k_none);
    Agent b = settledOn(light, light_weapons, Slot::k_arm);
    b.presentation.hand_slot = 3;
    EXPECT_EQ(carriedHandSlot(b.state, b.presentation),
              static_cast<Slot>(fallbackHandSlot(light, light_weapons)));
}

TEST(CarriedHandSlotTest, IsNulloptWithTheLanceOut) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons weapons = loadoutOf(suit);
        weapons[0] = W::k_speed_lance;
        for (Slot const x : handSlots(suit, weapons)) {
            Agent a = switchedTo(settledOn(suit, weapons, x), Slot::k_arm);
            a.state.live.melee.deployed = true;
            EXPECT_FALSE(carriedHandSlot(a.state, a.presentation).has_value()) << nameOf(suit);
        }
    }
}

// --- drawnFromCarry ---

TEST(DrawnFromCarryTest, IsTrueForASwitchBackToTheKeptGunAndStaysTrueAfterTheDraw) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const back =
                    switchedTo(switchedTo(settledOn(suit, weapons, x), r), x, at(1'000 * k_ms));
                ASSERT_EQ(back.presentation.hand_slot, static_cast<std::uint8_t>(x));
                EXPECT_TRUE(drawnFromCarry(back.state, back.presentation));
                // No `now`: still true once the draw is over, where handCarryBox has let go.
                WeaponAim const aim = aimOf(back.state, 90.0, 0.0);
                TickPoint const done = at(1'000 * k_ms + drawNs(back));
                EXPECT_FALSE(handCarryBox(back.state, aim, done, {}, back.presentation));
            }
        }
    }
}

TEST(DrawnFromCarryTest, IsFalseForOtherSwitchesTheMeleeSlotTheDefaultAndTheLance) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const hands = handSlots(suit, weapons);
        ASSERT_GE(hands.size(), 2U);
        Slot const x = hands[0];
        Slot const y = hands[1];
        Agent const carried = switchedTo(settledOn(suit, weapons, x), Slot::k_arm);
        Agent const r_to_y = switchedTo(carried, y, at(1'000 * k_ms));
        EXPECT_FALSE(drawnFromCarry(r_to_y.state, r_to_y.presentation));
        Agent const x_to_y = switchedTo(settledOn(suit, weapons, x), y);
        EXPECT_FALSE(drawnFromCarry(x_to_y.state, x_to_y.presentation));
        Agent const to_melee = switchedTo(carried, Slot::k_melee, at(1'000 * k_ms));
        EXPECT_FALSE(drawnFromCarry(to_melee.state, to_melee.presentation));
        Agent const fresh = settledOn(suit, weapons, x);
        EXPECT_FALSE(drawnFromCarry(fresh.state, fresh.presentation));

        SlotWeapons lance_weapons = weapons;
        lance_weapons[0] = W::k_speed_lance;
        Agent lance = switchedTo(switchedTo(settledOn(suit, lance_weapons, x), Slot::k_arm), x,
                                 at(1'000 * k_ms));
        ASSERT_TRUE(drawnFromCarry(lance.state, lance.presentation));
        lance.state.live.melee.deployed = true;
        EXPECT_FALSE(drawnFromCarry(lance.state, lance.presentation)) << nameOf(suit);
    }
}

// --- handCarryPose ---

TEST(HandCarryDropMmTest, ASideArmHasItsOwnDropAndEveryOtherClassTheCommonOne) {
    static_assert(handCarryDropMm(HoldClass::k_side_arm) == k_hand_carry_side_arm_drop_mm);
    EXPECT_EQ(handCarryDropMm(HoldClass::k_side_arm), k_hand_carry_side_arm_drop_mm);
    for (HoldClass const cls : {HoldClass::k_small, HoldClass::k_medium, HoldClass::k_large}) {
        EXPECT_EQ(handCarryDropMm(cls), k_hand_carry_drop_mm) << static_cast<int>(cls);
    }
}

TEST(HandCarryPoseTest, WithTheZeroMotionIsTheSameForEveryPitchOfOneHeading) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState state = stateOf(suit, weapons, Slot::k_arm);
        for (Slot const x : handSlots(suit, weapons)) {
            for (std::uint16_t const quantum : {std::uint16_t{0}, std::uint16_t{22'756}}) {
                // The view yaw on the heading (a whole quantum, so the steep band's heading is the
                // same as the level one's), so weaponAim's steep band keeps the heading.
                state.live.look.view_yaw = quantum;
                double const yaw = yawFromQuantum(quantum) / k_deg;
                WeaponBoxPose const level = handCarryPose(state, aimOf(state, yaw, 0.0), x);
                for (double const pitch : {-89.0, -60.0, 30.0, 89.0}) {
                    SCOPED_TRACE(nameOf(suit) + " pitch " + std::to_string(pitch));
                    expectBoxNear(level, handCarryPose(state, aimOf(state, yaw, pitch), x));
                }
            }
        }
    }
}

TEST(HandCarryPoseTest, DoesNotReadTheAimTarget) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
        for (Slot const x : handSlots(suit, weapons)) {
            for (double const pitch : {-30.0, 0.0, 45.0}) {
                SCOPED_TRACE(nameOf(suit) + " pitch " + std::to_string(pitch));
                Vec3<double> const frame = aimDirFromYawPitch(70.0 * k_deg, pitch * k_deg);
                WeaponAim const near{frame, eyePoint(state) + frame * (2'000.0 * mm)};
                WeaponAim const far{
                    frame, eyePoint(state) + Vec3<double>{0.0, -0.8, 0.6} * (25'000.0 * mm)};
                EXPECT_TRUE(sameBox(handCarryPose(state, near, x), handCarryPose(state, far, x)));
            }
        }
    }
}

TEST(HandCarryPoseTest, IsTheLevelHeldBoxTurnedAndMovedOnTheRestChest) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
        for (Slot const x : handSlots(suit, weapons)) {
            for (double const pitch : {-30.0, 0.0, 40.0}) {
                SCOPED_TRACE(nameOf(suit) + " slot " + std::to_string(static_cast<int>(x)));
                WeaponAim const aim = aimOf(state, 125.0, pitch);
                BoneFrame const c0 = chestOf(restSkeletonPose(state, aim.frame));
                WeaponBoxPose const h0 = firingWeaponPose(state, {c0.forward, aim.target}, x);
                WeaponBoxPose const k = handCarryPose(state, aim, x);
                W const w = weaponIn(state, x);
                Vec3<Length> const g0 = gripPalmPoint(h0, w, suit, BodySide::k_right);
                Vec3<Length> const moved =
                    g0 + c0.right * (k_hand_carry_lateral_mm * mm) -
                    c0.forward * (k_hand_carry_back_mm * mm) -
                    c0.up *
                        (handCarryDropMm(holdClassForSlot(suit, x, state.spawn.loadout.weapons)) *
                         mm);
                expectVecNear(moved, gripPalmPoint(k, w, suit, BodySide::k_right), k_tol);
                expectDirNear(rotated(h0.forward, c0.right, -k_hand_carry_tilt_deg * k_deg),
                              k.forward, 1e-9);
                EXPECT_QUANTITY_EQ(h0.half_extents.x, k.half_extents.x);
                EXPECT_QUANTITY_EQ(h0.half_extents.y, k.half_extents.y);
                EXPECT_QUANTITY_EQ(h0.half_extents.z, k.half_extents.z);
                // The muzzle goes down.
                EXPECT_LT(dot(k.forward, c0.up), dot(h0.forward, c0.up));
            }
        }
    }
}

TEST(HandCarryPoseTest, TranslatingTheBodyTranslatesTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState const a = stateOf(suit, weapons, Slot::k_arm);
        PlayerState b = a;
        b.live.body.position = Vec3Point<ExactLength>{1700 * mm, -1000 * mm, 500 * mm};
        b.live.body.prev_position = b.live.body.position;
        Vec3<Length> const d{500.0 * mm, -300.0 * mm, 200.0 * mm};
        for (Slot const x : handSlots(suit, weapons)) {
            WeaponBoxPose const ka = handCarryPose(a, aimOf(a, 30.0, 10.0), x);
            WeaponBoxPose const kb = handCarryPose(b, aimOf(b, 30.0, 10.0), x);
            expectVecNear(ka.center + d, kb.center, k_tol);
            expectDirNear(ka.forward, kb.forward, 1e-9);
            expectDirNear(ka.right, kb.right, 1e-9);
        }
    }
}

TEST(HandCarryPoseTest, TurningTheHeadingTurnsTheCarryAboutTheVerticalThroughTheFeet) {
    Vec3<double> const z{0.0, 0.0, 1.0};
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
        Vec3<Length> const feet{1200.0 * mm, -700.0 * mm, 300.0 * mm};
        for (Slot const x : handSlots(suit, weapons)) {
            WeaponBoxPose const k0 = handCarryPose(state, aimOf(state, 0.0, 0.0), x);
            WeaponBoxPose const k1 = handCarryPose(state, aimOf(state, 90.0, 0.0), x);
            Vec3<double> const h0 = aimDirFromYawPitch(0.0, 0.0);
            Vec3<double> const h1 = aimDirFromYawPitch(90.0 * k_deg, 0.0);
            auto const turn = [&](Vec3<double> const& v) {
                return h1 * dot(v, h0) + cross(z, h1) * dot(v, cross(z, h0)) + z * dot(v, z);
            };
            Vec3<Length> const r0 = k0.center - feet;
            Vec3<double> const r0_mm{r0.x.numerical_value_in(mm), r0.y.numerical_value_in(mm),
                                     r0.z.numerical_value_in(mm)};
            Vec3<double> const r1_mm = turn(r0_mm);
            expectVecNear(feet + Vec3<Length>{r1_mm.x * mm, r1_mm.y * mm, r1_mm.z * mm}, k1.center,
                          k_tol);
            expectDirNear(turn(k0.forward), k1.forward, 1e-9);
            expectDirNear(turn(k0.right), k1.right, 1e-9);
        }
    }
}

TEST(HandCarryPoseTest, UnderALookPoseFollowsTheChestNotTheView) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
        WeaponAim const aim = aimOf(state, 90.0, -60.0);
        BodyMotion const motion = armLayoutMotion(-60.0);
        BoneFrame const c0 = chestOf(restSkeletonPose(state, aim.frame));
        BoneFrame const c = chestOf(torsoSkeletonPose(state, aim.frame, motion));
        EXPECT_GT(magnitude(c.forward - c0.forward), 1e-3);
        auto const map = [&](Vec3<double> const& v) {
            return c.right * dot(v, c0.right) + c.forward * dot(v, c0.forward) +
                   c.up * dot(v, c0.up);
        };
        for (Slot const x : handSlots(suit, weapons)) {
            WeaponBoxPose const k0 = handCarryPose(state, aim, x);
            WeaponBoxPose const k = handCarryPose(state, aim, x, motion);
            Vec3<Length> const rel = k0.center - c0.origin;
            Vec3<Length> const want = c.origin + c.right * dot(rel, c0.right) +
                                      c.forward * dot(rel, c0.forward) + c.up * dot(rel, c0.up);
            expectVecNear(want, k.center, k_tol);
            expectDirNear(map(k0.forward), k.forward, 1e-9);
            expectDirNear(map(k0.right), k.right, 1e-9);
            expectDirNear(map(k0.up), k.up, 1e-9);
        }
    }
}

// --- handCarryBox ---

TEST(HandCarryBoxTest, LowersFromTheFiringBoxIntoTheCarryOverTheSuitDuration) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " -> " +
                             std::to_string(static_cast<int>(r)));
                Agent const a = switchedTo(settledOn(suit, weapons, x), r);
                WeaponAim const aim = aimOf(a.state, 90.0, 10.0);
                WeaponBoxPose const fire = firingWeaponPose(a.state, aim, x);
                WeaponBoxPose const k = handCarryPose(a.state, aim, x);
                std::int64_t const d = stowNs(a);
                auto const box_at = [&](std::int64_t t) {
                    std::optional<HandCarryBox> const c =
                        handCarryBox(a.state, aim, at(t), {}, a.presentation);
                    EXPECT_TRUE(c.has_value());
                    if (c) EXPECT_EQ(c->slot, x);
                    return c ? c->box : WeaponBoxPose{};
                };
                expectBoxNear(fire, box_at(0));
                expectBoxNear(blendWeaponPose(fire, k, 0.5), box_at(d / 2));
                for (std::int64_t t = k_ms; t < d; t += k_ms) {
                    expectBoxNear(blendWeaponPose(fire, k, static_cast<double>(t) / d), box_at(t));
                }
                WeaponBoxPose const before_end = box_at(d - k_ms);
                EXPECT_GT(magnitude(before_end.center - k.center), 1e-3 * mm);
                expectBoxNear(k, box_at(d));
                expectBoxNear(k, box_at(d + 37 * k_ms));
                expectBoxNear(k, box_at(5'000 * k_ms));
            }
        }
    }
}

TEST(HandCarryBoxTest, ASwitchBetweenRobotCarriedSlotsKeepsTheCarry) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    SlotWeapons const weapons = loadoutOf(suit);
    for (Slot const x : handSlots(suit, weapons)) {
        for (auto const [r, r2] :
             {std::pair{Slot::k_arm, Slot::k_weapon_4}, std::pair{Slot::k_weapon_4, Slot::k_arm}}) {
            Agent const a =
                switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), r2);
            WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
            WeaponBoxPose const k = handCarryPose(a.state, aim, x);
            for (std::int64_t t = 0; t <= 450 * k_ms; t += 50 * k_ms) {
                std::optional<HandCarryBox> const c =
                    handCarryBox(a.state, aim, at(t), {}, a.presentation);
                ASSERT_TRUE(c.has_value());
                EXPECT_EQ(c->slot, x);
                expectBoxNear(k, c->box);
            }
        }
    }
}

TEST(HandCarryBoxTest, RaisesFromTheCarryToTheHeldBoxOverTheDrawThenLetsGo) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(r)) + " -> " +
                             std::to_string(static_cast<int>(x)));
                Agent const a =
                    switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), x);
                WeaponAim const aim = aimOf(a.state, 90.0, -10.0);
                WeaponBoxPose const k = handCarryPose(a.state, aim, x);
                WeaponBoxPose const held = heldWeaponPose(a.state, aim);
                std::int64_t const d = drawNs(a);
                for (std::int64_t t = 0; t < d; t += k_ms) {
                    std::optional<HandCarryBox> const c =
                        handCarryBox(a.state, aim, at(t), {}, a.presentation);
                    ASSERT_TRUE(c.has_value()) << t;
                    EXPECT_EQ(c->slot, x);
                    expectBoxNear(blendWeaponPose(k, held, static_cast<double>(t) / d), c->box);
                }
                expectBoxNear(k, handCarryBox(a.state, aim, at(0), {}, a.presentation)->box);
                expectBoxNear(blendWeaponPose(k, held, 0.5),
                              handCarryBox(a.state, aim, at(d / 2), {}, a.presentation)->box);
                EXPECT_FALSE(handCarryBox(a.state, aim, at(d), {}, a.presentation).has_value());
            }
        }
    }
}

TEST(HandCarryBoxTest, ASwitchFromARobotSlotToAnotherHandGunHasNoCarry) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const hands = handSlots(suit, weapons);
        for (Slot const x : hands) {
            for (Slot const y : hands) {
                if (x == y) continue;
                Agent const a = switchedTo(
                    switchedTo(settledOn(suit, weapons, x), Slot::k_arm, at(-2'000 * k_ms)), y);
                WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
                for (std::int64_t t = 0; t <= drawNs(a); t += 10 * k_ms) {
                    EXPECT_FALSE(handCarryBox(a.state, aim, at(t), {}, a.presentation));
                }
            }
        }
    }
}

TEST(HandCarryBoxTest, WithoutASwitchIsTheCarryOnARobotSlotAndNothingOnAHandSlot) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const r : robotSlots(suit, weapons)) {
            Agent const a = settledOn(suit, weapons, r);
            ASSERT_FALSE(a.state.live.slots.switched_at.has_value());
            WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
            auto const fallback = static_cast<Slot>(fallbackHandSlot(suit, weapons));
            std::optional<HandCarryBox> const c = handCarryBox(a.state, aim, k_now);
            ASSERT_TRUE(c.has_value());
            EXPECT_EQ(c->slot, fallback);
            expectBoxNear(handCarryPose(a.state, aim, fallback), c->box);
        }
        for (Slot const x : handSlots(suit, weapons)) {
            Agent const a = settledOn(suit, weapons, x);
            EXPECT_FALSE(handCarryBox(a.state, aimOf(a.state, 90.0, 0.0), k_now).has_value());
        }
    }
}

// --- weaponBoxPoses ---

// Criterion 5: the kept slot's box is handCarryBox's; every other slot not resting on a forearm is
// as with the carry disengaged (the melee slot the hands' slot).
TEST(WeaponBoxPosesCarryTest, TheKeptSlotIsTheCarryBoxAndEveryOtherSlotIsUnchanged) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const robots = robotSlots(suit, weapons);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robots) {
                std::vector<Agent> agents;
                agents.push_back(switchedTo(settledOn(suit, weapons, x), r));
                for (Slot const r2 : robots) {
                    if (r2 != r)
                        agents.push_back(switchedTo(
                            switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), r2));
                }
                for (Agent const& a : agents) {
                    WeaponAim const aim = aimOf(a.state, 90.0, 15.0);
                    for (std::int64_t const t : {std::int64_t{0}, 40 * k_ms, stowNs(a) - k_ms,
                                                 stowNs(a), 300 * k_ms, 3'000 * k_ms}) {
                        auto const boxes = weaponBoxPoses(a.state, aim, at(t), {}, a.presentation);
                        std::optional<HandCarryBox> const c =
                            handCarryBox(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_TRUE(c.has_value());
                        ASSERT_EQ(c->slot, x);
                        ASSERT_TRUE(boxes[static_cast<std::size_t>(x)].has_value());
                        EXPECT_TRUE(sameBox(c->box, *boxes[static_cast<std::size_t>(x)]))
                            << nameOf(suit) << " t " << t;
                        auto const off =
                            weaponBoxPoses(a.state, aim, at(t), {}, meleeHanded(a.presentation));
                        // The melee and side-arm rests ride the posed forearms of humanArmPoses
                        // (idleWeaponPose), which the carry moves; every other slot is compared.
                        for (std::size_t i = 1; i < k_inventory_slot_count; ++i) {
                            if (i == static_cast<std::size_t>(x)) continue;
                            if (carrierClass(suit, weapons, static_cast<Slot>(i)) ==
                                weapon::WeaponCategoryType::k_side_arm) {
                                continue;
                            }
                            ASSERT_EQ(boxes[i].has_value(), off[i].has_value());
                            if (boxes[i]) {
                                EXPECT_TRUE(sameBox(*boxes[i], *off[i]))
                                    << nameOf(suit) << " kept " << static_cast<int>(x) << " on "
                                    << static_cast<int>(a.state.live.slots.current) << " slot " << i
                                    << " t " << t;
                            }
                        }
                        ++checked;
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// Criterion 11: with an in-hand slot current and no raise, or with the lance out, the recorded
// hands' slot changes nothing any changed function returns.
TEST(HandCarryUnengagedTest, TheRecordedHandSlotChangesNothingWhenNoCarryEngages) {
    auto const expect_same = [](Agent const& a, AgentPresentation const& other, TickPoint now) {
        WeaponAim const aim = aimOf(a.state, 90.0, 20.0);
        auto const b0 = weaponBoxPoses(a.state, aim, now, {}, a.presentation);
        auto const b1 = weaponBoxPoses(a.state, aim, now, {}, other);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            ASSERT_EQ(b0[i].has_value(), b1[i].has_value());
            if (b0[i]) EXPECT_TRUE(sameBox(*b0[i], *b1[i])) << i;
            auto const slot = static_cast<Slot>(i);
            EXPECT_EQ(weaponOpenFraction(a.state, a.presentation, now, slot),
                      weaponOpenFraction(a.state, other, now, slot));
        }
        HumanArmPoses const h0 = humanArmPoses(a.state, aim, now, {}, a.presentation);
        HumanArmPoses const h1 = humanArmPoses(a.state, aim, now, {}, other);
        EXPECT_TRUE(sameArm(h0.left, h1.left));
        EXPECT_TRUE(sameArm(h0.right, h1.right));
        TubeSwitchPoses const t0 = tubeSwitchPoses(a.state, aim, now, {}, a.presentation);
        TubeSwitchPoses const t1 = tubeSwitchPoses(a.state, aim, now, {}, other);
        EXPECT_EQ(t0.incoming.has_value(), t1.incoming.has_value());
        EXPECT_EQ(t0.outgoing.has_value(), t1.outgoing.has_value());
        std::vector<TubeCurve> const c0 = tubeCurves(a.state, aim, now, {}, a.presentation);
        std::vector<TubeCurve> const c1 = tubeCurves(a.state, aim, now, {}, other);
        ASSERT_EQ(c0.size(), c1.size());
        for (std::size_t i = 0; i < c0.size(); ++i) EXPECT_EQ(c0[i].attached, c1[i].attached);
        EXPECT_EQ(sidearmHandShare(a.state, a.presentation, now),
                  sidearmHandShare(a.state, other, now));
        EXPECT_EQ(tubeLiftWeight(a.state, now, a.presentation),
                  tubeLiftWeight(a.state, now, other));
    };
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const hands = handSlots(suit, weapons);
        for (Slot const x : hands) {
            for (Slot const y : hands) {
                if (x == y) continue;
                // X -> Y (an R -> Y switch puts the kept gun away from the carry).
                Agent const xy = switchedTo(settledOn(suit, weapons, x), y);
                for (Agent const& a : {xy}) {
                    for (std::int64_t const t :
                         {std::int64_t{0}, 30 * k_ms, 75 * k_ms, drawNs(a) - k_ms, drawNs(a)}) {
                        SCOPED_TRACE(nameOf(suit) + " t " + std::to_string(t));
                        AgentPresentation unset = a.presentation;
                        unset.hand_slot.reset();
                        expect_same(a, unset, at(t));
                        expect_same(a, meleeHanded(a.presentation), at(t));
                    }
                }
            }
            // The lance out on a robot-carried slot.
            SlotWeapons lance_weapons = weapons;
            lance_weapons[0] = W::k_speed_lance;
            Agent a = switchedTo(settledOn(suit, lance_weapons, x), Slot::k_arm);
            a.state.live.melee.deployed = true;
            for (std::int64_t const t : {std::int64_t{0}, 75 * k_ms, 2'000 * k_ms}) {
                expect_same(a, meleeHanded(a.presentation), at(t));
            }
        }
    }
}

// --- tubeSwitchPoses, tubeLiftWeight, tubeCurves ---

TEST(TubeSwitchCarryTest, NoTubePathRunsForTheGunLoweredIntoOrRaisedOutOfTheCarry) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            if (!tubeSlotOf(stateOf(suit, weapons, x), x).has_value()) continue;
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const down = switchedTo(settledOn(suit, weapons, x), r);
                Agent const up =
                    switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), x);
                for (Agent const& a : {down, up}) {
                    WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
                    for (std::int64_t t = 0; t <= 450 * k_ms; t += k_ms) {
                        TubeSwitchPoses const p =
                            tubeSwitchPoses(a.state, aim, at(t), {}, a.presentation);
                        EXPECT_FALSE(p.incoming.has_value()) << t;
                        EXPECT_FALSE(p.outgoing.has_value()) << t;
                        // The kept or raised gun is the only tube gun on the switch.
                        EXPECT_EQ(tubeLiftWeight(a.state, at(t), a.presentation), 0.0) << t;
                    }
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubeSwitchCarryTest, SwitchesBetweenHandSlotsAndTheMeleeSlotStillRunTheTubePaths) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> hands = handSlots(suit, weapons);
        hands.push_back(Slot::k_melee);
        for (Slot const x : hands) {
            for (Slot const y : hands) {
                if (x == y) continue;
                Agent const a = switchedTo(settledOn(suit, weapons, x), y);
                bool const out = tubeSlotOf(a.state, x).has_value();
                bool const in = tubeSlotOf(a.state, y).has_value();
                WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
                for (std::int64_t const t : {std::int64_t{0}, 30 * k_ms, 70 * k_ms}) {
                    TubeSwitchPoses const p =
                        tubeSwitchPoses(a.state, aim, at(t), {}, a.presentation);
                    EXPECT_EQ(p.outgoing.has_value(), out) << nameOf(suit);
                    EXPECT_EQ(p.incoming.has_value(), in) << nameOf(suit);
                    checked += (out || in) ? 1 : 0;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// Criterion 9: the carried tube gun's two tubes are free, at their rest ends (where they lie with
// the gun drawn and settled), through the lowering, the carry, a robot -> robot switch and the
// raise.
TEST(TubeCurvesCarryTest, TheKeptTubeGunsTubesAreFreeAtTheirRestEnds) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const robots = robotSlots(suit, weapons);
        for (Slot const x : handSlots(suit, weapons)) {
            Agent const drawn = settledOn(suit, weapons, x);
            std::optional<StowSlot> const stow = tubeSlotOf(drawn.state, x);
            if (!stow.has_value()) continue;
            WeaponAim const aim = aimOf(drawn.state, 90.0, 0.0);
            std::vector<TubeCurve> const rest = tubeCurves(drawn.state, aim, k_now);
            for (Slot const r : robots) {
                std::vector<Agent> agents{switchedTo(drawn, r),
                                          switchedTo(switchedTo(drawn, r, at(-2'000 * k_ms)), x)};
                for (Slot const r2 : robots) {
                    if (r2 != r)
                        agents.push_back(switchedTo(switchedTo(drawn, r, at(-2'000 * k_ms)), r2));
                }
                for (Agent const& a : agents) {
                    for (std::int64_t t = 0; t <= 450 * k_ms; t += 5 * k_ms) {
                        std::vector<TubeCurve> const curves =
                            tubeCurves(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_EQ(curves.size(), rest.size());
                        for (std::size_t i = 0; i < curves.size(); ++i) {
                            if (curves[i].slot != *stow) continue;
                            EXPECT_FALSE(curves[i].attached) << nameOf(suit) << " t " << t;
                            EXPECT_NEAR(curves[i].shape.bend_mm[3].x, rest[i].shape.bend_mm[3].x,
                                        1e-6);
                            EXPECT_NEAR(curves[i].shape.bend_mm[3].y, rest[i].shape.bend_mm[3].y,
                                        1e-6);
                            EXPECT_NEAR(curves[i].shape.bend_mm[3].z, rest[i].shape.bend_mm[3].z,
                                        1e-6);
                            ++checked;
                        }
                    }
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- humanArmPoses ---

// Criterion 8: settled on a robot-carried slot with a numbered hand slot, the right palm is on the
// carry's grip and the left arm is as with the carry disengaged (laser for the arm slot, ready for
// the large slot).
TEST(HumanArmPosesCarryTest, TheRightHandGripsTheCarryAndTheLeftArmIsUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent a = switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms));
                for (double const pitch : k_band_pitches) {
                    SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " on " +
                                 std::to_string(static_cast<int>(r)) + " pitch " +
                                 std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    HumanArmPoses const arms =
                        humanArmPoses(a.state, aim, k_now, {}, a.presentation);
                    std::optional<HandCarryBox> const c =
                        handCarryBox(a.state, aim, k_now, {}, a.presentation);
                    ASSERT_TRUE(c.has_value());
                    EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                    expectVecNear(
                        gripPalmPoint(c->box, weaponIn(a.state, x), suit, BodySide::k_right),
                        palmCenter(suit, arms.right), k_on_target);
                    HumanArmPoses const off =
                        humanArmPoses(a.state, aim, k_now, {}, meleeHanded(a.presentation));
                    EXPECT_TRUE(sameArm(off.left, arms.left));
                    EXPECT_EQ(arms.left.hold,
                              r == Slot::k_arm ? HandHold::k_laser : HandHold::k_ready);
                }
            }
        }
    }
}

TEST(HumanArmPosesCarryTest, TheLeftHandBlendsOffTheLoweringGunsOwnSettledLeft) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            Agent const a = switchedTo(settledOn(suit, weapons, x), Slot::k_arm);
            SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)));
            for (double const pitch : {-30.0, 0.0, 30.0}) {
                WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                PlayerState as_held = a.state;
                as_held.live.slots.current = static_cast<std::uint8_t>(x);
                HumanArmPoses const own =
                    settledHoldArms(as_held, aim, firingWeaponPose(a.state, aim, x));
                HumanArmPoses const start = humanArmPoses(a.state, aim, at(0), {}, a.presentation);
                EXPECT_EQ(start.left.hold, own.left.hold);
                expectVecNear(palmCenter(suit, own.left), palmCenter(suit, start.left),
                              k_on_target);
                for (std::int64_t const t : {stowNs(a), stowNs(a) + 50 * k_ms}) {
                    HumanArmPoses const done =
                        humanArmPoses(a.state, aim, at(t), {}, a.presentation);
                    HumanArmPoses const rules =
                        humanArmPoses(a.state, aim, at(t), {}, meleeHanded(a.presentation));
                    EXPECT_EQ(done.left.hold, rules.left.hold);
                    expectVecNear(palmCenter(suit, rules.left), palmCenter(suit, done.left), k_tol);
                }
            }
        }
    }
}

// The right arm the Carry rule gives while lowering, built from the header's pieces: `k_grip` on
// `grip(C.box, w_x, right)` with the elbow hint `hint`, solved as `solvedHoldArms` solves it.
HumanArmPose carryRightArm(Agent const& a, WeaponAim const& aim, TickPoint now, Slot x,
                           Vec3<double> const& hint) {
    std::optional<HandCarryBox> const c = handCarryBox(a.state, aim, now, {}, a.presentation);
    EXPECT_TRUE(c.has_value());
    if (!c.has_value()) return {};
    detail::HoldTargets targets;
    targets.right_hold = HandHold::k_grip;
    targets.right = detail::gripTarget(c->box, weaponIn(a.state, x), a.state.spawn.suit_type,
                                       BodySide::k_right);
    targets.right_hint = hint;
    SkeletonPose const torso = torsoSkeletonPose(a.state, aim.frame, {});
    BoneFrame const chest = chestOf(torso);
    return detail::solvedHoldArms(a.state, torso, targets, chest.right * -1.0 - chest.up, 0.0)
        .right;
}

// `H_X`: the right elbow hint of the kept gun's own settled hold.
Vec3<double> keptHint(Agent const& a, WeaponAim const& aim, Slot x) {
    SkeletonPose const torso = torsoSkeletonPose(a.state, aim.frame, {});
    BoneFrame const chest = chestOf(torso);
    return poleBendHint(
        detail::readyArmPose(torso, BodySide::k_right).shoulder,
        holdElbowPole(a.state, aim.frame,
                      holdClassForSlot(a.state.spawn.suit_type, x, a.state.spawn.loadout.weapons)),
        chest.right - chest.up);
}

void expectArmNear(HumanArmPose const& want, HumanArmPose const& got, Length tol) {
    EXPECT_EQ(want.hold, got.hold);
    EXPECT_EQ(want.grip, got.grip);
    expectVecNear(want.shoulder, got.shoulder, tol);
    expectVecNear(want.elbow, got.elbow, tol);
    expectVecNear(want.wrist, got.wrist, tol);
    expectDirNear(want.hand_forward, got.hand_forward, 1e-6);
    expectDirNear(want.hand_up, got.hand_up, 1e-6);
}

// "At the lowering's first tick the right arm's target, grip and hint are those of the kept gun's
// settled hold, and the right arm is continuous there."
TEST(HumanArmPosesCarryTest, AtTheLoweringsFirstTickTheRightArmIsTheKeptGunsSettledHold) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const before = settledOn(suit, weapons, x);
                Agent const a = switchedTo(before, r);
                for (double const pitch : {-45.0, 0.0, 30.0}) {
                    SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " -> " +
                                 std::to_string(static_cast<int>(r)) + " pitch " +
                                 std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    HumanArmPoses const held =
                        humanArmPoses(before.state, aim, at(-16 * k_ms), {}, before.presentation);
                    HumanArmPoses const first =
                        humanArmPoses(a.state, aim, at(0), {}, a.presentation);
                    expectArmNear(held.right, first.right, k_on_target);
                }
            }
        }
    }
}

// While lowering the right hint is `blendedHint(H_X, carry_hint, t_out')`; from `t_out' == 1` on it
// is `carry_hint`.
TEST(HumanArmPosesCarryTest, TheRightElbowHintBlendsFromTheKeptHoldToTheCarryWhileLowering) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const a = switchedTo(settledOn(suit, weapons, x), r);
                for (double const pitch : {-30.0, 0.0, 30.0}) {
                    SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " -> " +
                                 std::to_string(static_cast<int>(r)) + " pitch " +
                                 std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    Vec3<double> const carry_hint = detail::defaultElbowHint(
                        chestOf(torsoSkeletonPose(a.state, aim.frame, {})), BodySide::k_right);
                    TickPoint const half = at(stowNs(a) / 2);
                    double const t_out = slotStowProgress(a.state, a.presentation, half);
                    ASSERT_GT(t_out, 0.0);
                    ASSERT_LT(t_out, 1.0);
                    expectArmNear(
                        carryRightArm(a, aim, half, x,
                                      detail::blendedHint(keptHint(a, aim, x), carry_hint, t_out)),
                        humanArmPoses(a.state, aim, half, {}, a.presentation).right, k_tol);
                    for (std::int64_t const t : {stowNs(a), stowNs(a) + 50 * k_ms}) {
                        ASSERT_EQ(slotStowProgress(a.state, a.presentation, at(t)), 1.0);
                        expectArmNear(carryRightArm(a, aim, at(t), x, carry_hint),
                                      humanArmPoses(a.state, aim, at(t), {}, a.presentation).right,
                                      k_tol);
                    }
                }
            }
        }
    }
}

TEST(HumanArmPosesCarryTest, TheRaisedGunIsGrippedThroughTheDrawAndSettlesBitForBit) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const a =
                    switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), x);
                SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)));
                WeaponAim const aim = aimOf(a.state, 90.0, 0.0);
                std::int64_t const d = drawNs(a);
                for (std::int64_t const t : {std::int64_t{0}, d / 2, d - k_ms}) {
                    HumanArmPoses const arms =
                        humanArmPoses(a.state, aim, at(t), {}, a.presentation);
                    std::optional<HandCarryBox> const c =
                        handCarryBox(a.state, aim, at(t), {}, a.presentation);
                    ASSERT_TRUE(c.has_value());
                    EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                    expectVecNear(
                        gripPalmPoint(c->box, weaponIn(a.state, x), suit, BodySide::k_right),
                        palmCenter(suit, arms.right), k_on_target);
                }
                HumanArmPoses const settled =
                    humanArmPoses(a.state, aim, at(d), {}, a.presentation);
                HumanArmPoses const want =
                    settledHoldArms(a.state, aim, firingWeaponPose(a.state, aim, x));
                EXPECT_TRUE(sameArm(want.left, settled.left));
                EXPECT_TRUE(sameArm(want.right, settled.right));
            }
        }
    }
}

TEST(HumanArmPosesCarryTest, TheBucklerUpLeavesTheCarryingRightArmUnchanged) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons weapons = loadoutOf(suit);
        weapons[0] = W::k_buckler;
        for (Slot const x : handSlots(suit, weapons)) {
            Agent down = switchedTo(settledOn(suit, weapons, x), Slot::k_arm, at(-2'000 * k_ms));
            Agent up = down;
            up.state.live.melee.deployed = true;
            up.state.live.melee.deployed_at = at(-100 * k_ms);
            ASSERT_TRUE(carriedHandSlot(up.state, up.presentation).has_value());
            for (double const pitch : {-30.0, 0.0, 30.0}) {
                WeaponAim const aim = aimOf(down.state, 90.0, pitch);
                HumanArmPoses const a =
                    humanArmPoses(down.state, aim, k_now, {}, down.presentation);
                HumanArmPoses const b = humanArmPoses(up.state, aim, k_now, {}, up.presentation);
                EXPECT_TRUE(sameArm(a.right, b.right)) << nameOf(suit) << " " << pitch;
            }
        }
    }
}

// --- sidearmHandShare, weaponOpenFraction ---

TEST(HandCarryShareTest, AKeptOrRaisedSideArmHasTheFullHandShareAndAKeptGunIsOpen) {
    int side_arms = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            bool const side_arm =
                carrierClass(suit, weapons, x) == weapon::WeaponCategoryType::k_side_arm;
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const down = switchedTo(settledOn(suit, weapons, x), r);
                Agent const up =
                    switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), x);
                for (std::int64_t t = 0; t <= 450 * k_ms; t += 5 * k_ms) {
                    EXPECT_EQ(weaponOpenFraction(down.state, down.presentation, at(t), x), 1.0)
                        << nameOf(suit) << " t " << t;
                    if (side_arm) {
                        EXPECT_EQ(sidearmHandShare(down.state, down.presentation, at(t)), 1.0);
                        if (t < drawNs(up)) {
                            EXPECT_EQ(sidearmHandShare(up.state, up.presentation, at(t)), 1.0);
                        }
                    }
                }
                side_arms += side_arm ? 1 : 0;
            }
        }
    }
    EXPECT_GT(side_arms, 0);
}

// --- carryPutAwaySlot ---

// R -> Y: settled on the robot-carried `r` (switched there from `x` long ago), then switched to
// `y`.
Agent carriedThenTo(suit::SuitType suit, SlotWeapons const& weapons, Slot x, Slot r, Slot y) {
    return switchedTo(switchedTo(settledOn(suit, weapons, x), r, at(-2'000 * k_ms)), y);
}

TEST(CarryPutAwaySlotTest, ARobotToOtherHandSlotSwitchPutsTheKeptGunAway) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const hands = handSlots(suit, weapons);
        for (Slot const x : hands) {
            for (Slot const r : robotSlots(suit, weapons)) {
                for (Slot const y : hands) {
                    if (y == x) continue;
                    Agent const a = carriedThenTo(suit, weapons, x, r, y);
                    EXPECT_EQ(carryPutAwaySlot(a.state, a.presentation), x)
                        << nameOf(suit) << " " << static_cast<int>(x) << " on "
                        << static_cast<int>(r) << " -> " << static_cast<int>(y);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(CarryPutAwaySlotTest, ARobotToMeleeSwitchPutsTheKeptGunAway) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const a = carriedThenTo(suit, weapons, x, r, Slot::k_melee);
                EXPECT_EQ(carryPutAwaySlot(a.state, a.presentation), x) << nameOf(suit);
            }
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptForASwitchBackToTheKeptGun) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                Agent const a = carriedThenTo(suit, weapons, x, r, x);
                ASSERT_TRUE(drawnFromCarry(a.state, a.presentation));
                EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value()) << nameOf(suit);
            }
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptForASwitchBetweenRobotCarriedSlots) {
    suit::SuitType const suit = suit::SuitType::k_heavy;
    SlotWeapons const weapons = loadoutOf(suit);
    for (Slot const x : handSlots(suit, weapons)) {
        for (auto const [r, r2] :
             {std::pair{Slot::k_arm, Slot::k_weapon_4}, std::pair{Slot::k_weapon_4, Slot::k_arm}}) {
            Agent const a = carriedThenTo(suit, weapons, x, r, r2);
            EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value());
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptForEverySwitchThatStartsFromAnInHandSlot) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> from = handSlots(suit, weapons);
        from.push_back(Slot::k_melee);
        std::vector<Slot> to = from;
        for (Slot const r : robotSlots(suit, weapons)) to.push_back(r);
        for (Slot const x : from) {
            for (Slot const y : to) {
                if (x == y) continue;
                Agent const a = switchedTo(settledOn(suit, weapons, x), y);
                EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value())
                    << nameOf(suit) << " " << static_cast<int>(x) << " -> " << static_cast<int>(y);
                if (x == Slot::k_melee) continue;
                // Also after an earlier carry recorded a numbered hands' slot.
                for (Slot const r : robotSlots(suit, weapons)) {
                    Agent const b =
                        switchedTo(carriedThenTo(suit, weapons, x, r, x), y, at(1'000 * k_ms));
                    EXPECT_FALSE(carryPutAwaySlot(b.state, b.presentation).has_value());
                }
            }
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptWhenTheHandsSlotIsTheMeleeSlot) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const r : robotSlots(suit, weapons)) {
            for (Slot const y : handSlots(suit, weapons)) {
                Agent const a = carriedThenTo(suit, weapons, Slot::k_melee, r, y);
                EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value()) << nameOf(suit);
                Agent const b = carriedThenTo(suit, weapons, y, r, Slot::k_weapon_1);
                EXPECT_FALSE(carryPutAwaySlot(b.state, meleeHanded(b.presentation)).has_value());
            }
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptWithTheLanceOut) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons weapons = loadoutOf(suit);
        weapons[0] = W::k_speed_lance;
        std::vector<Slot> const hands = handSlots(suit, weapons);
        ASSERT_GE(hands.size(), 2U);
        Agent a = carriedThenTo(suit, weapons, hands[0], Slot::k_arm, hands[1]);
        ASSERT_EQ(carryPutAwaySlot(a.state, a.presentation), hands[0]);
        a.state.live.melee.deployed = true;
        EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value()) << nameOf(suit);
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptForTheDefaultPresentation) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> slots = handSlots(suit, weapons);
        slots.push_back(Slot::k_melee);
        for (Slot const r : robotSlots(suit, weapons)) slots.push_back(r);
        for (Slot const y : slots) {
            PlayerState state = stateOf(suit, weapons, y);
            EXPECT_FALSE(carryPutAwaySlot(state, AgentPresentation{}).has_value());
            state.live.slots.switched_at = k_now;
            EXPECT_FALSE(carryPutAwaySlot(state, AgentPresentation{}).has_value())
                << nameOf(suit) << " " << static_cast<int>(y);
        }
    }
}

TEST(CarryPutAwaySlotTest, IsNulloptWithARecordedSlotNowRobotCarriedOrEmpty) {
    suit::SuitType const heavy = suit::SuitType::k_heavy;
    SlotWeapons const weapons = loadoutOf(heavy);
    ASSERT_TRUE(robotCarried(heavy, weapons, Slot::k_weapon_4));
    Agent a = carriedThenTo(heavy, weapons, Slot::k_weapon_1, Slot::k_arm, Slot::k_weapon_2);
    ASSERT_EQ(carryPutAwaySlot(a.state, a.presentation), Slot::k_weapon_1);
    a.presentation.hand_slot = static_cast<std::uint8_t>(Slot::k_weapon_4);
    EXPECT_FALSE(carryPutAwaySlot(a.state, a.presentation).has_value());

    suit::SuitType const light = suit::SuitType::k_light;
    SlotWeapons const light_weapons = loadoutOf(light);
    ASSERT_EQ(light_weapons[3], W::k_none);
    Agent b = carriedThenTo(light, light_weapons, Slot::k_weapon_1, Slot::k_arm, Slot::k_weapon_2);
    ASSERT_EQ(carryPutAwaySlot(b.state, b.presentation), Slot::k_weapon_1);
    b.presentation.hand_slot = 3;
    EXPECT_FALSE(carryPutAwaySlot(b.state, b.presentation).has_value());
}

TEST(CarryPutAwaySlotTest, IsNeverTheCarriedHandSlotNorTheCurrentSlot) {
    int engaged = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> occupied;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            if (weapons[i] != W::k_none) occupied.push_back(static_cast<Slot>(i));
        }
        for (Slot const a : occupied) {
            for (Slot const b : occupied) {
                for (Slot const c : occupied) {
                    Agent const ag = switchedTo(
                        switchedTo(settledOn(suit, weapons, a), b, at(-2'000 * k_ms)), c);
                    std::optional<Slot> const put = carryPutAwaySlot(ag.state, ag.presentation);
                    if (!put.has_value()) continue;
                    ++engaged;
                    EXPECT_NE(put, carriedHandSlot(ag.state, ag.presentation));
                    EXPECT_NE(*put, c);
                }
            }
        }
    }
    EXPECT_GT(engaged, 0);
}

// --- handPutAwayProgress ---

TEST(HandPutAwayProgressTest, IsOneWithNoSwitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = stateOf(suit, loadoutOf(suit), Slot::k_weapon_1);
        ASSERT_FALSE(state.live.slots.switched_at.has_value());
        EXPECT_EQ(handPutAwayProgress(state, k_now), 1.0);
    }
}

TEST(HandPutAwayProgressTest, RunsFromZeroToOneOverTheSuitDurationMonotonically) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const y : {Slot::k_melee, Slot::k_weapon_1, Slot::k_weapon_2, Slot::k_arm}) {
            PlayerState state = stateOf(suit, weapons, y);
            state.live.slots.switched_at = k_now;
            std::int64_t const d = toNanos(suit::describe(suit).slot_switch_duration);
            EXPECT_EQ(handPutAwayProgress(state, at(0)), 0.0);
            EXPECT_LT(handPutAwayProgress(state, at(d - k_physics_tick_ns)), 1.0) << nameOf(suit);
            EXPECT_EQ(handPutAwayProgress(state, at(d)), 1.0);
            EXPECT_EQ(handPutAwayProgress(state, at(d + k_physics_tick_ns)), 1.0);
            EXPECT_EQ(handPutAwayProgress(state, at(5'000 * k_ms)), 1.0);
            double last = 0.0;
            for (std::int64_t t = 0; t <= d + 10 * k_ms; t += k_ms / 2) {
                double const p = handPutAwayProgress(state, at(t));
                EXPECT_GE(p, last) << t;
                EXPECT_LE(p, 1.0);
                last = p;
            }
        }
    }
}

TEST(HandPutAwayProgressTest, EqualsTubeOutgoingProgress) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const y : {Slot::k_melee, Slot::k_weapon_1, Slot::k_weapon_2, Slot::k_arm}) {
            PlayerState state = stateOf(suit, weapons, y);
            EXPECT_EQ(handPutAwayProgress(state, k_now), tubeOutgoingProgress(state, k_now));
            state.live.slots.switched_at = k_now;
            for (std::int64_t t = 0; t <= 400 * k_ms; t += k_ms) {
                EXPECT_EQ(handPutAwayProgress(state, at(t)), tubeOutgoingProgress(state, at(t)))
                    << nameOf(suit) << " t " << t;
            }
        }
    }
}

// --- tubeOutgoingPoseOn with a start ---

// The tube-stowed hand slots of `weapons` for `suit`.
std::vector<Slot> tubeHandSlots(suit::SuitType suit, SlotWeapons const& weapons) {
    std::vector<Slot> out;
    for (Slot const x : handSlots(suit, weapons)) {
        if (tubeSlotOf(stateOf(suit, weapons, x), x).has_value()) out.push_back(x);
    }
    return out;
}

TubeSwitchKeys keysOf(PlayerState const& state, Slot slot) {
    std::optional<TubeSwitchKeys> const keys =
        tubeSwitchKeys(state.spawn.suit_type, *tubeSlotOf(state, slot), weaponIn(state, slot));
    EXPECT_TRUE(keys.has_value());
    return keys.value_or(TubeSwitchKeys{});
}

void expectCentreAndAxesNear(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectVecNear(want.center, got.center, k_tol);
    expectDirNear(want.forward, got.forward, 1e-9);
    expectDirNear(want.right, got.right, 1e-9);
    expectDirNear(want.up, got.up, 1e-9);
}

TEST(TubeOutgoingPoseOnTest, AGivenStartIsTheBoxAtZeroAndTheRightHandHoldsItUntilTakeOver) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : tubeHandSlots(suit, weapons)) {
            PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
            for (double const pitch : {-40.0, 0.0, 35.0}) {
                SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " pitch " +
                             std::to_string(pitch));
                WeaponAim const aim = aimOf(state, 90.0, pitch);
                TubeSwitchKeys const keys = keysOf(state, x);
                WeaponBoxPose const start = handCarryPose(state, aim, x);
                SwitchGunPose const zero = tubeOutgoingPoseOn(state, aim, x, keys, 0.0, {}, start);
                expectCentreAndAxesNear(start, zero.box);
                // The half extents are the held envelope, as without a start.
                expectVecNear(tubeOutgoingPoseOn(state, aim, x, keys, 0.0).box.half_extents,
                              zero.box.half_extents, k_tol);
                for (int i = 0; i < 8; ++i) {
                    double const p = k_take_over_end * i / 8.0;
                    EXPECT_EQ(tubeOutgoingPoseOn(state, aim, x, keys, p, {}, start).holder,
                              Holder::k_right_hand)
                        << p;
                }
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(TubeOutgoingPoseOnTest, FromTakeOverOnAGivenStartChangesNothing) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : tubeHandSlots(suit, weapons)) {
            PlayerState const state = stateOf(suit, weapons, Slot::k_arm);
            WeaponAim const aim = aimOf(state, 90.0, 10.0);
            TubeSwitchKeys const keys = keysOf(state, x);
            WeaponBoxPose const start = handCarryPose(state, aim, x);
            std::vector<double> ps{k_take_over_end, k_hand_back_end, 1.0};
            for (double p = k_take_over_end; p < 1.0; p += 0.02) ps.push_back(p);
            for (double const p : ps) {
                SCOPED_TRACE(nameOf(suit) + " p " + std::to_string(p));
                SwitchGunPose const with = tubeOutgoingPoseOn(state, aim, x, keys, p, {}, start);
                SwitchGunPose const without = tubeOutgoingPoseOn(state, aim, x, keys, p);
                EXPECT_EQ(with.holder, without.holder);
                EXPECT_EQ(with.slot, without.slot);
                expectBoxNear(without.box, with.box);
            }
            // The end of the tube leg is the stow box.
            expectBoxNear(tubeStowPose(state, aim, x),
                          tubeOutgoingPoseOn(state, aim, x, keys, 1.0, {}, start).box);
        }
    }
}

// Criterion 4: without a start the path is the documented default (from the firing box) and the
// outgoing gun of a plain hand -> melee switch.
TEST(TubeOutgoingPoseOnTest, WithoutAStartIsThePathFromTheFiringBox) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : tubeHandSlots(suit, weapons)) {
            Agent const a = switchedTo(settledOn(suit, weapons, x), Slot::k_melee);
            WeaponAim const aim = aimOf(a.state, 90.0, -15.0);
            TubeSwitchKeys const keys = keysOf(a.state, x);
            WeaponBoxPose const fire = firingWeaponPose(a.state, aim, x);
            for (int i = 0; i < 40; ++i) {
                double const p = i / 40.0;
                SCOPED_TRACE(nameOf(suit) + " p " + std::to_string(p));
                SwitchGunPose const without = tubeOutgoingPoseOn(a.state, aim, x, keys, p);
                EXPECT_TRUE(sameBox(without.box,
                                    tubeOutgoingPoseOn(a.state, aim, x, keys, p, {}, fire).box));
                TubeSwitchPoses const poses =
                    tubeSwitchPosesAt(a.state, aim, 1.0, p, {}, a.presentation);
                ASSERT_TRUE(poses.outgoing.has_value());
                EXPECT_EQ(poses.outgoing->slot, x);
                EXPECT_EQ(poses.outgoing->holder, without.holder);
                expectBoxNear(without.box, poses.outgoing->box);
            }
            expectCentreAndAxesNear(fire, tubeOutgoingPoseOn(a.state, aim, x, keys, 0.0).box);
        }
    }
}

// --- criterion 2: a tube gun put away from the carry ---

TEST(CarryPutAwayTubeTest, TheKeptTubeGunRunsItsOutgoingPathFromTheCarryToItsStow) {
    int checked = 0;
    bool medium_carrier = false;
    bool from_large = false;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> targets = handSlots(suit, weapons);
        targets.push_back(Slot::k_melee);
        for (Slot const x : tubeHandSlots(suit, weapons)) {
            for (Slot const r : robotSlots(suit, weapons)) {
                for (Slot const y : targets) {
                    if (y == x) continue;
                    SCOPED_TRACE(nameOf(suit) + " " + std::to_string(static_cast<int>(x)) + " on " +
                                 std::to_string(static_cast<int>(r)) + " -> " +
                                 std::to_string(static_cast<int>(y)));
                    Agent const a = carriedThenTo(suit, weapons, x, r, y);
                    WeaponAim const aim = aimOf(a.state, 90.0, 10.0);
                    TubeSwitchKeys const keys = keysOf(a.state, x);
                    WeaponBoxPose const carry = handCarryPose(a.state, aim, x);
                    auto const xi = static_cast<std::size_t>(x);

                    TubeSwitchPoses const first =
                        tubeSwitchPoses(a.state, aim, at(0), {}, a.presentation);
                    ASSERT_TRUE(first.outgoing.has_value());
                    EXPECT_EQ(first.outgoing->slot, x);
                    expectCentreAndAxesNear(carry, first.outgoing->box);
                    TubeSwitchPoses const zero =
                        tubeSwitchPosesAt(a.state, aim, 0.0, 0.0, {}, a.presentation);
                    ASSERT_TRUE(zero.outgoing.has_value());
                    expectCentreAndAxesNear(carry, zero.outgoing->box);

                    for (double p = k_take_over_end; p < 1.0; p += 0.05) {
                        TubeSwitchPoses const poses =
                            tubeSwitchPosesAt(a.state, aim, 1.0, p, {}, a.presentation);
                        ASSERT_TRUE(poses.outgoing.has_value()) << p;
                        expectBoxNear(tubeOutgoingPoseOn(a.state, aim, x, keys, p).box,
                                      poses.outgoing->box);
                    }

                    std::int64_t const d = stowNs(a);
                    for (std::int64_t t = 0; t < d; t += 5 * k_ms) {
                        TubeSwitchPoses const poses =
                            tubeSwitchPoses(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_TRUE(poses.outgoing.has_value()) << t;
                        auto const boxes = weaponBoxPoses(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_TRUE(boxes[xi].has_value());
                        EXPECT_TRUE(sameBox(poses.outgoing->box, *boxes[xi])) << t;
                    }
                    EXPECT_GT(tubeLiftWeight(a.state, at(d / 2), a.presentation), 0.0);
                    for (std::int64_t const t : {d, d + 50 * k_ms}) {
                        EXPECT_FALSE(tubeSwitchPoses(a.state, aim, at(t), {}, a.presentation)
                                         .outgoing.has_value());
                        auto const boxes = weaponBoxPoses(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_TRUE(boxes[xi].has_value());
                        expectBoxNear(tubeStowPose(a.state, aim, x), *boxes[xi]);
                    }
                    if (carrierClass(suit, weapons, x) == weapon::WeaponCategoryType::k_medium) {
                        medium_carrier = true;
                    }
                    if (r != Slot::k_arm) from_large = true;
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_TRUE(medium_carrier);
    EXPECT_TRUE(from_large);
}

// --- criterion 3: a side arm put away from the carry ---

std::optional<Slot> sideArmSlotOf(suit::SuitType suit, SlotWeapons const& weapons) {
    for (Slot const x : handSlots(suit, weapons)) {
        if (carrierClass(suit, weapons, x) == weapon::WeaponCategoryType::k_side_arm) return x;
    }
    return std::nullopt;
}

TEST(CarryPutAwaySideArmTest, TheHandShareIsThePutAwayShareOnTheHandPutAwayClock) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::optional<Slot> const x = sideArmSlotOf(suit, weapons);
        ASSERT_TRUE(x.has_value()) << nameOf(suit);
        std::vector<Slot> targets = handSlots(suit, weapons);
        targets.push_back(Slot::k_melee);
        for (Slot const r : robotSlots(suit, weapons)) {
            for (Slot const y : targets) {
                if (y == *x) continue;
                Agent const a = carriedThenTo(suit, weapons, *x, r, y);
                ASSERT_EQ(carryPutAwaySlot(a.state, a.presentation), *x);
                for (std::int64_t t = 0; t <= stowNs(a) + 20 * k_ms; t += 2 * k_ms) {
                    double const t_x = handPutAwayProgress(a.state, at(t));
                    std::optional<double> const share =
                        sidearmHandShare(a.state, a.presentation, at(t));
                    ASSERT_TRUE(share.has_value());
                    EXPECT_EQ(*share, t_x < 1.0 ? sidearmPutAwayHandShare(t_x) : 0.0)
                        << nameOf(suit) << " -> " << static_cast<int>(y) << " t " << t;
                }
            }
        }
    }
}

TEST(CarryPutAwaySideArmTest, AtTheSwitchTickTheRightPalmIsOnTheCarrysGrip) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::optional<Slot> const x = sideArmSlotOf(suit, weapons);
        ASSERT_TRUE(x.has_value());
        for (Slot const r : robotSlots(suit, weapons)) {
            for (Slot const y : handSlots(suit, weapons)) {
                if (y == *x) continue;
                Agent const a = carriedThenTo(suit, weapons, *x, r, y);
                for (double const pitch : {-30.0, 0.0, 30.0}) {
                    SCOPED_TRACE(nameOf(suit) + " -> " + std::to_string(static_cast<int>(y)) +
                                 " pitch " + std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    HumanArmPoses const arms =
                        humanArmPoses(a.state, aim, at(0), {}, a.presentation);
                    EXPECT_EQ(arms.right.hold, HandHold::k_grip);
                    expectVecNear(gripPalmPoint(handCarryPose(a.state, aim, *x),
                                                weaponIn(a.state, *x), suit, BodySide::k_right),
                                  palmCenter(suit, arms.right), k_on_target);
                }
            }
        }
    }
}

TEST(CarryPutAwaySideArmTest, TheGunArcsOnItsSnapPoseThenRestsOnTheForearm) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::optional<Slot> const x = sideArmSlotOf(suit, weapons);
        ASSERT_TRUE(x.has_value());
        auto const xi = static_cast<std::size_t>(*x);
        for (Slot const r : robotSlots(suit, weapons)) {
            for (Slot const y : handSlots(suit, weapons)) {
                if (y == *x) continue;
                Agent const a = carriedThenTo(suit, weapons, *x, r, y);
                WeaponAim const aim = aimOf(a.state, 90.0, 5.0);
                std::int64_t const d = stowNs(a);
                for (std::int64_t t = 0; t <= d + 30 * k_ms; t += 5 * k_ms) {
                    SCOPED_TRACE(nameOf(suit) + " t " + std::to_string(t));
                    auto const boxes = weaponBoxPoses(a.state, aim, at(t), {}, a.presentation);
                    ASSERT_TRUE(boxes[xi].has_value());
                    if (handPutAwayProgress(a.state, at(t)) < 1.0) {
                        std::optional<SidearmSnapPose> const snap =
                            sidearmSnapPoseOf(a.state, aim, at(t), {}, a.presentation);
                        ASSERT_TRUE(snap.has_value());
                        EXPECT_TRUE(sameBox(snap->gun, *boxes[xi]));
                    } else {
                        expectBoxNear(idleWeaponPose(a.state, aim, at(t), *x, {}, a.presentation),
                                      *boxes[xi]);
                    }
                }
            }
        }
    }
}

// The side arm leaves the carry without a jump: at t_x = 0 the gun is where the carry held it.
TEST(CarryPutAwaySideArmTest, TheGunAtTheSwitchTickIsWhereTheCarryHeldIt) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::optional<Slot> const x = sideArmSlotOf(suit, weapons);
        ASSERT_TRUE(x.has_value());
        auto const xi = static_cast<std::size_t>(*x);
        for (Slot const r : robotSlots(suit, weapons)) {
            Agent const carried = switchedTo(settledOn(suit, weapons, *x), r, at(-2'000 * k_ms));
            for (Slot const y : handSlots(suit, weapons)) {
                if (y == *x) continue;
                Agent const a = switchedTo(carried, y);
                for (double const pitch : {-30.0, 0.0, 30.0}) {
                    SCOPED_TRACE(nameOf(suit) + " -> " + std::to_string(static_cast<int>(y)) +
                                 " pitch " + std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    auto const before =
                        weaponBoxPoses(carried.state, aim, at(0), {}, carried.presentation);
                    auto const after = weaponBoxPoses(a.state, aim, at(0), {}, a.presentation);
                    ASSERT_TRUE(before[xi].has_value());
                    ASSERT_TRUE(after[xi].has_value());
                    expectVecNear(before[xi]->center, after[xi]->center, k_tol);
                    expectDirNear(before[xi]->forward, after[xi]->forward, 1e-6);
                    expectDirNear(before[xi]->up, after[xi]->up, 1e-6);
                }
            }
        }
    }
}

TEST(CarryPutAwaySideArmTest, AtTheSwitchTickTheBoxIsTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::optional<Slot> const x = sideArmSlotOf(suit, weapons);
        ASSERT_TRUE(x.has_value());
        auto const xi = static_cast<std::size_t>(*x);
        for (Slot const r : robotSlots(suit, weapons)) {
            for (Slot const y : handSlots(suit, weapons)) {
                if (y == *x) continue;
                Agent const a = carriedThenTo(suit, weapons, *x, r, y);
                ASSERT_EQ(handPutAwayProgress(a.state, at(0)), 0.0);
                for (double const pitch : {-30.0, 0.0, 30.0}) {
                    SCOPED_TRACE(nameOf(suit) + " -> " + std::to_string(static_cast<int>(y)) +
                                 " pitch " + std::to_string(pitch));
                    WeaponAim const aim = aimOf(a.state, 90.0, pitch);
                    auto const boxes = weaponBoxPoses(a.state, aim, at(0), {}, a.presentation);
                    ASSERT_TRUE(boxes[xi].has_value());
                    WeaponBoxPose const carry = handCarryPose(a.state, aim, *x);
                    expectVecNear(carry.center, boxes[xi]->center, k_tol);
                    expectDirNear(carry.forward, boxes[xi]->forward, 1e-6);
                    expectDirNear(carry.up, boxes[xi]->up, 1e-6);
                    // The half extents are the rest box's, as on the whole snap path.
                    expectVecNear(
                        idleWeaponPose(a.state, aim, at(0), *x, {}, a.presentation).half_extents,
                        boxes[xi]->half_extents, k_tol);
                }
            }
        }
    }
}

// --- the two outgoing clauses of tubeSwitchPosesAt ---

// (a) the previous slot tube-stowed and left, (b) a tube-stowed gun put away from the carry: never
// both, and the outgoing gun's slot is the one of the clause that holds.
TEST(TubeSwitchCarryTest, TheTwoOutgoingClausesNeverBothHold) {
    int a_count = 0;
    int b_count = 0;
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> occupied;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            if (weapons[i] != W::k_none) occupied.push_back(static_cast<Slot>(i));
        }
        for (Slot const s0 : occupied) {
            for (Slot const s1 : occupied) {
                for (Slot const s2 : occupied) {
                    Agent const ag = switchedTo(
                        switchedTo(settledOn(suit, weapons, s0), s1, at(-2'000 * k_ms)), s2);
                    auto const prev = static_cast<Slot>(ag.presentation.previous_slot);
                    bool const a = prev != s2 && tubeSlotOf(ag.state, prev).has_value();
                    std::optional<Slot> const put = carryPutAwaySlot(ag.state, ag.presentation);
                    bool const b = put.has_value() && tubeSlotOf(ag.state, *put).has_value();
                    EXPECT_FALSE(a && b) << nameOf(suit) << " " << static_cast<int>(s0) << " "
                                         << static_cast<int>(s1) << " " << static_cast<int>(s2);
                    if (!a && !b) continue;
                    WeaponAim const aim = aimOf(ag.state, 90.0, 0.0);
                    TubeSwitchPoses const p =
                        tubeSwitchPosesAt(ag.state, aim, 1.0, 0.5, {}, ag.presentation);
                    if (a && carriedHandSlot(ag.state, ag.presentation) != prev) {
                        ASSERT_TRUE(p.outgoing.has_value());
                        EXPECT_EQ(p.outgoing->slot, prev);
                        ++a_count;
                    }
                    if (b) {
                        ASSERT_TRUE(p.outgoing.has_value());
                        EXPECT_EQ(p.outgoing->slot, *put);
                        ++b_count;
                    }
                }
            }
        }
    }
    EXPECT_GT(a_count, 0);
    EXPECT_GT(b_count, 0);
}

// --- weaponOpenFraction of the gun put away from the carry ---

TEST(CarryPutAwayOpenFractionTest, FoldsOnTheHandPutAwayClock) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        std::vector<Slot> const hands = handSlots(suit, weapons);
        for (Slot const x : hands) {
            bool const tube = tubeSlotOf(stateOf(suit, weapons, x), x).has_value();
            for (Slot const r : robotSlots(suit, weapons)) {
                for (Slot const y : hands) {
                    if (y == x) continue;
                    Agent const a = carriedThenTo(suit, weapons, x, r, y);
                    EXPECT_EQ(weaponOpenFraction(a.state, a.presentation, at(0), x), 1.0);
                    for (std::int64_t t = 0; t <= stowNs(a) + 20 * k_ms; t += k_ms) {
                        double const t_x = handPutAwayProgress(a.state, at(t));
                        double want = 0.0;
                        if (t_x < 1.0 && !tube) want = 1.0 - t_x;
                        if (t_x < k_take_over_end && tube) want = 1.0 - t_x / k_take_over_end;
                        EXPECT_NEAR(want, weaponOpenFraction(a.state, a.presentation, at(t), x),
                                    1e-12)
                            << nameOf(suit) << " " << static_cast<int>(x) << " t " << t;
                    }
                }
            }
        }
    }
}

// --- criterion 5: switches that put nothing away from the carry ---

// Melee <-> X switches give the same poses whatever numbered hands' slot is recorded.
TEST(CarryPutAwayUnengagedTest, MeleeAndHandSwitchesIgnoreTheRecordedHandSlot) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = loadoutOf(suit);
        for (Slot const x : handSlots(suit, weapons)) {
            for (auto const [from, to] :
                 {std::pair{Slot::k_melee, x}, std::pair{x, Slot::k_melee}}) {
                Agent const a = switchedTo(settledOn(suit, weapons, from), to);
                for (Slot const h : handSlots(suit, weapons)) {
                    AgentPresentation other = a.presentation;
                    other.hand_slot = static_cast<std::uint8_t>(h);
                    ASSERT_FALSE(carryPutAwaySlot(a.state, other).has_value());
                    for (std::int64_t const t : {std::int64_t{0}, 40 * k_ms, 90 * k_ms}) {
                        SCOPED_TRACE(nameOf(suit) + " t " + std::to_string(t));
                        WeaponAim const aim = aimOf(a.state, 90.0, 10.0);
                        auto const b0 = weaponBoxPoses(a.state, aim, at(t), {}, a.presentation);
                        auto const b1 = weaponBoxPoses(a.state, aim, at(t), {}, other);
                        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                            ASSERT_EQ(b0[i].has_value(), b1[i].has_value());
                            if (b0[i]) EXPECT_TRUE(sameBox(*b0[i], *b1[i])) << i;
                            auto const slot = static_cast<Slot>(i);
                            EXPECT_EQ(weaponOpenFraction(a.state, a.presentation, at(t), slot),
                                      weaponOpenFraction(a.state, other, at(t), slot));
                        }
                        HumanArmPoses const h0 =
                            humanArmPoses(a.state, aim, at(t), {}, a.presentation);
                        HumanArmPoses const h1 = humanArmPoses(a.state, aim, at(t), {}, other);
                        EXPECT_TRUE(sameArm(h0.left, h1.left));
                        EXPECT_TRUE(sameArm(h0.right, h1.right));
                        EXPECT_EQ(sidearmHandShare(a.state, a.presentation, at(t)),
                                  sidearmHandShare(a.state, other, at(t)));
                    }
                }
            }
        }
    }
}

// --- smoke ---

constexpr std::uint64_t k_agent = 7;

PlayerState const* agentIn(WorldState const& world) {
    for (PlayerState const& a : world.agents) {
        if (a.spawn.agent_id == k_agent) return &a;
    }
    return nullptr;
}

// A heavy with sword, chaingun S, impaler M, pistol, mortar and railgun, settled on slot 2,
// switches through stepWorld to the arm slot, then the large slot, then back to slot 2, its
// presentation folded every step. Slot 2's box follows held -> carry -> carry -> held, the right
// palm stays on its grip and slot 2's tubes stay free.
TEST(HandCarrySmokeTest, AHeavyKeepsItsImpalerInTheCarryThroughArmAndLargeSlotsAndRaisesItBack) {
    GameMap const map = flatFloor();
    PlayerState agent;
    agent.spawn.agent_id = k_agent;
    agent.spawn.suit_type = suit::SuitType::k_heavy;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.grounded = true;
    agent.spawn.loadout.weapons = loadoutOf(suit::SuitType::k_heavy);
    agent.live.arm.item = ArmItem::k_weapon;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        agent.live.slots.magazine_rounds[i] = magazineRounds(agent.spawn.loadout.weapons[i]);
    }
    agent.live.slots.current = static_cast<std::uint8_t>(Slot::k_weapon_2);
    WorldState world;
    world.agents.push_back(agent);
    AgentPresentation presentation;

    auto const kept = Slot::k_weapon_2;
    auto const kept_i = static_cast<std::size_t>(kept);
    std::optional<StowSlot> const stow = tubeSlotOf(agent, kept);
    ASSERT_TRUE(stow.has_value());

    enum class Want { k_held, k_carry, k_moving };
    auto const check = [&](PlayerState const& s, Want want, std::string const& what) {
        SCOPED_TRACE(what);
        WeaponAim const aim = weaponAimOf(s);
        auto const boxes = weaponBoxPoses(s, aim, world.tick, {}, presentation);
        ASSERT_TRUE(boxes[kept_i].has_value());
        if (want == Want::k_held) {
            expectBoxNear(heldWeaponPose(s, aim), *boxes[kept_i]);
        } else if (want == Want::k_carry) {
            expectBoxNear(handCarryPose(s, aim, kept), *boxes[kept_i]);
        } else {
            std::optional<HandCarryBox> const c =
                handCarryBox(s, aim, world.tick, {}, presentation);
            ASSERT_TRUE(c.has_value());
            EXPECT_EQ(c->slot, kept);
            EXPECT_TRUE(sameBox(c->box, *boxes[kept_i]));
        }
        HumanArmPoses const arms = humanArmPoses(s, aim, world.tick, {}, presentation);
        EXPECT_EQ(arms.right.hold, HandHold::k_grip);
        expectVecNear(
            gripPalmPoint(*boxes[kept_i], weaponIn(s, kept), s.spawn.suit_type, BodySide::k_right),
            palmCenter(s.spawn.suit_type, arms.right), k_on_target);
    };

    int checks = 0;
    for (Slot const target : {Slot::k_arm, Slot::k_weapon_4, Slot::k_weapon_2}) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(target);
        bool switched = false;
        for (int t = 0; t < 200; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldState const next = stepWorld(world, wi, map, nullptr, nullptr);
            in.intents.select_slot.reset();
            PlayerState const* before = agentIn(world);
            PlayerState const* after = agentIn(next);
            ASSERT_NE(before, nullptr);
            ASSERT_NE(after, nullptr);
            presentation = foldPresentation(presentation, *before, *after, nullptr, next.tick);
            world = next;
            PlayerState const& s = *agentIn(world);
            for (TubeCurve const& c : tubeCurves(s, weaponAimOf(s), world.tick, {}, presentation)) {
                if (c.slot == *stow) EXPECT_FALSE(c.attached) << "tick " << t;
            }
            bool const first =
                !switched && s.live.slots.current == static_cast<std::uint8_t>(target);
            if (first) {
                switched = true;
                check(s, Want::k_moving,
                      "first tick on " + std::to_string(static_cast<int>(target)));
                ++checks;
            }
            if (switched && slotSwitchProgress(s, world.tick) >= 1.0 &&
                slotStowProgress(s, presentation, world.tick) >= 1.0) {
                check(s, target == kept ? Want::k_held : Want::k_carry,
                      "clock end on " + std::to_string(static_cast<int>(target)));
                ++checks;
                break;
            }
        }
        ASSERT_TRUE(switched) << static_cast<int>(target);
    }
    EXPECT_EQ(checks, 6);
}

// A stepWorld run of one agent, its presentation folded every step as the app folds it.
struct PutAwayRun {
    GameMap map = flatFloor();
    WorldState world;
    AgentPresentation presentation;

    PutAwayRun(suit::SuitType suit, SlotWeapons const& weapons, Slot current) {
        PlayerState agent;
        agent.spawn.agent_id = k_agent;
        agent.spawn.suit_type = suit;
        agent.live.vitals.energy = suit::describe(suit).energy;
        agent.live.vitals.armor = suit::describe(suit).armor;
        agent.live.body.grounded = true;
        agent.spawn.loadout.weapons = weapons;
        agent.live.arm.item = ArmItem::k_weapon;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            agent.live.slots.magazine_rounds[i] = magazineRounds(weapons[i]);
        }
        agent.live.slots.current = static_cast<std::uint8_t>(current);
        world.agents.push_back(agent);
    }

    // Selects `target` and steps until it is current and every switch clock has run out, calling
    // `on_tick(state)` on every tick from the first one on `target`. False if it never switched.
    template <class F>
    bool switchAndSettle(Slot target, F&& on_tick) {
        PlayerInputState in;
        in.intents.select_slot = static_cast<std::uint8_t>(target);
        bool switched = false;
        for (int t = 0; t < 200; ++t) {
            in.controls.tick = world.tick + k_physics_tick_ns * ns;
            WorldInput wi;
            wi.agent_inputs.push_back(AgentInput(in));
            WorldState const next = stepWorld(world, wi, map, nullptr, nullptr);
            in.intents.select_slot.reset();
            presentation =
                foldPresentation(presentation, *agentIn(world), *agentIn(next), nullptr, next.tick);
            world = next;
            PlayerState const& s = *agentIn(world);
            if (s.live.slots.current != static_cast<std::uint8_t>(target)) continue;
            switched = true;
            on_tick(s);
            if (slotSwitchProgress(s, world.tick) >= 1.0 &&
                slotStowProgress(s, presentation, world.tick) >= 1.0 &&
                handPutAwayProgress(s, world.tick) >= 1.0) {
                return true;
            }
        }
        return switched;
    }
};

// A medium with sword, chaingun S, impaler M, pistol and railgun on slot 2 switches to the arm
// slot, waits in the carry, then switches to slot 1: slot 2 runs its outgoing tube path from the
// carry to its stow on the suit's duration, its left tube taking it from the hand-back on, while
// slot 1 draws on its incoming path.
TEST(HandCarryPutAwaySmokeTest, AMediumPutsItsKeptImpalerAwayFromTheCarryWhileDrawingSlotOne) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    SlotWeapons const weapons = {W::k_sword,  W::k_chaingun_s, W::k_impaler_m,
                                 W::k_pistol, W::k_none,       W::k_railgun};
    PutAwayRun run(suit, weapons, Slot::k_weapon_2);
    Slot const kept = Slot::k_weapon_2;
    auto const kept_i = static_cast<std::size_t>(kept);
    std::optional<StowSlot> const stow = tubeSlotOf(*agentIn(run.world), kept);
    ASSERT_TRUE(stow.has_value());
    ASSERT_TRUE(tubeSlotOf(*agentIn(run.world), Slot::k_weapon_1).has_value());

    ASSERT_TRUE(run.switchAndSettle(Slot::k_arm, [](PlayerState const&) {}));
    ASSERT_EQ(carriedHandSlot(*agentIn(run.world), run.presentation), kept);

    std::int64_t const d = toNanos(suit::describe(suit).slot_switch_duration);
    int on_path = 0;
    int on_left_tube = 0;
    int drawing = 0;
    bool stowed = false;
    ASSERT_TRUE(run.switchAndSettle(Slot::k_weapon_1, [&](PlayerState const& s) {
        TickPoint const now = run.world.tick;
        SCOPED_TRACE("since switch " + std::to_string(toNanos(now - *s.live.slots.switched_at)));
        WeaponAim const aim = weaponAimOf(s);
        ASSERT_EQ(carryPutAwaySlot(s, run.presentation), kept);
        double const u = handPutAwayProgress(s, now);
        TubeSwitchPoses const poses = tubeSwitchPoses(s, aim, now, {}, run.presentation);
        auto const boxes = weaponBoxPoses(s, aim, now, {}, run.presentation);
        ASSERT_TRUE(boxes[kept_i].has_value());
        if (u < 1.0) {
            EXPECT_LT(toNanos(now - *s.live.slots.switched_at), d);
            ASSERT_TRUE(poses.outgoing.has_value());
            EXPECT_EQ(poses.outgoing->slot, kept);
            // The path from the carry, as the header composes it.
            expectBoxNear(tubeOutgoingPoseOn(s, aim, kept, keysOf(s, kept), u, {},
                                             handCarryPose(s, aim, kept))
                              .box,
                          *boxes[kept_i]);
            for (TubeCurve const& c : tubeCurves(s, aim, now, {}, run.presentation)) {
                if (c.slot == *stow && c.side == TubeSide::k_left) {
                    EXPECT_EQ(c.attached, u >= k_hand_back_end) << u;
                    on_left_tube += c.attached ? 1 : 0;
                }
            }
            ++on_path;
        } else {
            EXPECT_GE(toNanos(now - *s.live.slots.switched_at), d);
            EXPECT_FALSE(poses.outgoing.has_value());
            expectBoxNear(tubeStowPose(s, aim, kept), *boxes[kept_i]);
            stowed = true;
        }
        if (tubeIncomingProgress(s, now) < 1.0) {
            ASSERT_TRUE(poses.incoming.has_value());
            EXPECT_EQ(poses.incoming->slot, Slot::k_weapon_1);
            ++drawing;
        }
    }));
    EXPECT_GT(on_path, 1);
    EXPECT_GT(on_left_tube, 0);
    EXPECT_GT(drawing, 0);
    EXPECT_TRUE(stowed);
}

// The same medium on slot 3 (the pistol) -> arm -> slot 1: the pistol arcs from the carry back
// onto the right forearm on the hand put-away clock.
TEST(HandCarryPutAwaySmokeTest, AMediumPutsItsKeptPistolBackOnTheForearmFromTheCarry) {
    suit::SuitType const suit = suit::SuitType::k_medium;
    SlotWeapons const weapons = {W::k_sword,  W::k_chaingun_s, W::k_impaler_m,
                                 W::k_pistol, W::k_none,       W::k_railgun};
    PutAwayRun run(suit, weapons, Slot::k_weapon_3);
    Slot const kept = Slot::k_weapon_3;
    auto const kept_i = static_cast<std::size_t>(kept);
    ASSERT_EQ(carrierClass(suit, weapons, kept), weapon::WeaponCategoryType::k_side_arm);

    ASSERT_TRUE(run.switchAndSettle(Slot::k_arm, [](PlayerState const&) {}));
    ASSERT_EQ(carriedHandSlot(*agentIn(run.world), run.presentation), kept);

    int arcing = 0;
    bool resting = false;
    ASSERT_TRUE(run.switchAndSettle(Slot::k_weapon_1, [&](PlayerState const& s) {
        TickPoint const now = run.world.tick;
        WeaponAim const aim = weaponAimOf(s);
        ASSERT_EQ(carryPutAwaySlot(s, run.presentation), kept);
        double const u = handPutAwayProgress(s, now);
        auto const boxes = weaponBoxPoses(s, aim, now, {}, run.presentation);
        ASSERT_TRUE(boxes[kept_i].has_value());
        std::optional<double> const share = sidearmHandShare(s, run.presentation, now);
        ASSERT_TRUE(share.has_value());
        if (u < 1.0) {
            EXPECT_EQ(*share, sidearmPutAwayHandShare(u));
            std::optional<SidearmSnapPose> const snap =
                sidearmSnapPoseOf(s, aim, now, {}, run.presentation);
            ASSERT_TRUE(snap.has_value());
            EXPECT_TRUE(sameBox(snap->gun, *boxes[kept_i]));
            ++arcing;
        } else {
            EXPECT_EQ(*share, 0.0);
            expectBoxNear(idleWeaponPose(s, aim, now, kept, {}, run.presentation), *boxes[kept_i]);
            resting = true;
        }
    }));
    EXPECT_GT(arcing, 1);
    EXPECT_TRUE(resting);
}

}  // namespace
}  // namespace unbound
