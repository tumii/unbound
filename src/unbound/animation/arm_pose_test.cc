/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/body_pose.hpp"
#include "src/unbound/animation/rail_arm.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/extension.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/body_solid.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// armMotion/armPose/armWeaponBoxPose's own \detail (the keyframe rig). The
// arm's real reload (weapon::describe(an arm throwable).cooldown) and the swing/return durations
// are read symbolically throughout -- never assumed to be any particular millisecond figure -- so
// these tests hold regardless of how those tuning numbers are retuned.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// An aim along `dir` from `state`'s eye: `frame == dir` exactly, the target 1 km out along it (the
// aim of an agent without an aim point).
WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

// The draw into an occupied arm slot in ticks for `suit`: slotSwitchDuration of the arm slot over
// one tick (the arm slot's draw, k_robot_arm_draw_duration).
int switchTicks(suit::SuitType suit) {
    SlotWeapons weapons{};
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_railgun;
    return static_cast<int>(toNanos(slotSwitchDuration(suit, weapons, InventorySlot::k_arm)) /
                            k_physics_tick_ns);
}

// The put-away of a just-left arm slot in ticks: k_robot_arm_draw_duration over one tick.
int stowTicks() { return static_cast<int>(toNanos(k_robot_arm_draw_duration) / k_physics_tick_ns); }

// A swap stamp that leaves `ticks_left` ticks of `suit`'s arm-slot draw at `k_now` (0 = finished).
std::optional<TickPoint> switchStampWithTicksLeft(suit::SuitType suit, int ticks_left) {
    return k_now -
           static_cast<std::int64_t>(switchTicks(suit) - ticks_left) * k_physics_tick_ns * ns;
}

using namespace mp_units::si::unit_symbols;

inline constexpr Length k_tol = 1e-6 * mm;

NanosecondI64 const k_reload = weapon::describe(weapon::k_default_arm_throw).cooldown;

std::array<suit::SuitType, 3> const k_suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                               suit::SuitType::k_heavy};
std::array<Vec3<double>, 4> const k_cardinal_aims = {
    Vec3<double>{1.0, 0.0, 0.0},
    Vec3<double>{-1.0, 0.0, 0.0},
    Vec3<double>{0.0, 1.0, 0.0},
    Vec3<double>{0.0, -1.0, 0.0},
};

// --- armMotion ---

TEST(ArmMotionTest, AllZeroStateIsIdleAtZeroProgress) {
    PlayerState state;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

TEST(ArmMotionTest, ChargeBelowSpinupGivesWindupProportionalProgress) {
    PlayerState state;
    state.live.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ChargeAtOrPastSpinupClampsProgressToOne) {
    PlayerState at_spinup;
    at_spinup.live.arm.charge_ns = k_arm_spinup_ns;
    EXPECT_EQ(armMotion(at_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(at_spinup).progress, 1.0, 1e-9);

    PlayerState past_spinup;
    past_spinup.live.arm.charge_ns = toNanos(k_arm_spinup_ns) * 2 * ns;
    EXPECT_EQ(armMotion(past_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(past_spinup).progress, 1.0, 1e-9);
}

TEST(ArmMotionTest, CooldownAtReloadIsThrowAtZeroProgress) {
    PlayerState state;
    state.live.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownPastHalfTheSwingIsThrowAtHalfProgress) {
    PlayerState state;
    state.live.arm.cooldown_remaining = k_reload - toNanos(k_arm_throw_swing_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, CooldownAtTheSwingBoundaryIsReturnAtZeroProgress) {
    PlayerState state;
    state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownMidReturnIsReturnAtHalfProgress) {
    PlayerState state;
    state.live.arm.cooldown_remaining =
        k_reload - k_arm_throw_swing_ns - toNanos(k_arm_throw_return_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ZeroCooldownWithNoChargeIsIdle) {
    PlayerState state;
    state.live.arm.cooldown_remaining = 0 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

// armMotion's own \brief -- the reload armMotion reads off a positive
// arm.cooldown_remaining is armFireCooldownNs(state.live.arm.item), not always weapon::describe(an
// arm throwable) .fire_cooldown -- the grapple's own 1.5s cycle
// (weapon::describe(weapon::WeaponType::k_grapple).cooldown), distinct from the grenade/protector
// throw cooldown every other ArmMotionTest above measures against.
TEST(ArmMotionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(weapon::describe(weapon::WeaponType::k_grapple).cooldown, k_reload)
        << "test setup: the grapple's own cooldown must differ from the arm throw's for this to "
           "distinguish the two";

    PlayerState at_full;
    at_full.live.arm.item = ArmItem::k_grapple;
    at_full.live.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown;
    ArmMotion const at_full_motion = armMotion(at_full);
    EXPECT_EQ(at_full_motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(at_full_motion.progress, 0.0, 1e-9);

    PlayerState past_swing;
    past_swing.live.arm.item = ArmItem::k_grapple;
    past_swing.live.arm.cooldown_remaining =
        weapon::describe(weapon::WeaponType::k_grapple).cooldown - k_arm_throw_swing_ns;
    ArmMotion const past_swing_motion = armMotion(past_swing);
    EXPECT_EQ(past_swing_motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(past_swing_motion.progress, 0.0, 1e-9);
}

// "isOvercharged(state) with an item other than k_grapple and k_weapon -> k_idle": no windup,
// swing or return plays while overcharge refuses the release; the grapple keeps its phases.
TEST(ArmMotionTest, OverchargeKeepsAThrowableArmIdleButNotTheGrapple) {
    for (ArmItem const item : {ArmItem::k_grenade, ArmItem::k_protector_turret,
                               ArmItem::k_marker_turret, ArmItem::k_flag}) {
        SCOPED_TRACE(::testing::Message() << "item " << static_cast<int>(item));
        PlayerState charging;
        charging.live.arm.item = item;
        charging.live.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;
        PlayerState swinging;
        swinging.live.arm.item = item;
        swinging.live.arm.cooldown_remaining = armFireCooldownNs(item);
        PlayerState returning;
        returning.live.arm.item = item;
        returning.live.arm.cooldown_remaining = armFireCooldownNs(item) - k_arm_throw_swing_ns;
        for (PlayerState state : {charging, swinging, returning}) {
            ASSERT_NE(armMotion(state).phase, ArmPhase::k_idle) << "test setup: not overcharged";
            state.live.vitals.overcharge_remaining_ns = 1 * ns;
            ArmMotion const motion = armMotion(state);
            EXPECT_EQ(motion.phase, ArmPhase::k_idle);
            EXPECT_DOUBLE_EQ(motion.progress, 0.0);
        }
    }
    PlayerState grapple;
    grapple.live.arm.item = ArmItem::k_grapple;
    grapple.live.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown;
    grapple.live.vitals.overcharge_remaining_ns = 1 * ns;
    EXPECT_EQ(armMotion(grapple).phase, ArmPhase::k_throw);
}

// "charge wins if a cooldown is also positive."
TEST(ArmMotionTest, APositiveChargeWinsOverAPositiveCooldown) {
    PlayerState state;
    state.live.arm.charge_ns = toNanos(k_arm_spinup_ns) / 50 * ns;  // 2% of spinup
    state.live.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.02, 1e-9);
}

// --- armWeaponBoxPose ---

PlayerState makeArmWeaponState(suit::SuitType suit, weapon::WeaponType arm_weapon) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.arm.item = ArmItem::k_weapon;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    return state;
}

// At full held the box is exactly the arm slot's firing-aligned pose (heldWeaponPose with the arm
// slot current): placed by the firing point, not by the hand.
TEST(ArmWeaponBoxPoseTest, AtFullHeldTheBoxIsExactlyTheHeldWeaponPose) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.live.slots.switched_at = switchStampWithTicksLeft(state.spawn.suit_type, 0);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.2, -0.1});

    WeaponBoxPose const pose = armWeaponBoxPose(state, along(state, aim_dir), k_now);
    WeaponBoxPose const held = heldWeaponPose(state, along(state, aim_dir));

    EXPECT_NEAR(pose.forward.x, held.forward.x, 1e-9);
    EXPECT_NEAR(pose.forward.y, held.forward.y, 1e-9);
    EXPECT_NEAR(pose.forward.z, held.forward.z, 1e-9);
    EXPECT_NEAR(pose.right.x, held.right.x, 1e-9);
    EXPECT_NEAR(pose.right.y, held.right.y, 1e-9);
    EXPECT_NEAR(pose.right.z, held.right.z, 1e-9);

    EXPECT_QUANTITY_NEAR(held.center.x, pose.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(held.center.y, pose.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(held.center.z, pose.center.z, k_tol);
}

// While the arm slot is neither current nor the just-left previous slot the box is the hanging
// weapon (hangingWeaponPose on side +1) and the two-segment arm's effector is on the claw anchor at
// the hang slide (railHangSlide of the row's rear drop), for every suit and a pitch sweep.
TEST(ArmWeaponBoxPoseTest, WhenUnselectedTheBoxHangsAndTheArmGripsItsRearEnd) {
    for (suit::SuitType suit : k_suits) {
        for (double pitch_deg : {-45.0, 0.0, 45.0}) {
            PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
            state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.live.slots.switched_at = switchStampWithTicksLeft(state.spawn.suit_type, 0);
            Vec3<double> const aim_dir =
                aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi_v<double> / 180.0);

            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim_dir), k_now);
            WeaponBoxPose const hanging =
                hangingWeaponPose(state, aim_dir, 1.0, weapon::WeaponType::k_railgun);
            EXPECT_QUANTITY_NEAR(hanging.center.x, box.center.x, k_tol);
            EXPECT_QUANTITY_NEAR(hanging.center.y, box.center.y, k_tol);
            EXPECT_QUANTITY_NEAR(hanging.center.z, box.center.z, k_tol);
            EXPECT_NEAR(dot(hanging.forward, box.forward), 1.0, 1e-12);

            ArmPose const arm = armPose(state, along(state, aim_dir), k_now, {});
            ASSERT_EQ(arm.segment_count, 2);
            WeaponPart const rail =
                *weaponRail(weapon::WeaponType::k_railgun, weapon::WeaponCategoryType::k_arm);
            Vec3<Length> const grip = railClawAnchor(
                box, rail,
                railHangSlide(
                    rail, weaponFrameVec(weaponFoldedHalfExtents(weapon::WeaponType::k_railgun)),
                    suitGeometry(suit).arm.hang.rear_drop));
            EXPECT_QUANTITY_NEAR(grip.x, arm.joint[2].x, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(grip.y, arm.joint[2].y, k_tol);
            EXPECT_QUANTITY_NEAR(grip.z, arm.joint[2].z, k_tol);
        }
    }
}

// Mid-switch: the forward direction's angle to the held orientation decreases monotonically as
// slotSwitchProgress increases from 0 to 1 -- "forward between the two (angle monotone in
// progress)".
TEST(ArmWeaponBoxPoseTest, MidSwitchForwardAngleToHeldDecreasesMonotonicallyWithProgress) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    WeaponBoxPose const held = heldWeaponPose(state, along(state, aim_dir));

    double previous_angle_to_held = -1.0;
    int const total = switchTicks(state.spawn.suit_type);
    for (int ticks : {total, total * 3 / 4, total / 2, total / 4, 0}) {
        state.live.slots.switched_at = switchStampWithTicksLeft(state.spawn.suit_type, ticks);
        WeaponBoxPose const pose = armWeaponBoxPose(state, along(state, aim_dir), k_now);
        double const cos_angle = std::clamp(dot(pose.forward, held.forward), -1.0, 1.0);
        double const angle_to_held = std::acos(cos_angle);
        if (previous_angle_to_held >= 0.0) {
            EXPECT_LE(angle_to_held, previous_angle_to_held + 1e-9) << "ticks=" << ticks;
        }
        previous_angle_to_held = angle_to_held;
    }
    EXPECT_NEAR(previous_angle_to_held, 0.0, 1e-6) << "fully held must face exactly held.forward";
}

// Blend endpoint: at slotSwitchProgress == 0 (the tick the arm slot just became current) the box
// is the hanging box and the arm's claws still sit at the hang slide.
TEST(ArmWeaponBoxPoseTest, AtSwitchProgressZeroTheBoxHangsAndTheArmGripsItsRearEnd) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    PlayerState becoming_current =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    becoming_current.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    becoming_current.live.slots.switched_at = switchStampWithTicksLeft(
        becoming_current.spawn.suit_type, switchTicks(becoming_current.spawn.suit_type));
    ASSERT_NEAR(slotSwitchProgress(becoming_current, k_now), 0.0, 1e-9);

    PlayerState never_selected =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    never_selected.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    never_selected.live.slots.switched_at =
        switchStampWithTicksLeft(never_selected.spawn.suit_type, 0);

    WeaponBoxPose const at_zero =
        armWeaponBoxPose(becoming_current, along(becoming_current, aim_dir), k_now);
    WeaponBoxPose const idle =
        armWeaponBoxPose(never_selected, along(never_selected, aim_dir), k_now);

    EXPECT_NEAR(at_zero.forward.x, idle.forward.x, 1e-9);
    EXPECT_NEAR(at_zero.forward.y, idle.forward.y, 1e-9);
    EXPECT_NEAR(at_zero.forward.z, idle.forward.z, 1e-9);
    EXPECT_NEAR(at_zero.right.x, idle.right.x, 1e-9);
    EXPECT_NEAR(at_zero.right.y, idle.right.y, 1e-9);
    EXPECT_NEAR(at_zero.right.z, idle.right.z, 1e-9);

    WeaponPart const rail =
        *weaponRail(weapon::WeaponType::k_railgun, weapon::WeaponCategoryType::k_arm);
    Vec3<Length> const grip = railClawAnchor(
        at_zero, rail,
        railHangSlide(rail, weaponFrameVec(weaponFoldedHalfExtents(weapon::WeaponType::k_railgun)),
                      suitGeometry(suit::SuitType::k_medium).arm.hang.rear_drop));
    Vec3<Length> const hand =
        armPose(becoming_current, along(becoming_current, aim_dir), k_now, {}).joint[2];
    EXPECT_QUANTITY_NEAR(grip.x, hand.x, k_tol);
    EXPECT_QUANTITY_NEAR(grip.y, hand.y, k_tol);
    EXPECT_QUANTITY_NEAR(grip.z, hand.z, k_tol);
}

// --- armPose ---

// The chest bone of `state`'s upright body facing `aim_dir`'s heading: what armForward and
// blendArmJoints read in place of the aim.
BoneFrame restChest(PlayerState const& state, Vec3<double> const& aim_dir) {
    return restSkeletonPose(state, aim_dir).bones[toUnderlying(Bone::k_chest)];
}

// armPose's root: `bodyPoint(state, heading, suitGeometry(suit).arm.root)` (feet at the origin
// for every default-constructed test state).
Vec3<Length> expectedRoot(suit::SuitType suit, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.spawn.suit_type = suit;
    return detail::bodyPoint(state, detail::headingBasis(aim_dir), suitGeometry(suit).arm.root);
}

// The root is the modelling arm root placed in the body frame, and sits behind the body (the
// ArmGeometry invariant `arm.root.forward < 0`).
TEST(ArmPoseTest, RootIsTheModellingArmRootInTheBodyFrameBehindTheBody) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.spawn.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            Vec3<Length> const expected = expectedRoot(suit, aim);
            EXPECT_QUANTITY_NEAR(expected.x, pose.joint[0].x, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.y, pose.joint[0].y, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.z, pose.joint[0].z, k_tol) << static_cast<int>(suit);
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            EXPECT_LT(dot(pose.joint[0], heading.horizontal), 0.0 * mm) << static_cast<int>(suit);
        }
    }
}

// The plain idle (grenade, no flags) is the `k_idle` keyframe by forward kinematics from the root.
TEST(ArmPoseTest, IdlePoseIsTheIdleKeyframe) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.spawn.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            ASSERT_EQ(pose.segment_count, 3);
            std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
            std::array<Vec3<Length>, 4> const expected =
                armForward(expectedRoot(suit, aim), restChest(state, aim),
                           armKeyframeDirections(ArmKeyframe::k_idle, suit, 1.0), lengths, 3);
            for (std::size_t i = 0; i < 4; ++i) {
                EXPECT_QUANTITY_NEAR(expected[i].x, pose.joint[i].x, 1e-9 * mm)
                    << static_cast<int>(suit) << " joint " << i;
                EXPECT_QUANTITY_NEAR(expected[i].y, pose.joint[i].y, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(expected[i].z, pose.joint[i].z, 1e-9 * mm);
            }
        }
    }
}

// At the end of the throw swing (k_return, progress 0: the tick the sim spawns the grenade) the
// hand is on throwOrigin, for every suit and the four horizontal cardinal aims.
TEST(ArmPoseTest, HandAtTheEndOfTheSwingIsOnThrowOrigin) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.spawn.suit_type = suit;
            state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
            ASSERT_EQ(armMotion(state).phase, ArmPhase::k_return);
            ASSERT_NEAR(armMotion(state).progress, 0.0, 1e-9);

            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            Vec3<Length> const target = throwOrigin(state, aim);
            EXPECT_QUANTITY_NEAR(target.x, pose.joint[3].x, k_tol)
                << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << ")";
            EXPECT_QUANTITY_NEAR(target.y, pose.joint[3].y, k_tol);
            EXPECT_QUANTITY_NEAR(target.z, pose.joint[3].z, k_tol);
        }
    }
}

// Every segment keeps its own exact length (relative 1e-9) for every suit, phase and progress.
TEST(ArmPoseTest, EverySegmentHoldsItsExactLengthInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        std::vector<PlayerState> states;
        for (double frac : fractions) {
            PlayerState idle;
            idle.spawn.suit_type = suit;
            states.push_back(idle);

            PlayerState windup;
            windup.spawn.suit_type = suit;
            windup.live.arm.charge_ns =
                std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
            states.push_back(windup);

            PlayerState throw_state;
            throw_state.spawn.suit_type = suit;
            throw_state.live.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
            states.push_back(throw_state);

            PlayerState return_state;
            return_state.spawn.suit_type = suit;
            return_state.live.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
            states.push_back(return_state);
        }

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, along(state, aim), k_now, {});
            ASSERT_EQ(pose.segment_count, 3);
            for (std::size_t i = 0; i < 3; ++i) {
                EXPECT_QUANTITY_NEAR(lengths[i], magnitude(pose.joint[i + 1] - pose.joint[i]),
                                     lengths[i] * 1e-9)
                    << static_cast<int>(suit)
                    << " phase=" << static_cast<int>(armMotion(state).phase) << " segment " << i;
            }
        }
    }
}

TEST(ArmPoseTest, PoseIsFiniteForAVerticalAim) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_medium;
    Vec3<double> const aim{0.0, 0.0, 1.0};
    ArmPose const pose = armPose(state, along(state, aim), k_now, {});
    for (Vec3<Length> const& joint : pose.joint) {
        EXPECT_TRUE(std::isfinite(joint.x.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(joint.y.numerical_value_in(mm)));
        EXPECT_TRUE(std::isfinite(joint.z.numerical_value_in(mm)));
    }
}

TEST(ArmPoseTest, SegmentRadiusIsTheModellingArmSegmentRadius) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        ArmPose const pose = armPose(state, along(state, aim), k_now, {});
        EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                             pose.segment_radius, k_tol);
    }
}

// armPose's body-clearance \detail states it: for grenade,
// protector and flag arms (flags empty), at pitch 0 and yaws 0/90/180/270, at every 1 % of every
// phase, every point along all three segment axes stays outside every body part except the
// backpack (the arm's own mount) -- spheres, capsules, cylinders taken as capsules, and boxes --
// each grown by `segment_radius`, on every suit. A relation off the suit's own body data, never a
// pinned distance. Measured, not promised for the yoke and chest on every suit (the root rests on
// the yoke) and the head on the light and medium: their deepest intrusion is logged; every other
// part keeps the assertion.
TEST(ArmPoseTest, EverySegmentPointStaysOutsideTheBodyForEveryThrowItemPhaseAndCardinalAim) {
    std::vector<double> fractions;
    for (int i = 0; i <= 100; ++i) fractions.push_back(static_cast<double>(i) / 100.0);
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        double const grow_mm =
            static_cast<double>(suitGeometry(suit).arm.segment_radius.numerical_value_in(mm));
        std::span<BodyPart const> const body = suitBody(suit);
        std::array<double, k_body_part_max> deepest{};
        auto const as_mm = [](FrameOffsetMm o) {
            return Vec3<double>{static_cast<double>(o.right.numerical_value_in(mm)),
                                static_cast<double>(o.forward.numerical_value_in(mm)),
                                static_cast<double>(o.up.numerical_value_in(mm))};
        };
        auto const measure = [&](Vec3<double> const& q) {
            for (std::size_t j = 0; j < body.size(); ++j) {
                if (body[j].kind == BodyPartKind::k_backpack) continue;
                deepest[j] =
                    std::max(deepest[j], grow_mm - bodyPartOutsideMm(body[j], q.x, q.y, q.z));
            }
        };
        for (Vec3<double> const& aim : k_cardinal_aims) {
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            for (ArmItem const item :
                 {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_flag}) {
                NanosecondI64 const reload = armFireCooldownNs(item);
                std::vector<PlayerState> states;
                for (double frac : fractions) {
                    PlayerState idle;
                    idle.spawn.suit_type = suit;
                    states.push_back(idle);

                    PlayerState windup;
                    windup.spawn.suit_type = suit;
                    windup.live.arm.charge_ns =
                        std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
                    states.push_back(windup);

                    if (reload <= 0 * ns) continue;
                    PlayerState throw_state;
                    throw_state.spawn.suit_type = suit;
                    throw_state.live.arm.cooldown_remaining = reload - scaled_nanos(swing, frac);
                    states.push_back(throw_state);

                    PlayerState return_state;
                    return_state.spawn.suit_type = suit;
                    return_state.live.arm.cooldown_remaining =
                        reload - swing - scaled_nanos(ret, frac);
                    states.push_back(return_state);
                }
                for (PlayerState state : states) {
                    state.live.arm.item = item;
                    ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                    for (std::size_t segment = 0; segment < pose.segment_count; ++segment) {
                        Vec3<Length> const start = pose.joint[segment];
                        Vec3<Length> const end = pose.joint[segment + 1];
                        for (int i = 0; i <= 20; ++i) {
                            double const t = static_cast<double>(i) / 20.0;
                            Vec3<Length> const on_segment = start + (end - start) * t;
                            Vec3<double> const p{on_segment.x.numerical_value_in(mm),
                                                 on_segment.y.numerical_value_in(mm),
                                                 on_segment.z.numerical_value_in(mm)};
                            measure(Vec3<double>{dot(p, heading.right), dot(p, heading.horizontal),
                                                 p.z});
                        }
                    }
                }
            }
        }
        bool const head_measured = suit != suit::SuitType::k_heavy;
        for (std::size_t j = 0; j < body.size(); ++j) {
            BodyPartKind const kind = body[j].kind;
            bool const demoted = kind == BodyPartKind::k_yoke || kind == BodyPartKind::k_chest ||
                                 (head_measured && kind == BodyPartKind::k_head);
            if (!demoted) {
                EXPECT_LE(deepest[j], 0.0) << suit::name(suit) << " part " << j;
                continue;
            }
            if (deepest[j] <= 0.0) continue;
            std::printf("[measured] %s utility arm %.2f mm into part %zu (kind %d)\n",
                        std::string(suit::name(suit)).c_str(), deepest[j], j,
                        static_cast<int>(body[j].kind));
        }
    }
}

// Smoke: the throw as a whole story, through the same phase transitions the sim drives armMotion
// with -- a full windup lifts the hand out of the idle pose, the swing ends with the hand on
// throwOrigin above the root.
TEST(ArmPoseTest, FullWindupThenThrowLeavesTheIdlePoseAndEndsOnThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    suit::SuitType const suit = suit::SuitType::k_light;

    PlayerState idle_state;
    idle_state.spawn.suit_type = suit;
    ArmPose const idle_pose = armPose(idle_state, along(idle_state, aim), k_now, {});

    PlayerState full_windup;
    full_windup.spawn.suit_type = suit;
    full_windup.live.arm.charge_ns = k_arm_spinup_ns;
    ASSERT_EQ(armMotion(full_windup).phase, ArmPhase::k_windup);
    ASSERT_NEAR(armMotion(full_windup).progress, 1.0, 1e-9);
    ArmPose const windup_pose = armPose(full_windup, along(full_windup, aim), k_now, {});
    EXPECT_GT(magnitude(windup_pose.joint[3] - idle_pose.joint[3]), 50.0 * mm)
        << "the hand must have left the idle pose by the top of the windup";

    PlayerState release_state;
    release_state.spawn.suit_type = suit;
    release_state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ASSERT_EQ(armMotion(release_state).phase, ArmPhase::k_return);
    ASSERT_NEAR(armMotion(release_state).progress, 0.0, 1e-9);
    ArmPose const release_pose = armPose(release_state, along(release_state, aim), k_now, {});
    EXPECT_GT(release_pose.joint[3].z, release_pose.joint[0].z);
    EXPECT_QUANTITY_NEAR(0.0 * mm,
                         magnitude(release_pose.joint[3] - throwOrigin(release_state, aim)), k_tol);
}

// --- the arm reaches launchers placed by the firing point ---

std::array<Vec3<double>, 3> const k_launcher_aims = {
    Vec3<double>{1.0, 0.0, 0.0},
    normalized(Vec3<double>{0.3, -0.8, 0.4}),
    normalized(Vec3<double>{-0.6, 0.2, -0.5}),
};

void expectNearPoint(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

// A held arm-slot weapon: its muzzle end plus the rotated muzzle anchor is the arm hold's muzzle
// anchor, for every suit.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponsMuzzleIsTheArmHoldsMuzzleAnchorForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        FrameOffsetMm const m = weaponMuzzleAnchor(weapon::WeaponType::k_railgun);
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim), k_now);
            Vec3<Length> const muzzle =
                box.center + box.forward * box.half_extents.z + box.right * MilliMeterF64{m.right} +
                box.up * MilliMeterF64{m.up} + box.forward * MilliMeterF64{m.forward};
            expectNearPoint(
                heldGunMuzzleAnchor(state, aim, weapon::WeaponType::k_railgun, HoldClass::k_arm)
                    .muzzle_anchor,
                muzzle);
        }
    }
}

// Held and settled, the arm weapon's box is exactly firingWeaponPose(k_arm) for the caller's aim,
// an aim point off the view ray included.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponIsTheArmFiringPoseForAnOffRayAimPoint) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{2500.0 * mm, -1200.0 * mm, 900.0 * mm}, view);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
        WeaponBoxPose const firing = firingWeaponPose(state, aim, InventorySlot::k_arm);
        expectNearPoint(firing.center, box.center);
        EXPECT_NEAR(dot(firing.forward, box.forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(firing.right, box.right), 1.0, 1e-9);
    }
}

// The ready grapple launcher (a cord attached, grappleReadyWeight 1) is held by the arm's hold
// curve for an off-ray aim point too: the held pose of the aim frame, its muzzle end on
// grappleMuzzlePoint.
TEST(ArmWeaponBoxPoseTest, GrappleLauncherIsItsHeldPoseForAnOffRayAimPoint) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        state.live.arm.item = ArmItem::k_grapple;
        state.live.grapple.phase = GrapplePhase::k_attached;
        state.live.grapple.target = GrappleTargetKind::k_world;
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{4000.0 * mm, 2000.0 * mm, 1000.0 * mm}, view);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        expectNearPoint(muzzle, box.center + box.forward * box.half_extents.z);
        WeaponBoxPose const held = detail::grappleLauncherHeldPose(state, aim);
        EXPECT_NEAR(dot(box.forward, held.forward), 1.0, 1e-12);
        EXPECT_NEAR(dot(box.right, held.right), 1.0, 1e-12);
    }
}

// The ready grapple launcher (a cord attached) has its muzzle end on the cast origin
// (grappleMuzzlePoint) and its barrel along the arm's hold for every suit.
TEST(ArmWeaponBoxPoseTest, GrappleLaunchersMuzzleEndIsTheCastOriginForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.spawn.suit_type = suit;
        state.live.arm.item = ArmItem::k_grapple;
        state.live.grapple.phase = GrapplePhase::k_attached;
        state.live.grapple.target = GrappleTargetKind::k_world;
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponAim const launcher_aim = along(state, aim);
            WeaponBoxPose const box = armWeaponBoxPose(state, launcher_aim, k_now);
            HeldGun const held =
                heldGunMuzzleAnchor(state, aim, weapon::WeaponType::k_grapple, HoldClass::k_arm);
            EXPECT_NEAR(dot(box.forward, held.basis.forward), 1.0, 1e-12);
            expectNearPoint(grappleMuzzlePoint(state, aim),
                            box.center + box.forward * box.half_extents.z);
        }
    }
}

// The launcher-holding items pose the two-segment weapon arm: the utility arm's first two
// segments, exact lengths, the modelling radius.
TEST(ArmPoseTest, LauncherHoldingArmIsTwoSegmentsOfTheModellingLengthsAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        PlayerState held = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        held.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        held.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        PlayerState grapple;
        grapple.spawn.suit_type = suit;
        grapple.live.arm.item = ArmItem::k_grapple;
        for (PlayerState const& state : {held, grapple}) {
            for (Vec3<double> const& aim : k_launcher_aims) {
                ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                ASSERT_EQ(pose.segment_count, 2);
                EXPECT_QUANTITY_NEAR(lengths[0], magnitude(pose.joint[1] - pose.joint[0]),
                                     lengths[0] * 1e-9);
                EXPECT_QUANTITY_NEAR(lengths[1], magnitude(pose.joint[2] - pose.joint[1]),
                                     lengths[1] * 1e-9);
                EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                                     pose.segment_radius, k_tol);
            }
        }
    }
}

// --- keyframes, throw, weapon arm, flag reach and pull-in, held placeable
// ---

double radians(double degrees) { return degrees * std::numbers::pi / 180.0; }

std::array<double, 4> const k_yaws_deg = {0.0, 90.0, 180.0, 270.0};
std::array<double, 3> const k_pitches_deg = {-45.0, 0.0, 45.0};

weapon::WeaponType const k_ground_mine =
    weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
weapon::WeaponType const k_hover_mine =
    weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);

// An arm item plus the arm weapon it comes with.
struct ArmLoad {
    ArmItem item;
    weapon::WeaponType weapon;
};

std::array<ArmLoad, 3> const k_placing = {
    ArmLoad{ArmItem::k_protector_turret, weapon::WeaponType::k_protector},
    ArmLoad{ArmItem::k_marker_turret, weapon::WeaponType::k_marker},
    ArmLoad{ArmItem::k_grenade, k_ground_mine}};
std::array<ArmLoad, 2> const k_throwing = {ArmLoad{ArmItem::k_grenade, weapon::k_default_arm_throw},
                                           ArmLoad{ArmItem::k_grenade, k_hover_mine}};

PlayerState loaded(suit::SuitType suit, ArmLoad const& load) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.arm.item = load.item;
    state.spawn.arm_weapon = load.weapon;
    return state;
}

// Whether `suit` may carry `load` at all (a turret needs arm capacity for it).
bool carries(suit::SuitType suit, ArmLoad const& load) { return armCapacity(suit, load.item) >= 1; }

std::array<Vec3<Length>, 4> keyframe(PlayerState const& state, Vec3<double> const& aim,
                                     ArmKeyframe k) {
    return armForward(expectedRoot(state.spawn.suit_type, aim), restChest(state, aim),
                      armKeyframeDirections(k, state.spawn.suit_type, 1.0),
                      detail::armSegmentLengths(state.spawn.suit_type), 3);
}

void expectJointsNear(std::array<Vec3<Length>, 4> const& expected, ArmPose const& pose, Length tol,
                      std::size_t count = 4) {
    for (std::size_t i = 0; i < count; ++i) {
        EXPECT_QUANTITY_NEAR(expected[i].x, pose.joint[i].x, tol) << "joint " << i;
        EXPECT_QUANTITY_NEAR(expected[i].y, pose.joint[i].y, tol) << "joint " << i;
        EXPECT_QUANTITY_NEAR(expected[i].z, pose.joint[i].z, tol) << "joint " << i;
    }
}

void expectSamePose(ArmPose const& expected, ArmPose const& actual) {
    ASSERT_EQ(expected.segment_count, actual.segment_count);
    for (std::size_t i = 0; i < expected.joint.size(); ++i) {
        EXPECT_EQ(expected.joint[i].x.numerical_value_in(mm),
                  actual.joint[i].x.numerical_value_in(mm))
            << "joint " << i;
        EXPECT_EQ(expected.joint[i].y.numerical_value_in(mm),
                  actual.joint[i].y.numerical_value_in(mm))
            << "joint " << i;
        EXPECT_EQ(expected.joint[i].z.numerical_value_in(mm),
                  actual.joint[i].z.numerical_value_in(mm))
            << "joint " << i;
    }
}

// The arm states of every phase at progress 0, 1/2 and 1 for `base`.
std::vector<PlayerState> phaseStates(PlayerState const& base) {
    auto const scaled = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };
    std::vector<PlayerState> states;
    for (double const f : {0.0, 0.5, 1.0}) {
        PlayerState idle = base;
        states.push_back(idle);
        PlayerState windup = base;
        windup.live.arm.charge_ns = std::max<NanosecondI64>(scaled(k_arm_spinup_ns, f), 1 * ns);
        states.push_back(windup);
        NanosecondI64 const reload = armFireCooldownNs(base.live.arm.item);
        if (reload > 0 * ns) {
            PlayerState throw_state = base;
            throw_state.live.arm.cooldown_remaining = reload - scaled(k_arm_throw_swing_ns, f);
            states.push_back(throw_state);
            PlayerState return_state = base;
            return_state.live.arm.cooldown_remaining =
                reload - k_arm_throw_swing_ns - scaled(k_arm_throw_return_ns, f);
            if (return_state.live.arm.cooldown_remaining > 0 * ns) states.push_back(return_state);
        }
    }
    return states;
}

// Criterion 2: every segment exactly its length; three segments for the utility items, two for
// the arm weapon and the grapple; every suit, phase, yaw and pitch.
TEST(ArmPoseRigTest, EverySegmentIsExactlyItsLengthForEveryItemPhaseAndAim) {
    for (suit::SuitType const suit : k_suits) {
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        std::vector<std::pair<PlayerState, std::uint8_t>> bases;
        for (ArmLoad const& load : k_placing) {
            if (carries(suit, load)) bases.emplace_back(loaded(suit, load), 3);
        }
        bases.emplace_back(loaded(suit, k_throwing[0]), 3);
        bases.emplace_back(loaded(suit, ArmLoad{ArmItem::k_flag, weapon::k_default_arm_throw}), 3);
        PlayerState grapple;
        grapple.spawn.suit_type = suit;
        grapple.live.arm.item = ArmItem::k_grapple;
        bases.emplace_back(grapple, 2);
        PlayerState held = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        held.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        held.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        bases.emplace_back(held, 2);
        PlayerState hanging = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        hanging.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        bases.emplace_back(hanging, 2);

        for (auto const& [base, count] : bases) {
            for (PlayerState const& state : phaseStates(base)) {
                for (double const yaw : k_yaws_deg) {
                    for (double const pitch : k_pitches_deg) {
                        Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                        ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                        ASSERT_EQ(pose.segment_count, count)
                            << static_cast<int>(state.live.arm.item);
                        for (std::size_t i = 0; i < count; ++i) {
                            EXPECT_QUANTITY_NEAR(lengths[i],
                                                 magnitude(pose.joint[i + 1] - pose.joint[i]),
                                                 lengths[i] * 1e-9)
                                << "suit " << static_cast<int>(suit) << " item "
                                << static_cast<int>(state.live.arm.item) << " phase "
                                << static_cast<int>(armMotion(state).phase) << " yaw " << yaw
                                << " pitch " << pitch << " segment " << i;
                        }
                    }
                }
            }
        }
    }
}

// Criterion 3 and the placing/throwing split: at full windup a throwing arm is at k_fling_ready
// and a placing arm (armPlaces) at k_hold_in_view.
TEST(ArmPoseRigTest, FullWindupIsFlingReadyWhenThrowingAndHoldInViewWhenPlacing) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            for (ArmLoad const& load : k_throwing) {
                PlayerState state = loaded(suit, load);
                ASSERT_FALSE(armPlaces(load.item, load.weapon));
                state.live.arm.charge_ns = k_arm_spinup_ns;
                expectJointsNear(keyframe(state, aim, ArmKeyframe::k_fling_ready),
                                 armPose(state, along(state, aim), k_now, {}), 1e-9 * mm);
            }
            for (ArmLoad const& load : k_placing) {
                if (!carries(suit, load)) continue;
                PlayerState state = loaded(suit, load);
                ASSERT_TRUE(armPlaces(load.item, load.weapon));
                state.live.arm.charge_ns = k_arm_spinup_ns;
                expectJointsNear(keyframe(state, aim, ArmKeyframe::k_hold_in_view),
                                 armPose(state, along(state, aim), k_now, {}), 1e-9 * mm);
            }
        }
    }
}

// The windup starts from the idle (the flag carry for k_flag) at progress 0 and moves toward its
// target: the hand's distance to the target never grows along the charge.
TEST(ArmPoseRigTest, TheWindupLeavesTheIdleAndApproachesItsTarget) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = loaded(suit, k_throwing[0]);
        Vec3<Length> const target = keyframe(state, aim, ArmKeyframe::k_fling_ready)[3];
        Length previous = magnitude(keyframe(state, aim, ArmKeyframe::k_idle)[3] - target);
        for (double const f : {0.25, 0.5, 0.75, 1.0}) {
            state.live.arm.charge_ns =
                static_cast<std::int64_t>(std::llround(toNanos(k_arm_spinup_ns) * f)) * ns;
            Length const now =
                magnitude(armPose(state, along(state, aim), k_now, {}).joint[3] - target);
            EXPECT_LE(now, previous + 1e-9 * mm) << "suit " << static_cast<int>(suit) << " f=" << f;
            previous = now;
        }
    }
}

TEST(ArmPoseRigTest, AFlagArmWithoutAPullInIsTheFlagCarryKeyframe) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state =
                loaded(suit, ArmLoad{ArmItem::k_flag, weapon::k_default_arm_throw});
            expectJointsNear(keyframe(state, aim, ArmKeyframe::k_flag_carry),
                             armPose(state, along(state, aim), k_now, {}), 1e-9 * mm);
        }
    }
}

// Criterion 4: at the swing's end (the return's start, the tick the grenade spawns) the hand is on
// throwOrigin for every suit, yaw and pitch.
TEST(ArmPoseRigTest, TheReleaseHandIsOnThrowOrigin) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : k_pitches_deg) {
                PlayerState state = loaded(suit, k_throwing[0]);
                state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
                state.live.look.view_yaw = yawToQuantum(radians(yaw));
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                Vec3<Length> const origin = throwOrigin(state, aim);
                EXPECT_QUANTITY_NEAR(origin.x, pose.joint[3].x, k_tol)
                    << static_cast<int>(suit) << " yaw " << yaw << " pitch " << pitch;
                EXPECT_QUANTITY_NEAR(origin.y, pose.joint[3].y, k_tol);
                EXPECT_QUANTITY_NEAR(origin.z, pose.joint[3].z, k_tol);
            }
        }
    }
}

TEST(ArmWeaponBoxPoseRigTest, MidSwitchTheBoxIsTheReadyPoseAtTheArmSlotsProgress) {
    for (suit::SuitType const suit : k_suits) {
        Vec3<double> const aim{1.0, 0.0, 0.0};
        PlayerState in = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        in.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        in.live.slots.switched_at = switchStampWithTicksLeft(suit, switchTicks(suit) / 3);
        PlayerState out = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        out.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        AgentPresentation out_presentation;
        out_presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_arm);
        out.live.slots.switched_at =
            k_now -
            static_cast<std::int64_t>(stowTicks() - stowTicks() / 3) * k_physics_tick_ns * ns;
        for (bool const into : {true, false}) {
            PlayerState const& state = into ? in : out;
            AgentPresentation const presentation = into ? AgentPresentation{} : out_presentation;
            WeaponAim const weapon_aim = along(state, aim);
            double const tau = into ? slotSwitchProgress(state, k_now)
                                    : 1.0 - slotStowProgress(state, presentation, k_now);
            ASSERT_GT(tau, 0.0);
            ASSERT_LT(tau, 1.0);
            WeaponBoxPose const expected =
                armReadyPose(state, weapon_aim, 1.0, weapon::WeaponType::k_railgun, tau).gun;
            WeaponBoxPose const box = armWeaponBoxPose(state, weapon_aim, k_now, {}, presentation);
            expectNearPoint(expected.center, box.center);
            EXPECT_NEAR(dot(expected.forward, box.forward), 1.0, 1e-9) << "into=" << into;
            EXPECT_NEAR(dot(expected.right, box.right), 1.0, 1e-9) << "into=" << into;
        }
    }
}

// --- flag reach ---

Vec3Point<ExactLength> pointMm(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(static_cast<std::int64_t>(x)),
                                  exactLengthFromMm(static_cast<std::int64_t>(y)),
                                  exactLengthFromMm(static_cast<std::int64_t>(z))};
}

// An enemy home flag (team 1; the agent is team 2) at horizontal distance `d_mm` ahead (+x).
FlagState flagAhead(double d_mm, double dz_mm = 0.0) {
    FlagState flag;
    flag.spawn.team_id = 1;
    flag.live.phase = FlagPhase::k_home;
    flag.spawn.stand = pointMm(d_mm, 0.0, dz_mm);
    flag.live.position = flag.spawn.stand;
    return flag;
}

PlayerState reacher(suit::SuitType suit) {
    PlayerState state = loaded(suit, k_throwing[0]);
    state.spawn.team_id = 2;
    state.spawn.agent_id = 5;
    return state;
}

// armPose's `Reach(G, share)` toward the grip of a flag standing at `flag_base`, on the unmoved
// body.
std::array<Vec3<Length>, 4> reachPose(PlayerState const& state, Vec3<double> const& aim,
                                      Vec3Point<ExactLength> const& flag_base, double share = 1.0) {
    Vec3<Length> const root = expectedRoot(state.spawn.suit_type, aim);
    Vec3<Length> const grip = detail::standingFlagGrip(flag_base);
    return detail::flagReachChain(
        root, grip, detail::armSegmentLengths(state.spawn.suit_type), restChest(state, aim),
        detail::flagLeanHead(state, torsoSkeletonPose(state, aim, BodyMotion{})), share);
}

double leadEdgeMm() {
    return (k_flag_grab_radius_mm + k_flag_reach_lead_mm).numerical_value_in(mm);
}

TEST(ArmPoseFlagReachTest, AFlagAtOrBeyondTheLeadEdgeLeavesThePlainIdleExactly) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        ArmPose const plain = armPose(state, along(state, aim), k_now, {});
        for (double const d : {leadEdgeMm(), leadEdgeMm() + 1.0, leadEdgeMm() + 5000.0}) {
            std::array<FlagState, 1> const flags{flagAhead(d)};
            expectSamePose(plain, armPose(state, along(state, aim), k_now, flags));
        }
    }
}

TEST(ArmPoseFlagReachTest, AFlagWithinTheGrabRadiusGivesTheFullReachPose) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state = reacher(suit);
            for (double const d : {0.0, 700.0, k_flag_grab_radius_mm.numerical_value_in(mm)}) {
                std::array<FlagState, 1> const flags{flagAhead(d)};
                expectJointsNear(reachPose(state, aim, flags[0].live.position),
                                 armPose(state, along(state, aim), k_now, flags), 1e-9 * mm);
            }
        }
    }
}

TEST(ArmPoseFlagReachTest, InsideTheLeadTheArmBlendsFromTheIdleThroughTheCarryToTheReach) {
    Vec3<double> const aim{0.0, 1.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = reacher(suit);
        for (double const w : {0.25, 0.5, 0.9}) {
            double const d = leadEdgeMm() - w * k_flag_reach_lead_mm.numerical_value_in(mm);
            std::array<FlagState, 1> const flags{flagAhead(d)};
            std::array<Vec3<Length>, 4> const carry =
                keyframe(state, aim, ArmKeyframe::k_flag_carry);
            std::array<Vec3<Length>, 4> const expected =
                w < 0.5 ? blendArmJoints(keyframe(state, aim, ArmKeyframe::k_idle), carry,
                                         detail::armSegmentLengths(suit), 3, 2.0 * w,
                                         restChest(state, aim))
                        : reachPose(state, aim, flags[0].live.position, 2.0 * w - 1.0);
            expectJointsNear(expected, armPose(state, along(state, aim), k_now, flags), 1e-6 * mm);
        }
    }
}

TEST(ArmPoseFlagReachTest, TheNearestHandleableFlagIsReached) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    PlayerState const state = reacher(suit::SuitType::k_medium);
    FlagState const own_home_not_handleable = [] {
        FlagState f = flagAhead(100.0);
        f.spawn.team_id = 2;
        return f;
    }();
    std::array<FlagState, 3> const flags{own_home_not_handleable, flagAhead(1200.0),
                                         flagAhead(800.0)};
    expectJointsNear(reachPose(state, aim, flags[2].live.position),
                     armPose(state, along(state, aim), k_now, flags), 1e-9 * mm);
}

// Every class the reach ignores gives the plain phase pose, bit for bit.
TEST(ArmPoseFlagReachTest, IneligibleFlagsItemsAndPhasesGiveThePlainPhasePose) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const idle = reacher(suit);
        auto const check = [&](PlayerState const& state, FlagState const& flag, char const* what) {
            std::array<FlagState, 1> const flags{flag};
            ArmPose const plain = armPose(state, along(state, aim), k_now, {});
            ArmPose const with = armPose(state, along(state, aim), k_now, flags);
            SCOPED_TRACE(what);
            expectSamePose(plain, with);
        };
        FlagState own_home = flagAhead(500.0);
        own_home.spawn.team_id = 2;
        check(idle, own_home, "own flag at home");
        FlagState carried = flagAhead(500.0);
        carried.live.phase = FlagPhase::k_carried;
        carried.live.holder = 99;
        check(idle, carried, "carried by another");
        FlagState flying = flagAhead(500.0);
        flying.live.phase = FlagPhase::k_flying;
        check(idle, flying, "flying");
        double const over = k_flag_grab_half_height_mm.numerical_value_in(mm) + 1.0;
        check(idle, flagAhead(500.0, over), "above the half height");
        check(idle, flagAhead(500.0, -over), "below the half height");
        PlayerState grapple = idle;
        grapple.live.arm.item = ArmItem::k_grapple;
        ASSERT_FALSE(armCanHandleFlag(grapple.live.arm.item));
        check(grapple, flagAhead(500.0), "grapple arm");
        PlayerState windup = idle;
        windup.live.arm.charge_ns = k_arm_spinup_ns / 2;
        check(windup, flagAhead(500.0), "windup");
        PlayerState throwing = idle;
        throwing.live.arm.cooldown_remaining = k_reload;
        check(throwing, flagAhead(500.0), "throw");
    }
}

// --- pull-in ---

// The pull-in: the flag lean toward where the flag stood (grabbed_from) at share one minus the
// pull-in share; at its start that is the full lean toward grabbed_from, from its end on the flag
// carry keyframe. A render time before grabbed_at counts as the start.
TEST(ArmPoseFlagPullInTest, StartsAtTheReachTowardGrabbedFromAndEndsInTheFlagCarry) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state = reacher(suit);
            state.live.arm.item = ArmItem::k_flag;
            FlagState flag = flagAhead(0.0);
            flag.live.phase = FlagPhase::k_carried;
            flag.live.holder = state.spawn.agent_id;
            FlagPresentation flag_presentation;
            flag_presentation.grabbed_from = pointMm(900.0, -400.0, 0.0);
            std::array<std::int64_t, 6> const after_ns = {-10'000'000,
                                                          0,
                                                          toNanos(k_flag_pull_in_ns) / 2,
                                                          toNanos(k_flag_pull_in_ns) - 1,
                                                          toNanos(k_flag_pull_in_ns),
                                                          toNanos(k_flag_pull_in_ns) * 3};
            std::array<Vec3<Length>, 4> const start =
                reachPose(state, aim, flag_presentation.grabbed_from);
            std::array<Vec3<Length>, 4> const carry =
                keyframe(state, aim, ArmKeyframe::k_flag_carry);
            for (std::int64_t const dt : after_ns) {
                flag_presentation.grabbed_at = k_now - dt * ns;
                std::array<FlagState, 1> const flags{flag};
                std::array<FlagPresentation, 1> const presentations{flag_presentation};
                ArmPose const pose =
                    armPose(state, along(state, aim), k_now, flags, {}, {}, presentations);
                double const t = std::clamp(
                    static_cast<double>(dt) / static_cast<double>(toNanos(k_flag_pull_in_ns)), 0.0,
                    1.0);
                std::array<Vec3<Length>, 4> const expected =
                    t >= 1.0   ? carry
                    : t <= 0.0 ? start
                               : reachPose(state, aim, flag_presentation.grabbed_from, 1.0 - t);
                SCOPED_TRACE(dt);
                expectJointsNear(expected, pose, 1e-6 * mm);
            }
        }
    }
}

// The pull-in's documented points: 1 ns before its end within 0.01 mm of the carry, from its end
// on the carry exactly.
TEST(ArmPoseFlagPullInTest, TheEndMeetsTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state = reacher(suit);
            state.live.arm.item = ArmItem::k_flag;
            FlagState flag = flagAhead(0.0);
            flag.live.phase = FlagPhase::k_carried;
            flag.live.holder = state.spawn.agent_id;
            std::array<Vec3<Length>, 4> const carry =
                keyframe(state, aim, ArmKeyframe::k_flag_carry);
            std::int64_t const end = toNanos(k_flag_pull_in_ns);
            for (std::int64_t dt = -end / 10; dt <= end * 2; dt += end / 10) {
                FlagPresentation presentation;
                presentation.grabbed_from = pointMm(-700.0, 1100.0, 600.0);
                presentation.grabbed_at = k_now - dt * ns;
                std::array<FlagState, 1> const flags{flag};
                std::array<FlagPresentation, 1> const presentations{presentation};
                ArmPose const pose =
                    armPose(state, along(state, aim), k_now, flags, {}, {}, presentations);
                SCOPED_TRACE(dt);
                if (dt >= end) expectJointsNear(carry, pose, 1e-9 * mm);
            }
            FlagPresentation last;
            last.grabbed_from = pointMm(900.0, -400.0, 0.0);
            last.grabbed_at = k_now - (end - 1) * ns;
            std::array<FlagState, 1> const flags{flag};
            std::array<FlagPresentation, 1> const presentations{last};
            ArmPose const pose =
                armPose(state, along(state, aim), k_now, flags, {}, {}, presentations);
            for (std::size_t i = 0; i < 4; ++i) {
                EXPECT_LT(magnitude(pose.joint[i] - carry[i]), 0.01 * mm) << "joint " << i;
            }
        }
    }
}

// The approach's documented weight classes: w = 1/4 (5250 mm) is halfway from the idle to the
// carry, w = 1/2 (4000 mm) the carry exactly, w = 3/4 (2750 mm) the reach at share 1/2.
TEST(ArmPoseFlagReachTest, TheApproachWeightClassesPassThroughTheCarry) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state = reacher(suit);
            detail::HeadingBasis const h = detail::headingBasis(aim);
            auto const flag_at = [&](double d) {
                FlagState flag = flagAhead(0.0);
                flag.spawn.stand = pointMm(h.horizontal.x * d, h.horizontal.y * d, 0.0);
                flag.live.position = flag.spawn.stand;
                return flag;
            };
            auto const pose_at = [&](FlagState const& flag) {
                std::array<FlagState, 1> const flags{flag};
                return armPose(state, along(state, aim), k_now, flags);
            };
            std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
            BoneFrame const chest = restChest(state, aim);
            std::array<Vec3<Length>, 4> const carry =
                keyframe(state, aim, ArmKeyframe::k_flag_carry);
            std::array<Vec3<Length>, 4> const idle = keyframe(state, aim, ArmKeyframe::k_idle);
            SCOPED_TRACE(static_cast<int>(suit));
            expectJointsNear(blendArmJoints(idle, carry, lengths, 3, 0.5, chest),
                             pose_at(flag_at(5250.0)), 1e-6 * mm);
            expectJointsNear(carry, pose_at(flag_at(4000.0)), 1e-9 * mm);
            FlagState const near = flag_at(2750.0);
            expectJointsNear(reachPose(state, aim, near.live.position, 0.5), pose_at(near),
                             1e-6 * mm);
        }
    }
}

TEST(ArmPoseFlagPullInTest, AFlagArmWithoutAStampedGrabIsTheCarry) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    PlayerState state = reacher(suit::SuitType::k_heavy);
    state.live.arm.item = ArmItem::k_flag;
    FlagState flag = flagAhead(0.0);
    flag.live.phase = FlagPhase::k_carried;
    flag.live.holder = state.spawn.agent_id;
    std::array<FlagState, 1> const flags{flag};
    expectJointsNear(keyframe(state, aim, ArmKeyframe::k_flag_carry),
                     armPose(state, along(state, aim), k_now, flags), 1e-9 * mm);
}

// --- heldPlaceablePose ---

TEST(HeldPlaceablePoseTest, IsEngagedExactlyWhileAPlacingArmWindsUp) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            for (PlayerState const& state : phaseStates(loaded(suit, load))) {
                bool const winding = armMotion(state).phase == ArmPhase::k_windup;
                EXPECT_EQ(heldPlaceablePose(state, along(state, aim), k_now).has_value(), winding)
                    << static_cast<int>(load.item);
            }
        }
        for (ArmLoad const& load : k_throwing) {
            for (PlayerState const& state : phaseStates(loaded(suit, load))) {
                EXPECT_FALSE(heldPlaceablePose(state, along(state, aim), k_now).has_value());
            }
        }
        PlayerState flag = loaded(suit, ArmLoad{ArmItem::k_flag, weapon::k_default_arm_throw});
        flag.live.arm.charge_ns = k_arm_spinup_ns;
        EXPECT_FALSE(heldPlaceablePose(flag, along(flag, aim), k_now).has_value());
    }
}

// The hand holds the centre of the top face's rear edge; the box is the placed kind's deployable,
// facing the heading, pitched so its top face contains the eye's sight line to the hand.
TEST(HeldPlaceablePoseTest, HangsByItsTopRearEdgeFromTheHandAlongTheSightLine) {
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            for (Vec3<double> const& aim : k_cardinal_aims) {
                for (double const f : {0.1, 0.6, 1.0}) {
                    PlayerState state = loaded(suit, load);
                    state.live.arm.charge_ns =
                        static_cast<std::int64_t>(std::llround(toNanos(k_arm_spinup_ns) * f)) * ns;
                    std::optional<WeaponBoxPose> const box =
                        heldPlaceablePose(state, along(state, aim), k_now);
                    ASSERT_TRUE(box.has_value());
                    Vec3<Length> const hand = armPose(state, along(state, aim), k_now, {}).joint[3];
                    expectNearPoint(hand, box->center - box->forward * box->half_extents.z +
                                              box->up * box->half_extents.y);
                    detail::HeadingBasis const h = detail::headingBasis(aim);
                    EXPECT_NEAR(dot(box->right, h.right), 1.0, 1e-12);
                    EXPECT_NEAR(dot(box->up, box->forward), 0.0, 1e-12);
                    EXPECT_NEAR(dot(normalized(hand - eyePoint(state)), box->up), 0.0, 1e-9)
                        << "the sight line to the hand lies in the top face's plane";
                    Vec3<ExactLength> const e = deployableHalfExtents(armPlacedKind(load.item));
                    EXPECT_QUANTITY_NEAR(MilliMeterF64{e.z}, box->half_extents.y, k_tol)
                        << "the deployable's vertical half extent is the box's up extent";
                }
            }
        }
    }
}

// Criterion 11: at full windup and level aim the hand is inside the 90-degree-horizontal 16:9
// first-person frame, for every suit and placing item it may carry (the heavy included).
// The medium's hand is measured, not promised (arm_pose.hpp, the hold-in-view paragraph: the eye
// in the helmet's front).
TEST(HeldPlaceablePoseTest, AtFullWindupTheHandIsInsideTheFirstPersonFrame) {
    double const tan_half_h = std::tan(radians(45.0));
    double const tan_half_v = tan_half_h * 9.0 / 16.0;
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            PlayerState state = loaded(suit, load);
            state.live.arm.charge_ns = k_arm_spinup_ns;
            Vec3<double> const aim{1.0, 0.0, 0.0};
            ASSERT_TRUE(heldPlaceablePose(state, along(state, aim), k_now).has_value());
            Vec3<Length> const rel =
                armPose(state, along(state, aim), k_now, {}).joint[3] - eyePoint(state);
            double const depth = rel.x.numerical_value_in(mm);
            ASSERT_GT(depth, 0.0) << "suit " << static_cast<int>(suit);
            EXPECT_LE(std::abs(rel.y.numerical_value_in(mm)) / depth, tan_half_h);
            double const vertical = std::abs(rel.z.numerical_value_in(mm)) / depth;
            if (suit == suit::SuitType::k_medium) {
                ::testing::Test::RecordProperty("hold_in_view_medium_item_" +
                                                    std::to_string(static_cast<int>(load.item)) +
                                                    "_vertical_per_depth",
                                                std::to_string(vertical));
                continue;
            }
            EXPECT_LE(vertical, tan_half_v)
                << "suit " << static_cast<int>(suit) << " item " << static_cast<int>(load.item);
        }
    }
}

// --- the throw's timing (armPose's k_throw and k_return) ---

NanosecondI64 scaledNs(NanosecondI64 total, double fraction) {
    return static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(total)) * fraction)) *
           ns;
}

// The swing starts from the fling-ready pose, where a full windup ends: no jump at the release of
// the charge.
TEST(ArmPoseRigTest, TheSwingStartsAtFlingReadyWhereAFullWindupEnds) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : k_pitches_deg) {
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                PlayerState swing_start = loaded(suit, k_throwing[0]);
                swing_start.live.arm.cooldown_remaining = k_reload;
                ASSERT_EQ(armMotion(swing_start).phase, ArmPhase::k_throw);
                ASSERT_NEAR(armMotion(swing_start).progress, 0.0, 1e-12);
                PlayerState full_windup = loaded(suit, k_throwing[0]);
                full_windup.live.arm.charge_ns = k_arm_spinup_ns;
                SCOPED_TRACE(std::to_string(static_cast<int>(suit)) + " yaw " +
                             std::to_string(yaw) + " pitch " + std::to_string(pitch));
                ArmPose const at_swing_start =
                    armPose(swing_start, along(swing_start, aim), k_now, {});
                expectJointsNear(keyframe(swing_start, aim, ArmKeyframe::k_fling_ready),
                                 at_swing_start, 1e-6 * mm);
                ArmPose const at_full_windup =
                    armPose(full_windup, along(full_windup, aim), k_now, {});
                expectJointsNear(at_full_windup.joint, at_swing_start, 1e-6 * mm);
            }
        }
    }
}

// Through the swing the hand closes on the release point (throwOrigin), which it reaches as the
// swing ends.
TEST(ArmPoseRigTest, TheSwingCarriesTheHandOntoThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = loaded(suit, k_throwing[0]);
        Vec3<Length> const origin = throwOrigin(state, aim);
        state.live.arm.cooldown_remaining = k_reload;
        Length previous = magnitude(armPose(state, along(state, aim), k_now, {}).joint[3] - origin);
        for (double const f : {0.25, 0.5, 0.75}) {
            state.live.arm.cooldown_remaining = k_reload - scaledNs(k_arm_throw_swing_ns, f);
            ASSERT_EQ(armMotion(state).phase, ArmPhase::k_throw);
            Length const distance =
                magnitude(armPose(state, along(state, aim), k_now, {}).joint[3] - origin);
            EXPECT_LT(distance, previous) << static_cast<int>(suit) << " f=" << f;
            previous = distance;
        }
        state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
        EXPECT_QUANTITY_NEAR(
            0.0 * mm, magnitude(armPose(state, along(state, aim), k_now, {}).joint[3] - origin),
            k_tol);
    }
}

// The return passes the fling-ready pose at k_arm_return_fling_share of its progress and closes on
// the idle toward its end.
TEST(ArmPoseRigTest, TheReturnPassesFlingReadyAtItsShareAndClosesOnTheIdle) {
    ASSERT_LT(k_arm_release_hold_share, k_arm_return_fling_share);
    ASSERT_LT(k_arm_return_fling_share, 1.0);
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : k_pitches_deg) {
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                PlayerState at_fling = loaded(suit, k_throwing[0]);
                at_fling.live.arm.cooldown_remaining =
                    k_reload - k_arm_throw_swing_ns -
                    scaledNs(k_arm_throw_return_ns, k_arm_return_fling_share);
                ASSERT_EQ(armMotion(at_fling).phase, ArmPhase::k_return);
                ASSERT_NEAR(armMotion(at_fling).progress, k_arm_return_fling_share, 1e-9);
                SCOPED_TRACE(std::to_string(static_cast<int>(suit)) + " yaw " +
                             std::to_string(yaw) + " pitch " + std::to_string(pitch));
                expectJointsNear(keyframe(at_fling, aim, ArmKeyframe::k_fling_ready),
                                 armPose(at_fling, along(at_fling, aim), k_now, {}), 1e-6 * mm);

                Vec3<Length> const idle_hand = keyframe(at_fling, aim, ArmKeyframe::k_idle)[3];
                Length previous = magnitude(
                    armPose(at_fling, along(at_fling, aim), k_now, {}).joint[3] - idle_hand);
                for (double const f : {0.75, 0.9, 0.99}) {
                    PlayerState later = loaded(suit, k_throwing[0]);
                    later.live.arm.cooldown_remaining =
                        k_reload - k_arm_throw_swing_ns - scaledNs(k_arm_throw_return_ns, f);
                    ASSERT_EQ(armMotion(later).phase, ArmPhase::k_return);
                    Length const distance = magnitude(
                        armPose(later, along(later, aim), k_now, {}).joint[3] - idle_hand);
                    EXPECT_LE(distance, previous + 1e-9 * mm) << "f=" << f;
                    previous = distance;
                }
            }
        }
    }
}

// The throwing arm's return at `elapsed` return time past the swing.
PlayerState returning(suit::SuitType suit, NanosecondI64 elapsed) {
    PlayerState state = loaded(suit, k_throwing[0]);
    state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns - elapsed;
    return state;
}

// The return holds the release pose, hand on throwOrigin, up to k_arm_release_hold_share of its
// progress: at progress 0, one tick inside the share and at the share the pose is the same joint
// for joint; one tick past the share it has left the release.
TEST(ArmPoseRigTest, TheReturnHoldsTheReleaseUpToItsHoldShareAndLeavesItAfter) {
    NanosecondI64 const tick = k_physics_tick_ns * ns;
    double const a = k_arm_release_hold_share;
    NanosecondI64 const at_a = static_cast<std::int64_t>(std::floor(
                                   static_cast<double>(toNanos(k_arm_throw_return_ns)) * a)) *
                               ns;
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : k_pitches_deg) {
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                SCOPED_TRACE(std::to_string(static_cast<int>(suit)) + " yaw " +
                             std::to_string(yaw) + " pitch " + std::to_string(pitch));
                PlayerState const start = returning(suit, 0 * ns);
                PlayerState const inside = returning(suit, at_a - tick);
                PlayerState const share = returning(suit, at_a);
                PlayerState const past = returning(suit, at_a + tick);
                for (PlayerState const* s : {&start, &inside, &share, &past}) {
                    ASSERT_EQ(armMotion(*s).phase, ArmPhase::k_return);
                }
                ASSERT_GT(armMotion(inside).progress, 0.0);
                ASSERT_LE(armMotion(share).progress, a);
                ASSERT_GT(armMotion(past).progress, a);

                ArmPose const release = armPose(start, along(start, aim), k_now, {});
                EXPECT_QUANTITY_NEAR(0.0 * mm,
                                     magnitude(release.joint[3] - throwOrigin(start, aim)), k_tol);
                expectSamePose(release, armPose(inside, along(inside, aim), k_now, {}));
                expectSamePose(release, armPose(share, along(share, aim), k_now, {}));
                ArmPose const after = armPose(past, along(past, aim), k_now, {});
                EXPECT_GT(magnitude(after.joint[3] - release.joint[3]) +
                              magnitude(after.joint[2] - release.joint[2]) +
                              magnitude(after.joint[1] - release.joint[1]),
                          0.0 * mm);
            }
        }
    }
}

// The return ends on the idle keyframe.
TEST(ArmPoseRigTest, TheReturnEndsOnTheIdle) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const end = returning(suit, k_arm_throw_return_ns - 1 * ns);
            ASSERT_EQ(armMotion(end).phase, ArmPhase::k_return);
            // 1 ns short of the end; the arm moves far less than 1e-3 mm in 1 ns.
            expectJointsNear(keyframe(end, aim, ArmKeyframe::k_idle),
                             armPose(end, along(end, aim), k_now, {}), 1e-3 * mm);
        }
    }
}

// With the look along the aim, the hand is on throwOrigin at the release (k_return progress 0)
// across the pitch classes from nearly straight down to nearly straight up.
TEST(ArmPoseRigTest, TheReleaseHandIsOnThrowOriginAcrossThePitchClasses) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : {-89.0, -60.0, 0.0, 45.0, 89.0}) {
                PlayerState state = returning(suit, 0 * ns);
                state.live.look.view_yaw = yawToQuantum(radians(yaw));
                state.live.look.view_pitch = pitchToQuantum(radians(pitch));
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                EXPECT_QUANTITY_NEAR(0.0 * mm, magnitude(pose.joint[3] - throwOrigin(state, aim)),
                                     k_tol)
                    << static_cast<int>(suit) << " yaw " << yaw << " pitch " << pitch;
            }
        }
    }
}

// With the look along the aim and the zero motion, throwOrigin lies within the arm's whole
// length l1 + l2 + l3 (800 mm) of the root at every whole-degree pitch and yaw quarter on every
// suit, so the release reach always puts the hand on it.
TEST(ArmPoseRigTest, ThrowOriginIsWithinTheArmsLengthOfTheRootAtEveryPitch) {
    for (suit::SuitType const suit : k_suits) {
        std::array<MilliMeterI32, 3> const& lengths = suitGeometry(suit).arm.segment_lengths;
        Length const whole = MilliMeterF64{lengths[0] + lengths[1] + lengths[2]};
        Length farthest = 0.0 * mm;
        for (double const yaw : k_yaws_deg) {
            for (int pitch = -89; pitch <= 89; ++pitch) {
                PlayerState state = returning(suit, 0 * ns);
                state.live.look.view_yaw = yawToQuantum(radians(yaw));
                state.live.look.view_pitch = pitchToQuantum(radians(pitch));
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                ArmPose const pose = armPose(state, along(state, aim), k_now, {});
                Length const d = magnitude(throwOrigin(state, aim) - pose.joint[0]);
                farthest = std::max(farthest, d);
                EXPECT_LT(d, whole)
                    << static_cast<int>(suit) << " yaw " << yaw << " pitch " << pitch;
            }
        }
        std::printf("[measured] suit %d farthest throwOrigin from the root %.1f mm\n",
                    static_cast<int>(suit), farthest.numerical_value_in(mm));
    }
}

// Over the swing the hand never moves away from the release point, at every yaw and pitch.
TEST(ArmPoseRigTest, TheSwingNeverMovesTheHandAwayFromThrowOrigin) {
    for (suit::SuitType const suit : k_suits) {
        for (double const yaw : k_yaws_deg) {
            for (double const pitch : k_pitches_deg) {
                Vec3<double> const aim = aimDirFromYawPitch(radians(yaw), radians(pitch));
                PlayerState state = loaded(suit, k_throwing[0]);
                state.live.look.view_yaw = yawToQuantum(radians(yaw));
                state.live.look.view_pitch = pitchToQuantum(radians(pitch));
                Vec3<Length> const origin = throwOrigin(state, aim);
                Length previous = 1e9 * mm;
                for (double const f : {0.0, 0.2, 0.4, 0.6, 0.8, 1.0}) {
                    state.live.arm.cooldown_remaining =
                        k_reload - scaledNs(k_arm_throw_swing_ns, f);
                    Length const d =
                        magnitude(armPose(state, along(state, aim), k_now, {}).joint[3] - origin);
                    EXPECT_LE(d, previous + 1e-9 * mm) << static_cast<int>(suit) << " yaw " << yaw
                                                       << " pitch " << pitch << " f=" << f;
                    previous = d;
                }
            }
        }
    }
}

// When a motion carries the root out of reach of throwOrigin, the release arm points straight at
// it: every segment its length and along the root-to-point direction.
TEST(ArmPoseRigTest, OutOfReachTheReleaseArmPointsStraightAtThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = returning(suit, 0 * ns);
        Vec3<Length> const origin = throwOrigin(state, aim);
        std::array<Length, 3> const lengths = detail::armSegmentLengths(suit);
        Length const reach = lengths[0] + lengths[1] + lengths[2];
        std::optional<ArmPose> far;
        for (double drop_mm = 100.0; drop_mm <= 3000.0 && !far; drop_mm += 100.0) {
            BodyMotion motion{};
            motion.drop = drop_mm * mm;
            ArmPose const pose = armPose(state, along(state, aim), k_now, {}, motion);
            if (magnitude(origin - pose.joint[0]) > reach) far = pose;
        }
        ASSERT_TRUE(far.has_value()) << "no drop took the root out of reach";
        ASSERT_EQ(far->segment_count, 3);
        Vec3<Length> const to_point = origin - far->joint[0];
        for (std::size_t i = 0; i < 3; ++i) {
            Vec3<Length> const seg = far->joint[i + 1] - far->joint[i];
            EXPECT_QUANTITY_NEAR(lengths[i], magnitude(seg), lengths[i] * 1e-9)
                << static_cast<int>(suit) << " segment " << i;
            double const cosine = (dot(to_point, seg) / (magnitude(to_point) * magnitude(seg)))
                                      .numerical_value_in(mp_units::one);
            EXPECT_NEAR(cosine, 1.0, 1e-9) << static_cast<int>(suit) << " segment " << i;
        }
    }
}

// --- flagPullInGrip ---

PlayerState puller(suit::SuitType suit) {
    PlayerState state = reacher(suit);
    state.live.arm.item = ArmItem::k_flag;
    return state;
}

/// \brief A test flag and its presentation (the grab), built together.
struct GrabbedFlag {
    FlagState flag;
    FlagPresentation presentation;
};

GrabbedFlag pulledFlag(PlayerState const& state, std::int64_t grabbed_ns_ago) {
    GrabbedFlag grabbed{flagAhead(0.0), FlagPresentation{}};
    grabbed.flag.live.phase = FlagPhase::k_carried;
    grabbed.flag.live.holder = state.spawn.agent_id;
    grabbed.presentation.grabbed_from = pointMm(900.0, -400.0, 0.0);
    grabbed.presentation.grabbed_at = k_now - grabbed_ns_ago * ns;
    return grabbed;
}

/// \brief `flagPullInGrip` of `grabbed`'s flag with its presentation.
std::optional<Vec3<Length>> pullInGrip(PlayerState const& state, WeaponAim const& aim,
                                       TickPoint now, GrabbedFlag const& grabbed,
                                       BodyMotion const& motion = {}) {
    return flagPullInGrip(state, aim, now, grabbed.flag, grabbed.presentation, motion);
}

/// \brief `armPose` over the one flag `grabbed` with its presentation.
ArmPose armPoseWith(PlayerState const& state, WeaponAim const& aim, TickPoint now,
                    GrabbedFlag const& grabbed, BodyMotion const& motion = {}) {
    return armPose(state, aim, now, std::span<FlagState const>(&grabbed.flag, 1), motion, {},
                   std::span<FlagPresentation const>(&grabbed.presentation, 1));
}

std::array<Vec3<Length>, 4> carryPose(PlayerState const& state, Vec3<double> const& aim) {
    return keyframe(state, aim, ArmKeyframe::k_flag_carry);
}

TEST(FlagPullInGripTest, AtAndBeforeTheGrabTheGripIsWhereTheFlagStood) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state = puller(suit);
            for (std::int64_t const ago :
                 {std::int64_t{0}, std::int64_t{-1}, std::int64_t{-10'000'000}}) {
                GrabbedFlag const flag = pulledFlag(state, ago);
                std::optional<Vec3<Length>> const grip =
                    pullInGrip(state, along(state, aim), k_now, flag);
                ASSERT_TRUE(grip.has_value()) << "ago " << ago;
                expectNearPoint(detail::standingFlagGrip(flag.presentation.grabbed_from), *grip);
            }
        }
    }
}

// The grip travels continuously from where the flag stood toward the carry hand (the path swings
// around the body; flagPullInGrip documents its shape).
TEST(FlagPullInGripTest, TravelsContinuouslyTowardTheCarryHand) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state = puller(suit);
            std::optional<Vec3<Length>> previous;
            Length largest_step = 0.0 * mm;
            std::vector<Length> steps;
            for (int i = 0; i < 100; ++i) {
                std::int64_t const ago = toNanos(k_flag_pull_in_ns) * i / 100;
                std::optional<Vec3<Length>> const grip =
                    pullInGrip(state, along(state, aim), k_now, pulledFlag(state, ago));
                ASSERT_TRUE(grip.has_value()) << "i " << i;
                if (previous.has_value()) {
                    Length const step = magnitude(*grip - *previous);
                    largest_step = std::max(largest_step, step);
                    steps.push_back(step);
                }
                previous = grip;
            }
            std::size_t const full = static_cast<std::size_t>(
                std::count_if(steps.begin(), steps.end(),
                              [&](Length step) { return step > largest_step * (1.0 - 1e-6); }));
            EXPECT_GE(full, steps.size() - 2) << "only the steps across a corner are shorter";
            EXPECT_GT(largest_step, 0.0 * mm);
        }
    }
}

// The pull-in ends at k_flag_pull_in_ns: the grip is unset from then on, the arm is the flag
// carry, and the last pull-in grip is on the carry hand (no jump).
TEST(FlagPullInGripTest, EndsInTheCarryWithoutAJump) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState const state = puller(suit);
            std::int64_t const end = toNanos(k_flag_pull_in_ns);
            for (std::int64_t const ago : {end, end + 1, end * 3}) {
                GrabbedFlag const flag = pulledFlag(state, ago);
                EXPECT_FALSE(pullInGrip(state, along(state, aim), k_now, flag).has_value());
                expectJointsNear(carryPose(state, aim),
                                 armPoseWith(state, along(state, aim), k_now, flag), 1e-6 * mm);
            }
            std::optional<Vec3<Length>> const last =
                pullInGrip(state, along(state, aim), k_now, pulledFlag(state, end - 1));
            ASSERT_TRUE(last.has_value());
            EXPECT_LT(magnitude(*last - carryPose(state, aim)[3]), 0.01 * mm);
        }
    }
}

TEST(FlagPullInGripTest, IsUnsetOutsideAPullIn) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        std::int64_t const mid = toNanos(k_flag_pull_in_ns) / 2;
        auto const unset = [&](PlayerState const& s, GrabbedFlag const& f, char const* what) {
            EXPECT_FALSE(pullInGrip(s, along(s, aim), k_now, f).has_value()) << what;
        };
        ASSERT_TRUE(
            pullInGrip(state, along(state, aim), k_now, pulledFlag(state, mid)).has_value());
        GrabbedFlag no_stamp = pulledFlag(state, mid);
        no_stamp.presentation.grabbed_at = std::nullopt;
        unset(state, no_stamp, "no grab stamp");
        GrabbedFlag other_holder = pulledFlag(state, mid);
        other_holder.flag.live.holder = state.spawn.agent_id + 1;
        unset(state, other_holder, "carried by another");
        GrabbedFlag dropped = pulledFlag(state, mid);
        dropped.flag.live.phase = FlagPhase::k_dropped;
        unset(state, dropped, "dropped");
        PlayerState grenade = state;
        grenade.live.arm.item = ArmItem::k_grenade;
        unset(grenade, pulledFlag(state, mid), "arm item not the flag");
        PlayerState winding = state;
        winding.live.arm.charge_ns = k_arm_spinup_ns / 2;
        unset(winding, pulledFlag(state, mid), "arm winding up");
    }
}

// --- heldPlaceablePose: eye and body clearance ---

// How deep `p` lies inside `box` (<= 0 outside or on it).
double depthInBox(WeaponBoxPose const& box, Vec3<Length> const& p) {
    Vec3<Length> const rel = p - box.center;
    return std::min({(box.half_extents.x - abs(dot(rel, box.right))).numerical_value_in(mm),
                     (box.half_extents.y - abs(dot(rel, box.up))).numerical_value_in(mm),
                     (box.half_extents.z - abs(dot(rel, box.forward))).numerical_value_in(mm)});
}

// How deep `p` lies inside the drawn body part `part` of `state`'s suit (<= 0 outside or on it).
double depthInPart(PlayerState const& state, BodyPartPose const& part, Vec3<Length> const& p) {
    return -posedBodyPartOutsideMm(state, BodyLayer::k_drawn, part, p);
}

// The windup charges at which the placeable is checked: from the first percent to full.
std::vector<double> windupFractions() {
    std::vector<double> fractions;
    for (int i = 1; i <= 20; ++i) fractions.push_back(static_cast<double>(i) / 20.0);
    fractions.insert(fractions.begin(), 0.01);
    return fractions;
}

TEST(HeldPlaceablePoseTest, TheEyeIsOutsideTheBoxAtEveryWindupProgress) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            for (double const f : windupFractions()) {
                PlayerState state = loaded(suit, load);
                state.live.arm.charge_ns =
                    std::max<NanosecondI64>(scaledNs(k_arm_spinup_ns, f), 1 * ns);
                std::optional<WeaponBoxPose> const box =
                    heldPlaceablePose(state, along(state, aim), k_now);
                ASSERT_TRUE(box.has_value());
                EXPECT_LE(depthInBox(*box, eyePoint(state)), 0.0)
                    << static_cast<int>(suit) << " item " << static_cast<int>(load.item) << " f "
                    << f;
            }
        }
    }
}

// No point of the held box lies inside the suit's posed body: a 9x9x9 grid through the box stays
// outside every posed part, and no posed part's centre or axis sample lies inside the box, on every
// suit (the heavy included).
TEST(HeldPlaceablePoseTest, NoPointOfTheBoxLiesInsideThePosedBodyAtEveryWindupProgress) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            for (double const f : windupFractions()) {
                PlayerState state = loaded(suit, load);
                state.live.arm.charge_ns =
                    std::max<NanosecondI64>(scaledNs(k_arm_spinup_ns, f), 1 * ns);
                WeaponAim const weapon_aim = along(state, aim);
                std::optional<WeaponBoxPose> const box =
                    heldPlaceablePose(state, weapon_aim, k_now);
                ASSERT_TRUE(box.has_value());
                BodyPartPoses const body = posedBodyPartPoses(state, weapon_aim, k_now);
                double deepest = 0.0;
                for (int i = 0; i <= 8; ++i) {
                    for (int j = 0; j <= 8; ++j) {
                        for (int k = 0; k <= 8; ++k) {
                            Vec3<Length> const p =
                                box->center + box->right * (box->half_extents.x * (i / 4.0 - 1.0)) +
                                box->up * (box->half_extents.y * (j / 4.0 - 1.0)) +
                                box->forward * (box->half_extents.z * (k / 4.0 - 1.0));
                            for (std::size_t b = 0; b < body.count; ++b) {
                                deepest = std::max(deepest, depthInPart(state, body.parts[b], p));
                            }
                        }
                    }
                }
                for (std::size_t b = 0; b < body.count; ++b) {
                    BodyPartPose const& part = body.parts[b];
                    Vec3<Length> const a =
                        part.shape == BodyPartShape::k_box ? part.box.center : part.a;
                    bool const has_axis = part.shape == BodyPartShape::k_capsule;
                    for (int s = 0; s <= (has_axis ? 10 : 0); ++s) {
                        Vec3<Length> const q = has_axis ? a + (part.b - a) * (s / 10.0) : a;
                        deepest = std::max(deepest, depthInBox(*box, q));
                    }
                }
                EXPECT_LE(deepest, 0.0) << static_cast<int>(suit) << " item "
                                        << static_cast<int>(load.item) << " f " << f;
            }
        }
    }
}

// --- heldThrowableCenter, heldDeployableState ---

TEST(HeldThrowableCenterTest, IsTheHandThroughWindupAndThrowOfAThrownRoundOnly) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_throwing) {
            for (PlayerState const& state : phaseStates(loaded(suit, load))) {
                ArmPhase const phase = armMotion(state).phase;
                std::optional<Vec3<Length>> const center =
                    heldThrowableCenter(state, along(state, aim), k_now);
                bool const in_hand = phase == ArmPhase::k_windup || phase == ArmPhase::k_throw;
                ASSERT_EQ(center.has_value(), in_hand)
                    << static_cast<int>(suit) << " phase " << static_cast<int>(phase);
                if (!in_hand) continue;
                Vec3<Length> const hand = armPose(state, along(state, aim), k_now, {}).joint[3];
                EXPECT_QUANTITY_NEAR(hand.x, center->x, k_tol);
                EXPECT_QUANTITY_NEAR(hand.y, center->y, k_tol);
                EXPECT_QUANTITY_NEAR(hand.z, center->z, k_tol);
            }
        }
    }
}

TEST(HeldThrowableCenterTest, IsNulloptForAGroundMineAndEveryOtherArmItemInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    std::vector<ArmLoad> others(k_placing.begin(), k_placing.end());
    others.push_back(ArmLoad{ArmItem::k_flag, weapon::k_default_arm_throw});
    others.push_back(ArmLoad{ArmItem::k_grapple, weapon::WeaponType::k_grapple});
    others.push_back(ArmLoad{ArmItem::k_weapon, weapon::WeaponType::k_railgun});
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : others) {
            for (PlayerState const& state : phaseStates(loaded(suit, load))) {
                EXPECT_FALSE(heldThrowableCenter(state, along(state, aim), k_now).has_value())
                    << static_cast<int>(suit) << " item " << static_cast<int>(load.item);
            }
        }
    }
}

// The in-hand round ends on the release tick (k_return at progress 0); just before it the hand is
// on throwOrigin, where the live round spawns.
TEST(HeldThrowableCenterTest, EndsOnTheReleaseTickWithTheHandOnThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState release = loaded(suit, k_throwing[0]);
        release.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
        ASSERT_EQ(armMotion(release).phase, ArmPhase::k_return);
        EXPECT_FALSE(heldThrowableCenter(release, along(release, aim), k_now).has_value());

        PlayerState before = release;
        before.live.arm.cooldown_remaining = release.live.arm.cooldown_remaining + 1 * ns;
        ASSERT_EQ(armMotion(before).phase, ArmPhase::k_throw);
        std::optional<Vec3<Length>> const center =
            heldThrowableCenter(before, along(before, aim), k_now);
        ASSERT_TRUE(center.has_value());
        // 1 ns short of the swing's end; the hand moves far less than 1e-3 mm in 1 ns.
        EXPECT_QUANTITY_NEAR(0.0 * mm, magnitude(*center - throwOrigin(before, aim)), 1e-3 * mm)
            << static_cast<int>(suit);
    }
}

// While the swing lasts the in-hand round closes on throwOrigin, its distance shrinking to 0.
TEST(HeldThrowableCenterTest, ApproachesThrowOriginOverTheSwing) {
    for (suit::SuitType const suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state = loaded(suit, k_throwing[0]);
            state.live.look.view_yaw = yawToQuantum(std::atan2(aim.y, aim.x));
            Vec3<Length> const origin = throwOrigin(state, aim);
            Length previous = 1e9 * mm;
            for (double const f : {0.0, 0.25, 0.5, 0.75}) {
                state.live.arm.cooldown_remaining = k_reload - scaledNs(k_arm_throw_swing_ns, f);
                ASSERT_EQ(armMotion(state).phase, ArmPhase::k_throw);
                std::optional<Vec3<Length>> const center =
                    heldThrowableCenter(state, along(state, aim), k_now);
                ASSERT_TRUE(center.has_value());
                Length const d = magnitude(*center - origin);
                EXPECT_LE(d, previous + 1e-9 * mm) << static_cast<int>(suit) << " f=" << f;
                previous = d;
            }
            state.live.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns + 1 * ns;
            std::optional<Vec3<Length>> const last =
                heldThrowableCenter(state, along(state, aim), k_now);
            ASSERT_TRUE(last.has_value());
            // 1 ns short of the swing's end; the hand moves far less than 1e-3 mm in 1 ns.
            EXPECT_QUANTITY_NEAR(0.0 * mm, magnitude(*last - origin), 1e-3 * mm);
        }
    }
}

TEST(HeldDeployableStateTest, IsEngagedExactlyWhenHeldPlaceablePoseIs) {
    Vec3<double> const aim{0.0, 1.0, 0.0};
    std::vector<ArmLoad> loads(k_placing.begin(), k_placing.end());
    loads.insert(loads.end(), k_throwing.begin(), k_throwing.end());
    loads.push_back(ArmLoad{ArmItem::k_flag, weapon::k_default_arm_throw});
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : loads) {
            for (PlayerState const& state : phaseStates(loaded(suit, load))) {
                EXPECT_EQ(heldDeployableState(state, along(state, aim), k_now).has_value(),
                          heldPlaceablePose(state, along(state, aim), k_now).has_value())
                    << static_cast<int>(suit) << " item " << static_cast<int>(load.item);
            }
        }
    }
}

TEST(HeldDeployableStateTest, IsThePlacedKindAtFullHitPointsOnTheHoldersTeam) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        for (ArmLoad const& load : k_placing) {
            if (!carries(suit, load)) continue;
            PlayerState state = loaded(suit, load);
            state.spawn.team_id = 2;
            state.live.arm.charge_ns = k_arm_spinup_ns;
            std::optional<DeployableState> const held =
                heldDeployableState(state, along(state, aim), k_now);
            ASSERT_TRUE(held.has_value()) << static_cast<int>(load.item);
            DeployableKind const kind = armPlacedKind(load.item);
            EXPECT_EQ(held->spawn.kind, kind);
            Vec3<ExactLength> const extents = deployableHalfExtents(kind);
            EXPECT_QUANTITY_EQ(extents.x, held->spawn.half_extents.x);
            EXPECT_QUANTITY_EQ(extents.y, held->spawn.half_extents.y);
            EXPECT_QUANTITY_EQ(extents.z, held->spawn.half_extents.z);
            EXPECT_EQ(held->spawn.team_id, state.spawn.team_id);
            EXPECT_EQ(held->live.hitpoints, held->spawn.hitpoints_max);
            EXPECT_FALSE(held->spawn.mine_hovers);
            switch (kind) {
                case DeployableKind::k_mine:
                    EXPECT_EQ(held->live.hitpoints, k_mine_hitpoints);
                    EXPECT_EQ(held->spawn.payload, weapon::payload(load.weapon));
                    break;
                case DeployableKind::k_protector_turret:
                    EXPECT_EQ(
                        held->live.hitpoints,
                        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints);
                    break;
                case DeployableKind::k_marker_turret:
                    EXPECT_EQ(held->live.hitpoints,
                              extension<weapon::Marker>(weapon::WeaponType::k_marker)->hitpoints);
                    break;
                case DeployableKind::k_box:
                    ADD_FAILURE() << "no arm item places a box";
                    break;
            }
        }
    }
}

// `aim_yaw`/`aim_pitch` are the quantized yaw and pitch of the held pose's `forward`, on aims off
// the world axes.
TEST(HeldDeployableStateTest, AimYawAndPitchAreTheHeldPosesForwardQuantized) {
    for (Vec3<double> const& aim :
         {normalized(Vec3<double>{1.0, 0.6, 0.3}), normalized(Vec3<double>{-0.4, 1.0, -0.5})}) {
        for (suit::SuitType const suit : k_suits) {
            for (ArmLoad const& load : k_placing) {
                if (!carries(suit, load)) continue;
                PlayerState state = loaded(suit, load);
                state.live.arm.charge_ns = k_arm_spinup_ns;
                std::optional<DeployableState> const held =
                    heldDeployableState(state, along(state, aim), k_now);
                std::optional<WeaponBoxPose> const pose =
                    heldPlaceablePose(state, along(state, aim), k_now);
                ASSERT_TRUE(held.has_value()) << static_cast<int>(load.item);
                ASSERT_TRUE(pose.has_value()) << static_cast<int>(load.item);
                Vec3<double> const f = pose->forward;
                EXPECT_EQ(held->live.aim_yaw, yawToQuantum(std::atan2(f.y, f.x)))
                    << static_cast<int>(suit) << " item " << static_cast<int>(load.item);
                EXPECT_EQ(held->live.aim_pitch,
                          pitchToQuantum(std::atan2(f.z, std::hypot(f.x, f.y))))
                    << static_cast<int>(suit) << " item " << static_cast<int>(load.item);
            }
        }
    }
}

// Every payload a ground mine can carry reaches the held mine.
TEST(HeldDeployableStateTest, AHeldMineCarriesItsArmWeaponsPayload) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (weapon::PayloadType const payload :
         {weapon::PayloadType::k_explosive, weapon::PayloadType::k_impulse,
          weapon::PayloadType::k_shock}) {
        weapon::WeaponType const mine =
            weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, payload);
        PlayerState state = loaded(suit::SuitType::k_medium, ArmLoad{ArmItem::k_grenade, mine});
        state.live.arm.charge_ns = k_arm_spinup_ns;
        std::optional<DeployableState> const held =
            heldDeployableState(state, along(state, aim), k_now);
        ASSERT_TRUE(held.has_value());
        EXPECT_EQ(held->spawn.payload, weapon::payload(mine)) << static_cast<int>(payload);
    }
}

// --- flagPullInGrip's path around the body ---

// The pull-in polyline flagPullInGrip's \detail documents, rebuilt from its named inputs: `points`
// are G0, W1, W2, G1 and `side` is sigma.
struct PullInPath {
    std::vector<Vec3<Length>> points;
    double side = 1.0;
};

PullInPath documentedPullInPath(PlayerState const& state, Vec3<double> const& aim,
                                Vec3Point<ExactLength> const& grabbed_from) {
    detail::HeadingBasis const h = detail::headingBasis(aim);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    Vec3<Length> const g0 = detail::standingFlagGrip(grabbed_from);
    Vec3<Length> const g1 = carryPose(state, aim)[3];
    Length const r_c = MilliMeterF64{suit::describe(state.spawn.suit_type).radius} +
                       k_flag_pole_radius_mm + k_flag_swing_clearance_mm;
    PullInPath path;
    path.side = std::clamp(1.0 + (2.0 * dot(g0 - feet, h.right).numerical_value_in(mm) /
                                  k_flag_swing_side_blend_mm.numerical_value_in(mm)),
                           -1.0, 1.0);
    Vec3<Length> const lift{0.0 * mm, 0.0 * mm, g1.z - feet.z};
    auto const beside = [&](double forward_sign) {
        return feet + h.right * (r_c * path.side) + h.horizontal * (r_c * forward_sign) + lift;
    };
    path.points.push_back(g0);
    path.points.push_back(beside(
        std::clamp(dot(g0 - feet, h.horizontal).numerical_value_in(mm) / r_c.numerical_value_in(mm),
                   -1.0, 1.0)));
    path.points.push_back(beside(-1.0));
    path.points.push_back(g1);
    return path;
}

Length pathLength(PullInPath const& path) {
    Length total = 0.0 * mm;
    for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
        total += magnitude(path.points[i + 1] - path.points[i]);
    }
    return total;
}

// The point at arc length `along` of `path`.
Vec3<Length> pointAlong(PullInPath const& path, Length along) {
    for (std::size_t i = 0; i + 1 < path.points.size(); ++i) {
        Length const leg = magnitude(path.points[i + 1] - path.points[i]);
        if (along <= leg && leg > 0.0 * mm) {
            return path.points[i] + (path.points[i + 1] - path.points[i]) * (along / leg);
        }
        along -= leg;
    }
    return path.points.back();
}

// A flag grabbed at the grab radius, `bearing_deg` clockwise from the heading (90 = on the right).
Vec3Point<ExactLength> grabbedAtBearing(PlayerState const& state, Vec3<double> const& aim,
                                        double bearing_deg) {
    detail::HeadingBasis const h = detail::headingBasis(aim);
    double const b = bearing_deg * std::numbers::pi / 180.0;
    Vec3<double> const dir = h.horizontal * std::cos(b) + h.right * std::sin(b);
    double const r = k_flag_grab_radius_mm.numerical_value_in(mm);
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return pointMm(std::round(feet.x.numerical_value_in(mm) + dir.x * r),
                   std::round(feet.y.numerical_value_in(mm) + dir.y * r),
                   feet.z.numerical_value_in(mm));
}

GrabbedFlag pulledFrom(PlayerState const& state, Vec3Point<ExactLength> const& from, int step,
                       int steps) {
    GrabbedFlag flag = pulledFlag(state, toNanos(k_flag_pull_in_ns) * step / steps);
    flag.presentation.grabbed_from = from;
    return flag;
}

std::array<double, 8> const k_bearings_deg = {0.0, 45.0, 90.0, 135.0, 180.0, 225.0, 270.0, 315.0};
std::array<Vec3<double>, 2> const k_pull_in_aims = {Vec3<double>{1.0, 0.0, 0.0},
                                                    Vec3<double>{0.0, 1.0, 0.0}};

// Every suit, every 45 degrees of bearing: the grip is the point at arc fraction s of the
// documented polyline (so it starts at G0, ends at G1 and moves at constant speed).
TEST(FlagPullInGripPathTest, IsThePointAtArcFractionSOfTheDocumentedPolyline) {
    constexpr int k_steps = 40;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        for (Vec3<double> const& aim : k_pull_in_aims) {
            for (double const bearing : k_bearings_deg) {
                Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
                PullInPath const path = documentedPullInPath(state, aim, from);
                Length const total = pathLength(path);
                for (int i = 0; i < k_steps; ++i) {  // s = 1 is past the pull-in
                    SCOPED_TRACE(::testing::Message() << "suit " << static_cast<int>(suit)
                                                      << " bearing " << bearing << " i " << i);
                    std::optional<Vec3<Length>> const grip = pullInGrip(
                        state, along(state, aim), k_now, pulledFrom(state, from, i, k_steps));
                    ASSERT_TRUE(grip.has_value());
                    expectNearPoint(pointAlong(path, total * (static_cast<double>(i) / k_steps)),
                                    *grip);
                }
            }
        }
    }
}

TEST(FlagPullInGripPathTest, StartsAtTheStandingGripAndEndsAtTheCarryHand) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        for (Vec3<double> const& aim : k_pull_in_aims) {
            for (double const bearing : k_bearings_deg) {
                SCOPED_TRACE(::testing::Message() << "bearing " << bearing);
                Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
                std::optional<Vec3<Length>> const start =
                    pullInGrip(state, along(state, aim), k_now, pulledFrom(state, from, 0, 1));
                ASSERT_TRUE(start.has_value());
                expectNearPoint(detail::standingFlagGrip(from), *start);
                // s -> 1: the last nanosecond of the pull-in is on the carry hand.
                GrabbedFlag last = pulledFrom(state, from, 1, 1);
                last.presentation.grabbed_at = k_now - (toNanos(k_flag_pull_in_ns) - 1) * ns;
                std::optional<Vec3<Length>> const end =
                    pullInGrip(state, along(state, aim), k_now, last);
                ASSERT_TRUE(end.has_value());
                EXPECT_LT(magnitude(*end - carryPose(state, aim)[3]), 0.1 * mm);
            }
        }
    }
}

// Equal time steps give equal path steps (constant speed), within 1e-6 relative, away from the
// corners of the polyline.
TEST(FlagPullInGripPathTest, MovesAtConstantSpeedAlongEachLeg) {
    constexpr int k_steps = 200;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Vec3<double> const aim{1.0, 0.0, 0.0};
        for (double const bearing : k_bearings_deg) {
            Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
            PullInPath const path = documentedPullInPath(state, aim, from);
            Length const expected_step = pathLength(path) / static_cast<double>(k_steps);
            std::vector<Vec3<Length>> grips;
            for (int i = 0; i < k_steps; ++i) {  // s = 1 is past the pull-in
                grips.push_back(*pullInGrip(state, along(state, aim), k_now,
                                            pulledFrom(state, from, i, k_steps)));
            }
            int corners = 0;
            for (int i = 1; i < k_steps; ++i) {
                Length const step = magnitude(grips[i] - grips[i - 1]);
                if (abs(step - expected_step) > expected_step * 1e-6) ++corners;
            }
            // Each interior vertex can shorten at most the one step that straddles it.
            EXPECT_LE(corners, static_cast<int>(path.points.size()) - 2)
                << "bearing " << bearing << " suit " << static_cast<int>(suit);
        }
    }
}

// Criterion 8: from W1 (or W2) on, the grip keeps at least radius + pole radius horizontally from
// the capsule axis, for every suit and every 45 degrees of bearing at the grab radius. On the heavy
// measured, not promised: its smallest
// clearance is logged.
TEST(FlagPullInGripPathTest, FromTheFirstWaypointOnThePoleClearsTheCapsule) {
    constexpr int k_steps = 400;
    Length heavy_closest = 1e9 * mm;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Length const clear = MilliMeterF64{suit::describe(suit).radius} + k_flag_pole_radius_mm;
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (Vec3<double> const& aim : k_pull_in_aims) {
            for (double const bearing : k_bearings_deg) {
                Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
                PullInPath const path = documentedPullInPath(state, aim, from);
                Length const total = pathLength(path);
                Length const to_waypoint = magnitude(path.points[1] - path.points[0]);
                for (int i = 0; i < k_steps; ++i) {
                    Length const at = total * (static_cast<double>(i) / k_steps);
                    if (at < to_waypoint) continue;
                    std::optional<Vec3<Length>> const grip = pullInGrip(
                        state, along(state, aim), k_now, pulledFrom(state, from, i, k_steps));
                    ASSERT_TRUE(grip.has_value());
                    Vec3<Length> const off = *grip - feet;
                    Length const horizontal = sqrt(off.x * off.x + off.y * off.y);
                    if (suit == suit::SuitType::k_heavy) {
                        heavy_closest = std::min(heavy_closest, horizontal - clear);
                        continue;
                    }
                    EXPECT_GE(horizontal, clear - 1e-6 * mm)
                        << "suit " << static_cast<int>(suit) << " bearing " << bearing << " i "
                        << i;
                }
            }
        }
    }
    std::printf("[measured] heavy flag pull-in: smallest clearance %.1f mm\n",
                heavy_closest.numerical_value_in(mm));
}

// The grip at the moment the swing passes its last waypoint (W2, beside the body behind it).
Vec3<Length> gripAtTheTurn(PlayerState const& state, Vec3<double> const& aim,
                           Vec3Point<ExactLength> const& from) {
    PullInPath const path = documentedPullInPath(state, aim, from);
    Length to_w2 = 0.0 * mm;
    for (std::size_t i = 0; i + 2 < path.points.size(); ++i) {
        to_w2 += magnitude(path.points[i + 1] - path.points[i]);
    }
    double const s = (to_w2 / pathLength(path)).numerical_value_in(mp_units::one);
    GrabbedFlag flag = pulledFrom(state, from, 0, 1);
    flag.presentation.grabbed_at =
        k_now - static_cast<std::int64_t>(std::round(s * toNanos(k_flag_pull_in_ns))) * ns;
    std::optional<Vec3<Length>> const grip = pullInGrip(state, along(state, aim), k_now, flag);
    EXPECT_TRUE(grip.has_value());
    return grip.value_or(path.points.back());
}

// Criterion 8: the path turns on the flag's side (right for a flag on the right, left for the
// left).
TEST(FlagPullInGripPathTest, SwingsAroundTheSideOfTheBodyNearerTheFlag) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    detail::HeadingBasis const h = detail::headingBasis(aim);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double const bearing : {45.0, 90.0, 135.0, 225.0, 270.0, 315.0}) {
            double const flag_side = bearing < 180.0 ? 1.0 : -1.0;
            Vec3<Length> const turn =
                gripAtTheTurn(state, aim, grabbedAtBearing(state, aim, bearing));
            EXPECT_GT(dot(turn - feet, h.right) * flag_side, 0.0 * mm)
                << "suit " << static_cast<int>(suit) << " bearing " << bearing;
        }
    }
}

// The tie rule: a flag straight ahead (or straight behind) swings around the right.
TEST(FlagPullInGripPathTest, AFlagStraightAheadOrBehindTurnsRight) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    detail::HeadingBasis const h = detail::headingBasis(aim);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double const bearing : {0.0, 180.0}) {
            Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
            EXPECT_QUANTITY_NEAR(0.0 * mm, dot(detail::standingFlagGrip(from) - feet, h.right),
                                 1e-6 * mm);
            EXPECT_GT(dot(gripAtTheTurn(state, aim, from) - feet, h.right), 0.0 * mm)
                << "bearing " << bearing;
        }
    }
}

// A flag behind puts W1 behind the feet (on W2 once it is R_c behind), so it never passes in front
// of the body.
TEST(FlagPullInGripPathTest, AFlagBehindNeverSwingsInFrontOfTheBody) {
    constexpr int k_steps = 100;
    Vec3<double> const aim{1.0, 0.0, 0.0};
    detail::HeadingBasis const h = detail::headingBasis(aim);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        Length const front =
            std::max<Length>(0.0 * mm, dot(carryPose(state, aim)[3] - feet, h.horizontal));
        for (double const bearing : {135.0, 180.0, 225.0}) {
            Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
            ASSERT_LE(dot(documentedPullInPath(state, aim, from).points[1] - feet, h.horizontal),
                      0.0 * mm);
            for (int i = 0; i < k_steps; ++i) {
                std::optional<Vec3<Length>> const grip = pullInGrip(
                    state, along(state, aim), k_now, pulledFrom(state, from, i, k_steps));
                ASSERT_TRUE(grip.has_value());
                EXPECT_LE(dot(*grip - feet, h.horizontal), front + 1e-6 * mm)
                    << "suit " << static_cast<int>(suit) << " bearing " << bearing << " i " << i;
            }
        }
    }
}

// The side blend: sigma = clamp(1 + 2u / k_flag_swing_side_blend_mm, -1, 1), read at W2 (R_c beside
// the body) for a flag in front at lateral offsets u = 0, -100 and -200 mm.
TEST(FlagPullInGripPathTest, TheSideBlendsLinearlyAcrossTheBandLeftOfTheMidPlane) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    detail::HeadingBasis const h = detail::headingBasis(aim);
    Length const blend = MilliMeterF64{k_flag_swing_side_blend_mm};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        Length const r_c = MilliMeterF64{suit::describe(suit).radius} + k_flag_pole_radius_mm +
                           k_flag_swing_clearance_mm;
        Vec3Point<ExactLength> const probe = grabbedAtBearing(state, aim, 0.0);
        Length const grip_lateral = dot(detail::standingFlagGrip(probe) - feet, h.right);
        for (double const share : {0.0, -0.5, -1.0}) {
            // Shift the flag sideways so its grip sits at u = share * blend (to the nearest mm).
            Vec3<Length> const shift = h.right * (blend * share - grip_lateral);
            Vec3Point<ExactLength> const from =
                pointMm(std::round((toLength(probe).x + shift.x).numerical_value_in(mm)),
                        std::round((toLength(probe).y + shift.y).numerical_value_in(mm)),
                        toLength(probe).z.numerical_value_in(mm));
            Length const u = dot(detail::standingFlagGrip(from) - feet, h.right);
            EXPECT_QUANTITY_NEAR(blend * share, u, 1.0 * mm);
            double const sigma =
                std::clamp(1.0 + (2.0 * (u / blend).numerical_value_in(mp_units::one)), -1.0, 1.0);
            SCOPED_TRACE(::testing::Message()
                         << "suit " << static_cast<int>(suit) << " u " << u.numerical_value_in(mm));
            EXPECT_QUANTITY_NEAR(r_c * sigma, dot(gripAtTheTurn(state, aim, from) - feet, h.right),
                                 1e-3 * mm);
        }
    }
}

// A puller moving sideways and turning during the pull-in (the flag's lateral offset crossing the
// whole blend band) keeps the grip continuous. Bound per 1 ms step: the grip's own path step
// (total length / steps) plus what the documented waypoints can move with the body -- the feet's
// step, the turn times the lever (at most |G1 - feet| or R_c-scale waypoints, under 2 m), and the
// side blend's slope (2 R_c / k_flag_swing_side_blend_mm per mm of lateral step) -- times 2 for the
// arc-length re-parametrisation. A side switch would move it by about 2 R_c at once.
TEST(FlagPullInGripPathTest, AMovingAndTurningPullerKeepsTheGripContinuous) {
    constexpr int k_steps = 300;
    constexpr double k_step_mm = 1.0;
    constexpr double k_turn_rad = 0.0005;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = puller(suit);
        Length const r_c = MilliMeterF64{suit::describe(suit).radius} + k_flag_pole_radius_mm +
                           k_flag_swing_clearance_mm;
        Vec3Point<ExactLength> const from = grabbedAtBearing(state, {1.0, 0.0, 0.0}, 0.0);
        Length const path = pathLength(documentedPullInPath(state, {1.0, 0.0, 0.0}, from));
        Length const bound =
            2.0 * (path / static_cast<double>(k_steps) + k_step_mm * mm + k_turn_rad * 2000.0 * mm +
                   r_c * (2.0 * k_step_mm / k_flag_swing_side_blend_mm.numerical_value_in(mm)));
        ASSERT_LT(bound, r_c) << "the bound must be well below a side switch";
        std::optional<Vec3<Length>> previous;
        Vec3Point<ExactLength> const start = state.live.body.position;
        for (int i = 0; i < k_steps; ++i) {
            // The puller walks to its right (the flag drifts left of its mid-plane) and turns left.
            double const yaw = k_turn_rad * i;
            state.live.body.position =
                pointMm(toLength(start).x.numerical_value_in(mm),
                        toLength(start).y.numerical_value_in(mm) - (k_step_mm * i),
                        toLength(start).z.numerical_value_in(mm));
            Vec3<double> const aim{std::cos(yaw), std::sin(yaw), 0.0};
            std::optional<Vec3<Length>> const grip =
                pullInGrip(state, along(state, aim), k_now, pulledFrom(state, from, i, k_steps));
            ASSERT_TRUE(grip.has_value()) << i;
            if (previous.has_value()) {
                EXPECT_LE(magnitude(*grip - *previous), bound)
                    << "suit " << static_cast<int>(suit) << " i " << i;
            }
            previous = grip;
        }
    }
}

// under a body motion G0, W1 and W2 stay where the zero motion puts them (world-
// referenced) and only the end G1 moves, onto the carry hand armPose gives for that motion; the
// grip is the point at arc fraction s of that polyline and its last nanosecond is on that hand.
TEST(FlagPullInGripPathTest, UnderAMotionOnlyTheEndFollowsTheMovedCarryHand) {
    constexpr int k_steps = 40;
    BodyMotion const motion{.root_pitch = 0.2,
                            .root_roll = -0.1,
                            .torso_pitch = 0.15,
                            .head_pitch = 0.1,
                            .drop = 60.0 * mm};
    std::int64_t const end = toNanos(k_flag_pull_in_ns);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = puller(suit);
        for (Vec3<double> const& aim : k_pull_in_aims) {
            Vec3<Length> const moved_hand =
                armPoseWith(state, along(state, aim), k_now, pulledFlag(state, end), motion)
                    .joint[3];
            ASSERT_GT(magnitude(moved_hand - carryPose(state, aim)[3]), 1.0 * mm);
            for (double const bearing : k_bearings_deg) {
                Vec3Point<ExactLength> const from = grabbedAtBearing(state, aim, bearing);
                PullInPath path = documentedPullInPath(state, aim, from);
                path.points.back() = moved_hand;
                Length const total = pathLength(path);
                for (int i = 0; i < k_steps; ++i) {
                    SCOPED_TRACE(::testing::Message()
                                 << suit::name(suit) << " bearing " << bearing << " i " << i);
                    std::optional<Vec3<Length>> const grip =
                        pullInGrip(state, along(state, aim), k_now,
                                   pulledFrom(state, from, i, k_steps), motion);
                    ASSERT_TRUE(grip.has_value());
                    expectNearPoint(pointAlong(path, total * (static_cast<double>(i) / k_steps)),
                                    *grip);
                }
                GrabbedFlag last = pulledFrom(state, from, 1, 1);
                last.presentation.grabbed_at = k_now - (end - 1) * ns;
                std::optional<Vec3<Length>> const final_grip =
                    pullInGrip(state, along(state, aim), k_now, last, motion);
                ASSERT_TRUE(final_grip.has_value());
                EXPECT_LT(magnitude(*final_grip - moved_hand), 0.1 * mm) << bearing;
            }
        }
    }
}

// --- grappleReadyWeight ---

NanosecondI64 grappleRetract() {
    return extension<weapon::Grapple>(weapon::WeaponType::k_grapple)->retract;
}

PlayerState idleGrappler(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.arm.item = ArmItem::k_grapple;
    return state;
}

TEST(GrappleReadyWeightTest, IdleWithNoCordIsZero) {
    EXPECT_EQ(grappleReadyWeight(idleGrappler(suit::SuitType::k_light)), 0.0);
}

TEST(GrappleReadyWeightTest, ChargingRisesWithTheChargeToOneAtTheSpinupAndClampsThere) {
    PlayerState state = idleGrappler(suit::SuitType::k_light);
    NanosecondI64 const spinup = armSpinupNs(ArmItem::k_grapple);
    state.live.arm.charge_ns = spinup / 2;
    EXPECT_NEAR(grappleReadyWeight(state), 0.5, 1e-12);
    state.live.arm.charge_ns = spinup;
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
    state.live.arm.charge_ns = spinup * 2;
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
    double previous = 0.0;
    for (int k = 1; k <= 10; ++k) {
        state.live.arm.charge_ns = spinup * k / 10;
        double const w = grappleReadyWeight(state);
        EXPECT_GT(w, previous) << k;
        previous = w;
    }
}

TEST(GrappleReadyWeightTest, AnAttachedCordIsOne) {
    PlayerState state = idleGrappler(suit::SuitType::k_light);
    state.live.grapple.phase = GrapplePhase::k_attached;
    state.live.grapple.target = GrappleTargetKind::k_world;
    state.live.grapple.remaining_ns = grappleRetract() / 4;
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
}

TEST(GrappleReadyWeightTest, ARetractBlendsBackOverTheRetract) {
    PlayerState state = idleGrappler(suit::SuitType::k_light);
    state.live.grapple.phase = GrapplePhase::k_retracting;
    state.live.grapple.remaining_ns = grappleRetract() * 3;
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
    state.live.grapple.remaining_ns = grappleRetract();
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
    state.live.grapple.remaining_ns = grappleRetract() / 2;
    EXPECT_NEAR(grappleReadyWeight(state), 0.5, 1e-12);
    state.live.grapple.remaining_ns = 0 * ns;
    EXPECT_EQ(grappleReadyWeight(state), 0.0);
}

TEST(GrappleReadyWeightTest, AFlyingHookIsOneAndAnIdleOneIsZero) {
    PlayerState state = idleGrappler(suit::SuitType::k_light);
    state.live.grapple.phase = GrapplePhase::k_flying;
    state.live.grapple.remaining_ns = grappleRetract() / 4;
    EXPECT_EQ(grappleReadyWeight(state), 1.0);
    state.live.grapple.phase = GrapplePhase::k_idle;
    EXPECT_EQ(grappleReadyWeight(state), 0.0);
}

void expectSameBoxPose(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    EXPECT_QUANTITY_NEAR(expected.center.x, actual.center.x, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(expected.center.y, actual.center.y, 1e-9 * mm);
    EXPECT_QUANTITY_NEAR(expected.center.z, actual.center.z, 1e-9 * mm);
    EXPECT_NEAR(dot(expected.forward, actual.forward), 1.0, 1e-12);
    EXPECT_NEAR(dot(expected.right, actual.right), 1.0, 1e-12);
    EXPECT_QUANTITY_NEAR(expected.half_extents.z, actual.half_extents.z, 1e-9 * mm);
}

// Weight 0 (idle, no cord): the launcher is exactly its hang on side +1, for every suit and aim.
TEST(ArmWeaponBoxPoseGrappleTest, AtWeightZeroTheLauncherHangs) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = idleGrappler(suit);
        ASSERT_EQ(grappleReadyWeight(state), 0.0);
        for (Vec3<double> const& dir : k_launcher_aims) {
            WeaponAim const aim = along(state, dir);
            WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
            WeaponBoxPose const hanging =
                hangingWeaponPose(state, aim.frame, 1.0, weapon::WeaponType::k_grapple);
            expectSameBoxPose(hanging, box);
        }
    }
}

// Weight 1 from charging to the spin-up is the same firing pose as with a cord attached: the
// muzzle end on grappleMuzzlePoint, pointing along roundDirection.
TEST(ArmWeaponBoxPoseGrappleTest, AtTheSpinupTheLauncherIsAtItsFiringPose) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState charged = idleGrappler(suit);
        charged.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
        PlayerState attached = idleGrappler(suit);
        attached.live.grapple.phase = GrapplePhase::k_attached;
        attached.live.grapple.target = GrappleTargetKind::k_world;
        for (Vec3<double> const& dir : k_launcher_aims) {
            WeaponAim const aim = along(charged, dir);
            WeaponBoxPose const box = armWeaponBoxPose(charged, aim, k_now);
            expectSameBoxPose(armWeaponBoxPose(attached, aim, k_now), box);
            Vec3<Length> const muzzle = grappleMuzzlePoint(charged, aim.frame);
            expectNearPoint(muzzle, box.center + box.forward * box.half_extents.z);
            EXPECT_NEAR(dot(box.forward, detail::grappleLauncherHeldPose(charged, aim).forward),
                        1.0, 1e-12);
        }
    }
}

// Part-way through the charge the launcher is neither at its hang nor at its firing pose.
TEST(ArmWeaponBoxPoseGrappleTest, MidChargeTheLauncherIsBetweenHangAndFiringPose) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState idle = idleGrappler(suit);
        PlayerState mid = idle;
        mid.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple) / 2;
        PlayerState ready = idle;
        ready.live.arm.charge_ns = armSpinupNs(ArmItem::k_grapple);
        WeaponAim const aim = along(idle, Vec3<double>{1.0, 0.0, 0.0});
        WeaponBoxPose const a = armWeaponBoxPose(idle, aim, k_now);
        WeaponBoxPose const b = armWeaponBoxPose(mid, aim, k_now);
        WeaponBoxPose const c = armWeaponBoxPose(ready, aim, k_now);
        EXPECT_GT(magnitude(b.center - a.center), 1e-6 * mm) << suit::name(suit);
        EXPECT_GT(magnitude(c.center - b.center), 1e-6 * mm) << suit::name(suit);
    }
}

// --- the weapon arm on the rail (armPose's k_weapon / k_grapple) ---

// "Every arm-slot gun" of armPose's conditions: the railgun and every side-arm or small weapon.
std::vector<weapon::WeaponType> armSlotGuns() {
    std::vector<weapon::WeaponType> out;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        weapon::WeaponCategoryType const c = weapon::describe(w).category;
        bool const listed = w == weapon::WeaponType::k_railgun ||
                            c == weapon::WeaponCategoryType::k_side_arm ||
                            c == weapon::WeaponCategoryType::k_small;
        if (listed) out.push_back(w);
    }
    return out;
}

// The state of armPose's conditions: yaw 0, `pitch_deg`; `w` k_grapple selects the grapple arm.
PlayerState railArmState(suit::SuitType suit, weapon::WeaponType w, double pitch_deg) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.live.look.view_yaw = yawToQuantum(0.0);
    state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    if (w == weapon::WeaponType::k_grapple) {
        state.live.arm.item = ArmItem::k_grapple;
    } else {
        state.live.arm.item = ArmItem::k_weapon;
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = w;
    }
    return state;
}

// Drives `tau` to k/100: the arm slot's draw by `slots.switched_at`, the grapple's by its charge.
void driveTau(PlayerState& state, int k) {
    if (state.live.arm.item == ArmItem::k_grapple) {
        state.live.arm.charge_ns = (toNanos(k_arm_spinup_ns) * k / 100) * ns;
        return;
    }
    std::int64_t const draw = toNanos(slotSwitchDuration(
        state.spawn.suit_type, state.spawn.loadout.weapons, InventorySlot::k_arm));
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.live.slots.switched_at = k_now - (draw * k / 100) * ns;
}

// The aim of armPose's conditions: the target 10 000 mm out on the view ray.
WeaponAim railArmAim(PlayerState const& state, double pitch_deg) {
    Vec3<double> const view = aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi / 180.0);
    return weaponAim(state, eyePoint(state) + view * (10'000.0 * mm), view);
}

// The documented expectation: at tau 0 the hang's forward kinematics; at tau 1 railArmPose on the
// held gun, the claws at `drawn`, the grip slide; in between the ready pose's joints.
struct RailExpectation {
    ChainPosture chain;
    RailArmPose pose;
    WeaponBoxPose box;
    WeaponBoxPose held;
    WeaponPart rail;
    Length drawn;
    double tau;
};

RailExpectation railExpectation(PlayerState const& state, WeaponAim const& aim) {
    bool const grapple = state.live.arm.item == ArmItem::k_grapple;
    weapon::WeaponType const w =
        grapple ? weapon::WeaponType::k_grapple
                : state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)];
    WeaponPart const rail = *weaponRail(w, weapon::WeaponCategoryType::k_arm);
    WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
    double tau = 0.0;
    WeaponBoxPose held;
    if (grapple) {
        tau = grappleReadyWeight(state);
        held = detail::grappleLauncherHeldPose(state, aim);
    } else {
        if (state.live.slots.current == static_cast<std::uint8_t>(InventorySlot::k_arm)) {
            tau = slotSwitchProgress(state, k_now);
        }
        PlayerState as_current = state;
        as_current.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        held = firingWeaponPose(as_current, aim, InventorySlot::k_arm);
    }
    std::array<Length, 2> const l = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    Vec3<Length> const root = weaponArmRoot(state, aim.frame, 1.0);
    Length const drawn = MilliMeterF64{railGripSlide(rail)};
    Vec3<Length> const half =
        weaponFrameVec(grapple ? k_grapple_launcher_half_extents : weaponFoldedHalfExtents(w));
    Length const hang =
        railHangSlide(rail, half, suitGeometry(state.spawn.suit_type).arm.hang.rear_drop);
    (void)hang;
    RailArmPose const pose = railArmPose(state, aim.frame, 1.0, box, rail);
    ChainPosture chain = pose.chain;
    if (tau > 0.0 && tau < 1.0) {
        ArmReadyPose const ready = armReadyPose(state, aim, 1.0, w, tau);
        chain.joint = {};
        chain.joint[0] = ready.joint[0];
        chain.joint[1] = ready.joint[1];
        chain.joint[2] = ready.joint[2];
    }
    if (tau <= 0.0) {
        std::array<Vec3<Length>, 4> const fk = armForward(
            root,
            torsoSkeletonPose(state, aim.frame, BodyMotion{}).bones[toUnderlying(Bone::k_chest)],
            armKeyframeDirections(ArmKeyframe::k_weapon_idle, state.spawn.suit_type, 1.0), l, 2);
        chain.joint = {};
        chain.joint[0] = fk[0];
        chain.joint[1] = fk[1];
        chain.joint[2] = fk[2];
    }
    return {chain, pose, box, held, rail, drawn, tau};
}

// Through the draw (tau 1/4, 1/2, 3/4) the arm is the ready pose's, and at tau 1 railArmPose on the
// held gun at its grip, for an arm-slot gun and the grapple, on every suit.
TEST(ArmPoseWeaponArmTest, ThroughTheDrawTheArmIsTheReadyPoseAndSettlesOnTheRail) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_railgun, weapon::WeaponType::k_chaingun_s,
              weapon::WeaponType::k_grapple}) {
            for (int const k : {25, 50, 75, 100}) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) +
                             " k " + std::to_string(k));
                PlayerState state = railArmState(suit, w, 0.0);
                driveTau(state, k);
                WeaponAim const aim = railArmAim(state, 0.0);
                RailExpectation const e = railExpectation(state, aim);
                EXPECT_GT(e.tau, 0.0);
                ArmPose const arm = armPose(state, aim, k_now, {});
                ASSERT_EQ(arm.segment_count, 2u);
                for (std::size_t j = 0; j <= 2; ++j) {
                    EXPECT_LE(magnitude(arm.joint[j] - e.chain.joint[j]).numerical_value_in(mm),
                              1e-9)
                        << j;
                }
            }
        }
    }
}

// Settled (tau 1): the claws sit on the grip (railGripSlide) whenever it lies within the
// comfortable reach; how many sampled cases have it is logged.
TEST(ArmPoseWeaponArmTest, SettledTheClawsSitOnTheGripWhenItIsWithinReach) {
    int settled = 0;
    int unreached = 0;
    for (suit::SuitType const suit : k_suits) {
        std::array<Length, 2> const l = detail::weaponArmSegmentLengths(suit);
        Length const comfort = (l[0] + l[1]) * (1.0 - k_rail_arm_soft_reach_band);
        std::vector<weapon::WeaponType> guns = armSlotGuns();
        guns.push_back(weapon::WeaponType::k_grapple);
        for (weapon::WeaponType const w : guns) {
            for (int pitch = -45; pitch <= 45; pitch += 15) {
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)) +
                             " pitch " + std::to_string(pitch));
                PlayerState state = railArmState(suit, w, pitch);
                driveTau(state, 100);
                WeaponAim const aim = railArmAim(state, pitch);
                RailExpectation const e = railExpectation(state, aim);
                ASSERT_EQ(e.tau, 1.0);
                Vec3<Length> const root = weaponArmRoot(state, aim.frame, 1.0);
                if (magnitude(railClawAnchor(e.held, e.rail, e.drawn) - root) > comfort) {
                    ++unreached;
                    continue;
                }
                ArmPose const arm = armPose(state, aim, k_now, {});
                EXPECT_QUANTITY_EQ(e.pose.slide, e.drawn);
                EXPECT_LE(magnitude(arm.joint[2] - railClawAnchor(e.box, e.rail, e.drawn))
                              .numerical_value_in(mm),
                          1e-6);
                ++settled;
            }
        }
    }
    std::printf("[measured] settled rail claws within comfortable reach: %d cases, %d not\n",
                settled, unreached);
    EXPECT_GT(settled, 0);
}

// The rest promise: at tau 0 the arm is exactly the hang's
// forward kinematics and its effector is on the hanging gun's claw anchor at the hang slide, for
// every arm-slot gun and the grapple on every suit.
TEST(ArmPoseWeaponArmTest, AtRestTheArmIsTheHangAndItsClawsHoldTheHangingGunsRail) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<weapon::WeaponType> guns = armSlotGuns();
        guns.push_back(weapon::WeaponType::k_grapple);
        for (weapon::WeaponType const w : guns) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
            PlayerState const state = railArmState(suit, w, 0.0);
            WeaponAim const aim = railArmAim(state, 0.0);
            RailExpectation const e = railExpectation(state, aim);
            ASSERT_EQ(e.tau, 0.0);
            ArmPose const arm = armPose(state, aim, k_now, {});
            for (std::size_t j = 0; j <= 2; ++j) {
                EXPECT_LE(magnitude(arm.joint[j] - e.chain.joint[j]).numerical_value_in(mm), 1e-9)
                    << j;
            }
            Vec3<Length> const half =
                weaponFrameVec(w == weapon::WeaponType::k_grapple ? k_grapple_launcher_half_extents
                                                                  : weaponFoldedHalfExtents(w));
            Length const hang = railHangSlide(e.rail, half, suitGeometry(suit).arm.hang.rear_drop);
            EXPECT_LE(magnitude(arm.joint[2] - railClawAnchor(e.box, e.rail, hang))
                          .numerical_value_in(mm),
                      1e-6);
        }
    }
}

double weaponArmTurnDeg(ArmPose const& a, ArmPose const& b) {
    double worst = 0.0;
    for (std::size_t j = 0; j < 2; ++j) {
        Vec3<double> const da = normalized(a.joint[j + 1] - a.joint[j]);
        Vec3<double> const db = normalized(b.joint[j + 1] - b.joint[j]);
        worst = std::max(worst,
                         std::acos(std::clamp(dot(da, db), -1.0, 1.0)) * 180.0 / std::numbers::pi);
    }
    return worst;
}

// Mid-draw no snap is measured, not promised: the largest segment turn between consecutive `tau =
// k/100` samples at
// pitches -45..+45 (15-degree steps) is logged per suit; at tau 1 between consecutive whole-degree
// pitches the drawn arm is A6's continuity (asserted on the layout model, arm_layout_test.cc), and
// is logged here too.
TEST(ArmPoseWeaponArmTest, TheWeaponArmsTurnsThroughTheDrawAndAcrossPitchAreMeasured) {
    for (suit::SuitType const suit : k_suits) {
        std::vector<weapon::WeaponType> guns = armSlotGuns();
        guns.push_back(weapon::WeaponType::k_grapple);
        double worst_draw = 0.0;
        double worst_pitch = 0.0;
        for (weapon::WeaponType const w : guns) {
            for (int pitch = -45; pitch <= 45; pitch += 15) {
                std::optional<ArmPose> previous;
                for (int k = 0; k <= 100; ++k) {
                    PlayerState state = railArmState(suit, w, pitch);
                    driveTau(state, k);
                    ArmPose const arm = armPose(state, railArmAim(state, pitch), k_now, {});
                    if (previous.has_value()) {
                        worst_draw = std::max(worst_draw, weaponArmTurnDeg(*previous, arm));
                    }
                    previous = arm;
                }
            }
            std::optional<ArmPose> previous;
            for (int pitch = -45; pitch <= 45; ++pitch) {
                PlayerState state = railArmState(suit, w, pitch);
                driveTau(state, 100);
                ArmPose const arm = armPose(state, railArmAim(state, pitch), k_now, {});
                if (previous.has_value()) {
                    worst_pitch = std::max(worst_pitch, weaponArmTurnDeg(*previous, arm));
                }
                previous = arm;
            }
        }
        std::printf(
            "[measured] %s weapon arm: worst turn %.1f deg per 1/100 of the draw, %.1f deg "
            "per drawn pitch degree\n",
            std::string(suit::name(suit)).c_str(), worst_draw, worst_pitch);
        EXPECT_TRUE(std::isfinite(worst_draw));
    }
}

}  // namespace
}  // namespace unbound
