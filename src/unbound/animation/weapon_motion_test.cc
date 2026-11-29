#include "src/unbound/animation/weapon_motion.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/baton_parts.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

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

// A tolerance for comparisons that should be exact modulo double rounding
// across a unit conversion (mm literal vs. Length's own metre representation).
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

PlayerState makeState(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Loadout const loadout = defaultLoadout(suit);
    state.spawn.loadout.weapons = loadout.weapons;
    return state;
}

// --- blendWeaponPose ---

WeaponBoxPose makeAxisAlignedPose(Vec3<Length> center, Vec3<double> forward, Vec3<double> right,
                                  Vec3<Length> half_extents) {
    return WeaponBoxPose{center, forward, right, cross(right, forward), half_extents};
}

// ISSUE 26-09-03-21 Weapon geometry, pose and sidearm test/doc nits
TEST(BlendWeaponPoseTest, TAtOrBelowZeroReturnsFromsCenterAndAboveOneReturnsTos) {
    WeaponBoxPose const from = makeAxisAlignedPose(
        Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<Length>{10.0 * mm, 10.0 * mm, 10.0 * mm});
    WeaponBoxPose const to = makeAxisAlignedPose(
        Vec3<Length>{100.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{1.0, 0.0, 0.0}, Vec3<Length>{20.0 * mm, 20.0 * mm, 20.0 * mm});

    WeaponBoxPose const at_zero = blendWeaponPose(from, to, -0.5);
    EXPECT_QUANTITY_NEAR(from.center.x, at_zero.center.x, k_tol);

    WeaponBoxPose const at_one = blendWeaponPose(from, to, 1.5);
    EXPECT_QUANTITY_NEAR(to.center.x, at_one.center.x, k_tol);
    EXPECT_QUANTITY_EQ(to.half_extents.x, at_one.half_extents.x);

    WeaponBoxPose const at_half = blendWeaponPose(from, to, 0.5);
    EXPECT_QUANTITY_NEAR(50.0 * mm, at_half.center.x, k_tol);
    EXPECT_NEAR(magnitude(at_half.forward), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(at_half.right), 1.0, 1e-9);
    EXPECT_NEAR(dot(at_half.forward, at_half.right), 0.0, 1e-9);
}

TEST(BlendWeaponPoseTest, AntiParallelForwardFallsBackToTosBasis) {
    WeaponBoxPose const from = makeAxisAlignedPose(
        Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{1.0, 0.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<Length>{10.0 * mm, 10.0 * mm, 10.0 * mm});
    WeaponBoxPose const to = makeAxisAlignedPose(
        Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{-1.0, 0.0, 0.0},
        Vec3<double>{0.0, 1.0, 0.0}, Vec3<Length>{10.0 * mm, 10.0 * mm, 10.0 * mm});

    WeaponBoxPose const blended = blendWeaponPose(from, to, 0.5);
    EXPECT_DOUBLE_EQ(blended.forward.x, to.forward.x);
    EXPECT_DOUBLE_EQ(blended.forward.y, to.forward.y);
    EXPECT_DOUBLE_EQ(blended.right.x, to.right.x);
    EXPECT_DOUBLE_EQ(blended.right.y, to.right.y);
}

// --- meleeSwingProgress / meleeBladePose ---

TEST(MeleeSwingProgressTest, RestIsNulloptCommitIsZeroAndItStaysAValueThroughTheFade) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);

    PlayerState state;
    state.live.melee.cooldown_remaining = 0 * ns;
    EXPECT_FALSE(meleeSwingProgress(state).has_value());

    state.live.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_sword);
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 0.0, 1e-9);

    state.live.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_sword) - spec.swing;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);

    state.live.melee.cooldown_remaining = 1 * ns;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);
}

TEST(MeleeBladePoseTest, SweepsFromTheLeftEndToTheRightEndAndSpansTheLeftHandToTheReachTip) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));

    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.melee.swing_yaw = 0;

    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    EXPECT_QUANTITY_NEAR(eyeHeightMm(suit::SuitType::k_light) - k_melee_pivot_below_eye_mm, pivot.z,
                         k_tol);
    for (double const progress : {0.0, 0.5, 1.0}) {
        WeaponBoxPose const blade = meleeBladeReachPose(state, progress);
        Vec3<Length> const tip = blade.center + blade.forward * blade.half_extents.z;
        Vec3<Length> const rear = blade.center - blade.forward * blade.half_extents.z;
        Vec3<Length> const expected_tip =
            pivot +
            meleeSwingDirection(0.0, 0.0, half_angle - 2.0 * half_angle * progress) * spec.range;
        Vec3<Length> const hand = meleeHandPoint(state, progress);
        EXPECT_QUANTITY_NEAR(expected_tip.x, tip.x, k_tol) << progress;
        EXPECT_QUANTITY_NEAR(expected_tip.y, tip.y, k_tol) << progress;
        EXPECT_QUANTITY_NEAR(expected_tip.z, tip.z, k_tol) << progress;
        EXPECT_QUANTITY_NEAR(hand.x, rear.x, k_tol) << progress;
        EXPECT_QUANTITY_NEAR(hand.y, rear.y, k_tol) << progress;
        EXPECT_QUANTITY_NEAR(hand.z, rear.z, k_tol) << progress;
        Vec3<double> const expected_forward = normalized(expected_tip - hand);
        EXPECT_NEAR(blade.forward.x, expected_forward.x, 1e-9) << progress;
        EXPECT_NEAR(blade.forward.y, expected_forward.y, 1e-9) << progress;
        EXPECT_NEAR(blade.forward.z, expected_forward.z, 1e-9) << progress;
    }
    // Left end at progress 0, right end at 1: the tip's direction from the pivot sweeps from +h
    // to -h about the latched yaw (0 here).
    Vec3<double> const start_dir = normalized(meleeBladeReachPose(state, 0.0).center +
                                              meleeBladeReachPose(state, 0.0).forward *
                                                  meleeBladeReachPose(state, 0.0).half_extents.z -
                                              pivot);
    Vec3<double> const end_dir = normalized(meleeBladeReachPose(state, 1.0).center +
                                            meleeBladeReachPose(state, 1.0).forward *
                                                meleeBladeReachPose(state, 1.0).half_extents.z -
                                            pivot);
    EXPECT_NEAR(start_dir.y, std::sin(half_angle), 1e-9);
    EXPECT_NEAR(end_dir.y, std::sin(-half_angle), 1e-9);
}

// meleeBladePose's \detail basis rule: `forward = unit(tip - meleeHandPoint)`, `up` =
// `meleeSwingNormal(swing_yaw, swing_pitch)` minus its `forward` component, normalised, `right =
// cross(forward, up)`, where `tip = pivot + meleeSwingDirection(...) * range`.
void expectDocumentedBladeBasis(PlayerState const& state, double progress) {
    weapon::WeaponType const w =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(w);
    double const swing_yaw = yawFromQuantum(state.live.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.live.melee.swing_pitch);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const tip = pivot + meleeSwingDirection(swing_yaw, swing_pitch,
                                                         half_angle - 2.0 * half_angle * progress) *
                                         spec.range;
    Vec3<double> const forward = normalized(tip - meleeHandPoint(state, progress));
    Vec3<double> const normal = meleeSwingNormal(swing_yaw, swing_pitch);
    Vec3<double> const up = normalized(normal - forward * dot(normal, forward));
    Vec3<double> const right = cross(forward, up);

    WeaponBoxPose const pose = meleeBladePose(state, progress);
    EXPECT_NEAR(pose.forward.x, forward.x, 1e-9);
    EXPECT_NEAR(pose.forward.y, forward.y, 1e-9);
    EXPECT_NEAR(pose.forward.z, forward.z, 1e-9);
    EXPECT_NEAR(pose.up.x, up.x, 1e-9);
    EXPECT_NEAR(pose.up.y, up.y, 1e-9);
    EXPECT_NEAR(pose.up.z, up.z, 1e-9);
    EXPECT_NEAR(pose.right.x, right.x, 1e-9);
    EXPECT_NEAR(pose.right.y, right.y, 1e-9);
    EXPECT_NEAR(pose.right.z, right.z, 1e-9);
}

// meleeBladePose's own \detail: "blade half width/height from
// weaponBoxHalfExtents of the melee slot's own occupant" -- reads
// state.spawn.loadout.weapons[k_melee], not a hardcoded k_sword.
// weaponBoxHalfExtents(k_shock_baton)/meleeOf(k_shock_baton) happen to share the blade's own
// numbers today (weapon_geometry_test.cc/melee_table_test.cc pin that relation directly), so this
// test names the equipped weapon explicitly rather than a literal, to stay a real regression pin
// regardless.
TEST(MeleeBladePoseTest, UsesTheEquippedMeleeWeaponsOwnSpecAndBox) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_baton;
    state.live.melee.swing_yaw = 0;

    weapon::WeaponType const equipped =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(equipped);
    Vec3<Length> const silhouette = weaponFrameVec(weaponBoxHalfExtents(equipped));

    WeaponBoxPose const pose = meleeBladePose(state, 0.5);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    EXPECT_QUANTITY_NEAR(
        spec.range, magnitude(pose.center + pose.forward * pose.half_extents.z - pivot), k_tol);
    EXPECT_QUANTITY_EQ(silhouette.x, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(silhouette.y, pose.half_extents.y);
}

// meleeBladePose's basis rule at a level latched swing (swing_pitch 0) and a yawed heading.
TEST(MeleeBladePoseTest, AtPitchZeroTheBasisFollowsTheDocumentedRule) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.melee.swing_yaw = yawToQuantum(0.6);
    for (double const progress : {0.0, 0.5, 1.0}) {
        SCOPED_TRACE(progress);
        expectDocumentedBladeBasis(state, progress);
    }
}

// meleeBladePose's basis rule for a genuinely tilted (nonzero-pitch) latched swing; not vacuous:
// the tilt moves `up` off world up.
TEST(MeleeBladePoseTest, TiltsWithTheLatchedPitchPerTheDocumentedBasisRule) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    state.live.melee.swing_yaw = yawToQuantum(0.2);
    state.live.melee.swing_pitch = pitchToQuantum(1.0);
    for (double const progress : {0.0, 0.5, 1.0}) {
        SCOPED_TRACE(progress);
        expectDocumentedBladeBasis(state, progress);
    }
    EXPECT_GT(std::abs(meleeBladePose(state, 0.5).up.z - 1.0), 1e-3);
}

// meleeBladePose's \detail for every suit and a pitched, yawed swing: the tip is `pivot +
// meleeSwingDirection(...) * range`, the rear the left hand of meleeHandPoint, the basis
// orthonormal.
TEST(MeleeBladePoseTest, RunsFromTheLeftHandToTheReachTipWithAnOrthonormalBasisAtEveryPitch) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (double const pitch_deg : {-45.0, 0.0, 45.0}) {
            PlayerState state = makeState(suit);
            state.live.body.position = Vec3Point<ExactLength>{-800 * mm, 2500 * mm, 120 * mm};
            state.live.melee.swing_yaw = yawToQuantum(2.3);
            state.live.melee.swing_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
            double const yaw = yawFromQuantum(state.live.melee.swing_yaw);
            double const pitch = pitchFromQuantum(state.live.melee.swing_pitch);
            weapon::Melee const& spec = meleeOf(
                state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)]);
            double const h = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
            Vec3<Length> const pivot =
                eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
            for (double const progress : {0.0, 0.5, 1.0}) {
                WeaponBoxPose const blade = meleeBladeReachPose(state, progress);
                Vec3<Length> const tip = blade.center + blade.forward * blade.half_extents.z;
                Vec3<Length> const rear = blade.center - blade.forward * blade.half_extents.z;
                Vec3<Length> const expected_tip =
                    pivot + meleeSwingDirection(yaw, pitch, h - (2.0 * h * progress)) * spec.range;
                Vec3<Length> const hand = meleeHandPoint(state, progress);
                EXPECT_QUANTITY_NEAR(expected_tip.x, tip.x, k_tol);
                EXPECT_QUANTITY_NEAR(expected_tip.y, tip.y, k_tol);
                EXPECT_QUANTITY_NEAR(expected_tip.z, tip.z, k_tol);
                EXPECT_QUANTITY_NEAR(hand.x, rear.x, k_tol);
                EXPECT_QUANTITY_NEAR(hand.y, rear.y, k_tol);
                EXPECT_QUANTITY_NEAR(hand.z, rear.z, k_tol);
                EXPECT_NEAR(dot(blade.forward, blade.forward), 1.0, 1e-9);
                EXPECT_NEAR(dot(blade.right, blade.right), 1.0, 1e-9);
                EXPECT_NEAR(dot(blade.up, blade.up), 1.0, 1e-9);
                EXPECT_NEAR(dot(blade.forward, blade.right), 0.0, 1e-9);
                EXPECT_NEAR(dot(blade.forward, blade.up), 0.0, 1e-9);
                EXPECT_NEAR(dot(blade.right, blade.up), 0.0, 1e-9);
            }
        }
    }
}

// --- weaponBoxPoses ---

TEST(WeaponBoxPosesTest, EmptySlotsAreNulloptAndSwapInProgressShowsBothEnds) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    ASSERT_EQ(state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);

    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.live.slots.switched_at =
        switchStampWithTicksLeft(state.spawn.suit_type, switchTicks(state.spawn.suit_type));
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, along(state, aim_dir), k_now, {}, presentation);
    EXPECT_FALSE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_4)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_2)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_1)].has_value());

    // On the switch tick, the new slot (small) is at its idle pose and the old one (sidearm) is
    // at its held pose.
    WeaponBoxPose const expected_small_idle = idleWeaponPose(
        state, along(state, aim_dir), k_now, InventorySlot::k_weapon_2, {}, presentation);
    WeaponBoxPose const expected_sidearm_held =
        firingWeaponPose(state, along(state, aim_dir), InventorySlot::k_weapon_1);
    EXPECT_QUANTITY_NEAR(expected_small_idle.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_weapon_2)]->center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_held.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_weapon_1)]->center.x,
                         k_tol);

    state.live.slots.switched_at = switchStampWithTicksLeft(state.spawn.suit_type, 0);
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const settled =
        weaponBoxPoses(state, along(state, aim_dir), k_now, {}, presentation);
    WeaponBoxPose const expected_small_held =
        firingWeaponPose(state, along(state, aim_dir), InventorySlot::k_weapon_2);
    WeaponBoxPose const expected_sidearm_idle = idleWeaponPose(
        state, along(state, aim_dir), k_now, InventorySlot::k_weapon_1, {}, presentation);
    EXPECT_QUANTITY_NEAR(expected_small_held.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_weapon_2)]->center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_idle.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_weapon_1)]->center.x,
                         k_tol);
}

// With the swap complete the current slot's entry is the held pose for the caller's aim, an aim
// point off the view ray included (the box points from its firing point at the aim point).
TEST(WeaponBoxPosesTest, AfterTheSwapTheCurrentSlotIsTheHeldPoseForAnOffRayAimPoint) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState state = makeState(suit);
        auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
        state.spawn.loadout.weapons[slot] = weapon::WeaponType::k_shotgun;
        state.live.slots.current = static_cast<std::uint8_t>(slot);
        state.live.slots.switched_at = switchStampWithTicksLeft(suit, 0);
        Vec3<double> const view{1.0, 0.0, 0.0};
        WeaponAim const aim = weaponAim(
            state, eyePoint(state) + Vec3<Length>{3000.0 * mm, 1500.0 * mm, 800.0 * mm}, view);

        std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
            weaponBoxPoses(state, aim, k_now);
        ASSERT_TRUE(poses[slot].has_value());
        WeaponBoxPose const held = heldWeaponPose(state, aim);
        EXPECT_QUANTITY_NEAR(held.center.x, poses[slot]->center.x, k_tol);
        EXPECT_QUANTITY_NEAR(held.center.y, poses[slot]->center.y, k_tol);
        EXPECT_QUANTITY_NEAR(held.center.z, poses[slot]->center.z, k_tol);
        EXPECT_NEAR(dot(held.forward, poses[slot]->forward), 1.0, 1e-9);
        EXPECT_NEAR(dot(held.right, poses[slot]->right), 1.0, 1e-9);
        // Off the view ray, the held box does not point along the view.
        EXPECT_LT(dot(held.forward, view), 1.0 - 1e-3);
    }
}

// weaponBoxPoses's own \detail: "every other slot -> its idle pose" -- an occupied slot that is
// neither the current slot, the previous slot (mid-swap), nor melee must sit exactly at its own
// idleWeaponPose while a DIFFERENT swap is in flight, not merely at the two tested endpoints.
TEST(WeaponBoxPosesTest, EveryOtherOccupiedSlotStaysAtItsIdlePoseDuringASwap) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    ASSERT_NE(state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.live.slots.switched_at =
        switchStampWithTicksLeft(state.spawn.suit_type, switchTicks(state.spawn.suit_type) /
                                                            2);  // mid-swap, not an endpoint
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, along(state, aim_dir), k_now, {}, presentation);

    WeaponBoxPose const melee_idle = idleWeaponPose(state, along(state, aim_dir), k_now,
                                                    InventorySlot::k_melee, {}, presentation);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const& melee_actual = *poses[static_cast<std::size_t>(InventorySlot::k_melee)];
    EXPECT_QUANTITY_NEAR(melee_idle.center.x, melee_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.y, melee_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.z, melee_actual.center.z, k_tol);

    WeaponBoxPose const medium_idle = idleWeaponPose(state, along(state, aim_dir), k_now,
                                                     InventorySlot::k_weapon_3, {}, presentation);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_3)].has_value());
    WeaponBoxPose const& medium_actual =
        *poses[static_cast<std::size_t>(InventorySlot::k_weapon_3)];
    EXPECT_QUANTITY_NEAR(medium_idle.center.x, medium_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.y, medium_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.z, medium_actual.center.z, k_tol);
}

TEST(WeaponBoxPosesTest, MeleeSlotFollowsTheBladePoseDuringASwing) {
    PlayerState state = makeState(suit::SuitType::k_light);
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_sword);
    state.live.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_sword) - NanosecondI64{toNanos(spec.swing) / 2 * ns};
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, along(state, aim_dir), k_now);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const expected = meleeBladePose(state, meleeArcProgress(0.5));
    WeaponBoxPose const actual = *poses[static_cast<std::size_t>(InventorySlot::k_melee)];
    EXPECT_QUANTITY_NEAR(expected.center.x, actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.center.y, actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.center.z, actual.center.z, k_tol);
}

// --- weaponPartPoses ---

// An envelope whose right/up/forward are exactly the world axes, at the origin -- so a part's
// `offset` maps directly onto world (x, y, z), the simplest frame to check placement against.
WeaponBoxPose identityEnvelope(weapon::WeaponType type) {
    return WeaponBoxPose{Vec3<Length>{0.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{0.0, 0.0, 1.0},
                         Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
                         weaponFrameVec(weaponBoxHalfExtents(type))};
}

std::vector<Vec3<Length>> barrelCenters(WeaponBoxPose const& envelope, weapon::WeaponType type,
                                        double spin_rad) {
    WeaponPartPoses const poses =
        weaponPartPoses(envelope, type, spin_rad, 0.0, 0.0, weapon::describe(type).category);
    std::span<WeaponPart const> const parts = weaponParts(type);
    std::vector<Vec3<Length>> centers;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].spins) centers.push_back(poses.parts[i].pose.center);
    }
    return centers;
}

// Order-independent comparison: every centre in `a` has a match in `b` within `tol`, and vice
// versa (equal sizes, so one direction plus a size check is enough).
bool centersMatchAsSet(std::vector<Vec3<Length>> const& a, std::vector<Vec3<Length>> const& b,
                       Length tol) {
    if (a.size() != b.size()) return false;
    std::vector<bool> used(b.size(), false);
    for (Vec3<Length> const& pa : a) {
        bool found = false;
        for (std::size_t j = 0; j < b.size(); ++j) {
            if (used[j]) continue;
            if (magnitude(pa - b[j]) <= tol) {
                used[j] = true;
                found = true;
                break;
            }
        }
        if (!found) return false;
    }
    return true;
}

// A part-less gun: one box equal to the envelope, then its trigger box.
TEST(WeaponPartPosesTest, SingleBoxWeaponReturnsOneBoxEqualToTheEnvelopeThenItsTrigger) {
    WeaponBoxPose const envelope = makeAxisAlignedPose(
        Vec3<Length>{100.0 * mm, -50.0 * mm, 20.0 * mm}, Vec3<double>{0.0, 0.0, 1.0},
        Vec3<double>{1.0, 0.0, 0.0},
        weaponFrameVec(weaponBoxHalfExtents(weapon::WeaponType::k_disc_launcher_s)));

    ASSERT_TRUE(weaponParts(weapon::WeaponType::k_disc_launcher_s).empty());
    WeaponPartPoses const result =
        weaponPartPoses(envelope, weapon::WeaponType::k_disc_launcher_s, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_disc_launcher_s).category);

    ASSERT_EQ(result.count, 2u);
    EXPECT_EQ(result.parts[0].shape, WeaponPartShape::k_box);
    EXPECT_QUANTITY_EQ(envelope.center.x, result.parts[0].pose.center.x);
    EXPECT_QUANTITY_EQ(envelope.center.y, result.parts[0].pose.center.y);
    EXPECT_QUANTITY_EQ(envelope.center.z, result.parts[0].pose.center.z);
    EXPECT_QUANTITY_EQ(envelope.half_extents.x, result.parts[0].pose.half_extents.x);
    EXPECT_QUANTITY_EQ(envelope.half_extents.y, result.parts[0].pose.half_extents.y);
    EXPECT_QUANTITY_EQ(envelope.half_extents.z, result.parts[0].pose.half_extents.z);
}

// A stretched melee blade pose's half extents (range_mm/2 in z) differ from the melee slot's own
// idle-mount box -- weaponPartPoses must echo the GIVEN envelope's half extents, not the
// catalogue's, for a weapon with no parts table.
TEST(WeaponPartPosesTest, AStretchedMeleeBladePoseKeepsItsOwnHalfExtents) {
    PlayerState state;
    state.spawn.suit_type = suit::SuitType::k_light;
    WeaponBoxPose const blade = meleeBladePose(state, 0.5);

    WeaponPartPoses const result =
        weaponPartPoses(blade, weapon::WeaponType::k_sword, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_sword).category);

    ASSERT_EQ(result.count, 1u);
    EXPECT_EQ(result.parts[0].shape, WeaponPartShape::k_box);
    EXPECT_QUANTITY_EQ(blade.half_extents.z, result.parts[0].pose.half_extents.z);
    EXPECT_NE(
        blade.half_extents.z.numerical_value_in(mm),
        weaponFrameVec(weaponBoxHalfExtents(weapon::WeaponType::k_sword)).z.numerical_value_in(mm));
}

// The two barrel boxes sit at their table offsets, mirrored across the envelope's centre; the
// trigger box follows them.
TEST(WeaponPartPosesTest, ShotgunWithIdentityEnvelopeAtOriginPlacesTwoMirroredBoxesAtTheirOffsets) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_shotgun);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_shotgun);
    ASSERT_EQ(parts.size(), 2u);

    WeaponPartPoses const result =
        weaponPartPoses(envelope, weapon::WeaponType::k_shotgun, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_shotgun).category);

    ASSERT_EQ(result.count, 3u);
    std::array<double, 2> xs = {result.parts[0].pose.center.x.numerical_value_in(mm),
                                result.parts[1].pose.center.x.numerical_value_in(mm)};
    std::sort(xs.begin(), xs.end());
    double const offset = std::abs(parts[0].offset.right.numerical_value_in(mm));
    EXPECT_GT(offset, 0.0);
    EXPECT_NEAR(xs[0], -offset, 1e-6);
    EXPECT_NEAR(xs[1], offset, 1e-6);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        EXPECT_EQ(result.parts[i].shape, WeaponPartShape::k_box);
        EXPECT_NEAR(result.parts[i].pose.center.y.numerical_value_in(mm), 0.0, 1e-9);
        EXPECT_NEAR(result.parts[i].pose.center.z.numerical_value_in(mm), 0.0, 1e-9);
    }
}

// The ring radius (how far "up" this barrel sits) is a tunable silhouette value
// (//unbound/modelling:weapon's chaingun s parts) -- pin the relation the design needs (a barrel
// directly above center,
// at the cluster's own forward offset, standing proud of the envelope's own center) rather than
// that exact figure.
TEST(WeaponPartPosesTest, ChaingunSAtSpinZeroHasABarrelCentreDirectlyAboveAtForward80) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_chaingun_s);

    std::vector<Vec3<Length>> const centers =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_s, 0.0);

    bool found = false;
    for (Vec3<Length> const& c : centers) {
        if (std::abs(c.x.numerical_value_in(mm)) < 1e-6 && c.y.numerical_value_in(mm) > 0.0 &&
            std::abs(c.z.numerical_value_in(mm) - 80.0) < 1e-6) {
            found = true;
            break;
        }
    }
    EXPECT_TRUE(found);
}

TEST(WeaponPartPosesTest, ChaingunSBarrelsMapOntoTheSameSetAtAThirdTurn) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_chaingun_s);
    std::vector<Vec3<Length>> const at_zero =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_s, 0.0);
    std::vector<Vec3<Length>> const at_third = barrelCenters(
        envelope, weapon::WeaponType::k_chaingun_s, 2.0 * std::numbers::pi_v<double> / 3.0);
    // The barrel offsets are whole mm (modelling:weapon rounds the trig-derived ones), so the
    // third-turn symmetry holds to within that rounding.
    EXPECT_TRUE(centersMatchAsSet(at_zero, at_third, 1.0 * mm));
}

TEST(WeaponPartPosesTest, ChaingunLBarrelsMapOntoTheSameSetAtAQuarterTurnAndTheBlockStaysPut) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_chaingun_l);
    std::vector<Vec3<Length>> const at_zero =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_l, 0.0);
    std::vector<Vec3<Length>> const at_quarter =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_l, std::numbers::pi_v<double> / 2.0);
    EXPECT_TRUE(centersMatchAsSet(at_zero, at_quarter, 1e-3 * mm));

    WeaponPartPoses const zero_poses =
        weaponPartPoses(envelope, weapon::WeaponType::k_chaingun_l, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_chaingun_l).category);
    WeaponPartPoses const quarter_poses = weaponPartPoses(
        envelope, weapon::WeaponType::k_chaingun_l, std::numbers::pi_v<double> / 2.0, 0.0, 0.0,
        weapon::describe(weapon::WeaponType::k_chaingun_l).category);
    EXPECT_QUANTITY_NEAR(zero_poses.parts[0].pose.center.x, quarter_poses.parts[0].pose.center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(zero_poses.parts[0].pose.center.y, quarter_poses.parts[0].pose.center.y,
                         k_tol);
    EXPECT_QUANTITY_NEAR(zero_poses.parts[0].pose.center.z, quarter_poses.parts[0].pose.center.z,
                         k_tol);
}

TEST(WeaponPartPosesTest, RotatedEnvelopeBasisPlacesPartsInThatFrame) {
    // forward = +y instead of +z; weaponPartPoses is a pure linear placement, so any orthonormal
    // basis (either handedness) works.
    WeaponBoxPose const envelope{
        Vec3<Length>{500.0 * mm, 0.0 * mm, 0.0 * mm}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, 0.0, -1.0},
        weaponFrameVec(weaponBoxHalfExtents(weapon::WeaponType::k_shotgun))};

    WeaponPartPoses const result =
        weaponPartPoses(envelope, weapon::WeaponType::k_shotgun, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_shotgun).category);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_shotgun);

    ASSERT_EQ(result.count, parts.size() + 1);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        Length const along_right =
            dot(result.parts[i].pose.center - envelope.center, envelope.right);
        Length const along_forward =
            dot(result.parts[i].pose.center - envelope.center, envelope.forward);
        Length const along_up = dot(result.parts[i].pose.center - envelope.center, envelope.up);
        EXPECT_NEAR(std::abs(along_right.numerical_value_in(mm)),
                    std::abs(parts[i].offset.right.numerical_value_in(mm)), 1e-6);
        EXPECT_NEAR(along_forward.numerical_value_in(mm), 0.0, 1e-6);
        EXPECT_NEAR(along_up.numerical_value_in(mm), 0.0, 1e-6);
    }
}

// --- weaponPartPoses: crossbow limbs ---

// Every limb's footprint (its box corners, projected through its own rolled basis) must stay
// inside the envelope's width/height at every additional spin angle -- checked directly off the
// posed corners, never a re-derived formula that could drift from the actual placement.
void expectLimbCornersInsideEnvelope(weapon::WeaponType type, double spin_rad) {
    Vec3<Length> const envelope_extents = weaponFrameVec(weaponBoxHalfExtents(type));
    WeaponBoxPose const envelope = identityEnvelope(type);
    WeaponPartPoses const posed =
        weaponPartPoses(envelope, type, spin_rad, 0.0, 0.0, weapon::describe(type).category);
    ASSERT_EQ(posed.count, weaponParts(type).size() + 1);
    std::span<WeaponPart const> const parts = weaponParts(type);
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].spins) continue;  // the stock (index 0): centred, trivially inside.
        WeaponBoxPose const& pose = posed.parts[i].pose;
        double const hx = pose.half_extents.x.numerical_value_in(mm);
        double const hy = pose.half_extents.y.numerical_value_in(mm);
        double const cx = pose.center.x.numerical_value_in(mm);
        double const cy = pose.center.y.numerical_value_in(mm);
        for (double const sx : {-1.0, 1.0}) {
            for (double const sy : {-1.0, 1.0}) {
                double const corner_x = cx + sx * hx * pose.right.x + sy * hy * pose.up.x;
                double const corner_y = cy + sx * hx * pose.right.y + sy * hy * pose.up.y;
                EXPECT_LE(std::abs(corner_x), envelope_extents.x.numerical_value_in(mm) + 1e-6)
                    << "part " << i << " spin " << spin_rad;
                EXPECT_LE(std::abs(corner_y), envelope_extents.y.numerical_value_in(mm) + 1e-6)
                    << "part " << i << " spin " << spin_rad;
            }
        }
    }
}

TEST(WeaponPartPosesTest, EveryImpalerLimbStaysInsideItsEnvelopeAtEverySpinAngle) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l}) {
        for (double const spin :
             {0.0, std::numbers::pi_v<double> / 3.0, std::numbers::pi_v<double> / 2.0}) {
            expectLimbCornersInsideEnvelope(type, spin);
        }
    }
}

// weaponPartPoses' own \detail: a roll additionally rotates the part's own right/up basis -- a
// half-limb rolled by pi/2 (no additional spin) has its `right` equal the envelope's own `up`
// times the half's side sign (the minus half points its `right` outward) (and
// `up` equal the envelope's own `-right`), the quarter-turn rotation formula applied directly.
TEST(WeaponPartPosesTest, RollRotatesTheLimbsOwnRightAndUpBasis) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_impaler_m);
    WeaponPartPoses const posed =
        weaponPartPoses(envelope, weapon::WeaponType::k_impaler_m, 0.0, 0.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_impaler_m).category);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_impaler_m);

    // Find the limb whose own roll is 90 degrees (the M family's second limb, per the design
    // table).
    bool found = false;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (!parts[i].spins) continue;
        if (parts[i].roll != 90 * deg) continue;
        found = true;
        WeaponBoxPose const& pose = posed.parts[i].pose;
        double const side = parts[i].offset.right < 0 * mm ? -1.0 : 1.0;
        EXPECT_NEAR(pose.right.x, side * envelope.up.x, 1e-9);
        EXPECT_NEAR(pose.right.y, side * envelope.up.y, 1e-9);
        EXPECT_NEAR(pose.right.z, side * envelope.up.z, 1e-9);
        EXPECT_NEAR(pose.up.x, -envelope.right.x, 1e-9);
        EXPECT_NEAR(pose.up.y, -envelope.right.y, 1e-9);
        EXPECT_NEAR(pose.up.z, -envelope.right.z, 1e-9);
    }
    ASSERT_TRUE(found) << "test setup: impaler M must have a limb rolled by pi/2";
}

// A cylinder's shape is unaffected by the basis roll (its half_extents.x == .y) -- a chaingun
// barrel's own pose is unchanged by the roll for the same reason weaponPartPoses'
// own \detail gives: every barrel's roll is 0.
TEST(WeaponPartPosesTest, EveryChaingunBarrelHasZeroRoll) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            EXPECT_EQ(part.roll, 0 * deg) << static_cast<int>(type);
        }
    }
}

// --- chaingunSpinAngle ---

// `slot` current and its chaingun held for its whole spin-up: full spin. Returns the presentation
// of that spin (rising).
AgentPresentation atFullSpin(PlayerState& state, InventorySlot slot) {
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    state.live.slots.spin_ns =
        weaponSpinup(state.spawn.loadout.weapons[static_cast<std::size_t>(slot)]);
    AgentPresentation presentation;
    presentation.spin_rising = true;
    return presentation;
}

TEST(ChaingunSpinAngleTest, NonChaingunSlotIsZeroEvenWhileCycling) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        10'000'000 * ns;
    EXPECT_DOUBLE_EQ(
        chaingunSpinAngle(state, AgentPresentation{}, InventorySlot::k_weapon_1, tickFromNanos(0)),
        0.0);
}

TEST(ChaingunSpinAngleTest, IdleChaingunSlotIsZero) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        0 * ns;
    EXPECT_DOUBLE_EQ(
        chaingunSpinAngle(state, AgentPresentation{}, InventorySlot::k_weapon_2, tickFromNanos(0)),
        0.0);
}

TEST(ChaingunSpinAngleTest, CyclingChaingunSlotIsWithinAFullTurn) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    AgentPresentation const spinning = atFullSpin(state, InventorySlot::k_weapon_2);
    double const angle =
        chaingunSpinAngle(state, spinning, InventorySlot::k_weapon_2, tickFromNanos(37'000'000));
    EXPECT_GE(angle, 0.0);
    EXPECT_LT(angle, 2.0 * std::numbers::pi_v<double>);
}

TEST(ChaingunSpinAngleTest, ACooldownRunFromFullToZeroTurnsOneBarrelStepForEverySize) {
    std::array<std::pair<weapon::WeaponType, InventorySlot>, 3> const cases = {{
        {weapon::WeaponType::k_chaingun_s, InventorySlot::k_weapon_2},
        {weapon::WeaponType::k_chaingun_m, InventorySlot::k_weapon_3},
        {weapon::WeaponType::k_chaingun_l, InventorySlot::k_weapon_4},
    }};
    for (auto const& [type, slot] : cases) {
        PlayerState state;
        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = type;
        AgentPresentation const spinning = atFullSpin(state, slot);
        auto const cooldown = weapon::describe(type).cooldown;
        auto const angle_at = [&](auto remaining) {
            state.live.slots.cooldown_remaining[static_cast<std::size_t>(slot)] = remaining;
            return chaingunSpinAngle(state, spinning, slot, tickFromNanos(1'000'000));
        };
        double const step = 2.0 * std::numbers::pi_v<double> / chaingunBarrelCount(type);

        EXPECT_DOUBLE_EQ(angle_at(cooldown), 0.0) << static_cast<int>(type);
        // Half the cooldown truncates to whole ns when C is odd, so the exact rule is checked
        // against the r actually stored, and the half step within that truncation.
        auto const half = cooldown / 2;
        double const c_ns = static_cast<double>(toNanos(cooldown));
        double const r_ns = static_cast<double>(toNanos(half));
        EXPECT_NEAR(angle_at(half), step * ((c_ns - r_ns) / c_ns), 1e-12) << static_cast<int>(type);
        EXPECT_NEAR(angle_at(half), step / 2.0, step / c_ns) << static_cast<int>(type);
        EXPECT_NEAR(angle_at(cooldown * 0), step, 1e-12) << static_cast<int>(type);
        EXPECT_DOUBLE_EQ(angle_at(cooldown * 2), 0.0) << static_cast<int>(type);
    }
}

TEST(ChaingunSpinAngleTest, FullSpinDoesNotDependOnTheTimestamp) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    AgentPresentation const spinning = atFullSpin(state, InventorySlot::k_weapon_3);
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::describe(weapon::WeaponType::k_chaingun_m).cooldown / 3;
    EXPECT_DOUBLE_EQ(
        chaingunSpinAngle(state, spinning, InventorySlot::k_weapon_3, tickFromNanos(0)),
        chaingunSpinAngle(state, spinning, InventorySlot::k_weapon_3, tickFromNanos(37'123'456)));
}

constexpr std::array<weapon::WeaponType, 3> k_chainguns = {weapon::WeaponType::k_chaingun_s,
                                                           weapon::WeaponType::k_chaingun_m,
                                                           weapon::WeaponType::k_chaingun_l};

// The full-spin angle of `w` in slot 2 with `remaining` left on its cooldown, at `now`.
double fullSpinAngle(weapon::WeaponType w, NanosecondI64 remaining, TickPoint now) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
    AgentPresentation const spinning = atFullSpin(state, InventorySlot::k_weapon_2);
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        remaining;
    return chaingunSpinAngle(state, spinning, InventorySlot::k_weapon_2, now);
}

TEST(ChaingunSpinAngleTest, FullSpinIsNonIncreasingInTheRemainingCooldown) {
    for (weapon::WeaponType const w : k_chainguns) {
        std::int64_t const c = toNanos(weapon::describe(w).cooldown);
        double previous = fullSpinAngle(w, 0 * ns, k_now);
        for (int i = 1; i <= 200; ++i) {
            double const a = fullSpinAngle(w, NanosecondI64{(c * i / 200) * ns}, k_now);
            EXPECT_LE(a, previous) << static_cast<int>(w) << " i " << i;
            previous = a;
        }
        EXPECT_LT(fullSpinAngle(w, NanosecondI64{c * ns}, k_now), fullSpinAngle(w, 0 * ns, k_now))
            << static_cast<int>(w);
    }
}

TEST(ChaingunSpinAngleTest, ACooldownAboveTheWeaponsGivesZeroLikeAShotTick) {
    for (weapon::WeaponType const w : k_chainguns) {
        std::int64_t const c = toNanos(weapon::describe(w).cooldown);
        EXPECT_DOUBLE_EQ(fullSpinAngle(w, NanosecondI64{(c + 1) * ns}, k_now), 0.0);
        EXPECT_DOUBLE_EQ(fullSpinAngle(w, NanosecondI64{(3 * c) * ns}, k_now), 0.0);
    }
}

TEST(ChaingunSpinAngleTest, FullSpinIsTheSameAtEveryTimestampForEverySize) {
    for (weapon::WeaponType const w : k_chainguns) {
        std::int64_t const c = toNanos(weapon::describe(w).cooldown);
        for (std::int64_t const r : {std::int64_t{0}, c / 7, c / 2, c - 1, c}) {
            double const reference = fullSpinAngle(w, NanosecondI64{r * ns}, tickFromNanos(0));
            for (std::int64_t const t : {std::int64_t{1}, std::int64_t{10'000'000},
                                         std::int64_t{123'456'789}, std::int64_t{98'765'432'109}}) {
                EXPECT_DOUBLE_EQ(fullSpinAngle(w, NanosecondI64{r * ns}, tickFromNanos(t)),
                                 reference)
                    << static_cast<int>(w) << " r " << r << " t " << t;
            }
        }
    }
}

TEST(ChaingunSpinAngleTest, WindingDownTheAngleIsMinusOmegaSSquaredOverTwoSpinupWrapped) {
    double const two_pi = 2.0 * std::numbers::pi_v<double>;
    for (weapon::WeaponType const w : k_chainguns) {
        PlayerState state;
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        AgentPresentation presentation;
        presentation.spin_rising = false;
        double const spinup = static_cast<double>(toNanos(weaponSpinup(w)));
        double const omega = two_pi / (static_cast<double>(chaingunBarrelCount(w)) *
                                       static_cast<double>(toNanos(weapon::describe(w).cooldown)));
        std::int64_t const n = toNanos(weaponSpinup(w)) / k_physics_tick_ns;
        for (std::int64_t const ticks : {std::int64_t{1}, std::int64_t{2}, n / 2, n}) {
            state.live.slots.spin_ns = ticks * k_physics_tick_ns * ns;
            double const s = static_cast<double>(ticks * k_physics_tick_ns);
            double reduced = std::fmod(-omega * s * s / (2.0 * spinup), two_pi);
            if (reduced < 0.0) reduced += two_pi;
            double const a = chaingunSpinAngle(state, presentation, InventorySlot::k_weapon_2,
                                               tickFromNanos(4'321));
            // Compare on the circle: a value just below 2*pi and one at 0 are the same angle.
            double const diff = std::remainder(a - reduced, two_pi);
            EXPECT_NEAR(diff, 0.0, 1e-9) << static_cast<int>(w) << " tick " << ticks;
        }
    }
}

// --- the drawn barrel ring against the sim's muzzles ---

// Distance from `point` to the axis line of the posed cylinder `part`, and its offset along the
// axis from the part's centre.
struct AxisOffset {
    Length off_axis;
    Length along;
};

AxisOffset axisOffset(WeaponPartPose const& part, Vec3<Length> const& point) {
    Vec3<Length> const rel = point - part.pose.center;
    Length const along = dot(rel, part.pose.forward);
    return AxisOffset{magnitude(rel - part.pose.forward * along), along};
}

// The spinning parts of `w` posed on the held box of `state`'s current slot at spin `spin_rad`.
std::vector<WeaponPartPose> posedBarrels(PlayerState const& state, WeaponAim const& aim,
                                         double spin_rad) {
    auto const slot = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponPartPoses const poses =
        weaponPartPoses(firingWeaponPose(state, aim, slot), w, spin_rad, 0.0, 0.0,
                        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot));
    std::span<WeaponPart const> const parts = weaponParts(w);
    std::vector<WeaponPartPose> barrels;
    for (std::size_t i = 0; i < parts.size(); ++i) {
        if (parts[i].spins) barrels.push_back(poses.parts[i]);
    }
    return barrels;
}

struct ChaingunHolder {
    suit::SuitType suit;
    InventorySlot slot;
    weapon::WeaponType weapon;
};

// Each chaingun on a suit and slot whose carrier holds it.
constexpr std::array<ChaingunHolder, 3> k_chaingun_holders = {{
    {suit::SuitType::k_medium, InventorySlot::k_weapon_2, weapon::WeaponType::k_chaingun_s},
    {suit::SuitType::k_medium, InventorySlot::k_weapon_3, weapon::WeaponType::k_chaingun_m},
    {suit::SuitType::k_heavy, InventorySlot::k_weapon_4, weapon::WeaponType::k_chaingun_l},
}};

PlayerState holding(ChaingunHolder const& h, NanosecondI64 remaining) {
    PlayerState state = makeState(h.suit);
    state.spawn.loadout.weapons[static_cast<std::size_t>(h.slot)] = h.weapon;
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(h.slot)] = remaining;
    return state;
}

// For every muzzle of the held chaingun at full spin with `remaining` on the cooldown: a barrel's
// axis passes within 1 mm of the muzzle point and the point lies along the barrel (a muzzle may sit
// on the barrel's front face, so the half length is compared up to rounding).
void expectABarrelOnEveryMuzzle(ChaingunHolder const& h, NanosecondI64 remaining) {
    PlayerState state = holding(h, remaining);
    AgentPresentation const spinning = atFullSpin(state, h.slot);
    ASSERT_NE(carrierClass(h.suit, state.spawn.loadout.weapons, h.slot),
              weapon::WeaponCategoryType::k_none)
        << "test setup: the carrier holds the chaingun";
    WeaponAim const aim = weaponAimOf(state);
    double const angle = chaingunSpinAngle(state, spinning, h.slot, k_now);
    std::vector<WeaponPartPose> const barrels = posedBarrels(state, aim, angle);
    ASSERT_FALSE(barrels.empty());
    std::size_t const muzzles = weaponMuzzles(h.weapon).size();
    for (std::uint64_t spawned = 0; spawned < 2 * muzzles; ++spawned) {
        Vec3<Length> const muzzle = muzzlePoint(state, aim, spawned);
        bool found = false;
        for (WeaponPartPose const& barrel : barrels) {
            AxisOffset const o = axisOffset(barrel, muzzle);
            if (o.off_axis <= 1.0 * mm && abs(o.along) <= barrel.pose.half_extents.z + k_tol) {
                found = true;
                break;
            }
        }
        EXPECT_TRUE(found) << static_cast<int>(h.weapon) << " shot index "
                           << muzzleIndexForShot(h.weapon, spawned);
    }
}

TEST(ChaingunBarrelOnMuzzleTest, OnAShotTickABarrelLiesOnEveryMuzzle) {
    for (ChaingunHolder const& h : k_chaingun_holders) {
        SCOPED_TRACE(static_cast<int>(h.weapon));
        expectABarrelOnEveryMuzzle(h, weapon::describe(h.weapon).cooldown);
    }
}

TEST(ChaingunBarrelOnMuzzleTest, WithTheCooldownRunOutABarrelLiesOnEveryMuzzle) {
    for (ChaingunHolder const& h : k_chaingun_holders) {
        SCOPED_TRACE(static_cast<int>(h.weapon));
        expectABarrelOnEveryMuzzle(h, 0 * ns);
    }
}

// Non-vacuous: half way through the cooldown the ring is half a barrel step off, and no drawn
// barrel covers a muzzle.
TEST(ChaingunBarrelOnMuzzleTest, HalfWayThroughTheCooldownNoBarrelCoversAMuzzle) {
    for (ChaingunHolder const& h : k_chaingun_holders) {
        SCOPED_TRACE(static_cast<int>(h.weapon));
        PlayerState state = holding(h, weapon::describe(h.weapon).cooldown / 2);
        AgentPresentation const spinning = atFullSpin(state, h.slot);
        WeaponAim const aim = weaponAimOf(state);
        double const angle = chaingunSpinAngle(state, spinning, h.slot, k_now);
        std::vector<WeaponPartPose> const barrels = posedBarrels(state, aim, angle);
        for (std::uint64_t spawned = 0; spawned < weaponMuzzles(h.weapon).size(); ++spawned) {
            Vec3<Length> const muzzle = muzzlePoint(state, aim, spawned);
            for (WeaponPartPose const& barrel : barrels) {
                EXPECT_GT(axisOffset(barrel, muzzle).off_axis,
                          MilliMeterF64{k_chaingun_barrel_draw_radius})
                    << "shot index " << muzzleIndexForShot(h.weapon, spawned);
            }
        }
    }
}

// the spin follows slots.spin_ns, not the cooldown.

PlayerState chaingunInSlot2(weapon::WeaponType w) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    return state;
}

TEST(ChaingunSpinAngleTest, ANonCurrentChaingunSlotIsZeroEvenAtFullSpin) {
    PlayerState state = chaingunInSlot2(weapon::WeaponType::k_chaingun_s);
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    AgentPresentation const spinning = atFullSpin(state, InventorySlot::k_weapon_2);
    EXPECT_DOUBLE_EQ(
        chaingunSpinAngle(state, spinning, InventorySlot::k_weapon_3, tickFromNanos(37'000'000)),
        0.0);
}

TEST(ChaingunSpinAngleTest, TheCurrentChaingunAtRestIsZeroWhateverTheCooldown) {
    PlayerState state = chaingunInSlot2(weapon::WeaponType::k_chaingun_s);
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        10'000'000 * ns;
    for (bool const rising : {false, true}) {
        AgentPresentation presentation;
        presentation.spin_rising = rising;
        EXPECT_DOUBLE_EQ(chaingunSpinAngle(state, presentation, InventorySlot::k_weapon_2,
                                           tickFromNanos(37'000'000)),
                         0.0);
    }
}

double omegaOf(weapon::WeaponType w) {
    double const period_ns = static_cast<double>(chaingunBarrelCount(w)) *
                             static_cast<double>(toNanos(weapon::describe(w).cooldown));
    return 2.0 * std::numbers::pi_v<double> / period_ns;
}

TEST(ChaingunSpinAngleTest, RisingFromRestTheAngleIsOmegaSSquaredOverTwoSpinup) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        PlayerState state = chaingunInSlot2(w);
        AgentPresentation presentation;
        presentation.spin_rising = true;
        double const spinup = static_cast<double>(toNanos(weaponSpinup(w)));
        for (std::int64_t const ticks : {1, 2, 3}) {
            state.live.slots.spin_ns = ticks * k_physics_tick_ns * ns;
            double const s = static_cast<double>(ticks * k_physics_tick_ns);
            double const expected =
                std::fmod(omegaOf(w) * s * s / (2.0 * spinup), 2.0 * std::numbers::pi_v<double>);
            EXPECT_NEAR(chaingunSpinAngle(state, presentation, InventorySlot::k_weapon_2,
                                          tickFromNanos(123)),
                        expected, 1e-9)
                << static_cast<int>(w) << " tick " << ticks;
        }
    }
}

TEST(ChaingunSpinAngleTest, RisingFromRestEachTickAdvancesAtLeastAsMuchAsTheLast) {
    PlayerState state = chaingunInSlot2(weapon::WeaponType::k_chaingun_l);
    AgentPresentation presentation;
    presentation.spin_rising = true;
    double previous_angle = 0.0;
    double previous_advance = 0.0;
    // Few enough ticks that the unwrapped angle stays below a full turn (s << S).
    for (std::int64_t t = 1; t <= 4; ++t) {
        state.live.slots.spin_ns = t * k_physics_tick_ns * ns;
        double const angle =
            chaingunSpinAngle(state, presentation, InventorySlot::k_weapon_2, tickFromNanos(0));
        ASSERT_GT(angle, previous_angle) << "test setup: still inside the first turn at tick " << t;
        double const advance = angle - previous_angle;
        EXPECT_GE(advance, previous_advance) << "tick " << t;
        previous_angle = angle;
        previous_advance = advance;
    }
}

TEST(ChaingunSpinAngleTest, EveryBranchStaysWithinAFullTurn) {
    double const two_pi = 2.0 * std::numbers::pi_v<double>;
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        PlayerState state = chaingunInSlot2(w);
        std::int64_t const n = toNanos(weaponSpinup(w)) / k_physics_tick_ns;
        for (bool const rising : {false, true}) {
            AgentPresentation presentation;
            presentation.spin_rising = rising;
            for (std::int64_t t = 0; t <= n; ++t) {
                state.live.slots.spin_ns = t * k_physics_tick_ns * ns;
                double const a = chaingunSpinAngle(state, presentation, InventorySlot::k_weapon_2,
                                                   tickFromNanos(t * 7'777));
                EXPECT_GE(a, 0.0) << static_cast<int>(w) << rising << t;
                EXPECT_LT(a, two_pi) << static_cast<int>(w) << rising << t;
            }
        }
    }
}

// --- crossbowSpinAngle ---

TEST(CrossbowSpinAngleTest, NonMagazineWeaponIsZero) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_pistol;
    EXPECT_EQ(crossbowSpinAngle(state, InventorySlot::k_weapon_2), 0.0);
}

TEST(CrossbowSpinAngleTest, FullMagazineIsZero) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    state.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(weapon::WeaponType::k_impaler_m);
    EXPECT_EQ(crossbowSpinAngle(state, InventorySlot::k_weapon_3), 0.0);
}

// One round fired, mid-cooldown (the burst interval not yet elapsed): the angle has advanced past
// the first step's start but not reached its end.
TEST(CrossbowSpinAngleTest, OneRoundFiredMidCooldownIsStrictlyBetweenZeroAndOneStep) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    state.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type) - 1;
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        spec.cooldown / 2;

    double const angle = crossbowSpinAngle(state, InventorySlot::k_weapon_3);
    double const step =
        2.0 * std::numbers::pi_v<double> / crossbowLimbCount(weapon::WeaponType::k_impaler_m);
    EXPECT_GT(angle, 0.0);
    EXPECT_LT(angle, step);
}

// While reloading, the angle is frozen at step * fired -- for M with all 4 rounds fired, that is
// step * 4 == 4 * (2pi/4) == 2pi, which wraps to exactly 0.
TEST(CrossbowSpinAngleTest, ReloadingWithEveryRoundFiredWrapsToZero) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    state.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = 0;
    state.live.slots
        .magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineReload(spec.type);

    EXPECT_NEAR(crossbowSpinAngle(state, InventorySlot::k_weapon_3), 0.0, 1e-9);
}

// Monotone over a burst: sampling the angle at increasing (fired, progress) pairs -- fired
// counting 1..magazine-1 rounds spent, progress sweeping 0->1 within each -- never decreases,
// since the formula `step * (fired - 1 + progress)` is non-decreasing in both its own inputs.
// Stops short of the magazine emptying (fired == magazine), where the angle wraps to 0 -- that
// case is its own test (ReloadingWithEveryRoundFiredWrapsToZero).
TEST(CrossbowSpinAngleTest, AngleNeverDecreasesWhileFiringThroughAMagazine) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_3);

    double previous_angle = -1.0;
    for (std::uint8_t fired = 1; fired < magazineRounds(spec.type); ++fired) {
        state.live.slots.magazine_rounds[slot] =
            static_cast<std::uint8_t>(magazineRounds(spec.type) - fired);
        for (int step10 = 0; step10 <= 10; ++step10) {
            std::int64_t const elapsed_ns = toNanos(spec.cooldown) * step10 / 10;
            state.live.slots.cooldown_remaining[slot] =
                spec.cooldown - NanosecondI64{elapsed_ns * ns};
            double const angle = crossbowSpinAngle(state, InventorySlot::k_weapon_3);
            EXPECT_GE(angle + 1e-9, previous_angle)
                << "fired " << static_cast<int>(fired) << " step10 " << step10;
            previous_angle = angle;
        }
    }
}

// Positive is counter-clockwise about `forward` (CSV "ccw"): a small positive advance past a
// fresh step boundary reads as a small positive angle, not wrapped negative.
TEST(CrossbowSpinAngleTest, SignIsPositiveJustAfterAStepBoundary) {
    PlayerState state;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_s);
    state.live.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        magazineRounds(spec.type) - 1;
    // Just past the fire tick: almost the full cooldown still remaining, i.e. progress just above
    // 0 -- the very start of the first step.
    state.live.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        spec.cooldown - NanosecondI64{1'000'000 * ns};

    EXPECT_GT(crossbowSpinAngle(state, InventorySlot::k_weapon_2), 0.0);
}

// After a switch the slot's cooldown can exceed the weapon's own cooldown: progress is clamped, so
// the angle equals the progress-0 value instead of running backward.
TEST(CrossbowSpinAngleTest, CooldownAboveTheWeaponsOwnIsClampedToTheProgressZeroAngle) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_impaler_s, weapon::WeaponType::k_impaler_m,
          weapon::WeaponType::k_impaler_l}) {
        std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_2);
        weapon::WeaponDescription const& spec = weapon::describe(w);
        PlayerState at_start;
        at_start.spawn.loadout.weapons[slot] = w;
        at_start.live.slots.magazine_rounds[slot] = magazineRounds(w) - 1;
        at_start.live.slots.cooldown_remaining[slot] = spec.cooldown;
        PlayerState after_switch = at_start;
        after_switch.live.slots.cooldown_remaining[slot] = spec.cooldown * 3;

        double const angle = crossbowSpinAngle(after_switch, InventorySlot::k_weapon_2);
        EXPECT_DOUBLE_EQ(angle, crossbowSpinAngle(at_start, InventorySlot::k_weapon_2))
            << weapon::name(w);
        EXPECT_GE(angle, 0.0);
        EXPECT_LT(angle, 2.0 * std::numbers::pi_v<double>);
    }
}

// --- slotSwitchProgress ---

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

TEST(SlotSwitchProgressTest, IsOneWithoutASwitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        ASSERT_FALSE(state.live.slots.switched_at.has_value());
        EXPECT_EQ(slotSwitchProgress(state, k_now), 1.0);
    }
}

TEST(SlotSwitchProgressTest, RunsFromZeroAtTheSwitchThroughHalfToOneAtTheDuration) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.slots.switched_at = k_now;
        NanosecondI64 const duration = suit::describe(suit).slot_switch_duration;
        EXPECT_EQ(slotSwitchProgress(state, k_now), 0.0);
        EXPECT_NEAR(slotSwitchProgress(state, k_now + duration / 2), 0.5, 1e-12);
        EXPECT_EQ(slotSwitchProgress(state, k_now + duration), 1.0);
        EXPECT_EQ(slotSwitchProgress(state, k_now + duration * 3), 1.0);
    }
}

TEST(SlotSwitchProgressTest, IncreasesStrictlyOnEveryTickInsideTheWindow) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.slots.switched_at = k_now;
        double previous = -1.0;
        for (int tick = 0; tick <= switchTicks(suit); ++tick) {
            double const progress = slotSwitchProgress(
                state, k_now + static_cast<std::int64_t>(tick) * k_physics_tick_ns * ns);
            EXPECT_GT(progress, previous) << suit::name(suit) << " tick " << tick;
            if (tick < switchTicks(suit)) EXPECT_LT(progress, 1.0);
            previous = progress;
        }
        EXPECT_EQ(previous, 1.0);
    }
}

// --- slotStowProgress ---

TEST(SlotStowProgressTest, IsOneWithoutASwitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        ASSERT_FALSE(state.live.slots.switched_at.has_value());
        EXPECT_EQ(slotStowProgress(state, AgentPresentation{}, k_now), 1.0);
    }
}

// Zero at the switch, one half at half the suit's duration and one at it, whatever the
// destination: the side-arm carrier, the occupied arm slot and every other slot alike.
TEST(SlotStowProgressTest, RunsOnTheSuitDurationWhateverTheDestination) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = makeState(suit);
        base.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        NanosecondI64 const duration = suit::describe(suit).slot_switch_duration;
        bool saw_side_arm = false;
        bool saw_arm = false;
        bool saw_other = false;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const to = static_cast<InventorySlot>(i);
            if (base.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
            weapon::WeaponCategoryType const c = carrierClass(suit, base.spawn.loadout.weapons, to);
            saw_side_arm = saw_side_arm || c == weapon::WeaponCategoryType::k_side_arm;
            saw_arm = saw_arm || c == weapon::WeaponCategoryType::k_arm;
            saw_other = saw_other || c == weapon::WeaponCategoryType::k_small;
            PlayerState state = base;
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(i == 1 ? 2 : 1);
            state.live.slots.current = static_cast<std::uint8_t>(i);
            state.live.slots.switched_at = k_now;
            SCOPED_TRACE(std::string(suit::name(suit)) + " to slot " + std::to_string(i));
            EXPECT_EQ(slotStowProgress(state, presentation, k_now), 0.0);
            EXPECT_NEAR(slotStowProgress(state, presentation, k_now + duration / 2), 0.5, 1e-12);
            EXPECT_EQ(slotStowProgress(state, presentation, k_now + duration), 1.0);
            EXPECT_EQ(slotStowProgress(state, presentation, k_now + duration * 3), 1.0);
        }
        EXPECT_TRUE(saw_side_arm) << suit::name(suit);
        EXPECT_TRUE(saw_arm) << suit::name(suit);
        EXPECT_TRUE(saw_other) << suit::name(suit);
    }
}

TEST(SlotStowProgressTest, IsMonotonicOverEveryTick) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        AgentPresentation presentation;
        presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
        state.live.slots.switched_at = k_now;
        double previous = -1.0;
        for (int tick = 0; tick <= 2 * switchTicks(suit); ++tick) {
            double const progress =
                slotStowProgress(state, presentation,
                                 k_now + static_cast<std::int64_t>(tick) * k_physics_tick_ns * ns);
            EXPECT_GE(progress, previous) << suit::name(suit) << " tick " << tick;
            previous = progress;
        }
    }
}

// A just-left arm or large-carrier slot puts away over
// k_robot_arm_draw_duration, every other just-left slot over the suit's duration, whatever the
// destination; monotone over every tick.
TEST(SlotStowProgressTest, AJustLeftRobotCarriedSlotStowsOverTheRobotArmDraw) {
    bool saw_large = false;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = makeState(suit);
        base.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        bool saw_arm = false;
        for (std::size_t from = 0; from < k_inventory_slot_count; ++from) {
            if (base.spawn.loadout.weapons[from] == weapon::WeaponType::k_none) continue;
            weapon::WeaponCategoryType const c =
                carrierClass(suit, base.spawn.loadout.weapons, static_cast<InventorySlot>(from));
            bool const robot =
                c == weapon::WeaponCategoryType::k_arm || c == weapon::WeaponCategoryType::k_large;
            saw_arm = saw_arm || c == weapon::WeaponCategoryType::k_arm;
            saw_large = saw_large || c == weapon::WeaponCategoryType::k_large;
            NanosecondI64 const d =
                robot ? k_robot_arm_draw_duration : suit::describe(suit).slot_switch_duration;
            for (std::size_t to = 0; to < k_inventory_slot_count; ++to) {
                if (to == from) continue;
                PlayerState state = base;
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(from);
                state.live.slots.current = static_cast<std::uint8_t>(to);
                state.live.slots.switched_at = k_now;
                SCOPED_TRACE(std::string(suit::name(suit)) + " from " + std::to_string(from) +
                             " to " + std::to_string(to));
                EXPECT_EQ(slotStowProgress(state, presentation, k_now), 0.0);
                EXPECT_LT(slotStowProgress(state, presentation, k_now + d - k_physics_tick_ns * ns),
                          1.0);
                EXPECT_EQ(slotStowProgress(state, presentation, k_now + d), 1.0);
                double previous = 0.0;
                for (std::int64_t tick = 0; tick <= toNanos(d) / k_physics_tick_ns + 5; ++tick) {
                    double const p = slotStowProgress(state, presentation,
                                                      k_now + tick * k_physics_tick_ns * ns);
                    EXPECT_GE(p, previous) << tick;
                    previous = p;
                }
            }
        }
        EXPECT_TRUE(saw_arm) << suit::name(suit);
    }
    EXPECT_TRUE(saw_large);
}

// Where the current slot's draw is the suit's duration the stow equals the draw progress.
TEST(SlotStowProgressTest, EqualsSlotSwitchProgressForASuitDurationDraw) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const to = static_cast<InventorySlot>(i);
            if (slotSwitchDuration(suit, state.spawn.loadout.weapons, to) !=
                suit::describe(suit).slot_switch_duration) {
                continue;
            }
            state.live.slots.current = static_cast<std::uint8_t>(i);
            state.live.slots.switched_at = k_now;
            for (int tick = 0; tick <= switchTicks(suit); ++tick) {
                TickPoint const now =
                    k_now + static_cast<std::int64_t>(tick) * k_physics_tick_ns * ns;
                EXPECT_EQ(slotStowProgress(state, AgentPresentation{}, now),
                          slotSwitchProgress(state, now));
            }
        }
    }
}

// A switch from a hand gun to the arm slot (a 400 ms draw) still stows the outgoing gun over the
// suit's slot_switch_duration (the large carrier's gun stows over the robot-arm draw instead): on
// its way before, its idle pose from then on, while the arm slot's own draw is still running.
TEST(WeaponBoxPosesTest, ASwitchToTheArmSlotLowersTheOutgoingGunIntoTheCarryOverTheSuitDuration) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = makeState(suit);
        base.live.arm.item = ArmItem::k_weapon;
        base.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        NanosecondI64 const stow = suit::describe(suit).slot_switch_duration;
        ASSERT_LT(stow, slotSwitchDuration(suit, base.spawn.loadout.weapons, InventorySlot::k_arm));
        for (InventorySlot const from : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            if (base.spawn.loadout.weapons[static_cast<std::size_t>(from)] ==
                    weapon::WeaponType::k_none ||
                carrierClass(suit, base.spawn.loadout.weapons, from) ==
                    weapon::WeaponCategoryType::k_large) {
                continue;
            }
            for (double const t_out : {0.0, 0.5, 0.9, 1.0}) {
                PlayerState state = base;
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(from);
                presentation.hand_slot = presentation.previous_slot;
                state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_arm);
                state.live.slots.switched_at =
                    k_now - std::llround(static_cast<double>(toNanos(stow)) * t_out) * ns;
                ASSERT_LT(slotSwitchProgress(state, k_now), 1.0);
                WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
                std::optional<WeaponBoxPose> const box = weaponBoxPoses(
                    state, aim, k_now, {}, presentation)[static_cast<std::size_t>(from)];
                ASSERT_TRUE(box.has_value());
                WeaponBoxPose const carry = handCarryPose(state, aim, from);
                Length const off_carry = magnitude(box->center - carry.center);
                if (t_out < 1.0) {
                    EXPECT_GT(off_carry, 1e-3 * mm)
                        << suit::name(suit) << " from " << static_cast<int>(from) << " " << t_out;
                } else {
                    EXPECT_LE(off_carry, 1e-6 * mm)
                        << suit::name(suit) << " from " << static_cast<int>(from);
                }
                ++checked;
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// A switch between two tube-stowed slots: the drawn slot's box is the tube path's incoming box and
// the left slot's its outgoing box while each is engaged; once done the drawn slot is held and the
// left one back on its stow (its idle pose).
TEST(WeaponBoxPosesTest, ATubeToTubeSwitchShowsBothTubePathsThenTheHeldGunAndTheStow) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = makeState(suit);
        std::vector<InventorySlot> tubes;
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            if (tubeSlotOf(base, slot).has_value()) tubes.push_back(slot);
        }
        if (tubes.size() < 2) continue;
        NanosecondI64 const d = suit::describe(suit).slot_switch_duration;
        for (double const t : {0.0, 0.2, 0.5, 0.8, 1.0}) {
            PlayerState state = base;
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(tubes[0]);
            state.live.slots.current = static_cast<std::uint8_t>(tubes[1]);
            state.live.slots.switched_at =
                k_now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
            WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
            auto const boxes = weaponBoxPoses(state, aim, k_now, {}, presentation);
            TubeSwitchPoses const tube = tubeSwitchPoses(state, aim, k_now, {}, presentation);
            std::optional<WeaponBoxPose> const in = boxes[static_cast<std::size_t>(tubes[1])];
            std::optional<WeaponBoxPose> const out = boxes[static_cast<std::size_t>(tubes[0])];
            ASSERT_TRUE(in.has_value());
            ASSERT_TRUE(out.has_value());
            SCOPED_TRACE(std::string(suit::name(suit)) + " t " + std::to_string(t));
            if (t < 1.0) {
                ASSERT_TRUE(tube.incoming.has_value());
                ASSERT_TRUE(tube.outgoing.has_value());
                EXPECT_LE(magnitude(in->center - tube.incoming->box.center), 1e-6 * mm);
                EXPECT_LE(magnitude(out->center - tube.outgoing->box.center), 1e-6 * mm);
            } else {
                EXPECT_LE(magnitude(in->center - heldWeaponPose(state, aim).center), 1e-6 * mm);
                EXPECT_LE(magnitude(out->center - tubeStowPose(state, aim, tubes[0]).center),
                          1e-3 * mm);
            }
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- idleWeaponPose ---

// The first catalogue weapon of `category`.
weapon::WeaponType firstOfCategory(weapon::WeaponCategoryType category) {
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (weapon::category(type) == category) return type;
    }
    return weapon::WeaponType::k_none;
}

void expectNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

// A back-rest case: the numbered slot whose weapon rides the small, medium or large carrier.
struct BackRestCase {
    InventorySlot slot;
    weapon::WeaponCategoryType carrier;
};

// `suit` with a side arm, a small, a medium and a large weapon in positions 1..4, each only if the
// suit has that carrier, so `carrierClass` assigns every weapon its own category.
PlayerState carrierState(suit::SuitType suit) {
    PlayerState state = makeState(suit);
    suit::WeaponCapacity const& capacity = suit::describe(suit).capacity;
    auto const put = [&](InventorySlot slot, weapon::WeaponCategoryType category, int count) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] =
            count > 0 ? firstOfCategory(category) : weapon::WeaponType::k_none;
    };
    put(InventorySlot::k_weapon_1, weapon::WeaponCategoryType::k_side_arm, capacity.sidearm);
    put(InventorySlot::k_weapon_2, weapon::WeaponCategoryType::k_small, capacity.small);
    put(InventorySlot::k_weapon_3, weapon::WeaponCategoryType::k_medium, capacity.medium);
    put(InventorySlot::k_weapon_4, weapon::WeaponCategoryType::k_large, capacity.large);
    return state;
}

std::vector<BackRestCase> backRestCases(PlayerState const& state) {
    std::vector<BackRestCase> cases;
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_2, InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] ==
            weapon::WeaponType::k_none) {
            continue;
        }
        cases.push_back(
            {slot, carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot)});
    }
    return cases;
}

TEST(IdleWeaponPoseTest, BackRestsAreTheStowKeyOrTheLargeArmsHangingPose) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = carrierState(suit);
        state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -300 * mm, 450 * mm};
        for (BackRestCase const& c : backRestCases(state)) {
            weapon::WeaponType const w =
                state.spawn.loadout.weapons[static_cast<std::size_t>(c.slot)];
            ASSERT_EQ(c.carrier, weapon::category(w)) << suit::name(suit);
            for (double const yaw : {0.0, 1.1, -2.4}) {
                Vec3<double> const aim = aimDirFromYawPitch(yaw, 0.0);
                WeaponBoxPose const pose = idleWeaponPose(state, along(state, aim), k_now, c.slot);
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                Vec3<Length> const extents = weaponFrameVec(weaponBoxHalfExtents(w));
                expectNear(extents, pose.half_extents);
                WeaponBoxPose const expected = c.carrier == weapon::WeaponCategoryType::k_large
                                                   ? hangingWeaponPose(state, aim, -1.0, w)
                                                   : tubeStowPose(state, along(state, aim), c.slot);
                expectNear(expected.center, pose.center);
                EXPECT_NEAR(dot(expected.forward, pose.forward), 1.0, 1e-12);
                EXPECT_NEAR(dot(expected.up, pose.up), 1.0, 1e-12);
            }
        }
    }
}

TEST(IdleWeaponPoseTest, BackRestsDoNotDependOnPitch) {
    double const yaw = 0.8;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = carrierState(suit);
        for (BackRestCase const& c : backRestCases(state)) {
            WeaponBoxPose const level =
                idleWeaponPose(state, along(state, aimDirFromYawPitch(yaw, 0.0)), k_now, c.slot);
            for (double const pitch :
                 {std::numbers::pi_v<double> / 4.0, -std::numbers::pi_v<double> / 4.0}) {
                WeaponBoxPose const pitched = idleWeaponPose(
                    state, along(state, aimDirFromYawPitch(yaw, pitch)), k_now, c.slot);
                expectNear(level.center, pitched.center);
                EXPECT_NEAR(dot(level.forward, pitched.forward), 1.0, 1e-12);
                EXPECT_NEAR(dot(level.right, pitched.right), 1.0, 1e-12);
            }
        }
    }
}

TEST(IdleWeaponPoseTest, SmallAndMediumLieBarrelLeftGripBackAndLargeHangsMuzzleUp) {
    double const yaw = -0.6;
    Vec3<double> const heading{std::cos(yaw), std::sin(yaw), 0.0};
    Vec3<double> const heading_right{std::sin(yaw), -std::cos(yaw), 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = carrierState(suit);
        for (BackRestCase const& c : backRestCases(state)) {
            WeaponBoxPose const pose =
                idleWeaponPose(state, along(state, aimDirFromYawPitch(yaw, 0.2)), k_now, c.slot);
            if (c.carrier == weapon::WeaponCategoryType::k_large) {
                EXPECT_NEAR(pose.forward.z, 1.0, 1e-12);
                EXPECT_NEAR(dot(pose.up, heading), -1.0, 1e-12);
            } else {
                EXPECT_NEAR(dot(pose.forward, heading_right), -1.0, 1e-9) << "barrel left";
                EXPECT_NEAR(dot(pose.up, heading), 1.0, 1e-9) << "top face to the pack, grip back";
            }
        }
    }
}

// The stows lie on the mirror plane.
TEST(IdleWeaponPoseTest, StowsAreCentredOnTheMirrorPlane) {
    Vec3<double> const aim = aimDirFromYawPitch(2.0, -0.3);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = carrierState(suit);
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (BackRestCase const& c : backRestCases(state)) {
            if (c.carrier == weapon::WeaponCategoryType::k_large) continue;
            WeaponBoxPose const pose = idleWeaponPose(state, along(state, aim), k_now, c.slot);
            Vec3<double> const right = detail::headingBasis(aim).right;
            EXPECT_QUANTITY_NEAR(dot(pose.center - feet, right), 0.0 * mm, k_tol)
                << suit::name(suit);
        }
    }
}

// --- idleWeaponPose: carriers ---

// Every occupied carried slot of `state` (melee, then positions 1..4) with its carrier class.
std::vector<BackRestCase> everyRestCase(PlayerState const& state) {
    std::vector<BackRestCase> cases;
    for (InventorySlot const slot :
         {InventorySlot::k_melee, InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
          InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
        if (state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] ==
            weapon::WeaponType::k_none) {
            continue;
        }
        cases.push_back(
            {slot, carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot)});
    }
    return cases;
}

void expectOrthonormal(WeaponBoxPose const& pose) {
    EXPECT_NEAR(dot(pose.forward, pose.forward), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.right), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.up, pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.forward, pose.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(pose.forward, pose.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9);
}

constexpr std::array<double, 2> k_rest_yaws_deg = {0.0, 90.0};
constexpr std::array<double, 3> k_rest_pitches_deg = {-45.0, 0.0, 45.0};

Vec3<double> aimAt(double yaw_deg, double pitch_deg) {
    return aimDirFromYawPitch(yaw_deg * std::numbers::pi_v<double> / 180.0,
                              pitch_deg * std::numbers::pi_v<double> / 180.0);
}

TEST(IdleWeaponPoseTest, EveryCarrierClassHasAnOrthonormalBasisAndTheWeaponsHalfExtents) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = carrierState(suit);
        std::vector<BackRestCase> const cases = everyRestCase(state);
        ASSERT_GE(cases.size(), 3u) << suit::name(suit);
        for (BackRestCase const& c : cases) {
            weapon::WeaponType const w =
                state.spawn.loadout.weapons[static_cast<std::size_t>(c.slot)];
            for (double const yaw : k_rest_yaws_deg) {
                for (double const pitch : k_rest_pitches_deg) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " " +
                                 std::string(weapon::name(w)) + " yaw " + std::to_string(yaw) +
                                 " pitch " + std::to_string(pitch));
                    WeaponBoxPose const pose =
                        idleWeaponPose(state, along(state, aimAt(yaw, pitch)), k_now, c.slot);
                    expectOrthonormal(pose);
                    expectNear(weaponFrameVec(weaponFoldedHalfExtents(w)), pose.half_extents);
                }
            }
        }
    }
}

TEST(IdleWeaponPoseTest, StowsLieBehindThePackTheMediumAboveTheSmall) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = carrierState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2100 * mm, 300 * mm};
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        BodyLandmarks const land = bodyLandmarks(suitGeometry(suit).body_proportions);
        for (double const yaw : k_rest_yaws_deg) {
            Vec3<double> const aim = aimAt(yaw, 0.0);
            detail::HeadingBasis const h = detail::headingBasis(aim);
            std::optional<Length> small_up;
            std::optional<Length> medium_up;
            for (BackRestCase const& c : backRestCases(state)) {
                if (c.carrier == weapon::WeaponCategoryType::k_large) continue;
                WeaponBoxPose const pose = idleWeaponPose(state, along(state, aim), k_now, c.slot);
                SCOPED_TRACE(std::string(suit::name(suit)) + " yaw " + std::to_string(yaw));
                Vec3<Length> const rear = pose.center - pose.forward * pose.half_extents.z;
                EXPECT_LT(dot(rear - feet, h.horizontal), MilliMeterF64{land.backpack_rear})
                    << "the rear face behind the pack";
                Length const up = pose.center.z - feet.z;
                (c.carrier == weapon::WeaponCategoryType::k_medium ? medium_up : small_up) = up;
            }
            if (small_up.has_value() && medium_up.has_value()) {
                EXPECT_GT(*medium_up, *small_up) << suit::name(suit);
            }
        }
    }
}

TEST(IdleWeaponPoseTest, TheLargeWeaponHangsFromTheLargeArm) {
    PlayerState state = carrierState(suit::SuitType::k_heavy);
    state.live.body.position = Vec3Point<ExactLength>{400 * mm, -900 * mm, 150 * mm};
    for (double const yaw : k_rest_yaws_deg) {
        for (double const pitch : k_rest_pitches_deg) {
            Vec3<double> const aim = aimAt(yaw, pitch);
            ASSERT_EQ(carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons,
                                   InventorySlot::k_weapon_4),
                      weapon::WeaponCategoryType::k_large);
            WeaponBoxPose const pose =
                idleWeaponPose(state, along(state, aim), k_now, InventorySlot::k_weapon_4);
            WeaponBoxPose const hanging = hangingWeaponPose(
                state, aim, -1.0,
                state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)]);
            expectNear(hanging.center, pose.center);
            EXPECT_NEAR(dot(hanging.forward, pose.forward), 1.0, 1e-12) << yaw << " " << pitch;
            EXPECT_NEAR(dot(hanging.up, pose.up), 1.0, 1e-12) << yaw << " " << pitch;
        }
    }
}

// The documented rest relation for `slot` of `state`: the side arm on the posed right forearm
// bone's armour ridge (`sidearmRestBox`), the melee grip on the posed left one (`meleeRestBox`).
void expectOnItsForearm(PlayerState const& state, Vec3<double> const& aim_dir, InventorySlot slot) {
    WeaponAim const aim = along(state, aim_dir);
    weapon::WeaponCategoryType const carrier =
        carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
    ASSERT_TRUE(carrier == weapon::WeaponCategoryType::k_side_arm ||
                carrier == weapon::WeaponCategoryType::k_melee);
    bool const right_arm = carrier == weapon::WeaponCategoryType::k_side_arm;
    HumanArmPoses const arms = humanArmPoses(state, aim, k_now);
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, {});
    WeaponBoxPose const pose = idleWeaponPose(state, aim, k_now, slot);
    WeaponBoxPose const rest =
        right_arm ? sidearmRestBox(state.spawn.suit_type, w,
                                   forearmBone(torso, arms.right, BodySide::k_right))
                  : meleeRestBox(state.spawn.suit_type, w,
                                 forearmBone(torso, arms.left, BodySide::k_left));
    expectNear(rest.center, pose.center);
    EXPECT_NEAR(dot(rest.forward, pose.forward), 1.0, 1e-9);
    EXPECT_NEAR(dot(rest.up, pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.up, cross(pose.right, pose.forward)), 1.0, 1e-9);
}

TEST(IdleWeaponPoseTest, SidearmAndMeleeGripRestOnTheirPosedForearmRidges) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = carrierState(suit);
        state.live.body.position = Vec3Point<ExactLength>{250 * mm, 50 * mm, -80 * mm};
        for (std::uint8_t const current : {static_cast<std::uint8_t>(InventorySlot::k_melee),
                                           static_cast<std::uint8_t>(InventorySlot::k_weapon_2)}) {
            state.live.slots.current = current;
            AgentPresentation presentation;
            presentation.previous_slot = current;
            for (double const yaw : k_rest_yaws_deg) {
                for (double const pitch : k_rest_pitches_deg) {
                    SCOPED_TRACE(std::string(suit::name(suit)) + " current " +
                                 std::to_string(current) + " yaw " + std::to_string(yaw) +
                                 " pitch " + std::to_string(pitch));
                    expectOnItsForearm(state, aimAt(yaw, pitch), InventorySlot::k_weapon_1);
                    expectOnItsForearm(state, aimAt(yaw, pitch), InventorySlot::k_melee);
                }
            }
        }
    }
}

TEST(IdleWeaponPoseTest, TheRestedSidearmMovesWithTheForearmWhenATwoHandedWeaponIsDrawn) {
    PlayerState state = carrierState(suit::SuitType::k_medium);
    Vec3<double> const aim = aimAt(30.0, 0.0);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
    WeaponBoxPose const before =
        idleWeaponPose(state, along(state, aim), k_now, InventorySlot::k_weapon_1);
    HumanArmPose const arm_before = humanArmPoses(state, along(state, aim), k_now).right;

    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    HumanArmPose const arm_after = humanArmPoses(state, along(state, aim), k_now).right;
    ASSERT_EQ(arm_after.hold, HandHold::k_grip);
    ASSERT_GT(magnitude(arm_after.wrist - arm_before.wrist), 10.0 * mm);
    WeaponBoxPose const after =
        idleWeaponPose(state, along(state, aim), k_now, InventorySlot::k_weapon_1);
    EXPECT_GT(magnitude(after.center - before.center), 10.0 * mm);
    expectOnItsForearm(state, aim, InventorySlot::k_weapon_1);
}

// --- folding weapons ---

constexpr std::array<weapon::WeaponType, 6> k_impalers = {
    weapon::WeaponType::k_impaler_s,    weapon::WeaponType::k_impaler_m,
    weapon::WeaponType::k_impaler_l,    weapon::WeaponType::k_impaler_ex_s,
    weapon::WeaponType::k_impaler_ex_m, weapon::WeaponType::k_impaler_ex_l};

void expectPoseNear(WeaponBoxPose const& expected, WeaponBoxPose const& actual) {
    expectNear(expected.center, actual.center);
    expectNear(expected.half_extents, actual.half_extents);
    for (auto const& [e, a] :
         {std::pair{expected.forward, actual.forward}, std::pair{expected.right, actual.right},
          std::pair{expected.up, actual.up}}) {
        EXPECT_NEAR(e.x, a.x, 1e-9);
        EXPECT_NEAR(e.y, a.y, 1e-9);
        EXPECT_NEAR(e.z, a.z, 1e-9);
    }
}

// A tilted, off-origin envelope with an orthonormal basis, so the fold is checked in a frame that
// is not the world's.
WeaponBoxPose tiltedEnvelope(weapon::WeaponType type) {
    Vec3<double> const forward = normalized(Vec3<double>{1.0, 2.0, 0.5});
    Vec3<double> const right = normalized(cross(forward, Vec3<double>{0.0, 0.0, 1.0}));
    return WeaponBoxPose{Vec3<Length>{300.0 * mm, -120.0 * mm, 1400.0 * mm}, forward, right,
                         cross(right, forward), weaponFrameVec(weaponFoldedHalfExtents(type))};
}

Vec3<Length> hingeOf(WeaponBoxPose const& pose) {
    return pose.center - pose.right * pose.half_extents.x;
}

TEST(WeaponPartPosesFoldTest, NonFoldingWeaponsIgnoreTheFold) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
          weapon::WeaponType::k_chaingun_l, weapon::WeaponType::k_railgun}) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        for (double const spin : {0.0, 0.7}) {
            WeaponPartPoses const open =
                weaponPartPoses(envelope, type, spin, 0.0, 0.0, weapon::describe(type).category);
            for (double const fold : {0.5, 1.0}) {
                WeaponPartPoses const folded = weaponPartPoses(envelope, type, spin, fold, 0.0,
                                                               weapon::describe(type).category);
                ASSERT_EQ(open.count, folded.count) << weapon::name(type);
                for (std::size_t i = 0; i < open.count; ++i) {
                    SCOPED_TRACE(std::string(weapon::name(type)) + " part " + std::to_string(i));
                    EXPECT_EQ(open.parts[i].shape, folded.parts[i].shape);
                    expectPoseNear(open.parts[i].pose, folded.parts[i].pose);
                }
            }
        }
    }
}

TEST(WeaponPartPosesFoldTest, TheSpineOfAnImpalerIgnoresTheFold) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const open =
            weaponPartPoses(envelope, type, 0.3, 0.0, 0.0, weapon::describe(type).category);
        WeaponPartPoses const folded =
            weaponPartPoses(envelope, type, 0.3, 1.0, 0.0, weapon::describe(type).category);
        SCOPED_TRACE(weapon::name(type));
        expectPoseNear(open.parts[0].pose, folded.parts[0].pose);
    }
}

TEST(WeaponPartPosesFoldTest, CountEqualsThePartTablePlusTheTriggerAtEveryFold) {
    for (weapon::WeaponType const type : k_impalers) {
        for (double const fold : {0.0, 0.5, 1.0}) {
            EXPECT_EQ(weaponPartPoses(tiltedEnvelope(type), type, 0.0, fold, 0.0,
                                      weapon::describe(type).category)
                          .count,
                      weaponParts(type).size() + 1)
                << weapon::name(type);
        }
    }
    // An empty table is one box equal to the envelope whatever the fold, then the trigger.
    ASSERT_TRUE(weaponParts(weapon::WeaponType::k_disc_launcher_s).empty());
    WeaponBoxPose const envelope = tiltedEnvelope(weapon::WeaponType::k_disc_launcher_s);
    WeaponPartPoses const one =
        weaponPartPoses(envelope, weapon::WeaponType::k_disc_launcher_s, 0.0, 1.0, 0.0,
                        weapon::describe(weapon::WeaponType::k_disc_launcher_s).category);
    ASSERT_EQ(one.count, 2u);
    expectPoseNear(envelope, one.parts[0].pose);
}

// At fold 0 the two halves of a limb share the hinge, point their `right` in opposite directions
// and have centres `s` either side of it, so together they span one bar of length 4s.
TEST(WeaponPartPosesFoldTest, OpenHalvesOfEachLimbMeetAtTheHingeAndSpanTheBar) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        for (double const spin : {0.0, 0.3, 1.0}) {
            WeaponPartPoses const posed =
                weaponPartPoses(envelope, type, spin, 0.0, 0.0, weapon::describe(type).category);
            for (std::size_t i = 1; i + 1 < posed.count; i += 2) {
                SCOPED_TRACE(std::string(weapon::name(type)) + " spin " + std::to_string(spin) +
                             " pair " + std::to_string(i));
                WeaponBoxPose const& a = posed.parts[i].pose;
                WeaponBoxPose const& b = posed.parts[i + 1].pose;
                expectNear(hingeOf(a), hingeOf(b));
                EXPECT_NEAR(dot(a.right, b.right), -1.0, 1e-9);
                expectNear(hingeOf(a) + a.right * a.half_extents.x, a.center);
                expectNear(a.center - a.right * (2.0 * a.half_extents.x), b.center);
                // The bar lies across the weapon, perpendicular to the envelope's forward.
                EXPECT_NEAR(dot(a.right, envelope.forward), 0.0, 1e-9);
                EXPECT_NEAR(dot(a.forward, envelope.forward), 1.0, 1e-9);
            }
        }
    }
}

TEST(WeaponPartPosesFoldTest, FullyFoldedHalvesLieBackAlongTheWeaponFromTheirHinge) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        for (double const spin : {0.0, 0.3, 1.0}) {
            WeaponPartPoses const open =
                weaponPartPoses(envelope, type, spin, 0.0, 0.0, weapon::describe(type).category);
            WeaponPartPoses const folded =
                weaponPartPoses(envelope, type, spin, 1.0, 0.0, weapon::describe(type).category);
            std::span<WeaponPart const> const parts = weaponParts(type);
            for (std::size_t i = 0; i < parts.size(); ++i) {
                if (!parts[i].folds) continue;
                SCOPED_TRACE(std::string(weapon::name(type)) + " spin " + std::to_string(spin) +
                             " part " + std::to_string(i));
                WeaponBoxPose const& pose = folded.parts[i].pose;
                EXPECT_NEAR(pose.right.x, -envelope.forward.x, 1e-9);
                EXPECT_NEAR(pose.right.y, -envelope.forward.y, 1e-9);
                EXPECT_NEAR(pose.right.z, -envelope.forward.z, 1e-9);
                Vec3<Length> const hinge = hingeOf(open.parts[i].pose);
                expectNear(hinge - envelope.forward * pose.half_extents.x, pose.center);
            }
        }
    }
}

TEST(WeaponPartPosesFoldTest, TheHingeStaysPutAndTheAxesStayOrthonormalAtEveryFold) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        for (double const spin : {0.0, 1.0}) {
            WeaponPartPoses const open =
                weaponPartPoses(envelope, type, spin, 0.0, 0.0, weapon::describe(type).category);
            for (double const fold : {0.0, 0.25, 0.5, 0.75, 1.0}) {
                WeaponPartPoses const posed = weaponPartPoses(envelope, type, spin, fold, 0.0,
                                                              weapon::describe(type).category);
                for (std::size_t i = 0; i < posed.count; ++i) {
                    SCOPED_TRACE(std::string(weapon::name(type)) + " fold " + std::to_string(fold) +
                                 " part " + std::to_string(i));
                    expectOrthonormal(posed.parts[i].pose);
                    expectNear(open.parts[i].pose.half_extents, posed.parts[i].pose.half_extents);
                    expectNear(hingeOf(open.parts[i].pose), hingeOf(posed.parts[i].pose));
                }
            }
        }
    }
}

// weaponPartPoses' \detail: the minus half-limb's basis is left-handed, every other part's
// matches the envelope's handedness.
TEST(WeaponPartPosesFoldTest, OnlyTheMinusHalfLimbHasALeftHandedBasis) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        double const envelope_hand = dot(envelope.up, cross(envelope.right, envelope.forward));
        std::span<WeaponPart const> const parts = weaponParts(type);
        for (double const fold : {0.0, 0.5, 1.0}) {
            WeaponPartPoses const posed =
                weaponPartPoses(envelope, type, 0.3, fold, 0.0, weapon::describe(type).category);
            for (std::size_t i = 0; i < posed.count; ++i) {
                WeaponBoxPose const& p = posed.parts[i].pose;
                bool const minus =
                    i < parts.size() && parts[i].folds && parts[i].offset.right < 0 * mm;
                double const hand = dot(p.up, cross(p.right, p.forward));
                EXPECT_NEAR(hand, minus ? -1.0 : envelope_hand, 1e-9)
                    << weapon::name(type) << " part " << i << " fold " << fold;
            }
        }
    }
}

TEST(WeaponPartPosesFoldTest, TheFoldIsClampedToZeroToOne) {
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const open =
            weaponPartPoses(envelope, type, 0.4, 0.0, 0.0, weapon::describe(type).category);
        WeaponPartPoses const below =
            weaponPartPoses(envelope, type, 0.4, -0.5, 0.0, weapon::describe(type).category);
        WeaponPartPoses const folded =
            weaponPartPoses(envelope, type, 0.4, 1.0, 0.0, weapon::describe(type).category);
        WeaponPartPoses const above =
            weaponPartPoses(envelope, type, 0.4, 1.7, 0.0, weapon::describe(type).category);
        for (std::size_t i = 0; i < open.count; ++i) {
            SCOPED_TRACE(std::string(weapon::name(type)) + " part " + std::to_string(i));
            expectPoseNear(open.parts[i].pose, below.parts[i].pose);
            expectPoseNear(folded.parts[i].pose, above.parts[i].pose);
        }
    }
}

// weaponFoldedHalfExtents' \brief: every folded part lies inside the folded envelope at every roll
// (the parts of weaponParts; the trigger box hangs below the spine by design).
TEST(WeaponPartPosesFoldTest, EveryFoldedPartLiesInsideTheFoldedEnvelopeAtEverySpin) {
    constexpr int k_spins = 12;
    for (weapon::WeaponType const type : k_impalers) {
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        Vec3<Length> const bound = envelope.half_extents;
        for (int step = 0; step < k_spins; ++step) {
            double const spin = 2.0 * std::numbers::pi_v<double> * step / k_spins;
            WeaponPartPoses const posed =
                weaponPartPoses(envelope, type, spin, 1.0, 0.0, weapon::describe(type).category);
            for (std::size_t i = 0; i < weaponParts(type).size(); ++i) {
                WeaponBoxPose const& p = posed.parts[i].pose;
                for (double const sx : {-1.0, 1.0}) {
                    for (double const sy : {-1.0, 1.0}) {
                        for (double const sz : {-1.0, 1.0}) {
                            Vec3<Length> const rel = p.center + p.right * (sx * p.half_extents.x) +
                                                     p.up * (sy * p.half_extents.y) +
                                                     p.forward * (sz * p.half_extents.z) -
                                                     envelope.center;
                            SCOPED_TRACE(std::string(weapon::name(type)) + " spin " +
                                         std::to_string(step) + " part " + std::to_string(i));
                            EXPECT_LE(abs(dot(rel, envelope.right)), bound.x + k_tol);
                            EXPECT_LE(abs(dot(rel, envelope.up)), bound.y + k_tol);
                            EXPECT_LE(abs(dot(rel, envelope.forward)), bound.z + k_tol);
                        }
                    }
                }
            }
        }
    }
}

// --- weaponOpenFraction ---

// the just-left slot closes on t_out (slotStowProgress), not on the current slot's draw, for a
// switch to the side-arm carrier (shorter draw): `1 - t_out`, or for a tube-stowed slot `1 - t_out
// / k_take_over_end` below k_take_over_end and 0 after. On a switch to the arm slot (longer draw)
// the just-left numbered slot is the gun kept in the hand carry and stays open (1).
TEST(WeaponOpenFractionTest, TheJustLeftSlotClosesOnTheStowProgressOrStaysOpenInTheCarry) {
    int side_arm = 0;
    int arm = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState base = makeState(suit);
        base.live.arm.item = ArmItem::k_weapon;
        base.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        for (std::size_t to_i = 1; to_i < k_inventory_slot_count; ++to_i) {
            auto const to = static_cast<InventorySlot>(to_i);
            weapon::WeaponCategoryType const to_class =
                carrierClass(suit, base.spawn.loadout.weapons, to);
            bool const to_side_arm = to_class == weapon::WeaponCategoryType::k_side_arm;
            bool const to_arm = to_class == weapon::WeaponCategoryType::k_arm;
            if (!to_side_arm && !to_arm) continue;
            for (InventorySlot const from :
                 {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
                  InventorySlot::k_weapon_4}) {
                auto const from_i = static_cast<std::size_t>(from);
                if (from == to ||
                    base.spawn.loadout.weapons[from_i] == weapon::WeaponType::k_none) {
                    continue;
                }
                weapon::WeaponCategoryType const c =
                    carrierClass(suit, base.spawn.loadout.weapons, from);
                bool const pair = c == weapon::WeaponCategoryType::k_small ||
                                  c == weapon::WeaponCategoryType::k_medium;
                bool const large = c == weapon::WeaponCategoryType::k_large;
                if (large && to_arm) continue;
                NanosecondI64 const stow =
                    large ? k_robot_arm_draw_duration : suit::describe(suit).slot_switch_duration;
                for (double const t_out : {0.1, 0.25, 0.6}) {
                    PlayerState state = base;
                    AgentPresentation presentation;
                    presentation.previous_slot = static_cast<std::uint8_t>(from);
                    if (to_arm) presentation.hand_slot = presentation.previous_slot;
                    state.live.slots.current = static_cast<std::uint8_t>(to);
                    state.live.slots.switched_at =
                        k_now - std::llround(static_cast<double>(toNanos(stow)) * t_out) * ns;
                    ASSERT_NE(slotSwitchProgress(state, k_now),
                              slotStowProgress(state, presentation, k_now));
                    double const closing =
                        pair ? (t_out < k_take_over_end ? 1.0 - (t_out / k_take_over_end) : 0.0)
                             : 1.0 - t_out;
                    double const expected = to_arm ? 1.0 : closing;
                    EXPECT_NEAR(weaponOpenFraction(state, presentation, k_now, from), expected,
                                1e-9)
                        << suit::name(suit) << " from " << from_i << " to " << to_i << " t_out "
                        << t_out;
                    (to_side_arm ? side_arm : arm) += 1;
                }
            }
        }
    }
    EXPECT_GT(side_arm, 0);
    EXPECT_GT(arm, 0);
}

constexpr InventorySlot k_from = InventorySlot::k_weapon_1;
constexpr InventorySlot k_to = InventorySlot::k_weapon_2;

// A light holding a pistol in position 1 and an impaler S in position 2, `current` drawn.
PlayerState openState(InventorySlot current) {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_from)] = weapon::WeaponType::k_pistol;
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_to)] = weapon::WeaponType::k_impaler_s;
    state.live.slots.current = static_cast<std::uint8_t>(current);
    return state;
}

TEST(WeaponOpenFractionTest, WithoutASwitchOnlyTheCurrentSlotIsOpen) {
    PlayerState const state = openState(k_from);
    EXPECT_EQ(weaponOpenFraction(state, AgentPresentation{}, k_now, k_from), 1.0);
    EXPECT_EQ(weaponOpenFraction(state, AgentPresentation{}, k_now, k_to), 0.0);
    EXPECT_EQ(weaponOpenFraction(state, AgentPresentation{}, k_now, InventorySlot::k_melee), 0.0);
}

// The impaler (position 2) is the light's tube-stowed small gun, so it is handed to the right hand
// still folded and opens from k_tube_in_end to the end of the switch; the pistol (the side arm)
// folds over the whole switch.
TEST(WeaponOpenFractionTest, DuringASwitchTheCurrentOpensAsThePreviousFolds) {
    PlayerState state = openState(k_to);
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(k_from);
    state.live.slots.switched_at = k_now;
    NanosecondI64 const duration = suit::describe(state.spawn.suit_type).slot_switch_duration;
    for (auto const& [at, t] :
         {std::pair{k_now, 0.0}, std::pair{k_now + duration / 2, 0.5},
          std::pair{k_now + duration * 3 / 4, 0.75}, std::pair{k_now + duration, 1.0}}) {
        SCOPED_TRACE(t);
        EXPECT_NEAR(weaponOpenFraction(state, presentation, at, k_to),
                    t < k_tube_in_end ? 0.0 : (t - k_tube_in_end) / (1.0 - k_tube_in_end), 1e-9);
        EXPECT_NEAR(weaponOpenFraction(state, presentation, at, k_from), 1.0 - t, 1e-9);
        EXPECT_EQ(weaponOpenFraction(state, presentation, at, InventorySlot::k_melee), 0.0);
    }
}

// The current slot reloading with `elapsed_fraction` of its reload done.
PlayerState reloadingAt(double elapsed_fraction) {
    PlayerState state = openState(k_to);
    NanosecondI64 const total = magazineReload(weapon::WeaponType::k_impaler_s);
    auto const elapsed = static_cast<std::int64_t>(
        std::llround(static_cast<double>(toNanos(total)) * elapsed_fraction));
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(k_to)] =
        total - NanosecondI64{elapsed * ns};
    return state;
}

TEST(WeaponOpenFractionTest, AReloadFoldsInAtTheStartStaysFoldedAndOpensAtTheEnd) {
    ASSERT_GT(magazineReload(weapon::WeaponType::k_impaler_s), 0 * ns);
    double const k = k_fold_reload_fraction;
    // Just started: still open; half the fold-in edge: half open.
    EXPECT_NEAR(weaponOpenFraction(reloadingAt(0.0), AgentPresentation{}, k_now, k_to), 1.0, 1e-6);
    EXPECT_NEAR(weaponOpenFraction(reloadingAt(k / 2.0), AgentPresentation{}, k_now, k_to), 0.5,
                1e-6);
    // The folded middle, both of its boundaries included.
    for (double const e : {k, 0.5, 1.0 - k}) {
        EXPECT_NEAR(weaponOpenFraction(reloadingAt(e), AgentPresentation{}, k_now, k_to), 0.0, 1e-6)
            << e;
    }
    EXPECT_NEAR(weaponOpenFraction(reloadingAt(1.0 - (k / 2.0)), AgentPresentation{}, k_now, k_to),
                0.5, 1e-6);
    EXPECT_NEAR(weaponOpenFraction(reloadingAt(0.999999), AgentPresentation{}, k_now, k_to), 1.0,
                1e-4);
}

TEST(WeaponOpenFractionTest, IsNonIncreasingThenNonDecreasingThroughAReloadAndStaysInRange) {
    double previous = 2.0;
    bool opening = false;
    for (int step = 0; step <= 100; ++step) {
        double const f =
            weaponOpenFraction(reloadingAt(step / 100.0), AgentPresentation{}, k_now, k_to);
        EXPECT_GE(f, 0.0);
        EXPECT_LE(f, 1.0);
        if (f > previous + 1e-12) opening = true;
        if (opening) {
            EXPECT_GE(f + 1e-12, previous) << step;
        }
        previous = f;
    }
    EXPECT_TRUE(opening);
}

TEST(WeaponOpenFractionTest, AReloadScalesTheSwitchProgress) {
    PlayerState state = reloadingAt(k_fold_reload_fraction / 2.0);
    AgentPresentation presentation;
    presentation.previous_slot = static_cast<std::uint8_t>(k_from);
    state.live.slots.switched_at = k_now;
    NanosecondI64 const duration = suit::describe(state.spawn.suit_type).slot_switch_duration;
    double const open = (0.75 - k_tube_in_end) / (1.0 - k_tube_in_end);
    EXPECT_NEAR(weaponOpenFraction(state, presentation, k_now + duration * 3 / 4, k_to), open * 0.5,
                1e-6);
}

TEST(WeaponOpenFractionTest, AReloadingHolsteredSlotIsFolded) {
    PlayerState state = reloadingAt(1.0 - (k_fold_reload_fraction / 2.0));
    state.live.slots.current = static_cast<std::uint8_t>(k_from);
    EXPECT_EQ(weaponOpenFraction(state, AgentPresentation{}, k_now, k_to), 0.0);
}

TEST(WeaponOpenFractionTest, AWeaponWithoutAMagazineReloadIgnoresTheReloadTimer) {
    weapon::WeaponType no_reload = weapon::WeaponType::k_none;
    for (std::size_t i = 1; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (magazineReload(type) == 0 * ns &&
            weapon::category(type) == weapon::WeaponCategoryType::k_side_arm) {
            no_reload = type;
            break;
        }
    }
    if (no_reload == weapon::WeaponType::k_none) GTEST_SKIP() << "no side arm without a reload";
    PlayerState state = openState(k_from);
    state.spawn.loadout.weapons[static_cast<std::size_t>(k_from)] = no_reload;
    state.live.slots.magazine_reload_remaining[static_cast<std::size_t>(k_from)] = 500'000'000 * ns;
    EXPECT_EQ(weaponOpenFraction(state, AgentPresentation{}, k_now, k_from), 1.0)
        << weapon::name(no_reload);
}

// --- idleWeaponPose: folded rests ---

TEST(IdleWeaponPoseTest, AnImpalerAtRestUsesItsFoldedEnvelopeForEverySuitAndSize) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const type : k_impalers) {
            PlayerState state = makeState(suit);
            InventorySlot const slot =
                weapon::category(type) == weapon::WeaponCategoryType::k_small
                    ? InventorySlot::k_weapon_2
                : weapon::category(type) == weapon::WeaponCategoryType::k_medium
                    ? InventorySlot::k_weapon_3
                    : InventorySlot::k_weapon_4;
            state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = type;
            state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_melee);
            WeaponBoxPose const pose =
                idleWeaponPose(state, along(state, aimAt(30.0, 10.0)), k_now, slot);
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(type)));
            expectNear(weaponFrameVec(weaponFoldedHalfExtents(type)), pose.half_extents);
            expectOrthonormal(pose);
        }
    }
}

// --- meleeBladePose: the extending blade ---

PlayerState swingingLight() {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.live.melee.swing_yaw = 0;
    return state;
}

Length bladeLength(WeaponBoxPose const& pose) { return pose.half_extents.z * 2.0; }

TEST(MeleeBladePoseTest, StartsAtTheFoldedLengthFromTheHandAlongTheReachPose) {
    PlayerState const state = swingingLight();
    WeaponBoxPose const blade = meleeBladePose(state, 0.0);
    WeaponBoxPose const reach = meleeBladeReachPose(state, 0.0);
    EXPECT_QUANTITY_NEAR(bladeLength(blade), MilliMeterF64{k_melee_folded_length}, k_tol);
    expectNear(reach.center - reach.forward * reach.half_extents.z,
               blade.center - blade.forward * blade.half_extents.z);
    EXPECT_NEAR(dot(blade.forward, reach.forward), 1.0, 1e-12);
    EXPECT_NEAR(dot(blade.right, reach.right), 1.0, 1e-12);
    EXPECT_NEAR(dot(blade.up, reach.up), 1.0, 1e-12);
    EXPECT_QUANTITY_NEAR(blade.half_extents.x, reach.half_extents.x, k_tol);
    EXPECT_QUANTITY_NEAR(blade.half_extents.y, reach.half_extents.y, k_tol);
}

TEST(MeleeBladePoseTest, FromTheExtendFractionOnItIsTheReachPose) {
    PlayerState const state = swingingLight();
    for (double const progress : {k_melee_extend_fraction, 0.5, 1.0}) {
        SCOPED_TRACE(progress);
        expectPoseNear(meleeBladeReachPose(state, progress), meleeBladePose(state, progress));
    }
}

TEST(MeleeBladePoseTest, LengthNeverShrinksAndTheRearStaysOnTheHand) {
    PlayerState const state = swingingLight();
    Length previous = 0.0 * mm;
    for (int step = 0; step <= 40; ++step) {
        double const progress = step / 40.0;
        WeaponBoxPose const blade = meleeBladePose(state, progress);
        WeaponBoxPose const reach = meleeBladeReachPose(state, progress);
        EXPECT_GE(bladeLength(blade) + k_tol, previous) << progress;
        EXPECT_LE(bladeLength(blade), bladeLength(reach) + k_tol) << progress;
        expectNear(reach.center - reach.forward * reach.half_extents.z,
                   blade.center - blade.forward * blade.half_extents.z);
        previous = bladeLength(blade);
    }
}

// --- robot-carried switch paths ---

using CarrierCategory = weapon::WeaponCategoryType;

constexpr std::array<InventorySlot, 4> k_numbered = {
    InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
    InventorySlot::k_weapon_4};

void expectSameBox(WeaponBoxPose const& expected, WeaponBoxPose const& actual, Length tol) {
    EXPECT_QUANTITY_NEAR(expected.center.x, actual.center.x, tol);
    EXPECT_QUANTITY_NEAR(expected.center.y, actual.center.y, tol);
    EXPECT_QUANTITY_NEAR(expected.center.z, actual.center.z, tol);
    EXPECT_NEAR(dot(expected.forward, actual.forward), 1.0, 1e-9);
    EXPECT_NEAR(dot(expected.right, actual.right), 1.0, 1e-9);
    EXPECT_NEAR(dot(expected.up, actual.up), 1.0, 1e-9);
    EXPECT_QUANTITY_NEAR(expected.half_extents.x, actual.half_extents.x, tol);
    EXPECT_QUANTITY_NEAR(expected.half_extents.y, actual.half_extents.y, tol);
    EXPECT_QUANTITY_NEAR(expected.half_extents.z, actual.half_extents.z, tol);
}

// `state` switched from `from` to `to`, `fraction` of the way through the switch (the robot arm's
// draw when either end is robot-carried, else the suit's duration).
PlayerState switching(PlayerState state, InventorySlot from, InventorySlot to, double fraction) {
    state.live.slots.current = static_cast<std::uint8_t>(to);
    auto const robot_carried = [&](InventorySlot slot) {
        CarrierCategory const c =
            carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot);
        return c == CarrierCategory::k_arm || c == CarrierCategory::k_large;
    };
    NanosecondI64 const duration = robot_carried(from) || robot_carried(to)
                                       ? k_robot_arm_draw_duration
                                       : suit::describe(state.spawn.suit_type).slot_switch_duration;
    auto const elapsed =
        static_cast<std::int64_t>(std::llround(static_cast<double>(toNanos(duration)) * fraction));
    state.live.slots.switched_at = k_now - elapsed * ns;
    return state;
}

// The large carrier's gun draws along the large arm's ready path: mid-draw
// it is armReadyPose(state, aim, -1, w, t).gun, and from t = 1 the held pose.
TEST(WeaponBoxPosesTest, ALargeGunDrawsAlongTheLargeArmsReadyPath) {
    PlayerState const base = makeState(suit::SuitType::k_heavy);
    int checked = 0;
    for (InventorySlot const slot : k_numbered) {
        if (carrierClass(base.spawn.suit_type, base.spawn.loadout.weapons, slot) !=
            CarrierCategory::k_large) {
            continue;
        }
        ++checked;
        weapon::WeaponType const w = base.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
        for (double const t : {0.25, 0.5, 0.75, 1.0}) {
            PlayerState const in = switching(base, InventorySlot::k_melee, slot, t);
            AgentPresentation in_presentation;
            in_presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
            WeaponAim const aim = along(in, Vec3<double>{1.0, 0.0, 0.0});
            WeaponBoxPose const expected =
                t < 1.0 ? armReadyPose(in, aim, -1.0, w, slotSwitchProgress(in, k_now)).gun
                        : heldWeaponPose(in, aim);
            std::optional<WeaponBoxPose> const got =
                weaponBoxPoses(in, aim, k_now, {}, in_presentation)[static_cast<std::size_t>(slot)];
            ASSERT_TRUE(got.has_value());
            expectSameBox(expected, *got, k_tol);
        }
    }
    EXPECT_GT(checked, 0) << "the heavy's default loadout carries a large gun";
}

// --- the trigger box in weaponPartPoses, triggerGripPoint ---

std::vector<weapon::WeaponType> everyWeaponType() {
    std::vector<weapon::WeaponType> types;
    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        types.push_back(static_cast<weapon::WeaponType>(i));
    }
    return types;
}

TEST(WeaponPartPosesTriggerTest, CountIsThePartsOrOneBoxPlusOneForAnEngagedTriggerOrRail) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        bool const underside =
            weaponTriggerBox(type, weapon::describe(type).category).has_value() ||
            weaponRail(type, weapon::describe(type).category).has_value();
        bool const magazine = weaponMagazineBox(type, weapon::describe(type).category).has_value();
        std::size_t const expected = std::max<std::size_t>(1, weaponParts(type).size()) +
                                     (underside ? 1 : 0) + (magazine ? 1 : 0);
        for (double const fold : {0.0, 1.0}) {
            WeaponPartPoses const posed = weaponPartPoses(tiltedEnvelope(type), type, 0.4, fold,
                                                          0.0, weapon::describe(type).category);
            EXPECT_EQ(posed.count, expected) << weapon::name(type);
            EXPECT_LE(posed.count, k_weapon_part_max + 2) << weapon::name(type);
        }
    }
}

// The trigger is the last part, or the last but one when the seated magazine follows it: a box of
// the trigger's half extents, on the envelope's axes, at the trigger offset in the envelope's
// frame, and exactly at triggerGripPoint.
TEST(WeaponPartPosesTriggerTest, TheLastPartIsTheTriggerPosedThroughTheEnvelopesAxes) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        std::optional<WeaponPart> const trigger =
            weaponTriggerBox(type, weapon::describe(type).category);
        if (!trigger.has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const posed =
            weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        std::size_t const trailing =
            weaponMagazineBox(type, weapon::describe(type).category).has_value() ? 2 : 1;
        ASSERT_GE(posed.count, 1u + trailing);
        WeaponPartPose const& last = posed.parts[posed.count - trailing];
        EXPECT_EQ(last.shape, WeaponPartShape::k_box);
        Vec3<Length> const o = weaponFrameVec(trigger->offset);
        WeaponBoxPose const expected{
            envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z,
            envelope.forward, envelope.right, envelope.up,
            weaponFrameVec(k_weapon_trigger_half_extents)};
        expectPoseNear(expected, last.pose);
        expectNear(triggerGripPoint(envelope, type), last.pose.center);
    }
}

// --- the light pistol's seated magazine and dark parts ---

void expectSamePartPose(WeaponPartPose const& a, WeaponPartPose const& b);  // defined below

// `part` placed in `envelope`'s frame on its axes, as weaponPartPoses places the underside boxes.
WeaponBoxPose placedOnAxes(WeaponBoxPose const& envelope, WeaponPart const& part) {
    Vec3<Length> const o = weaponFrameVec(part.offset);
    return WeaponBoxPose{
        envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z,
        envelope.forward, envelope.right, envelope.up, weaponFrameVec(part.half_extents)};
}

TEST(WeaponPartPosesMagazineTest, LightPistolHandHeldEndsInItsTriggerThenItsMagazineAtEveryMotion) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    WeaponBoxPose const envelope = tiltedEnvelope(w);
    for (weapon::WeaponCategoryType const carrier :
         {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
          weapon::WeaponCategoryType::k_medium}) {
        std::optional<WeaponPart> const trigger = weaponTriggerBox(w, carrier);
        std::optional<WeaponPart> const magazine = weaponMagazineBox(w, carrier);
        ASSERT_TRUE(trigger.has_value());
        ASSERT_TRUE(magazine.has_value());
        for (double const spin : {0.0, 1.3}) {
            for (double const fold : {0.0, 1.0}) {
                for (double const brk : {0.0, 0.4}) {
                    WeaponPartPoses const posed =
                        weaponPartPoses(envelope, w, spin, fold, brk, carrier);
                    ASSERT_EQ(posed.count, weaponParts(w).size() + 2);
                    WeaponPartPose const& t = posed.parts[posed.count - 2];
                    WeaponPartPose const& m = posed.parts[posed.count - 1];
                    EXPECT_EQ(t.shape, WeaponPartShape::k_box);
                    EXPECT_EQ(m.shape, WeaponPartShape::k_box);
                    expectPoseNear(placedOnAxes(envelope, *trigger), t.pose);
                    expectPoseNear(placedOnAxes(envelope, *magazine), m.pose);
                }
            }
        }
    }
}

TEST(WeaponPartPosesMagazineTest, LightPistolOnTheArmEndsInItsRailWithoutAMagazine) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    ASSERT_TRUE(weaponRail(w, weapon::WeaponCategoryType::k_arm).has_value());
    WeaponPartPoses const posed =
        weaponPartPoses(tiltedEnvelope(w), w, 0.0, 0.0, 0.0, weapon::WeaponCategoryType::k_arm);
    EXPECT_EQ(posed.count, weaponParts(w).size() + 1);
}

TEST(WeaponPartPosesMagazineTest, EachPosedPartCarriesItsDarkFlagAndTheUndersidePartsAreNotDark) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        for (weapon::WeaponCategoryType const carrier :
             {weapon::describe(type).category, weapon::WeaponCategoryType::k_arm}) {
            WeaponPartPoses const posed =
                weaponPartPoses(tiltedEnvelope(type), type, 0.0, 0.0, 0.0, carrier);
            std::span<WeaponPart const> const table = weaponParts(type);
            for (std::size_t i = 0; i < posed.count; ++i) {
                bool const expected = i < table.size() && table[i].dark;
                EXPECT_EQ(posed.parts[i].dark, expected) << weapon::name(type) << " part " << i;
            }
        }
    }
}

TEST(WeaponPartPosesMagazineTest, HandHeldAndArmDifferOnlyInTheTrailingUndersideParts) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    WeaponBoxPose const envelope = tiltedEnvelope(w);
    WeaponPartPoses const hand =
        weaponPartPoses(envelope, w, 0.0, 0.0, 0.0, weapon::WeaponCategoryType::k_side_arm);
    WeaponPartPoses const arm =
        weaponPartPoses(envelope, w, 0.0, 0.0, 0.0, weapon::WeaponCategoryType::k_arm);
    std::size_t const n = weaponParts(w).size();
    ASSERT_GE(hand.count, n);
    ASSERT_GE(arm.count, n);
    for (std::size_t k = 0; k < n; ++k) expectSamePartPose(hand.parts[k], arm.parts[k]);
}

TEST(WithoutSeatedReloadPartTest, DropsExactlyTheLightPistolsMagazineOnAHandHeldCarrier) {
    weapon::WeaponType const w = weapon::WeaponType::k_pistol;
    for (weapon::WeaponCategoryType const carrier :
         {weapon::WeaponCategoryType::k_side_arm, weapon::WeaponCategoryType::k_small,
          weapon::WeaponCategoryType::k_medium}) {
        WeaponPartPoses const posed = weaponPartPoses(tiltedEnvelope(w), w, 0.0, 0.0, 0.0, carrier);
        WeaponPartPoses const without = withoutSeatedReloadPart(posed, w, carrier);
        ASSERT_EQ(without.count, posed.count - 1);
        for (std::size_t k = 0; k < without.count; ++k) {
            expectSamePartPose(posed.parts[k], without.parts[k]);
            EXPECT_EQ(posed.parts[k].dark, without.parts[k].dark);
        }
    }
}

TEST(WithoutSeatedReloadPartTest, LeavesEveryOtherGunAndCarrierUnchanged) {
    std::array<std::pair<weapon::WeaponType, weapon::WeaponCategoryType>, 2> const cases = {{
        {weapon::WeaponType::k_pistol, weapon::WeaponCategoryType::k_arm},
        {weapon::WeaponType::k_chaingun_m,
         weapon::describe(weapon::WeaponType::k_chaingun_m).category},
    }};
    for (auto const& [w, carrier] : cases) {
        WeaponPartPoses const posed = weaponPartPoses(tiltedEnvelope(w), w, 0.3, 0.0, 0.0, carrier);
        WeaponPartPoses const without = withoutSeatedReloadPart(posed, w, carrier);
        ASSERT_EQ(without.count, posed.count) << weapon::name(w);
        for (std::size_t k = 0; k < posed.count; ++k) {
            expectSamePartPose(posed.parts[k], without.parts[k]);
        }
    }
}

TEST(WithoutSeatedReloadPartTest, TheRevolverLosesItsDrumAndChambersAndKeepsTheRestInOrder) {
    weapon::WeaponType const w = weapon::WeaponType::k_revolver;
    weapon::WeaponCategoryType const carrier = weapon::WeaponCategoryType::k_side_arm;
    WeaponPartPoses const posed = weaponPartPoses(tiltedEnvelope(w), w, 0.0, 0.0, 0.0, carrier);
    WeaponPartPoses const without = withoutSeatedReloadPart(posed, w, carrier);
    ASSERT_EQ(without.count, posed.count - 7);
    for (std::size_t k = 0; k < 5; ++k) expectSamePartPose(posed.parts[k], without.parts[k]);
    for (std::size_t k = 5; k < without.count; ++k) {
        expectSamePartPose(posed.parts[k + 7], without.parts[k]);
    }
}

// Lowest point of a box posed on `env`'s axes, along `env.up`.
Length lowestAlongUp(WeaponPartPose const& part, WeaponBoxPose const& env) {
    return dot(part.pose.center - env.center, env.up) - part.pose.half_extents.y;
}

// Smoke: a light suit holding the light pistol and a medium suit holding the revolver, posed
// through weaponBoxPoses and drawnWeaponParts as the renderers do. The gun's own parts lie inside
// the envelope; the pistol's magazine sticks out below its trigger box; the revolver's chambers lie
// within its drum.
TEST(SideArmSmokeTest, LightPistolAndRevolverModelsSitInTheirEnvelopesWhenHeld) {
    for (auto const& [suit, w] :
         {std::pair{suit::SuitType::k_light, weapon::WeaponType::k_pistol},
          std::pair{suit::SuitType::k_medium, weapon::WeaponType::k_revolver}}) {
        SCOPED_TRACE(weapon::name(w));
        PlayerState state = makeState(suit);
        auto const slot = static_cast<std::size_t>(InventorySlot::k_weapon_1);
        state.spawn.loadout.weapons[slot] = w;
        state.live.slots.current = slot;
        WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
        auto const boxes = weaponBoxPoses(state, aim, k_now);
        ASSERT_TRUE(boxes[slot].has_value());
        WeaponBoxPose const& env = *boxes[slot];
        weapon::WeaponCategoryType const carrier = weapon::describe(w).category;
        WeaponPartPoses const posed = drawnWeaponParts(env, w, 0.0, 0.0, 0.0, carrier);
        std::size_t const n = weaponParts(w).size();
        ASSERT_GE(posed.count, n + 1);
        for (std::size_t i = 0; i < n; ++i) {
            WeaponPartPose const& p = posed.parts[i];
            Vec3<Length> const d = p.pose.center - env.center;
            EXPECT_LE(abs(dot(d, env.right)) + p.pose.half_extents.x, env.half_extents.x + k_tol)
                << i;
            EXPECT_LE(abs(dot(d, env.up)) + p.pose.half_extents.y, env.half_extents.y + k_tol) << i;
            EXPECT_LE(abs(dot(d, env.forward)) + p.pose.half_extents.z, env.half_extents.z + k_tol)
                << i;
        }
        if (w == weapon::WeaponType::k_pistol) {
            ASSERT_EQ(posed.count, n + 2);
            EXPECT_LT(lowestAlongUp(posed.parts[n + 1], env), lowestAlongUp(posed.parts[n], env));
            continue;
        }
        std::optional<WeaponPartPose> drum;
        for (std::size_t i = 0; i < n; ++i) {
            if (posed.parts[i].shape == WeaponPartShape::k_cylinder && !posed.parts[i].dark) {
                drum = posed.parts[i];
            }
        }
        ASSERT_TRUE(drum.has_value());
        int chambers = 0;
        for (std::size_t i = 0; i < n; ++i) {
            WeaponPartPose const& c = posed.parts[i];
            Vec3<Length> const d = c.pose.center - drum->pose.center;
            if (!c.dark || abs(dot(d, env.forward)) > k_tol) continue;
            ++chambers;
            Vec3<Length> const radial = d - env.forward * dot(d, env.forward);
            EXPECT_LE(magnitude(radial) + c.pose.half_extents.x, drum->pose.half_extents.x + k_tol)
                << i;
        }
        EXPECT_EQ(chambers, 6);
    }
}

TEST(WeaponPartPosesTriggerTest, SpinAndFoldNeverMoveTheTrigger) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        if (!weaponTriggerBox(type, weapon::describe(type).category).has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const rest =
            weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        for (double const spin : {0.9, 2.5}) {
            for (double const fold : {0.0, 0.5, 1.0}) {
                WeaponPartPoses const moved = weaponPartPoses(envelope, type, spin, fold, 0.0,
                                                              weapon::describe(type).category);
                ASSERT_EQ(moved.count, rest.count);
                expectPoseNear(rest.parts[rest.count - 1].pose, moved.parts[moved.count - 1].pose);
            }
        }
    }
}

TEST(WeaponPartPosesTriggerTest, TheTriggerDoesNotReadTheEnvelopesHalfExtents) {
    weapon::WeaponType const type = weapon::WeaponType::k_disc_launcher_m;
    WeaponBoxPose const envelope = tiltedEnvelope(type);
    WeaponBoxPose stretched = envelope;
    stretched.half_extents = stretched.half_extents * 2.0;
    WeaponPartPoses const a =
        weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
    WeaponPartPoses const b =
        weaponPartPoses(stretched, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
    expectPoseNear(a.parts[a.count - 1].pose, b.parts[b.count - 1].pose);
}

// --- the rail in weaponPartPoses ---

TEST(WeaponPartPosesRailTest, EveryLargeWeaponEndsInItsRailPosedThroughTheEnvelopesAxes) {
    int checked = 0;
    for (weapon::WeaponType const type : everyWeaponType()) {
        std::optional<WeaponPart> const rail = weaponRail(type, weapon::describe(type).category);
        if (!rail.has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        ++checked;
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const posed =
            weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        ASSERT_GE(posed.count, 2u);
        WeaponPartPose const& last = posed.parts[posed.count - 1];
        EXPECT_EQ(last.shape, WeaponPartShape::k_box);
        Vec3<Length> const o = weaponFrameVec(rail->offset);
        WeaponBoxPose const expected{
            envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z,
            envelope.forward, envelope.right, envelope.up, weaponFrameVec(rail->half_extents)};
        expectPoseNear(expected, last.pose);
    }
    EXPECT_GT(checked, 0);
}

TEST(WeaponPartPosesRailTest, SpinFoldAndBreakNeverMoveTheRail) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        if (!weaponRail(type, weapon::describe(type).category).has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponPartPoses const rest =
            weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        for (double const spin : {0.9, 2.5}) {
            for (double const fold : {0.0, 0.5, 1.0}) {
                for (double const brk : {0.0, 0.6}) {
                    WeaponPartPoses const moved = weaponPartPoses(envelope, type, spin, fold, brk,
                                                                  weapon::describe(type).category);
                    ASSERT_EQ(moved.count, rest.count);
                    expectPoseNear(rest.parts[rest.count - 1].pose,
                                   moved.parts[moved.count - 1].pose);
                }
            }
        }
    }
}

TEST(WeaponPartPosesRailTest, TheRailDoesNotReadTheEnvelopesHalfExtents) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        if (!weaponRail(type, weapon::describe(type).category).has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        WeaponBoxPose const envelope = tiltedEnvelope(type);
        WeaponBoxPose stretched = envelope;
        stretched.half_extents = stretched.half_extents * 2.0;
        WeaponPartPoses const a =
            weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        WeaponPartPoses const b =
            weaponPartPoses(stretched, type, 0.0, 0.0, 0.0, weapon::describe(type).category);
        expectPoseNear(a.parts[a.count - 1].pose, b.parts[b.count - 1].pose);
    }
}

TEST(TriggerGripPointTest, MovesWithTheBoxUnderTranslation) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_impaler_m}) {
        WeaponBoxPose const box = tiltedEnvelope(type);
        WeaponBoxPose moved = box;
        Vec3<Length> const shift{-250.0 * mm, 75.0 * mm, 410.0 * mm};
        moved.center = box.center + shift;
        expectNear(triggerGripPoint(box, type) + shift, triggerGripPoint(moved, type));
    }
}

// Rotating the box about its centre rotates the grip point's offset from the centre the same way:
// its components along the box's own axes are unchanged.
TEST(TriggerGripPointTest, KeepsItsOffsetInTheBoxFrameUnderRotation) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_shotgun, weapon::WeaponType::k_grenade_launcher_m,
          weapon::WeaponType::k_impaler_ex_s}) {
        WeaponBoxPose const tilted = tiltedEnvelope(type);
        WeaponBoxPose const level =
            makeAxisAlignedPose(tilted.center, Vec3<double>{0.0, 1.0, 0.0},
                                Vec3<double>{1.0, 0.0, 0.0}, tilted.half_extents);
        for (WeaponBoxPose const& box : {tilted, level}) {
            Vec3<Length> const d = triggerGripPoint(box, type) - box.center;
            Vec3<Length> const o =
                weaponFrameVec(weaponTriggerBox(type, weapon::describe(type).category)->offset);
            EXPECT_QUANTITY_NEAR(o.x, dot(d, box.right), 1e-6 * mm) << weapon::name(type);
            EXPECT_QUANTITY_NEAR(o.y, dot(d, box.up), 1e-6 * mm) << weapon::name(type);
            EXPECT_QUANTITY_NEAR(o.z, dot(d, box.forward), 1e-6 * mm) << weapon::name(type);
        }
    }
}

// fistGripPoint's \brief: the point `hand_radius` below the grip box's bottom face, straight under
// the trigger box's centre.
TEST(FistGripPointTest, IsHandRadiusBelowTheGripsBottomFaceUnderTheTrigger) {
    for (weapon::WeaponType const type : everyWeaponType()) {
        std::optional<WeaponPart> const trigger =
            weaponTriggerBox(type, weapon::describe(type).category);
        if (!trigger.has_value()) continue;
        WeaponBoxPose const box = tiltedEnvelope(type);
        Vec3<Length> const o = weaponFrameVec(trigger->offset);
        Vec3<Length> const g = weaponFrameVec(weaponGripHalfExtents(type));
        for (Length const hand : {55.0 * mm, 70.0 * mm}) {
            Vec3<Length> const d = fistGripPoint(box, type, hand) - box.center;
            EXPECT_QUANTITY_NEAR(-g.y, dot(d, box.up) + hand, k_tol) << weapon::name(type);
            EXPECT_QUANTITY_NEAR(o.x, dot(d, box.right), k_tol) << weapon::name(type);
            EXPECT_QUANTITY_NEAR(o.z, dot(d, box.forward), k_tol) << weapon::name(type);
            Vec3<Length> const below = triggerGripPoint(box, type) - fistGripPoint(box, type, hand);
            EXPECT_GT(dot(below, box.up), 0.0 * mm) << "the point is under the trigger";
        }
    }
}

TEST(FistGripPointTest, MovesWithTheBoxUnderTranslation) {
    weapon::WeaponType const type = weapon::WeaponType::k_shotgun;
    WeaponBoxPose const box = tiltedEnvelope(type);
    WeaponBoxPose moved = box;
    Vec3<Length> const shift{120.0 * mm, -40.0 * mm, 300.0 * mm};
    moved.center = box.center + shift;
    expectNear(fistGripPoint(box, type, 60.0 * mm) + shift, fistGripPoint(moved, type, 60.0 * mm));
}

// Putting the large gun away is its ready path backwards: armReadyPose(state, aim, -1, w, 1 -
// t_out).gun.
TEST(WeaponBoxPosesTest, ALargeGunPutAwayIsItsReadyPathBackwards) {
    PlayerState const base = makeState(suit::SuitType::k_heavy);
    int checked = 0;
    for (InventorySlot const slot : k_numbered) {
        if (carrierClass(base.spawn.suit_type, base.spawn.loadout.weapons, slot) !=
            CarrierCategory::k_large) {
            continue;
        }
        weapon::WeaponType const w = base.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
        for (double const t : {0.25, 0.5, 0.75}) {
            PlayerState const out = switching(base, slot, InventorySlot::k_melee, t);
            AgentPresentation out_presentation;
            out_presentation.previous_slot = static_cast<std::uint8_t>(slot);
            WeaponAim const aim = along(out, Vec3<double>{1.0, 0.0, 0.0});
            WeaponBoxPose const expected =
                armReadyPose(out, aim, -1.0, w,
                             1.0 - slotStowProgress(out, out_presentation, k_now))
                    .gun;
            std::optional<WeaponBoxPose> const got = weaponBoxPoses(
                out, aim, k_now, {}, out_presentation)[static_cast<std::size_t>(slot)];
            ASSERT_TRUE(got.has_value());
            expectSameBox(expected, *got, k_tol);
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// --- side arm models ---

TEST(WeaponPartPosesTest, BallLauncherIsOneCylinderWithItsHalfExtentsThenTheTriggerBoxLast) {
    weapon::WeaponType const w = weapon::WeaponType::k_ball_launcher;
    WeaponBoxPose const envelope{Vec3<Length>{100.0 * mm, 200.0 * mm, 300.0 * mm},
                                 Vec3<double>{1.0, 0.0, 0.0}, Vec3<double>{0.0, -1.0, 0.0},
                                 Vec3<double>{0.0, 0.0, 1.0},
                                 weaponFrameVec(weaponBoxHalfExtents(w))};
    WeaponPartPoses const posed =
        weaponPartPoses(envelope, w, 0.0, 0.0, 0.0, weapon::describe(w).category);
    ASSERT_EQ(posed.count, 2U);
    WeaponPartPose const& body = posed.parts[0];
    EXPECT_EQ(body.shape, WeaponPartShape::k_cylinder);
    Vec3<Length> const expected = weaponFrameVec(weaponParts(w)[0].half_extents);
    EXPECT_QUANTITY_NEAR(body.pose.half_extents.x, expected.x, k_tol);
    EXPECT_QUANTITY_NEAR(body.pose.half_extents.y, expected.y, k_tol);
    EXPECT_QUANTITY_NEAR(body.pose.half_extents.z, expected.z, k_tol);
    EXPECT_NEAR(dot(body.pose.forward, envelope.forward), 1.0, 1e-9);
    WeaponPartPose const& trigger = posed.parts[1];
    EXPECT_EQ(trigger.shape, WeaponPartShape::k_box);
    Vec3<Length> const trigger_half = weaponFrameVec(k_weapon_trigger_half_extents);
    EXPECT_QUANTITY_NEAR(trigger.pose.half_extents.x, trigger_half.x, k_tol);
    EXPECT_QUANTITY_NEAR(trigger.pose.half_extents.y, trigger_half.y, k_tol);
    EXPECT_QUANTITY_NEAR(trigger.pose.half_extents.z, trigger_half.z, k_tol);
}

// Smoke: a light suit holding each side arm at level aim, posed through the entry points both
// renderers use. Every part's centre lies within the drawn envelope, and the trigger box and the
// seated magazine (the trailing underside parts) hang below the envelope's centre.
TEST(SideArmSmokeTest, LightSuitHoldsEverySideArmWithPartsInsideAndTheTriggerBelow) {
    for (weapon::WeaponType const w :
         {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
          weapon::WeaponType::k_thumper, weapon::WeaponType::k_ball_launcher}) {
        PlayerState state = makeState(suit::SuitType::k_light);
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
        state.live.slots.current = static_cast<std::size_t>(InventorySlot::k_weapon_1);
        WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
        auto const boxes = weaponBoxPoses(state, aim, k_now);
        std::optional<WeaponBoxPose> const& env =
            boxes[static_cast<std::size_t>(InventorySlot::k_weapon_1)];
        ASSERT_TRUE(env.has_value()) << weapon::name(w);
        WeaponPartPoses const posed =
            weaponPartPoses(*env, w, 0.0, 0.0, 0.0, weapon::describe(w).category);
        ASSERT_TRUE(weaponTriggerBox(w, weapon::describe(w).category).has_value())
            << weapon::name(w);
        std::size_t const trailing =
            weaponMagazineBox(w, weapon::describe(w).category).has_value() ? 2 : 1;
        ASSERT_GE(posed.count, 1U + trailing) << weapon::name(w);
        for (std::size_t i = 0; i + trailing < posed.count; ++i) {
            Vec3<Length> const d = posed.parts[i].pose.center - env->center;
            EXPECT_LE(abs(dot(d, env->right)), env->half_extents.x + k_tol) << weapon::name(w);
            EXPECT_LE(abs(dot(d, env->up)), env->half_extents.y + k_tol) << weapon::name(w);
            EXPECT_LE(abs(dot(d, env->forward)), env->half_extents.z + k_tol) << weapon::name(w);
        }
        for (std::size_t i = posed.count - trailing; i < posed.count; ++i) {
            Vec3<Length> const t = posed.parts[i].pose.center - env->center;
            EXPECT_LT(dot(t, env->up), 0.0 * mm) << weapon::name(w);
        }
    }
}

// --- weaponPartPoses on a robot carrier ---

WeaponBoxPose tiltedEnvelope(Vec3<Length> const& half_extents) {
    Vec3<double> const forward = normalized(Vec3<double>{0.6, 0.0, 0.8});
    Vec3<double> const right{0.0, -1.0, 0.0};
    return WeaponBoxPose{Vec3<Length>{40.0 * mm, -120.0 * mm, 900.0 * mm}, forward, right,
                         cross(right, forward), half_extents};
}

void expectSamePartPose(WeaponPartPose const& a, WeaponPartPose const& b) {
    EXPECT_EQ(a.shape, b.shape);
    EXPECT_LT(magnitude(a.pose.center - b.pose.center).numerical_value_in(mm), 1e-9);
    EXPECT_LT(magnitude(a.pose.forward - b.pose.forward), 1e-12);
    EXPECT_LT(magnitude(a.pose.right - b.pose.right), 1e-12);
    EXPECT_LT(magnitude(a.pose.up - b.pose.up), 1e-12);
    EXPECT_LT(magnitude(a.pose.half_extents - b.pose.half_extents).numerical_value_in(mm), 1e-9);
}

TEST(WeaponPartPosesCarrierTest, TheGrappleOnTheArmIsTheLauncherEnvelopePlusItsRail) {
    WeaponBoxPose const envelope = tiltedEnvelope(weaponFrameVec(k_grapple_launcher_half_extents));
    WeaponPartPoses const result = weaponPartPoses(envelope, weapon::WeaponType::k_grapple, 0.0,
                                                   0.0, 0.0, weapon::WeaponCategoryType::k_arm);
    ASSERT_EQ(result.count, 2u);
    expectSamePartPose(WeaponPartPose{WeaponPartShape::k_box, envelope}, result.parts[0]);
    WeaponPart const rail =
        *weaponRail(weapon::WeaponType::k_grapple, weapon::WeaponCategoryType::k_arm);
    Vec3<Length> const o = weaponFrameVec(rail.offset);
    WeaponBoxPose const expected{
        envelope.center + envelope.right * o.x + envelope.up * o.y + envelope.forward * o.z,
        envelope.forward, envelope.right, envelope.up, weaponFrameVec(rail.half_extents)};
    expectSamePartPose(WeaponPartPose{WeaponPartShape::k_box, expected}, result.parts[1]);
}

// A hand-held gun on its own carrier and on the arm: the same parts but the trailing underside
// ones, which are the trigger box (then the seated magazine, when the gun has one) on the one and
// the rail on the other.
TEST(WeaponPartPosesCarrierTest, TheSameGunOnTwoCarriersDiffersOnlyInTheLastPart) {
    int checked = 0;
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        if (!weaponTriggerBox(type, weapon::WeaponCategoryType::k_side_arm).has_value()) continue;
        SCOPED_TRACE(std::string(weapon::name(type)));
        WeaponBoxPose const envelope = tiltedEnvelope(weaponFrameVec(weaponBoxHalfExtents(type)));
        WeaponPartPoses const hand =
            weaponPartPoses(envelope, type, 0.3, 0.0, 0.0, weapon::WeaponCategoryType::k_side_arm);
        WeaponPartPoses const arm =
            weaponPartPoses(envelope, type, 0.3, 0.0, 0.0, weapon::WeaponCategoryType::k_arm);
        std::size_t const magazine =
            weaponMagazineBox(type, weapon::WeaponCategoryType::k_side_arm).has_value() ? 1 : 0;
        ASSERT_FALSE(weaponMagazineBox(type, weapon::WeaponCategoryType::k_arm).has_value());
        ASSERT_EQ(hand.count, arm.count + magazine);
        ASSERT_GE(arm.count, 2u);
        for (std::size_t k = 0; k + 1 < arm.count; ++k)
            expectSamePartPose(hand.parts[k], arm.parts[k]);
        WeaponPart const rail = *weaponRail(type, weapon::WeaponCategoryType::k_arm);
        EXPECT_LT(magnitude(arm.parts[arm.count - 1].pose.half_extents -
                            weaponFrameVec(rail.half_extents))
                      .numerical_value_in(mm),
                  1e-9);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(WeaponPartPosesCarrierTest, CountIsThePartsPlusOneWhenTriggerOrRailIsEngaged) {
    for (std::size_t i = 0; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const type = static_cast<weapon::WeaponType>(i);
        WeaponBoxPose const envelope = tiltedEnvelope(weaponFrameVec(weaponBoxHalfExtents(type)));
        for (std::size_t c = 0; c < static_cast<std::size_t>(weapon::WeaponCategoryType::k_count);
             ++c) {
            auto const carrier = static_cast<weapon::WeaponCategoryType>(c);
            bool const engaged = weaponTriggerBox(type, carrier).has_value() ||
                                 weaponRail(type, carrier).has_value();
            bool const magazine = weaponMagazineBox(type, carrier).has_value();
            std::size_t const expected = std::max<std::size_t>(1, weaponParts(type).size()) +
                                         (engaged ? 1 : 0) + (magazine ? 1 : 0);
            EXPECT_EQ(weaponPartPoses(envelope, type, 0.0, 0.0, 0.0, carrier).count, expected)
                << weapon::name(type) << " on " << c;
        }
    }
}

// --- the side arm on its link ---

// `carrierState(suit)` with the side arm (`k_weapon_1`) drawn from `from` at progress `t` (the
// side arm current, its own draw duration), or with `put_away` put away to `from` at stow progress
// `t` (`from` current, the suit's stow duration).
struct SidearmSwitch {
    PlayerState state;
    AgentPresentation presentation;
};

SidearmSwitch sidearmSwitch(suit::SuitType suit, InventorySlot from, double t, bool put_away) {
    SidearmSwitch s{carrierState(suit), {}};
    InventorySlot const side = InventorySlot::k_weapon_1;
    InventorySlot const current = put_away ? from : side;
    s.state.live.slots.current = static_cast<std::uint8_t>(current);
    s.presentation.previous_slot = static_cast<std::uint8_t>(put_away ? side : from);
    NanosecondI64 const d = put_away
                                ? suit::describe(suit).slot_switch_duration
                                : slotSwitchDuration(suit, s.state.spawn.loadout.weapons, current);
    s.state.live.slots.switched_at = k_now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
    return s;
}

bool hasSidearm(suit::SuitType suit) { return sidearmSlot(carrierState(suit)).has_value(); }

TEST(SidearmSlotTest, IsTheSideArmCarriersSlotAndNulloptWithoutOne) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = carrierState(suit);
        if (state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] ==
            weapon::WeaponType::k_none) {
            continue;
        }
        EXPECT_EQ(sidearmSlot(state), InventorySlot::k_weapon_1) << suit::name(suit);
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
            weapon::WeaponType::k_none;
        EXPECT_FALSE(sidearmSlot(state).has_value()) << suit::name(suit);
        EXPECT_FALSE(sidearmHandShare(state, {}, k_now).has_value()) << suit::name(suit);
        ++checked;
    }
    EXPECT_GT(checked, 0);
}

TEST(SidearmHandShareTest, IsZeroWhileAnotherSlotIsSettledAndOneWhenTheSideArmIsSettled) {
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        PlayerState state = carrierState(suit);
        for (InventorySlot const other : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            state.live.slots.current = static_cast<std::uint8_t>(other);
            AgentPresentation presentation;
            presentation.previous_slot = static_cast<std::uint8_t>(other);
            std::optional<double> const hs = sidearmHandShare(state, presentation, k_now);
            ASSERT_TRUE(hs.has_value());
            EXPECT_EQ(*hs, 0.0) << suit::name(suit);
        }
        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        AgentPresentation presentation;
        presentation.previous_slot = state.live.slots.current;
        std::optional<double> const hs = sidearmHandShare(state, presentation, k_now);
        ASSERT_TRUE(hs.has_value());
        EXPECT_EQ(*hs, 1.0) << suit::name(suit);
    }
}

TEST(SidearmHandShareTest, FollowsTheDrawAndPutAwaySchedules) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (double const t : {0.0, 0.25, 0.5, 0.6, 0.85, 0.95}) {
            SidearmSwitch const draw = sidearmSwitch(suit, InventorySlot::k_melee, t, false);
            double const td = slotSwitchProgress(draw.state, k_now);
            ASSERT_LT(td, 1.0);
            std::optional<double> const a = sidearmHandShare(draw.state, draw.presentation, k_now);
            ASSERT_TRUE(a.has_value());
            EXPECT_EQ(*a, sidearmDrawHandShare(td)) << suit::name(suit) << " draw " << t;

            SidearmSwitch const away = sidearmSwitch(suit, InventorySlot::k_melee, t, true);
            double const ts = slotStowProgress(away.state, away.presentation, k_now);
            ASSERT_LT(ts, 1.0);
            std::optional<double> const b = sidearmHandShare(away.state, away.presentation, k_now);
            ASSERT_TRUE(b.has_value());
            EXPECT_EQ(*b, sidearmPutAwayHandShare(ts)) << suit::name(suit) << " put-away " << t;
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

void expectSameBox(WeaponBoxPose const& want, WeaponBoxPose const& got) {
    expectNear(want.center, got.center);
    EXPECT_NEAR(dot(want.forward, got.forward), 1.0, 1e-9);
    EXPECT_NEAR(dot(want.up, got.up), 1.0, 1e-9);
}

// The side arm's box rides its link about the pin at the schedule's hand share while it is drawn
// or put away, is the held pose once drawn and its rest once put away.
TEST(WeaponBoxPosesTest, TheSideArmRidesItsLinkThroughTheDrawAndThePutAway) {
    int checked = 0;
    auto const side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (InventorySlot const from : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            for (bool const put_away : {false, true}) {
                for (double const t : {0.0, 0.3, 0.5, 0.7, 0.85, 0.95, 1.0}) {
                    SidearmSwitch const s = sidearmSwitch(suit, from, t, put_away);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " from " +
                                 std::to_string(static_cast<int>(from)) +
                                 (put_away ? " put-away " : " draw ") + std::to_string(t));
                    WeaponAim const aim = along(s.state, aimAt(0.0, 10.0));
                    std::optional<WeaponBoxPose> const box =
                        weaponBoxPoses(s.state, aim, k_now, {}, s.presentation)[side];
                    ASSERT_TRUE(box.has_value());
                    HumanArmPose const right =
                        humanArmPoses(s.state, aim, k_now, {}, s.presentation).right;
                    weapon::WeaponType const w = s.state.spawn.loadout.weapons[side];
                    double const p = put_away ? slotStowProgress(s.state, s.presentation, k_now)
                                              : slotSwitchProgress(s.state, k_now);
                    if (p >= 1.0) {
                        expectSameBox(
                            put_away ? idleWeaponPose(s.state, aim, k_now,
                                                      InventorySlot::k_weapon_1, {}, s.presentation)
                                     : heldWeaponPose(s.state, aim),
                            *box);
                    } else {
                        double const share =
                            put_away ? sidearmPutAwayHandShare(p) : sidearmDrawHandShare(p);
                        BoneFrame const forearm = forearmBone(
                            torsoSkeletonPose(s.state, aim.frame, {}), right, BodySide::k_right);
                        expectSameBox(sidearmSnapPose(suit, w, forearm, right, share).gun, *box);
                    }
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The right hand opens by the schedule's share during the side-arm draw and put-away; the left arm
// never opens, and the right arm once settled has share 0.
TEST(HumanArmPosesTest, TheRightHandsOpenShareFollowsTheSideArmSchedules) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (InventorySlot const from : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            bool const tube = tubeSlotOf(carrierState(suit), from).has_value();
            for (bool const put_away : {false, true}) {
                for (double const t : {0.0, 0.05, 0.2, 0.5, 0.7, 0.9, 0.97, 1.0}) {
                    SidearmSwitch const s = sidearmSwitch(suit, from, t, put_away);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " from " +
                                 std::to_string(static_cast<int>(from)) +
                                 (put_away ? " put-away " : " draw ") + std::to_string(t));
                    HumanArmPoses const arms = humanArmPoses(
                        s.state, along(s.state, aimAt(0.0, 0.0)), k_now, {}, s.presentation);
                    EXPECT_EQ(arms.left.open_share, 0.0);
                    double const p = put_away ? slotStowProgress(s.state, s.presentation, k_now)
                                              : slotSwitchProgress(s.state, k_now);
                    double const want = p >= 1.0 ? 0.0
                                        : put_away
                                            ? sidearmPutAwayOpenShare(p, tube ? k_tube_in_end : 1.0)
                                            : sidearmDrawOpenShare(p);
                    EXPECT_NEAR(arms.right.open_share, want, 1e-12);
                    EXPECT_GE(arms.right.open_share, 0.0);
                    EXPECT_LE(arms.right.open_share, 1.0);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(HumanArmPosesTest, NoHandOpensOutsideASideArmSwitch) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = carrierState(suit);
        for (InventorySlot const to :
             {InventorySlot::k_melee, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
            if (state.spawn.loadout.weapons[static_cast<std::size_t>(to)] ==
                weapon::WeaponType::k_none) {
                continue;
            }
            NanosecondI64 const d = slotSwitchDuration(suit, state.spawn.loadout.weapons, to);
            for (double const t : {0.0, 0.5, 1.0}) {
                PlayerState s = state;
                AgentPresentation presentation;
                presentation.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_melee);
                s.live.slots.current = static_cast<std::uint8_t>(to);
                s.live.slots.switched_at =
                    k_now - std::llround(static_cast<double>(toNanos(d)) * t) * ns;
                HumanArmPoses const arms =
                    humanArmPoses(s, along(s, aimAt(0.0, 0.0)), k_now, {}, presentation);
                EXPECT_EQ(arms.left.open_share, 0.0) << suit::name(suit);
                EXPECT_EQ(arms.right.open_share, 0.0) << suit::name(suit);
            }
        }
    }
}

// The right palm does not jump across the draw's and the put-away's phase bounds: no step above
// 1e-3 mm per 1e-6 of progress.
TEST(HumanArmPosesTest, TheRightPalmIsContinuousAcrossTheSideArmPhaseBounds) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (InventorySlot const from : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            bool const tube = tubeSlotOf(carrierState(suit), from).has_value();
            for (bool const put_away : {false, true}) {
                std::vector<double> const bounds =
                    put_away ? std::vector<double>{k_sidearm_open_end, k_sidearm_swing_back_end,
                                                   tube ? k_tube_in_end : 0.999}
                             : std::vector<double>{1e-5, k_sidearm_reach_end, k_sidearm_swing_end};
                for (double const b : bounds) {
                    SidearmSwitch const s = sidearmSwitch(suit, from, b, put_away);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " from " +
                                 std::to_string(static_cast<int>(from)) +
                                 (put_away ? " put-away " : " draw ") + std::to_string(b));
                    NanosecondI64 const d =
                        put_away ? suit::describe(suit).slot_switch_duration
                                 : slotSwitchDuration(suit, s.state.spawn.loadout.weapons,
                                                      InventorySlot::k_weapon_1);
                    std::int64_t const step = std::max<std::int64_t>(
                        1, std::llround(static_cast<double>(toNanos(d)) * 1e-6));
                    WeaponAim const aim = along(s.state, aimAt(0.0, 0.0));
                    // A jump shows as one step far above the steady steps on either side of the
                    // bound; a change of speed at the bound does not.
                    std::optional<Vec3<Length>> previous;
                    std::vector<Length> steps;
                    for (std::int64_t k = -3; k <= 3; ++k) {
                        TickPoint const now = k_now + (k * step) * ns;
                        Vec3<Length> const palm = palmCenter(
                            suit, humanArmPoses(s.state, aim, now, {}, s.presentation).right);
                        if (previous) steps.push_back(magnitude(palm - *previous));
                        previous = palm;
                    }
                    Length const steady = std::max(steps.front(), steps.back());
                    for (Length const d : steps) EXPECT_LE(d, steady * 2.0 + 1e-6 * mm);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// The right arms `humanArmPoses` yields for the side arm, with their posed forearm bones: ready
// (melee settled), holding the small gun, the settled side-arm hold, and draws and put-aways from
// and to melee and the small gun, at steep and level pitches.
struct SideArmArm {
    std::string what;
    HumanArmPose arm;
    BoneFrame forearm;
};

std::vector<SideArmArm> sideArmArms(suit::SuitType suit, std::vector<double> const& pitches) {
    std::vector<SideArmArm> out;
    auto const add = [&](std::string what, PlayerState const& state,
                         AgentPresentation const& presentation, double pitch) {
        WeaponAim const aim = along(state, aimAt(0.0, pitch));
        HumanArmPose const right = humanArmPoses(state, aim, k_now, {}, presentation).right;
        out.push_back(
            {std::move(what), right,
             forearmBone(torsoSkeletonPose(state, aim.frame, {}), right, BodySide::k_right)});
    };
    for (double const pitch : pitches) {
        std::string const at = " pitch " + std::to_string(static_cast<int>(pitch));
        for (InventorySlot const settled :
             {InventorySlot::k_melee, InventorySlot::k_weapon_2, InventorySlot::k_weapon_1}) {
            PlayerState state = carrierState(suit);
            state.live.slots.current = static_cast<std::uint8_t>(settled);
            AgentPresentation presentation;
            presentation.previous_slot = state.live.slots.current;
            add("settled " + std::to_string(static_cast<int>(settled)) + at, state, presentation,
                pitch);
        }
        for (InventorySlot const other : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            for (bool const put_away : {false, true}) {
                for (int k = 0; k < 20; ++k) {
                    SidearmSwitch const s = sidearmSwitch(suit, other, k / 20.0, put_away);
                    add(std::string(put_away ? "put-away " : "draw ") +
                            std::to_string(static_cast<int>(other)) + " t " + std::to_string(k) +
                            "/20" + at,
                        s.state, s.presentation, pitch);
                }
            }
        }
    }
    return out;
}

// The game's right arms at `pitches` meet sidearmSnapPose's preconditions (unit orthogonal hand
// axes, the attach point at rest and in the hand at least 1 mm from the pin) for every side arm,
// on every suit, and the snap pose is finite there at both ends.
void expectSnapPreconditions(std::vector<double> const& pitches) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (SideArmArm const& c : sideArmArms(suit, pitches)) {
            SCOPED_TRACE(std::string(suit::name(suit)) + " " + c.what);
            HumanArmPose const& arm = c.arm;
            EXPECT_NEAR(magnitude(arm.hand_forward), 1.0, 1e-9);
            EXPECT_NEAR(magnitude(arm.hand_up), 1.0, 1e-9);
            EXPECT_NEAR(dot(arm.hand_forward, arm.hand_up), 0.0, 1e-9);
            for (weapon::WeaponType const w :
                 {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
                  weapon::WeaponType::k_thumper, weapon::WeaponType::k_ball_launcher}) {
                Vec3<Length> const pin = sidearmPivot(suit, w, c.forearm);
                Vec3<Length> const rest = sidearmAttachPoint(sidearmRestBox(suit, w, c.forearm), w);
                Vec3<Length> const hand = sidearmAttachPoint(sidearmInHandBox(suit, w, arm), w);
                EXPECT_GE(magnitude(rest - pin).numerical_value_in(mm), 1.0);
                EXPECT_GE(magnitude(hand - pin).numerical_value_in(mm), 1.0);
                for (double const share : {0.0, 1.0}) {
                    WeaponBoxPose const gun = sidearmSnapPose(suit, w, c.forearm, arm, share).gun;
                    EXPECT_TRUE(std::isfinite(gun.center.x.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(gun.center.y.numerical_value_in(mm)));
                    EXPECT_TRUE(std::isfinite(gun.center.z.numerical_value_in(mm)));
                }
            }
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(SidearmSnapPoseTest, OnTheGamesRightArmsAtModeratePitchesThePreconditionsHold) {
    expectSnapPreconditions({-45.0, 0.0, 45.0});
}

TEST(SidearmSnapPoseTest, OnTheGamesRightArmsAtSteepPitchesThePreconditionsHold) {
    expectSnapPreconditions({-89.0, 89.0});
}

// Drawing from melee and putting away to melee at pitch 89: the right hand turns, it does not
// flip; its forward never turns by more than 10 degrees per 1/100 of progress, except while the
// put-away straightens the gun (its turn into the link hand is short by design).
TEST(HumanArmPosesTest, AtPitch89TheRightHandTurnsEvenlyThroughASideArmDrawAndPutAway) {
    int checked = 0;
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (bool const put_away : {false, true}) {
            double const end = put_away ? 1.0 : k_sidearm_reach_end;
            std::optional<Vec3<double>> previous;
            double worst = 0.0;
            for (int k = 0; k <= 100; ++k) {
                double const t = end * k / 100.0;
                SidearmSwitch const s = sidearmSwitch(suit, InventorySlot::k_melee, t, put_away);
                Vec3<double> const forward =
                    humanArmPoses(s.state, along(s.state, aimAt(0.0, 89.0)), k_now, {},
                                  s.presentation)
                        .right.hand_forward;
                if (previous && (!put_away || t > k_sidearm_straighten_end)) {
                    // The step's angle, scaled to a step of 1/100 of progress.
                    double const angle = std::acos(std::clamp(dot(*previous, forward), -1.0, 1.0)) *
                                         180.0 / std::numbers::pi * (1.0 / 100.0) / (end / 100.0);
                    worst = std::max(worst, angle);
                }
                previous = forward;
            }
            EXPECT_LE(worst, 10.0) << suit::name(suit) << (put_away ? " put-away" : " draw");
            ++checked;
        }
    }
    EXPECT_GT(checked, 0);
}

// Smoke: drawing and putting away the side arm from and to the melee slot and the small gun,
// sampled every 2 ms. Every box is finite; while the side arm is not settled its box is the snap
// pose's gun (`sidearmSnapPoseOf`).
TEST(SideArmSmokeTest, DrawAndPutAwaySampledEvery2MsStayFiniteAndRideTheLink) {
    int checked = 0;
    auto const side = static_cast<std::size_t>(InventorySlot::k_weapon_1);
    auto const finite = [](Vec3<Length> const& p) {
        return std::isfinite(p.x.numerical_value_in(mm)) &&
               std::isfinite(p.y.numerical_value_in(mm)) &&
               std::isfinite(p.z.numerical_value_in(mm));
    };
    for (suit::SuitType const suit : k_suits) {
        if (!hasSidearm(suit)) continue;
        for (InventorySlot const other : {InventorySlot::k_melee, InventorySlot::k_weapon_2}) {
            for (bool const put_away : {false, true}) {
                SidearmSwitch s = sidearmSwitch(suit, other, 0.0, put_away);
                WeaponAim const aim = along(s.state, aimAt(0.0, 0.0));
                for (std::int64_t ms = 0; ms <= 400; ms += 2) {
                    TickPoint const now = k_now + ms * 1'000'000 * ns;
                    SCOPED_TRACE(std::string(suit::name(suit)) + " other " +
                                 std::to_string(static_cast<int>(other)) +
                                 (put_away ? " put-away " : " draw ") + std::to_string(ms));
                    auto const boxes = weaponBoxPoses(s.state, aim, now, {}, s.presentation);
                    for (std::optional<WeaponBoxPose> const& b : boxes) {
                        if (b.has_value()) EXPECT_TRUE(finite(b->center));
                    }
                    std::optional<SidearmSnapPose> const snap =
                        sidearmSnapPoseOf(s.state, aim, now, {}, s.presentation);
                    ASSERT_TRUE(snap.has_value());
                    ASSERT_TRUE(boxes[side].has_value());
                    double const p = put_away ? slotStowProgress(s.state, s.presentation, now)
                                              : slotSwitchProgress(s.state, now);
                    if (p < 1.0) expectSameBox(snap->gun, *boxes[side]);
                    ++checked;
                }
            }
        }
    }
    EXPECT_GT(checked, 0);
}

// --- The wrist crossbows: a bar that never turns and folds around the reload. ---

constexpr std::array<weapon::WeaponType, 2> k_wrist_crossbows = {
    weapon::WeaponType::k_wrist_crossbow, weapon::WeaponType::k_wrist_crossbow_ex};

TEST(WristCrossbowMotionTest, SpinAngleIsZeroAtEveryStateOfAShotAndReloadCycle) {
    InventorySlot const slot = InventorySlot::k_weapon_1;
    std::size_t const i = static_cast<std::size_t>(slot);
    for (weapon::WeaponType const gun : k_wrist_crossbows) {
        NanosecondI64 const reload = magazineReload(gun);
        PlayerState state = makeState(suit::SuitType::k_light);
        state.spawn.loadout.weapons[i] = gun;
        state.live.slots.magazine_rounds[i] = 1;
        EXPECT_EQ(crossbowSpinAngle(state, slot), 0.0) << "loaded";

        state.live.slots.magazine_rounds[i] = 0;
        state.live.slots.cooldown_remaining[i] = weapon::describe(gun).cooldown;
        EXPECT_EQ(crossbowSpinAngle(state, slot), 0.0) << "the tick of the shot";

        for (NanosecondI64 const left : {reload, reload / 2, reload / 100}) {
            state.live.slots.magazine_reload_remaining[i] = left;
            EXPECT_EQ(crossbowSpinAngle(state, slot), 0.0) << "reloading";
        }

        state.live.slots.magazine_reload_remaining[i] = 0 * ns;
        state.live.slots.magazine_rounds[i] = 1;
        EXPECT_EQ(crossbowSpinAngle(state, slot), 0.0) << "refilled";
    }
}

TEST(WristCrossbowMotionTest, SpinAngleIsZeroForASpentMagazineWithNoReloadRunning) {
    InventorySlot const slot = InventorySlot::k_weapon_1;
    std::size_t const i = static_cast<std::size_t>(slot);
    for (weapon::WeaponType const gun : k_wrist_crossbows) {
        PlayerState state = makeState(suit::SuitType::k_light);
        state.spawn.loadout.weapons[i] = gun;
        state.live.slots.magazine_rounds[i] = 0;
        state.live.slots.cooldown_remaining[i] = weapon::describe(gun).cooldown / 2;
        EXPECT_EQ(crossbowSpinAngle(state, slot), 0.0);
    }
}

TEST(WristCrossbowMotionTest, BarIsFoldedAtRestOpenHeldAndFoldsAtEachEndOfTheReload) {
    AgentPresentation const presentation;
    InventorySlot const slot = InventorySlot::k_weapon_1;
    std::size_t const i = static_cast<std::size_t>(slot);
    for (weapon::WeaponType const gun : k_wrist_crossbows) {
        NanosecondI64 const reload = magazineReload(gun);
        PlayerState state = makeState(suit::SuitType::k_light);
        state.spawn.loadout.weapons[i] = gun;
        state.live.slots.magazine_rounds[i] = 1;

        state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
        EXPECT_EQ(weaponOpenFraction(state, presentation, k_now, slot), 0.0) << "rest";

        state.live.slots.current = static_cast<std::uint8_t>(i);
        EXPECT_EQ(weaponOpenFraction(state, presentation, k_now, slot), 1.0) << "held";

        state.live.slots.magazine_rounds[i] = 0;
        state.live.slots.magazine_reload_remaining[i] = reload - (reload / 1000);
        double const opening_edge = weaponOpenFraction(state, presentation, k_now, slot);
        EXPECT_GT(opening_edge, 0.0);
        EXPECT_LT(opening_edge, 1.0);

        state.live.slots.magazine_reload_remaining[i] = reload / 2;
        EXPECT_EQ(weaponOpenFraction(state, presentation, k_now, slot), 0.0) << "mid reload";

        state.live.slots.magazine_reload_remaining[i] = reload / 1000;
        double const closing_edge = weaponOpenFraction(state, presentation, k_now, slot);
        EXPECT_GT(closing_edge, 0.0);
        EXPECT_LT(closing_edge, 1.0);
    }
}

}  // namespace
}  // namespace unbound
