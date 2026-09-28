#include "src/unbound/pose/arm_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "src/unbound/pose/arm_chain.hpp"
#include "src/unbound/pose/weapon_parts.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// armMotion/armPose's own \detail (PLAN-arm-kinematics, Design "Arm timeline" / "The utility arm
// on the chain"). The arm's real reload (weapon::describe(an arm throwable).cooldown) and the
// swing/return durations are read symbolically throughout -- never assumed to be any particular
// millisecond figure -- so these tests hold regardless of how those tuning numbers are retuned.
namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// An aim along `dir` from `state`'s eye: `frame == dir` exactly, the target 1 km out along it (the
// aim of an agent without an aim point).
WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

// The swap animation's length in ticks for `suit`: its `slot_switch_duration` over one tick.
int switchTicks(suit::SuitType suit) {
    return static_cast<int>(toNanos(suit::describe(suit).slot_switch_duration) / k_physics_tick_ns);
}

// A swap stamp that leaves `ticks_left` ticks of `suit`'s swap animation at `k_now` (0 = finished).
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
    state.arm.charge_ns = toNanos(k_arm_spinup_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ChargeAtOrPastSpinupClampsProgressToOne) {
    PlayerState at_spinup;
    at_spinup.arm.charge_ns = k_arm_spinup_ns;
    EXPECT_EQ(armMotion(at_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(at_spinup).progress, 1.0, 1e-9);

    PlayerState past_spinup;
    past_spinup.arm.charge_ns = toNanos(k_arm_spinup_ns) * 2 * ns;
    EXPECT_EQ(armMotion(past_spinup).phase, ArmPhase::k_windup);
    EXPECT_NEAR(armMotion(past_spinup).progress, 1.0, 1e-9);
}

TEST(ArmMotionTest, CooldownAtReloadIsThrowAtZeroProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownPastHalfTheSwingIsThrowAtHalfProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload - toNanos(k_arm_throw_swing_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, CooldownAtTheSwingBoundaryIsReturnAtZeroProgress) {
    PlayerState state;
    state.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.0, 1e-9);
}

TEST(ArmMotionTest, CooldownMidReturnIsReturnAtHalfProgress) {
    PlayerState state;
    state.arm.cooldown_remaining =
        k_reload - k_arm_throw_swing_ns - toNanos(k_arm_throw_return_ns) / 2 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(motion.progress, 0.5, 1e-9);
}

TEST(ArmMotionTest, ZeroCooldownWithNoChargeIsIdle) {
    PlayerState state;
    state.arm.cooldown_remaining = 0 * ns;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_idle);
    EXPECT_DOUBLE_EQ(motion.progress, 0.0);
}

// PLAN-arm-alternatives: armMotion's own \brief -- the reload armMotion reads off a positive
// arm.cooldown_remaining is armFireCooldownNs(state.arm.item), not always weapon::describe(an arm
// throwable) .fire_cooldown -- the grapple's own 1.5s cycle
// (weapon::describe(weapon::WeaponType::k_grapple).cooldown), distinct from the grenade/protector
// throw cooldown every other ArmMotionTest above measures against.
TEST(ArmMotionTest, GrappleCooldownReadsTheGrapplesOwnFireCooldownNotTheArmThrowsReload) {
    ASSERT_NE(weapon::describe(weapon::WeaponType::k_grapple).cooldown, k_reload)
        << "test setup: the grapple's own cooldown must differ from the arm throw's for this to "
           "distinguish the two";

    PlayerState at_full;
    at_full.arm.item = ArmItem::k_grapple;
    at_full.arm.cooldown_remaining = weapon::describe(weapon::WeaponType::k_grapple).cooldown;
    ArmMotion const at_full_motion = armMotion(at_full);
    EXPECT_EQ(at_full_motion.phase, ArmPhase::k_throw);
    EXPECT_NEAR(at_full_motion.progress, 0.0, 1e-9);

    PlayerState past_swing;
    past_swing.arm.item = ArmItem::k_grapple;
    past_swing.arm.cooldown_remaining =
        weapon::describe(weapon::WeaponType::k_grapple).cooldown - k_arm_throw_swing_ns;
    ArmMotion const past_swing_motion = armMotion(past_swing);
    EXPECT_EQ(past_swing_motion.phase, ArmPhase::k_return);
    EXPECT_NEAR(past_swing_motion.progress, 0.0, 1e-9);
}

// "charge wins if a cooldown is also positive."
TEST(ArmMotionTest, APositiveChargeWinsOverAPositiveCooldown) {
    PlayerState state;
    state.arm.charge_ns = toNanos(k_arm_spinup_ns) / 50 * ns;  // 2% of spinup
    state.arm.cooldown_remaining = k_reload;
    ArmMotion const motion = armMotion(state);
    EXPECT_EQ(motion.phase, ArmPhase::k_windup);
    EXPECT_NEAR(motion.progress, 0.02, 1e-9);
}

// --- armKeyframes (PLAN-weapon-presentation) ---

// "k_grapple: hand and windup target both the SAME point" -- idle == windup, seeding
// solvePosture's hint only.
TEST(ArmKeyframesTest, GrappleIdleHandEqualsItsOwnWindupTarget) {
    ArmKeyframes const keyframes = armKeyframes(ArmItem::k_grapple);
    EXPECT_DOUBLE_EQ(keyframes.idle_offsets_mm[2].x, keyframes.windup_target_mm.x);
    EXPECT_DOUBLE_EQ(keyframes.idle_offsets_mm[2].y, keyframes.windup_target_mm.y);
    EXPECT_DOUBLE_EQ(keyframes.idle_offsets_mm[2].z, keyframes.windup_target_mm.z);
}

// "k_flag: hand above and behind the right shoulder" -- offset.x (right) > 0, offset.y (forward)
// < 0 (behind), offset.z (up) > 0 (above), per armBodyPoint's own right/forward/up mapping.
TEST(ArmKeyframesTest, FlagHandOffsetIsRightBehindAndAboveTheRoot) {
    ArmKeyframes const keyframes = armKeyframes(ArmItem::k_flag);
    Vec3<double> const hand_offset = keyframes.idle_offsets_mm[2];
    EXPECT_GT(hand_offset.x, 0.0) << "right of the root, toward the right shoulder";
    EXPECT_LT(hand_offset.y, 0.0) << "behind the root";
    EXPECT_GT(hand_offset.z, 0.0) << "above the root";
}

// Every ArmItem's idle posture, solved on a default (arm_item-only) state, is a viable posture --
// "all keyframes pass postureViolation == k_none after solving (via armPose on a default state)".
// k_grapple/k_weapon are included even though armPose's own \detail documents that they bypass the
// plain idle triangle for a currently-selected slot; on a DEFAULT state (current/previous slot both
// 0, not k_arm) k_weapon stays at the plain idle triangle, while k_grapple's own override runs
// unconditionally (its own \detail) -- solvePosture's own contract still guarantees k_none either
// way.
// Swept over every suit and the four horizontal cardinal aims, so this also directly exercises
// arm_pose.hpp's own documented k_grapple carve-out (its \detail: on a Medium/Heavy at some aims
// the held-grip target sits past the chain's own reach, and `solvePosture`'s reach-sphere fallback
// applies) -- `postureViolation == k_none` must still hold there, per `solvePosture`'s own
// contract, even though the grip itself may then read closer to the body than the literal target.
TEST(ArmKeyframesTest, EveryItemsPoseOnEverySuitAndCardinalAimSatisfiesEveryChainConstraint) {
    std::array<ArmItem, 5> const items = {ArmItem::k_grenade, ArmItem::k_protector_turret,
                                          ArmItem::k_weapon, ArmItem::k_grapple, ArmItem::k_flag};
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<Vec3<double>, 4> const cardinal_aims = {
        Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{-1.0, 0.0, 0.0},
        Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0},
    };
    for (ArmItem item : items) {
        for (suit::SuitType suit : suits) {
            for (Vec3<double> const& aim : cardinal_aims) {
                PlayerState state;
                state.arm.item = item;
                state.suit_type = suit;
                ArmPose const pose = armPose(state, along(state, aim), k_now);
                ArmPosture const posture{{pose.root, pose.joint_1, pose.joint_2, pose.hand}};
                EXPECT_EQ(postureViolation(utilityArmSpec(suit), posture),
                          ArmPostureViolation::k_none)
                    << "item=" << static_cast<int>(item) << " suit=" << static_cast<int>(suit)
                    << " aim=(" << aim.x << "," << aim.y << ")";
            }
        }
    }
}

// --- armWeaponBoxPose (PLAN-weapon-presentation) ---

PlayerState makeArmWeaponState(suit::SuitType suit, weapon::WeaponType arm_weapon) {
    PlayerState state;
    state.suit_type = suit;
    state.arm.item = ArmItem::k_weapon;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    return state;
}

// At full held the box is exactly the arm slot's firing-aligned pose (heldWeaponPose with the arm
// slot current): placed by the firing point, not by the hand.
TEST(ArmWeaponBoxPoseTest, AtFullHeldTheBoxIsExactlyTheHeldWeaponPose) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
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

// The idle grip inset of `box` (weapon_parts.hpp `k_arm_idle_grip_fraction`, developer
// 2026-09-28): that fraction of the box's length forward of its rear face.
Length idleGripInset(WeaponBoxPose const& box) {
    return box.half_extents.z * (2.0 * k_arm_idle_grip_fraction);
}

// While the arm slot is neither current nor the just-left previous slot: the grip equals the idle
// hand bit-exactly (an algebraic identity regardless of what armPose's hand numerically is --
// armWeaponBoxPose's own \detail; PLAN-rail-idle-and-crosshair lowered that hand, via solvePosture,
// so this no longer needs solvePosture to be skipped), and the idle orientation tilts well above
// horizontal ("out of sight in first person") -- the plan's own >= 15 degree bound, checked loosely
// since the actual idle tilt is much steeper.
TEST(ArmWeaponBoxPoseTest, WhenUnselectedGripEqualsTheIdleHandAndForwardTiltsWellAboveHorizontal) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = armWeaponBoxPose(state, along(state, aim_dir), k_now);
    Vec3<Length> const idle_hand = armPose(state, along(state, aim_dir), k_now).hand;
    Vec3<Length> const grip =
        pose.center - pose.forward * (pose.half_extents.z - idleGripInset(pose));

    EXPECT_QUANTITY_NEAR(idle_hand.x, grip.x, k_tol);
    EXPECT_QUANTITY_NEAR(idle_hand.y, grip.y, k_tol);
    EXPECT_QUANTITY_NEAR(idle_hand.z, grip.z, k_tol);

    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const above_horizontal_rad =
        std::asin(std::clamp(dot(pose.forward, world_up), -1.0, 1.0));
    EXPECT_GE(above_horizontal_rad, 15.0 * std::numbers::pi_v<double> / 180.0);

    // Centre behind the eye plane: dot(center - eye, forward_heading) < 0.
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_LT(dot(pose.center - eye, heading.horizontal), 0.0 * mm);
}

// Mid-switch: the forward direction's angle to the held orientation decreases monotonically as
// slotSwitchProgress increases from 0 to 1 -- "forward between the two (angle monotone in
// progress)".
TEST(ArmWeaponBoxPoseTest, MidSwitchForwardAngleToHeldDecreasesMonotonicallyWithProgress) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    WeaponBoxPose const held = heldWeaponPose(state, along(state, aim_dir));

    double previous_angle_to_held = -1.0;
    int const total = switchTicks(state.suit_type);
    for (int ticks : {total, total * 3 / 4, total / 2, total / 4, 0}) {
        state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, ticks);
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

// --- idleArmWeaponTopZ (PLAN-rail-idle-and-crosshair) ---

// idleArmWeaponTopZ's own \brief, spelled out independently of the function under test: the
// arm slot's firing-aligned held pose's own centre z at a LEVEL aim along the heading (the target
// k_view_aim_distance_mm ahead of the eye), plus the box's own up half extent.
TEST(IdleArmWeaponTopZTest, EqualsHeldRightShoulderPoseTopZOnLevelHeadingForEverySuit) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    for (suit::SuitType suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
        WeaponAim const level =
            weaponAim(state, eyePoint(state) + heading.horizontal * k_view_aim_distance_mm,
                      heading.horizontal);
        WeaponBoxPose const held = firingWeaponPose(state, level, InventorySlot::k_arm);
        Vec3<Length> const half_extents =
            weaponFrameVec(weaponBoxHalfExtents(weapon::WeaponType::k_railgun));
        Length const expected = held.center.z + half_extents.y;
        EXPECT_QUANTITY_NEAR(expected, idleArmWeaponTopZ(state, aim_dir), k_tol)
            << static_cast<int>(suit);
    }
}

// "Invariant under aim_dir's own pitch -- only heading matters": every pitch at the SAME yaw
// yields the identical cap.
TEST(IdleArmWeaponTopZTest, InvariantUnderAimPitchForTheSameHeading) {
    PlayerState state = makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    double const yaw_rad = 0.4;
    Length const level = idleArmWeaponTopZ(state, aimDirFromYawPitch(yaw_rad, 0.0));
    for (double pitch_deg : {-60.0, -20.0, 20.0, 60.0}) {
        double const pitch_rad = pitch_deg * std::numbers::pi_v<double> / 180.0;
        Vec3<double> const aim_dir = aimDirFromYawPitch(yaw_rad, pitch_rad);
        EXPECT_QUANTITY_NEAR(level, idleArmWeaponTopZ(state, aim_dir), k_tol) << pitch_deg;
    }
}

// --- armWeaponBoxPose idle (PLAN-rail-idle-and-crosshair) ---

// idleArmWeaponDrop's own \detail spells out the axis-aligned-box support-function identity for a
// box's own top z (the max over its eight corners) from its centre and orthonormal axes alone;
// reused here to measure armWeaponBoxPose's own idle box without re-deriving its internals.
Length maxCornerZ(WeaponBoxPose const& box) {
    return box.center.z + box.half_extents.x * std::abs(box.right.z) +
           box.half_extents.y * std::abs(box.up.z) + box.half_extents.z * std::abs(box.forward.z);
}

std::array<double, 3> const k_idle_pitch_degrees = {-60.0, 0.0, 60.0};

// Acceptance criterion: "max corner z of armWeaponBoxPose <= idleArmWeaponTopZ + 1 mm, and > the
// shoulder thruster z (the tip still shows above the shoulder)" -- armPose's own \detail names the
// root's own z offset "the thrusters' own height", so pose.root.z stands in for "the shoulder
// thruster z" here.
TEST(ArmWeaponBoxPoseTest,
     IdleMaxCornerZStaysWithinTheCapAndAboveTheShoulderAcrossSuitsAndPitches) {
    Length const one_mm = 1.0 * mm;
    for (suit::SuitType suit : k_suits) {
        for (double pitch_deg : k_idle_pitch_degrees) {
            PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
            state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
            double const pitch_rad = pitch_deg * std::numbers::pi_v<double> / 180.0;
            Vec3<double> const aim_dir = aimDirFromYawPitch(0.0, pitch_rad);

            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim_dir), k_now);
            Length const top_z = maxCornerZ(box);
            EXPECT_LE(top_z, idleArmWeaponTopZ(state, aim_dir) + one_mm)
                << static_cast<int>(suit) << " pitch=" << pitch_deg;

            Length const shoulder_z = armPose(state, along(state, aim_dir), k_now).root.z;
            EXPECT_GT(top_z, shoulder_z) << static_cast<int>(suit) << " pitch=" << pitch_deg;
        }
    }
}

// "Idle grip == armPose().hand bit-exact" -- the algebraic identity armWeaponBoxPose's own
// \detail documents, checked across every suit and the same pitch sweep as the corner-z bound
// above.
TEST(ArmWeaponBoxPoseTest, IdleGripEqualsArmPoseHandAcrossSuitsAndPitches) {
    for (suit::SuitType suit : k_suits) {
        for (double pitch_deg : k_idle_pitch_degrees) {
            PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
            state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.slots.switched_at = switchStampWithTicksLeft(state.suit_type, 0);
            double const pitch_rad = pitch_deg * std::numbers::pi_v<double> / 180.0;
            Vec3<double> const aim_dir = aimDirFromYawPitch(0.0, pitch_rad);

            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim_dir), k_now);
            Vec3<Length> const grip =
                box.center - box.forward * (box.half_extents.z - idleGripInset(box));
            Vec3<Length> const hand = armPose(state, along(state, aim_dir), k_now).hand;
            EXPECT_QUANTITY_NEAR(grip.x, hand.x, k_tol)
                << static_cast<int>(suit) << " pitch=" << pitch_deg;
            EXPECT_QUANTITY_NEAR(grip.y, hand.y, k_tol);
            EXPECT_QUANTITY_NEAR(grip.z, hand.z, k_tol);
        }
    }
}

// Blend endpoint: at slotSwitchProgress == 0 (the tick the arm slot just became current) the
// orientation matches the idle box's own (blendWeaponPose's own "`from` at t == 0" contract), and
// the grip still algebraically tracks armPose's own hand.
TEST(ArmWeaponBoxPoseTest, AtSwitchProgressZeroOrientationMatchesTheIdleBoxAndGripTracksHand) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    PlayerState becoming_current =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    becoming_current.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
    becoming_current.slots.switched_at = switchStampWithTicksLeft(
        becoming_current.suit_type, switchTicks(becoming_current.suit_type));
    ASSERT_NEAR(slotSwitchProgress(becoming_current, k_now), 0.0, 1e-9);

    PlayerState never_selected =
        makeArmWeaponState(suit::SuitType::k_medium, weapon::WeaponType::k_railgun);
    never_selected.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    never_selected.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    never_selected.slots.switched_at = switchStampWithTicksLeft(never_selected.suit_type, 0);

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

    Vec3<Length> const grip =
        at_zero.center - at_zero.forward * (at_zero.half_extents.z - idleGripInset(at_zero));
    Vec3<Length> const hand =
        armPose(becoming_current, along(becoming_current, aim_dir), k_now).hand;
    EXPECT_QUANTITY_NEAR(grip.x, hand.x, k_tol);
    EXPECT_QUANTITY_NEAR(grip.y, hand.y, k_tol);
    EXPECT_QUANTITY_NEAR(grip.z, hand.z, k_tol);
}

// --- armPose ---

Vec3<double> const k_world_up{0.0, 0.0, 1.0};

// armPose's root: `bodyPoint(state, heading, suitGeometry(suit).arm.root)` (feet at the origin
// for every default-constructed test state).
Vec3<Length> expectedRoot(suit::SuitType suit, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    return detail::bodyPoint(state, detail::headingBasis(aim_dir), suitGeometry(suit).arm.root);
}

// armPose's own release-target z-clamp (Design "The utility arm on the chain", developer's
// 2026-09-15 finding): the release target's own ceiling is raised to the target's own z when that
// exceeds the ordinary suit-height ceiling, so the hand reaches `throwOrigin` unclamped from above
// rather than stopping at the fixed ceiling. `feet.z` is 0 for every test state here
// (default-constructed PlayerState).
Length clampedZ(suit::SuitType suit, Length z) {
    Length const floor = 0.0 * mm + k_arm_pose_z_margin_mm;
    Length const ordinary_ceiling = 0.0 * mm + suit::describe(suit).height - k_arm_pose_z_margin_mm;
    Length const ceiling = std::max(ordinary_ceiling, z);
    return std::clamp(z, floor, ceiling);
}

// The root is the modelling arm root placed in the body frame, and sits behind the body (the
// ArmGeometry invariant `arm.root.forward < 0`).
TEST(ArmPoseTest, RootIsTheModellingArmRootInTheBodyFrameBehindTheBody) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now);
            Vec3<Length> const expected = expectedRoot(suit, aim);
            EXPECT_QUANTITY_NEAR(expected.x, pose.root.x, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.y, pose.root.y, k_tol) << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.z, pose.root.z, k_tol) << static_cast<int>(suit);
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            EXPECT_LT(dot(pose.root, heading.horizontal), 0.0 * mm) << static_cast<int>(suit);
        }
    }
}

// Design "The utility arm on the chain": the idle posture is the keyframe triangle
// (`armKeyframes(item).idle_offsets_mm`, scaled by `armKeyframeScale(suit)` so the picture is
// identical at every size) placed at `root` and re-scaled to exactly `utilityArmSpec`'s own
// segment length per segment (`detail::rescaleChainExact`) -- pinned within 1mm per the plan's
// own acceptance criterion.
TEST(ArmPoseTest, IdlePostureMatchesTheKeyframeTriangleWithinOneMillimeter) {
    Length const one_mm = 1.0 * mm;
    for (suit::SuitType suit : k_suits) {
        double const f = armKeyframeScale(suit);
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now);

            Vec3<Length> const root = expectedRoot(suit, aim);
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            ArmKeyframes const keyframes = armKeyframes(state.arm.item);
            std::array<Vec3<Length>, 4> const raw = {
                root, detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[0] * f),
                detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[1] * f),
                detail::armBodyPoint(root, heading, keyframes.idle_offsets_mm[2] * f)};
            ArmPosture const expected = detail::rescaleChainExact(utilityArmSpec(suit), raw);

            EXPECT_QUANTITY_NEAR(expected.joint[1].x, pose.joint_1.x, one_mm)
                << static_cast<int>(suit);
            EXPECT_QUANTITY_NEAR(expected.joint[1].y, pose.joint_1.y, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[1].z, pose.joint_1.z, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[2].x, pose.joint_2.x, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[2].y, pose.joint_2.y, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[2].z, pose.joint_2.z, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[3].x, pose.hand.x, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[3].y, pose.hand.y, one_mm);
            EXPECT_QUANTITY_NEAR(expected.joint[3].z, pose.hand.z, one_mm);
        }
    }
}

// Design "The utility arm on the chain": `postureViolation` on the idle posture reports `k_none`
// -- exact segments (`suitGeometry(suit).arm.segment_length`) and both the root cone and both turn
// angles within their limits ("turn angles ~155 deg / ~115 deg, base direction ~34 deg off straight
// down" -- angles scale-independent, so identical for every suit).
TEST(ArmPoseTest, IdlePostureSatisfiesEveryChainConstraint) {
    for (suit::SuitType suit : k_suits) {
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            ArmPose const pose = armPose(state, along(state, aim), k_now);
            ArmPosture const posture{{pose.root, pose.joint_1, pose.joint_2, pose.hand}};
            EXPECT_EQ(postureViolation(utilityArmSpec(suit), posture), ArmPostureViolation::k_none)
                << static_cast<int>(suit);
        }
    }
}

// At the throw release boundary (progress 1) the hand lands within `armPose`'s own documented
// tolerance of `throwOrigin`, for every suit and the four horizontal cardinal aims: the developer's
// 2026-09-15 decision suit-scaled the chain's own reach (3 x `arm.segment_length`)
// alongside `throwOrigin`'s own suit-scaled eye-frame offsets specifically so the hand reaches on
// every suit, closing the Medium/Heavy reach-sphere carve-out the plan's own acceptance line
// otherwise requires (`solvePosture`'s own documented contract for an unreachable target still
// applies as a fallback below, in case a future retune reopens the gap).
TEST(ArmPoseTest, HandAtTheThrowReleaseBoundaryMatchesThrowOriginOrTheDocumentedReachSphere) {
    for (suit::SuitType suit : k_suits) {
        Length const reach = 3.0 * MilliMeterF64{suitGeometry(suit).arm.segment_length};
        for (Vec3<double> const& aim : k_cardinal_aims) {
            PlayerState state;
            state.suit_type = suit;
            state.arm.cooldown_remaining = k_reload - k_arm_throw_swing_ns;
            ASSERT_EQ(armMotion(state).phase, ArmPhase::k_return);
            ASSERT_NEAR(armMotion(state).progress, 0.0, 1e-9);

            ArmPose const pose = armPose(state, along(state, aim), k_now);
            Vec3<Length> const raw_target = throwOrigin(state, aim);
            Vec3<Length> const z_clamped_target{raw_target.x, raw_target.y,
                                                clampedZ(suit, raw_target.z)};
            Length const target_distance = magnitude(z_clamped_target - pose.root);

            if (target_distance <= reach) {
                EXPECT_QUANTITY_NEAR(z_clamped_target.x, pose.hand.x,
                                     k_arm_chain_target_tolerance_mm)
                    << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << ")";
                EXPECT_QUANTITY_NEAR(z_clamped_target.y, pose.hand.y,
                                     k_arm_chain_target_tolerance_mm);
                EXPECT_QUANTITY_NEAR(z_clamped_target.z, pose.hand.z,
                                     k_arm_chain_target_tolerance_mm);
            } else {
                EXPECT_QUANTITY_NEAR(reach, magnitude(pose.hand - pose.root), 1.0 * mm)
                    << static_cast<int>(suit) << " aim=(" << aim.x << "," << aim.y << ")";
                Vec3<double> const expected_dir = normalized(z_clamped_target - pose.root);
                Vec3<double> const actual_dir = normalized(pose.hand - pose.root);
                EXPECT_NEAR(expected_dir.x, actual_dir.x, 1e-3) << static_cast<int>(suit);
                EXPECT_NEAR(expected_dir.y, actual_dir.y, 1e-3) << static_cast<int>(suit);
                EXPECT_NEAR(expected_dir.z, actual_dir.z, 1e-3) << static_cast<int>(suit);
            }
        }
    }
}

// Every segment keeps its own exact length (Design "The utility arm on the chain":
// `postureViolation == k_none` throughout, since every posture `armPose` returns has gone through
// `posturePath`'s own constraint projection or is the exactly re-scaled idle triangle), for every
// suit, phase and progress.
TEST(ArmPoseTest, EverySegmentHoldsItsExactLengthInEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    Length const length_tol = 1e-2 * mm;
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        Length const l = MilliMeterF64{suitGeometry(suit).arm.segment_length};
        std::vector<PlayerState> states;
        for (double frac : fractions) {
            PlayerState idle;
            idle.suit_type = suit;
            states.push_back(idle);

            PlayerState windup;
            windup.suit_type = suit;
            windup.arm.charge_ns =
                std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
            states.push_back(windup);

            PlayerState throw_state;
            throw_state.suit_type = suit;
            throw_state.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
            states.push_back(throw_state);

            PlayerState return_state;
            return_state.suit_type = suit;
            return_state.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
            states.push_back(return_state);
        }

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, along(state, aim), k_now);
            EXPECT_QUANTITY_NEAR(l, magnitude(pose.joint_1 - pose.root), length_tol)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(armMotion(state).phase);
            EXPECT_QUANTITY_NEAR(l, magnitude(pose.joint_2 - pose.joint_1), length_tol)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(armMotion(state).phase);
            EXPECT_QUANTITY_NEAR(l, magnitude(pose.hand - pose.joint_2), length_tol)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(armMotion(state).phase);
        }
    }
}

TEST(ArmPoseTest, PoseIsFiniteForAVerticalAim) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_medium;
    Vec3<double> const aim{0.0, 0.0, 1.0};
    ArmPose const pose = armPose(state, along(state, aim), k_now);
    EXPECT_TRUE(std::isfinite(pose.root.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.root.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.root.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_1.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_1.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_1.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_2.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_2.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.joint_2.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.hand.z.numerical_value_in(mm)));
}

TEST(ArmPoseTest, SegmentRadiusIsTheModellingArmSegmentRadius) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        ArmPose const pose = armPose(state, along(state, aim), k_now);
        EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                             pose.segment_radius, k_tol);
    }
}

// Design "The utility arm on the chain": `hand`, `joint_1` and `joint_2` all stay inside
// `[feet.z + k_arm_pose_z_margin_mm, feet.z + suit::describe(suit).height -
// k_arm_pose_z_margin_mm]`, and while `k_idle` every joint stays within
// `suit::describe(suit).radius + 50mm` of `root` along the heading's own `right` axis (the tight
// fold, "never broadening the silhouette laterally") -- for every suit, a spread of progress values
// in every phase.
TEST(ArmPoseTest, JointsStayInsideTheZBandAndTheIdleFoldStaysTight) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    Length const k_lateral_margin = 50.0 * mm;
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        Length const feet_z = 0.0 * mm;
        // The band bound itself is a target `armPose` z-clamps its effector target to before
        // solving; `posturePath`'s own convergence tolerance (`k_arm_chain_target_tolerance_mm`)
        // means the solved joint can land just outside it by up to that much.
        Length const band_tol = k_arm_chain_target_tolerance_mm;
        Length const z_floor = feet_z + k_arm_pose_z_margin_mm - band_tol;
        Length const ordinary_z_ceiling =
            feet_z + suit::describe(suit).height - k_arm_pose_z_margin_mm + band_tol;
        // k_throw/k_return alone chase throwOrigin's own (possibly higher) z -- armPose's own
        // \detail on the release target's raised ceiling.
        PlayerState reference;
        reference.suit_type = suit;
        Length const release_z_ceiling =
            std::max(ordinary_z_ceiling, throwOrigin(reference, aim).z + band_tol);
        Length const idle_lateral_bound = suit::describe(suit).radius + k_lateral_margin;
        detail::HeadingBasis const heading = detail::headingBasis(aim);

        std::vector<PlayerState> states;
        for (double frac : fractions) {
            PlayerState idle;
            idle.suit_type = suit;
            states.push_back(idle);

            PlayerState windup;
            windup.suit_type = suit;
            windup.arm.charge_ns =
                std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
            states.push_back(windup);

            PlayerState throw_state;
            throw_state.suit_type = suit;
            throw_state.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
            states.push_back(throw_state);

            PlayerState return_state;
            return_state.suit_type = suit;
            return_state.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
            states.push_back(return_state);
        }

        for (PlayerState const& state : states) {
            ArmPose const pose = armPose(state, along(state, aim), k_now);
            ArmMotion const motion = armMotion(state);
            Length const z_ceiling =
                (motion.phase == ArmPhase::k_throw || motion.phase == ArmPhase::k_return)
                    ? release_z_ceiling
                    : ordinary_z_ceiling;
            EXPECT_GE(pose.hand.z, z_floor)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(pose.hand.z, z_ceiling)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_GE(pose.joint_1.z, z_floor)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(pose.joint_1.z, z_ceiling)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_GE(pose.joint_2.z, z_floor)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);
            EXPECT_LE(pose.joint_2.z, z_ceiling)
                << static_cast<int>(suit) << " phase=" << static_cast<int>(motion.phase);

            if (motion.phase == ArmPhase::k_idle) {
                auto const lateral = [&](Vec3<Length> const& p) {
                    return dot(p - pose.root, heading.right);
                };
                EXPECT_LE(mp_units::abs(lateral(pose.hand)), idle_lateral_bound)
                    << static_cast<int>(suit);
                EXPECT_LE(mp_units::abs(lateral(pose.joint_1)), idle_lateral_bound)
                    << static_cast<int>(suit);
                EXPECT_LE(mp_units::abs(lateral(pose.joint_2)), idle_lateral_bound)
                    << static_cast<int>(suit);
            }
        }
    }
}

// No pop: the hand never moves farther in one `k_arm_chain_step_s` tick than that phase's own
// `armPhaseSpec(phase, suit).max_rate_rad_s` lets a 3 x `arm.segment_length` chain sweep in that
// time (a bound derived from the spec itself, `2 * 3 * arm.segment_length * sin(max_rate_rad_s *
// step_s / 2)`, so it holds regardless of how those constants are retuned) -- catching a
// discontinuous jump (e.g. a bend-plane side flip) rather than pinning a specific
// millisecond-scale animation curve. PLAN-arm-kinematics fix round 1: each phase now paces its
// own reorientation across its own full duration (`armPhaseSpec`'s own doc) instead of sharing
// the throw swing's 40 rad/s uniformly, so the bound is per-phase too (windup ~3.84 rad/s after
// fix round 3's own extra pacing margin, throw 40 rad/s, return ~12 rad/s).
TEST(ArmPoseTest, HandMotionIsContinuousWithinEveryPhase) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;
    auto const tick_ns = static_cast<std::int64_t>(k_arm_chain_step_s * 1e9);

    for (suit::SuitType suit : k_suits) {
        auto const max_step_for = [suit](ArmPhase phase) {
            return 2.0 * 3.0 * MilliMeterF64{suitGeometry(suit).arm.segment_length} *
                   std::sin(armPhaseSpec(phase, suit).max_rate_rad_s * k_arm_chain_step_s / 2.0);
        };
        Length const windup_max_step = max_step_for(ArmPhase::k_windup);
        Length const throw_max_step = max_step_for(ArmPhase::k_throw);
        Length const return_max_step = max_step_for(ArmPhase::k_return);

        std::vector<Vec3<Length>> windup_hands;
        for (std::int64_t t = 0; t <= toNanos(k_arm_spinup_ns); t += tick_ns) {
            PlayerState state;
            state.suit_type = suit;
            state.arm.charge_ns = std::max<std::int64_t>(t, 1) * ns;
            windup_hands.push_back(armPose(state, along(state, aim), k_now).hand);
        }

        std::vector<Vec3<Length>> throw_hands;
        for (std::int64_t t = 0; t < toNanos(swing); t += tick_ns) {
            PlayerState state;
            state.suit_type = suit;
            state.arm.cooldown_remaining = k_reload - t * ns;
            throw_hands.push_back(armPose(state, along(state, aim), k_now).hand);
        }

        std::vector<Vec3<Length>> return_hands;
        for (std::int64_t t = 0; t < toNanos(ret); t += tick_ns) {
            PlayerState state;
            state.suit_type = suit;
            state.arm.cooldown_remaining = k_reload - swing - t * ns;
            return_hands.push_back(armPose(state, along(state, aim), k_now).hand);
        }

        for (auto const& [hands, max_step] :
             {std::pair{&windup_hands, windup_max_step}, std::pair{&throw_hands, throw_max_step},
              std::pair{&return_hands, return_max_step}}) {
            for (std::size_t i = 1; i < hands->size(); ++i) {
                EXPECT_LE(magnitude((*hands)[i] - (*hands)[i - 1]), max_step)
                    << static_cast<int>(suit) << " i=" << i;
            }
        }
    }
}

// 2026-09-07 developer finding ("the arm should not clip the player"), relaxed by the developer's
// 2026-09-15 decision (slight clipping accepted) and retargeted by PLAN-suit-body-model: the arm's
// root now sits on the backpack top, inside the collision capsule, so the clearance is measured
// against the drawn body instead. For every suit and every aim direction with a well-defined
// horizontal component, every point along all three segments stays outside every body part
// (spheres, capsules, cylinders taken as capsules, and boxes), each grown by `segment_radius -
// k_arm_body_clip_tolerance_mm`, for every phase and progress. The backpack, the arm's own
// mount, is exempt, as arm_pose.hpp documents (every suitBody part except the backpack). A
// relation off the suit's own body data, never a pinned distance.
TEST(ArmPoseTest, EverySegmentPointStaysOutsideTheBodyForEveryThrowItemPhaseAndCardinalAim) {
    std::array<double, 5> const fractions = {0.0, 0.25, 0.5, 0.75, 1.0};
    NanosecondI64 const swing = k_arm_throw_swing_ns;
    NanosecondI64 const ret = k_arm_throw_return_ns;

    auto const scaled_nanos = [](NanosecondI64 total, double fraction) {
        return static_cast<std::int64_t>(std::llround(toNanos(total) * fraction)) * ns;
    };

    for (suit::SuitType suit : k_suits) {
        double const grow_mm =
            static_cast<double>(suitGeometry(suit).arm.segment_radius.numerical_value_in(mm)) -
            k_arm_body_clip_tolerance_mm.numerical_value_in(mm);
        std::span<BodyPart const> const body = suitBody(suit);
        auto const as_mm = [](FrameOffsetMm o) {
            return Vec3<double>{static_cast<double>(o.right.numerical_value_in(mm)),
                                static_cast<double>(o.forward.numerical_value_in(mm)),
                                static_cast<double>(o.up.numerical_value_in(mm))};
        };
        auto const clipped_part = [&](Vec3<double> const& q) -> std::optional<BodyPartKind> {
            for (BodyPart const& part : body) {
                if (part.kind == BodyPartKind::k_backpack) continue;
                Vec3<double> const a = as_mm(part.a);
                double const reach =
                    static_cast<double>(part.radius.numerical_value_in(mm)) + grow_mm;
                switch (part.shape) {
                    case BodyPartShape::k_sphere:
                        if (magnitude(q - a) < reach) return part.kind;
                        break;
                    case BodyPartShape::k_capsule:
                    case BodyPartShape::k_cylinder: {
                        Vec3<double> const ab = as_mm(part.b) - a;
                        double const s = std::clamp(dot(q - a, ab) / dot(ab, ab), 0.0, 1.0);
                        if (magnitude(q - (a + ab * s)) < reach) return part.kind;
                        break;
                    }
                    case BodyPartShape::k_box: {
                        Vec3<double> const h = as_mm(part.half_extents);
                        if (std::abs(q.x - a.x) < h.x + grow_mm &&
                            std::abs(q.y - a.y) < h.y + grow_mm &&
                            std::abs(q.z - a.z) < h.z + grow_mm) {
                            return part.kind;
                        }
                        break;
                    }
                }
            }
            return std::nullopt;
        };
        for (Vec3<double> const& aim : k_cardinal_aims) {
            detail::HeadingBasis const heading = detail::headingBasis(aim);
            std::vector<PlayerState> states;
            for (double frac : fractions) {
                PlayerState idle;
                idle.suit_type = suit;
                states.push_back(idle);

                PlayerState windup;
                windup.suit_type = suit;
                windup.arm.charge_ns =
                    std::max<NanosecondI64>(scaled_nanos(k_arm_spinup_ns, frac), 1 * ns);
                states.push_back(windup);

                PlayerState throw_state;
                throw_state.suit_type = suit;
                throw_state.arm.cooldown_remaining = k_reload - scaled_nanos(swing, frac);
                states.push_back(throw_state);

                PlayerState return_state;
                return_state.suit_type = suit;
                return_state.arm.cooldown_remaining = k_reload - swing - scaled_nanos(ret, frac);
                states.push_back(return_state);
            }

            for (ArmItem const item :
                 {ArmItem::k_grenade, ArmItem::k_protector_turret, ArmItem::k_flag}) {
                for (PlayerState state : states) {
                    state.arm.item = item;
                    ArmPose const pose = armPose(state, along(state, aim), k_now);
                    ArmMotion const motion = armMotion(state);
                    std::array<std::pair<Vec3<Length>, Vec3<Length>>, 3> const segments = {
                        {{pose.root, pose.joint_1},
                         {pose.joint_1, pose.joint_2},
                         {pose.joint_2, pose.hand}}};
                    for (auto const& [start, end] : segments) {
                        for (int i = 0; i <= 10; ++i) {
                            double const t = static_cast<double>(i) / 10.0;
                            Vec3<Length> const on_segment = start + (end - start) * t;
                            Vec3<double> const p{on_segment.x.numerical_value_in(mm),
                                                 on_segment.y.numerical_value_in(mm),
                                                 on_segment.z.numerical_value_in(mm)};
                            std::optional<BodyPartKind> const clipped = clipped_part(Vec3<double>{
                                dot(p, heading.right), dot(p, heading.horizontal), p.z});
                            EXPECT_FALSE(clipped.has_value())
                                << "part=" << (clipped ? static_cast<int>(*clipped) : -1)
                                << " suit=" << static_cast<int>(suit) << " aim=(" << aim.x << ","
                                << aim.y << ") phase=" << static_cast<int>(motion.phase)
                                << " t=" << t << " item=" << static_cast<int>(item);
                        }
                    }
                }
            }
        }
    }
}

// Smoke (Design "Timeline"): the throw as a whole story, through the same phase transitions the
// sim drives armMotion with -- a full windup lifts the hand out of the idle fold, the throw swing
// carries it above the root's own height at some point along the way (the arm swings over the
// shoulder, not underneath it), and the swing ends with the hand at throwOrigin (or, if that
// suit's own throwOrigin sits past the chain's fixed reach, on the reach sphere toward it -- the
// same documented carve-out as HandAtTheThrowReleaseBoundaryMatchesThrowOriginOrTheDocumentedReach
// Sphere above).
TEST(ArmPoseTest, FullWindupThenThrowLeavesTheIdleFoldRisesAboveRootAndEndsAtThrowOrigin) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    suit::SuitType const suit = suit::SuitType::k_light;

    PlayerState idle_state;
    idle_state.suit_type = suit;
    ArmPose const idle_pose = armPose(idle_state, along(idle_state, aim), k_now);

    PlayerState full_windup;
    full_windup.suit_type = suit;
    full_windup.arm.charge_ns = k_arm_spinup_ns;
    ASSERT_EQ(armMotion(full_windup).phase, ArmPhase::k_windup);
    ASSERT_NEAR(armMotion(full_windup).progress, 1.0, 1e-9);
    ArmPose const windup_pose = armPose(full_windup, along(full_windup, aim), k_now);
    EXPECT_GT(magnitude(windup_pose.hand - idle_pose.hand), 50.0 * mm)
        << "the hand must have left the idle fold by the top of the windup";

    NanosecondI64 const swing = k_arm_throw_swing_ns;
    auto const tick_ns = static_cast<std::int64_t>(k_arm_chain_step_s * 1e9);
    bool saw_hand_above_root = false;
    for (std::int64_t t = 0; t < toNanos(swing); t += tick_ns) {
        PlayerState throw_state;
        throw_state.suit_type = suit;
        throw_state.arm.cooldown_remaining = k_reload - t * ns;
        ASSERT_EQ(armMotion(throw_state).phase, ArmPhase::k_throw) << "t=" << t;
        ArmPose const pose = armPose(throw_state, along(throw_state, aim), k_now);
        if (pose.hand.z > pose.root.z) saw_hand_above_root = true;
    }
    EXPECT_TRUE(saw_hand_above_root)
        << "the swing must carry the hand above the root's own height at some point";

    PlayerState end_of_swing;
    end_of_swing.suit_type = suit;
    end_of_swing.arm.cooldown_remaining = k_reload - swing;
    ASSERT_EQ(armMotion(end_of_swing).phase, ArmPhase::k_return);
    ASSERT_NEAR(armMotion(end_of_swing).progress, 0.0, 1e-9);
    ArmPose const release_pose = armPose(end_of_swing, along(end_of_swing, aim), k_now);
    Vec3<Length> const raw_target = throwOrigin(end_of_swing, aim);
    Vec3<Length> const z_clamped_target{raw_target.x, raw_target.y, clampedZ(suit, raw_target.z)};
    Length const reach = 3.0 * MilliMeterF64{suitGeometry(suit).arm.segment_length};
    Length const target_distance = magnitude(z_clamped_target - release_pose.root);
    if (target_distance <= reach) {
        EXPECT_QUANTITY_NEAR(z_clamped_target.x, release_pose.hand.x,
                             k_arm_chain_target_tolerance_mm);
        EXPECT_QUANTITY_NEAR(z_clamped_target.y, release_pose.hand.y,
                             k_arm_chain_target_tolerance_mm);
        EXPECT_QUANTITY_NEAR(z_clamped_target.z, release_pose.hand.z,
                             k_arm_chain_target_tolerance_mm);
    } else {
        EXPECT_QUANTITY_NEAR(reach, magnitude(release_pose.hand - release_pose.root), 1.0 * mm);
    }
}

// --- PLAN-modelling-firing-positions: the arm reaches launchers placed by the firing point ---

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

// A held arm-slot weapon: its muzzle end plus the rotated muzzle anchor is the right-shoulder
// firing point, for every suit.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponsMuzzleIsTheRightShoulderFiringPointForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        FrameOffsetMm const m = weaponMuzzleAnchor(weapon::WeaponType::k_railgun);
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponBoxPose const box = armWeaponBoxPose(state, along(state, aim), k_now);
            Vec3<Length> const muzzle =
                box.center + box.forward * box.half_extents.z + box.right * MilliMeterF64{m.right} +
                box.up * MilliMeterF64{m.up} + box.forward * MilliMeterF64{m.forward};
            expectNearPoint(firingPoint(state, aim, FiringMount::k_right_shoulder), muzzle);
        }
    }
}

// Held and settled, the arm weapon's box is exactly firingWeaponPose(k_arm) for the caller's aim,
// an aim point off the view ray included.
TEST(ArmWeaponBoxPoseTest, HeldArmWeaponIsTheArmFiringPoseForAnOffRayAimPoint) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.slots.switched_at = switchStampWithTicksLeft(suit, 0);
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

// The grapple launcher points from its muzzle at an off-ray aim point (roundDirection), its
// muzzle end still on grappleMuzzlePoint at the aim frame.
TEST(ArmWeaponBoxPoseTest, GrappleLauncherPointsAtAnOffRayAimPointFromItsMuzzle) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        state.arm.item = ArmItem::k_grapple;
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{4000.0 * mm, 2000.0 * mm, 1000.0 * mm}, view);
        WeaponBoxPose const box = armWeaponBoxPose(state, aim, k_now);
        Vec3<Length> const muzzle = grappleMuzzlePoint(state, aim.frame);
        expectNearPoint(muzzle, box.center + box.forward * box.half_extents.z);
        EXPECT_NEAR(dot(box.forward, roundDirection(muzzle, aim)), 1.0, 1e-12);
        EXPECT_NEAR(dot(box.forward, normalized(aim.target - muzzle)), 1.0, 1e-12);
    }
}

TEST(ArmWeaponBoxPoseTest, GrappleLaunchersMuzzleEndIsTheRightShoulderFiringPointForEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state;
        state.suit_type = suit;
        state.arm.item = ArmItem::k_grapple;
        for (Vec3<double> const& aim : k_launcher_aims) {
            WeaponAim const launcher_aim = along(state, aim);
            WeaponBoxPose const box = armWeaponBoxPose(state, launcher_aim, k_now);
            Vec3<double> const forward = roundDirection(
                firingPoint(state, aim, FiringMount::k_right_shoulder), launcher_aim);
            EXPECT_NEAR(dot(box.forward, forward), 1.0, 1e-12);
            expectNearPoint(firingPoint(state, aim, FiringMount::k_right_shoulder),
                            box.center + box.forward * box.half_extents.z);
        }
    }
}

// The segment lengths and radius come from the suit's arm geometry for the launcher-holding
// items too, whose hand targets sit at the firing position.
TEST(ArmPoseTest, LauncherHoldingArmKeepsTheModellingSegmentLengthAndRadius) {
    for (suit::SuitType const suit : k_suits) {
        Length const l = MilliMeterF64{suitGeometry(suit).arm.segment_length};
        PlayerState held = makeArmWeaponState(suit, weapon::WeaponType::k_railgun);
        held.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        held.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        PlayerState grapple;
        grapple.suit_type = suit;
        grapple.arm.item = ArmItem::k_grapple;
        for (PlayerState const& state : {held, grapple}) {
            for (Vec3<double> const& aim : k_launcher_aims) {
                ArmPose const pose = armPose(state, along(state, aim), k_now);
                Length const tol = 0.01 * mm;
                EXPECT_QUANTITY_NEAR(l, magnitude(pose.joint_1 - pose.root), tol);
                EXPECT_QUANTITY_NEAR(l, magnitude(pose.joint_2 - pose.joint_1), tol);
                EXPECT_QUANTITY_NEAR(l, magnitude(pose.hand - pose.joint_2), tol);
                EXPECT_QUANTITY_NEAR(MilliMeterF64{suitGeometry(suit).arm.segment_radius},
                                     pose.segment_radius, k_tol);
            }
        }
    }
}

// weapon_parts.hpp `k_arm_idle_grip_fraction`: the idle grip lies that fraction of the box's
// length forward of its rear face, inside the box, for every arm-slot box size.
TEST(ArmIdleGripTest, IdleInsetIsTheDocumentedFractionOfTheBoxLengthAndLiesInsideTheBox) {
    EXPECT_GT(k_arm_idle_grip_fraction, 0.0);
    EXPECT_LT(k_arm_idle_grip_fraction, 1.0);
    for (double const half_z : {50.0, 400.0, 900.0}) {
        Vec3<Length> const half{30.0 * mm, 40.0 * mm, half_z * mm};
        Length const inset = detail::idleArmGripInset(half);
        EXPECT_QUANTITY_NEAR(inset, half.z * (2.0 * k_arm_idle_grip_fraction), 1e-9 * mm);
        EXPECT_GT(inset, 0.0 * mm);
        EXPECT_LT(inset, half.z * 2.0);
    }
    // Proportional: doubling the box doubles the inset.
    Vec3<Length> const a{30.0 * mm, 40.0 * mm, 300.0 * mm};
    Vec3<Length> const b{30.0 * mm, 40.0 * mm, 600.0 * mm};
    EXPECT_QUANTITY_NEAR(detail::idleArmGripInset(b), detail::idleArmGripInset(a) * 2.0, 1e-9 * mm);
}

}  // namespace
}  // namespace unbound
