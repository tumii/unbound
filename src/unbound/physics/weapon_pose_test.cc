#include "src/unbound/physics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/melee_table.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// A tolerance for comparisons that should be exact modulo double rounding
// across a unit conversion (mm literal vs. Length's own metre representation).
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

PlayerState makeState(SuitType suit) {
    PlayerState state;
    state.suit_type = suit;
    Loadout const loadout = defaultLoadout(suit);
    state.weapons = loadout.weapons;
    return state;
}

// --- heldWeaponPose / muzzlePoint ---

// Light at the origin aiming +x with the default loadout, sidearm equipped: the plan's own
// worked example (Acceptance criteria) -- muzzle = eye + f * (800 fwd, 220 right, -260 up), with
// f == 1 for Light.
TEST(WeaponPoseTest, HeldSidearmMuzzleForLightAtOriginAimingPositiveXMatchesTheFormula) {
    PlayerState state = makeState(SuitType::k_light);
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    ASSERT_EQ(currentWeapon(state), WeaponType::k_pistol);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    EXPECT_DOUBLE_EQ(pose.right.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.y, -1.0);
    EXPECT_DOUBLE_EQ(pose.up.z, 1.0);

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(eye.x + k_hand_muzzle_forward_mm, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - k_hand_muzzle_right_mm, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z - k_hand_muzzle_down_mm, muzzle.z, k_tol);
}

// A Heavy with k_mortar equipped (its own large slot): shoulder-mounted, muzzle ahead, LEFT and
// ABOVE the eye -- muzzle = eye + f * (700 fwd, -350 right, +200 up).
TEST(WeaponPoseTest, HeldMortarMuzzleForHeavyAtOriginAimingPositiveXIsAheadLeftAndAbove) {
    PlayerState state = makeState(SuitType::k_heavy);
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_large);
    ASSERT_EQ(currentWeapon(state), WeaponType::k_mortar);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    double const f = suitOffsetScale(SuitType::k_heavy);
    EXPECT_QUANTITY_NEAR(eye.x + f * k_shoulder_muzzle_forward_mm, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y + f * k_shoulder_muzzle_left_mm, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + f * k_shoulder_muzzle_up_mm, muzzle.z, k_tol);
}

// The muzzle's direction from the eye is suit-invariant: the same weapon at the same aim
// direction lands at the same normalized offset for every suit, since every offset scales by
// suitOffsetScale.
TEST(WeaponPoseTest, MuzzleDirectionFromEyeIsSuitInvariantForTheSameWeaponAndAim) {
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.4, -0.2});

    Vec3<double> reference{};
    for (std::size_t i = 0; i < suits.size(); ++i) {
        PlayerState state;
        state.suit_type = suits[i];
        state.weapons[static_cast<std::size_t>(InventorySlot::k_sidearm)] = WeaponType::k_pistol;
        state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);

        Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
        Vec3<Length> const eye = eyePoint(state);
        Vec3<double> const direction = normalized(muzzle - eye);
        if (i == 0) {
            reference = direction;
        } else {
            EXPECT_NEAR(direction.x, reference.x, 1e-9);
            EXPECT_NEAR(direction.y, reference.y, 1e-9);
            EXPECT_NEAR(direction.z, reference.z, 1e-9);
        }
    }
}

// A vertical aim direction is the documented degenerate case: cross(aim_dir, world_up) is too
// short to normalize, so `right` falls back to world +x instead of producing a NaN, and the
// resulting basis stays orthonormal.
TEST(WeaponPoseTest, HeldPoseUsesWorldXAsRightWhenAimIsVerticalAndStaysFinite) {
    PlayerState state = makeState(SuitType::k_medium);
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    Vec3<double> const aim_dir{0.0, 0.0, 1.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    EXPECT_DOUBLE_EQ(pose.right.x, 1.0);
    EXPECT_DOUBLE_EQ(pose.right.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.z, 0.0);
    EXPECT_NEAR(magnitude(pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9);

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    EXPECT_TRUE(std::isfinite(muzzle.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.z.numerical_value_in(mm)));
}

// The muzzle (a fired round's spawn point) must never land inside the firer's own capsule, for
// every suit, every weapon its own default loadout carries (Heavy's default already includes the
// mortar) and every axis-aligned aim direction.
TEST(WeaponPoseTest, MuzzleIsOutsideTheCapsuleForEverySuitEveryDefaultLoadoutWeaponAndEveryAim) {
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
    std::array<Vec3<double>, 6> const aims = {
        Vec3<double>{1.0, 0.0, 0.0},  Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},  Vec3<double>{0.0, 0.0, -1.0},
    };

    for (SuitType suit : suits) {
        PlayerState state = makeState(suit);
        Vec3<Length> const capsule_bottom{0.0 * mm, 0.0 * mm, suitRadiusMm(suit)};
        Vec3<Length> const capsule_top{0.0 * mm, 0.0 * mm, suitHeightMm(suit) - suitRadiusMm(suit)};

        for (std::size_t slot_index = 0; slot_index < k_inventory_slot_count; ++slot_index) {
            if (state.weapons[slot_index] == WeaponType::k_none) continue;
            if (state.weapons[slot_index] == WeaponType::k_melee) continue;  // never fired
            state.current_slot = static_cast<std::uint8_t>(slot_index);

            for (Vec3<double> const& aim : aims) {
                Vec3<Length> const muzzle = muzzlePoint(state, aim);
                Vec3<double> normal{};
                Length penetration{};
                bool const overlaps =
                    sphereCapsuleOverlap(muzzle, 0.0 * mm, capsule_bottom, capsule_top,
                                         suitRadiusMm(suit), &normal, &penetration);
                EXPECT_FALSE(overlaps)
                    << "suit=" << static_cast<int>(suit) << " slot=" << slot_index << " aim=("
                    << aim.x << ", " << aim.y << ", " << aim.z << ")";
            }
        }
    }
}

// weaponPose's own \pre documents what happens when it's violated (an empty slot): the pose is
// still finite, with zero half extents (weaponBoxHalfExtents(k_none) == 0) -- never NaN/garbage,
// even though callers are expected to skip an empty slot rather than call this.
TEST(WeaponPoseTest, EmptySlotStillReturnsAFinitePoseWithZeroHalfExtents) {
    PlayerState state = makeState(SuitType::k_light);
    ASSERT_EQ(state.weapons[static_cast<std::size_t>(InventorySlot::k_large)], WeaponType::k_none);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose =
        weaponPose(state, aim_dir, InventorySlot::k_large, WeaponMount::k_back);

    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.z);
    EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
}

// --- weaponPose: left/right side mounts and the back stack ---

TEST(WeaponPoseTest, SideMountsStandWithForwardEqualToWorldUp) {
    PlayerState state = makeState(SuitType::k_heavy);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.5, 0.2});

    WeaponBoxPose const melee_idle =
        weaponPose(state, aim_dir, InventorySlot::k_melee, WeaponMount::k_left_side);
    WeaponBoxPose const sidearm_idle =
        weaponPose(state, aim_dir, InventorySlot::k_sidearm, WeaponMount::k_right_side);

    EXPECT_DOUBLE_EQ(melee_idle.forward.x, 0.0);
    EXPECT_DOUBLE_EQ(melee_idle.forward.y, 0.0);
    EXPECT_DOUBLE_EQ(melee_idle.forward.z, 1.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.x, 0.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.y, 0.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.z, 1.0);

    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(SuitType::k_heavy) * 0.5};

    // melee's centre is on the -side_right side, the sidearm's on +side_right -- side_right is
    // melee_idle.right (== sidearm_idle.right, both mounts share the same heading basis).
    Vec3<double> const side_right = melee_idle.right;
    Length const melee_lateral = dot(melee_idle.center - capsule_center, side_right);
    Length const sidearm_lateral = dot(sidearm_idle.center - capsule_center, side_right);
    EXPECT_LT(melee_lateral, 0.0 * mm);
    EXPECT_GT(sidearm_lateral, 0.0 * mm);

    Length const expected_distance = suitRadiusMm(SuitType::k_heavy) +
                                     weaponBoxHalfExtents(WeaponType::k_melee).x +
                                     k_side_mount_gap_mm;
    EXPECT_QUANTITY_NEAR(-expected_distance, melee_lateral, k_tol);

    // Heavy's own default loadout carries a shotgun in the sidearm slot (not a pistol).
    Length const expected_sidearm_distance = suitRadiusMm(SuitType::k_heavy) +
                                             weaponBoxHalfExtents(WeaponType::k_shotgun).x +
                                             k_side_mount_gap_mm;
    EXPECT_QUANTITY_NEAR(expected_sidearm_distance, sidearm_lateral, k_tol);
}

TEST(WeaponPoseTest, BackMountsAreThreeSlotsWithTheMediumOnTheSpine) {
    PlayerState state = makeState(SuitType::k_heavy);
    Vec3<double> const heading = normalized(Vec3<double>{1.0, 0.5, 0.2});
    Vec3<double> const horizontal = normalized(Vec3<double>{heading.x, heading.y, 0.0});

    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(SuitType::k_heavy) * 0.5};

    WeaponBoxPose const small =
        weaponPose(state, heading, InventorySlot::k_small, WeaponMount::k_back);
    WeaponBoxPose const medium =
        weaponPose(state, heading, InventorySlot::k_medium, WeaponMount::k_back);
    WeaponBoxPose const large =
        weaponPose(state, heading, InventorySlot::k_large, WeaponMount::k_back);

    for (WeaponBoxPose const* pose : {&small, &medium, &large}) {
        Length const along_heading = dot(pose->center - capsule_center, horizontal);
        EXPECT_LT(along_heading, 0.0 * mm);
    }

    Length const medium_lateral = dot(medium.center - capsule_center, medium.right);
    EXPECT_NEAR(medium_lateral.numerical_value_in(mm), 0.0, 1e-6);

    Length const small_lateral = dot(small.center - capsule_center, small.right);
    Length const large_lateral = dot(large.center - capsule_center, large.right);
    EXPECT_LT(small_lateral, 0.0 * mm);
    EXPECT_GT(large_lateral, 0.0 * mm);
    EXPECT_NEAR(small_lateral.numerical_value_in(mm), -large_lateral.numerical_value_in(mm), 1e-6);
}

// --- throwOrigin ---

TEST(ThrowOriginTest, MatchesTheFormulaAndIsTheMirrorOfTheShoulderMuzzle) {
    PlayerState state = makeState(SuitType::k_light);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    Vec3<Length> const origin = throwOrigin(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    // aim_dir == +x puts basis.right at world -y (see the held-pose test above), so the "+right"
    // offset lands at eye.y - k_throw_origin_right_mm, not +.
    EXPECT_QUANTITY_NEAR(eye.x + k_throw_origin_forward_mm, origin.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - k_throw_origin_right_mm, origin.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + k_throw_origin_up_mm, origin.z, k_tol);

    // Mirror of the shoulder muzzle across the aim's vertical plane: same forward/up components,
    // the right component negated. `weaponPose`'s own shoulder-mount muzzle (public API) is
    // `pose.center + pose.forward * pose.half_extents.z`, exactly regardless of `slot`'s half
    // extents (the `k_medium` slot is empty in `makeState`'s default loadout here, so
    // `half_extents.z == 0` and `pose.center` already IS the muzzle).
    WeaponBoxPose const shoulder_pose =
        weaponPose(state, aim_dir, InventorySlot::k_medium, WeaponMount::k_shoulder);
    Vec3<Length> const shoulder_muzzle =
        shoulder_pose.center + shoulder_pose.forward * shoulder_pose.half_extents.z;
    Length const shoulder_forward_component = dot(shoulder_muzzle - eye, shoulder_pose.forward);
    Length const shoulder_right_component = dot(shoulder_muzzle - eye, shoulder_pose.right);
    Length const shoulder_up_component = dot(shoulder_muzzle - eye, shoulder_pose.up);
    Length const origin_forward_component = dot(origin - eye, shoulder_pose.forward);
    Length const origin_right_component = dot(origin - eye, shoulder_pose.right);
    Length const origin_up_component = dot(origin - eye, shoulder_pose.up);
    EXPECT_QUANTITY_NEAR(shoulder_forward_component, origin_forward_component, k_tol);
    EXPECT_QUANTITY_NEAR(-shoulder_right_component, origin_right_component, k_tol);
    EXPECT_QUANTITY_NEAR(shoulder_up_component, origin_up_component, k_tol);
}

TEST(ThrowOriginTest, DirectionFromEyeIsSuitInvariant) {
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
    Vec3<double> const aim_dir = normalized(Vec3<double>{0.3, -0.7, 0.1});

    Vec3<double> reference{};
    for (std::size_t i = 0; i < suits.size(); ++i) {
        PlayerState state;
        state.suit_type = suits[i];
        Vec3<Length> const origin = throwOrigin(state, aim_dir);
        Vec3<Length> const eye = eyePoint(state);
        Vec3<double> const direction = normalized(origin - eye);
        if (i == 0) {
            reference = direction;
        } else {
            EXPECT_NEAR(direction.x, reference.x, 1e-9);
            EXPECT_NEAR(direction.y, reference.y, 1e-9);
            EXPECT_NEAR(direction.z, reference.z, 1e-9);
        }
    }
}

TEST(ThrowOriginTest, IsOutsideTheCapsulePlusSeventyMillimetresForEverySuitAndAxisAlignedAim) {
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
    std::array<Vec3<double>, 6> const aims = {
        Vec3<double>{1.0, 0.0, 0.0},  Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},  Vec3<double>{0.0, 0.0, -1.0},
    };
    Length const grenade_radius = 70.0 * mm;

    for (SuitType suit : suits) {
        PlayerState state;
        state.suit_type = suit;
        Vec3<Length> const capsule_bottom{0.0 * mm, 0.0 * mm, suitRadiusMm(suit)};
        Vec3<Length> const capsule_top{0.0 * mm, 0.0 * mm, suitHeightMm(suit) - suitRadiusMm(suit)};

        for (Vec3<double> const& aim : aims) {
            Vec3<Length> const origin = throwOrigin(state, aim);
            Vec3<double> normal{};
            Length penetration{};
            bool const overlaps =
                sphereCapsuleOverlap(origin, grenade_radius, capsule_bottom, capsule_top,
                                     suitRadiusMm(suit), &normal, &penetration);
            EXPECT_FALSE(overlaps) << "suit=" << static_cast<int>(suit) << " aim=(" << aim.x << ", "
                                   << aim.y << ", " << aim.z << ")";
        }
    }
}

// --- blendWeaponPose ---

WeaponBoxPose makeAxisAlignedPose(Vec3<Length> center, Vec3<double> forward, Vec3<double> right,
                                  Vec3<Length> half_extents) {
    return WeaponBoxPose{center, forward, right, cross(right, forward), half_extents};
}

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

// --- slotSwitchProgress ---

TEST(SlotSwitchProgressTest, ZeroAtFullTicksOneAtZeroTicks) {
    PlayerState state;
    state.slot_switch_ticks = k_slot_switch_ticks;
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state), 0.0);

    state.slot_switch_ticks = 0;
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state), 1.0);
}

// --- meleeSwingProgress / meleeBladePose ---

TEST(MeleeSwingProgressTest, RestIsNulloptCommitIsZeroAndItStaysAValueThroughTheFade) {
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);

    PlayerState state;
    state.melee_cooldown_remaining = 0 * ns;
    EXPECT_FALSE(meleeSwingProgress(state).has_value());

    state.melee_cooldown_remaining = spec.cooldown;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 0.0, 1e-9);

    state.melee_cooldown_remaining = spec.cooldown - spec.swing;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);

    state.melee_cooldown_remaining = 1 * ns;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);
}

TEST(MeleeBladePoseTest, SweepsFromTheLeftEndToTheRightEndAndSpansPivotToRange) {
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));

    PlayerState state;
    state.suit_type = SuitType::k_light;
    state.melee_swing_yaw = 0;

    WeaponBoxPose const at_start = meleeBladePose(state, 0.0);
    EXPECT_NEAR(at_start.forward.x, std::cos(half_angle), 1e-9);
    EXPECT_NEAR(at_start.forward.y, std::sin(half_angle), 1e-9);

    WeaponBoxPose const at_end = meleeBladePose(state, 1.0);
    EXPECT_NEAR(at_end.forward.x, std::cos(-half_angle), 1e-9);
    EXPECT_NEAR(at_end.forward.y, std::sin(-half_angle), 1e-9);

    EXPECT_QUANTITY_NEAR(spec.range_mm * 0.5, at_start.half_extents.z, k_tol);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    EXPECT_QUANTITY_NEAR(spec.range_mm * 0.5, magnitude(at_start.center - pivot), k_tol);
    EXPECT_QUANTITY_NEAR(eyeHeightMm(SuitType::k_light) - k_melee_pivot_below_eye_mm, pivot.z,
                         k_tol);
}

// --- weaponBoxPoses ---

TEST(WeaponBoxPosesTest, EmptySlotsAreNulloptAndSwapInProgressShowsBothEnds) {
    PlayerState state = makeState(SuitType::k_medium);
    ASSERT_EQ(state.weapons[static_cast<std::size_t>(InventorySlot::k_large)], WeaponType::k_none);

    state.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    state.slot_switch_ticks = k_slot_switch_ticks;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir);
    EXPECT_FALSE(poses[static_cast<std::size_t>(InventorySlot::k_large)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_small)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_sidearm)].has_value());

    // On the switch tick, the new slot (small) is at its idle pose and the old one (sidearm) is
    // at its held pose.
    WeaponBoxPose const expected_small_idle =
        idleWeaponPose(state, aim_dir, InventorySlot::k_small);
    WeaponBoxPose const expected_sidearm_held = weaponPose(
        state, aim_dir, InventorySlot::k_sidearm, heldMount(weaponSpec(WeaponType::k_pistol).slot));
    EXPECT_QUANTITY_NEAR(expected_small_idle.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_small)]->center.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_held.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_sidearm)]->center.x,
                         k_tol);

    state.slot_switch_ticks = 0;
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const settled =
        weaponBoxPoses(state, aim_dir);
    WeaponBoxPose const expected_small_held =
        weaponPose(state, aim_dir, InventorySlot::k_small,
                   heldMount(weaponSpec(WeaponType::k_chaingun_s).slot));
    WeaponBoxPose const expected_sidearm_idle =
        idleWeaponPose(state, aim_dir, InventorySlot::k_sidearm);
    EXPECT_QUANTITY_NEAR(expected_small_held.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_small)]->center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_idle.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_sidearm)]->center.x,
                         k_tol);
}

// weaponBoxPoses's own \detail: "every other slot -> its idle pose" -- an occupied slot that is
// neither the current slot, the previous slot (mid-swap), nor melee must sit exactly at its own
// idleWeaponPose while a DIFFERENT swap is in flight, not merely at the two tested endpoints.
TEST(WeaponBoxPosesTest, EveryOtherOccupiedSlotStaysAtItsIdlePoseDuringASwap) {
    PlayerState state = makeState(SuitType::k_medium);
    ASSERT_NE(state.weapons[static_cast<std::size_t>(InventorySlot::k_medium)], WeaponType::k_none);
    state.previous_slot = static_cast<std::uint8_t>(InventorySlot::k_sidearm);
    state.current_slot = static_cast<std::uint8_t>(InventorySlot::k_small);
    state.slot_switch_ticks = k_slot_switch_ticks / 2;  // mid-swap, not an endpoint
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir);

    WeaponBoxPose const melee_idle = idleWeaponPose(state, aim_dir, InventorySlot::k_melee);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const& melee_actual = *poses[static_cast<std::size_t>(InventorySlot::k_melee)];
    EXPECT_QUANTITY_NEAR(melee_idle.center.x, melee_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.y, melee_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.z, melee_actual.center.z, k_tol);

    WeaponBoxPose const medium_idle = idleWeaponPose(state, aim_dir, InventorySlot::k_medium);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_medium)].has_value());
    WeaponBoxPose const& medium_actual = *poses[static_cast<std::size_t>(InventorySlot::k_medium)];
    EXPECT_QUANTITY_NEAR(medium_idle.center.x, medium_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.y, medium_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.z, medium_actual.center.z, k_tol);
}

TEST(WeaponBoxPosesTest, MeleeSlotFollowsTheBladePoseDuringASwing) {
    PlayerState state = makeState(SuitType::k_light);
    MeleeSpec const& spec = meleeSpec(WeaponType::k_melee);
    state.melee_cooldown_remaining = spec.cooldown - NanosecondI64{toNanos(spec.swing) / 2 * ns};
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const expected = meleeBladePose(state, 0.5);
    WeaponBoxPose const actual = *poses[static_cast<std::size_t>(InventorySlot::k_melee)];
    EXPECT_QUANTITY_NEAR(expected.center.x, actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.center.y, actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.center.z, actual.center.z, k_tol);
}

}  // namespace
}  // namespace unbound
