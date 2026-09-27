#include "src/unbound/physics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>
#include <utility>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/physics/thruster_layout.hpp"
#include "src/unbound/physics/weapon_shape.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"

namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

// A swap stamp that leaves `ticks_left` ticks of the swap animation at `k_now` (0 = finished).
std::optional<TickPoint> switchStampWithTicksLeft(int ticks_left) {
    return k_now -
           static_cast<std::int64_t>(k_slot_switch_ticks - ticks_left) * k_physics_tick_ns * ns;
}

using namespace mp_units::si::unit_symbols;

// A tolerance for comparisons that should be exact modulo double rounding
// across a unit conversion (mm literal vs. Length's own metre representation).
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

PlayerState makeState(suit::SuitType suit) {
    PlayerState state;
    state.suit_type = suit;
    Loadout const loadout = defaultLoadout(suit);
    state.loadout.weapons = loadout.weapons;
    return state;
}

// --- aimDirFromYawPitch / aimDirFromViewAngles ---

TEST(AimDirFromYawPitchTest, ZeroYawZeroPitchIsWorldPlusX) {
    Vec3<double> const aim = aimDirFromYawPitch(0.0, 0.0);
    EXPECT_NEAR(aim.x, 1.0, 1e-9);
    EXPECT_NEAR(aim.y, 0.0, 1e-9);
    EXPECT_NEAR(aim.z, 0.0, 1e-9);
}

TEST(AimDirFromYawPitchTest, QuarterTurnYawIsWorldPlusY) {
    Vec3<double> const aim = aimDirFromYawPitch(std::numbers::pi_v<double> / 2.0, 0.0);
    EXPECT_NEAR(aim.x, 0.0, 1e-9);
    EXPECT_NEAR(aim.y, 1.0, 1e-9);
    EXPECT_NEAR(aim.z, 0.0, 1e-9);
}

TEST(AimDirFromYawPitchTest, QuarterTurnPitchIsWorldPlusZ) {
    Vec3<double> const aim = aimDirFromYawPitch(0.0, std::numbers::pi_v<double> / 2.0);
    EXPECT_NEAR(aim.x, 0.0, 1e-9);
    EXPECT_NEAR(aim.y, 0.0, 1e-9);
    EXPECT_NEAR(aim.z, 1.0, 1e-9);
}

TEST(AimDirFromYawPitchTest, IsUnitLengthOverAGridOfAngles) {
    for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
        for (int pitch_step = -2; pitch_step <= 2; ++pitch_step) {
            double const yaw = yaw_step * std::numbers::pi_v<double> / 4.0;
            double const pitch = pitch_step * std::numbers::pi_v<double> / 4.0;
            Vec3<double> const aim = aimDirFromYawPitch(yaw, pitch);
            EXPECT_NEAR(magnitude(aim), 1.0, 1e-9) << "yaw=" << yaw << " pitch=" << pitch;
        }
    }
}

TEST(AimDirFromViewAnglesTest, MatchesYawPitchOfTheStatesOwnQuantizedFields) {
    PlayerState state;
    state.look.view_yaw = yawToQuantum(1.234);
    state.look.view_pitch = pitchToQuantum(-0.4);

    Vec3<double> const actual = aimDirFromViewAngles(state);
    Vec3<double> const expected = aimDirFromYawPitch(yawFromQuantum(state.look.view_yaw),
                                                     pitchFromQuantum(state.look.view_pitch));
    EXPECT_NEAR(actual.x, expected.x, 1e-12);
    EXPECT_NEAR(actual.y, expected.y, 1e-12);
    EXPECT_NEAR(actual.z, expected.z, 1e-12);
}

// --- heldWeaponPose / muzzlePoint ---

// Light at the origin aiming +x with the default loadout, sidearm equipped: the plan's own
// worked example (Acceptance criteria) -- muzzle = eye + f * (800 fwd, 220 right, -260 up), with
// f == 1 for Light.
TEST(WeaponPoseTest, HeldSidearmMuzzleForLightAtOriginAimingPositiveXMatchesTheFormula) {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_pistol);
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
    PlayerState state = makeState(suit::SuitType::k_heavy);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_mortar);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    double const f = suitOffsetScale(suit::SuitType::k_heavy);
    EXPECT_QUANTITY_NEAR(eye.x + f * k_shoulder_muzzle_forward_mm, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y + f * k_shoulder_muzzle_left_mm, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + f * k_shoulder_muzzle_up_mm, muzzle.z, k_tol);
}

// The muzzle's direction from the eye is suit-invariant: the same weapon at the same aim
// direction lands at the same normalized offset for every suit, since every offset scales by
// suitOffsetScale.
TEST(WeaponPoseTest, MuzzleDirectionFromEyeIsSuitInvariantForTheSameWeaponAndAim) {
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.4, -0.2});

    Vec3<double> reference{};
    for (std::size_t i = 0; i < suits.size(); ++i) {
        PlayerState state;
        state.suit_type = suits[i];
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
            weapon::WeaponType::k_pistol;
        state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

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
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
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
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<Vec3<double>, 6> const aims = {
        Vec3<double>{1.0, 0.0, 0.0},  Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},  Vec3<double>{0.0, 0.0, -1.0},
    };

    for (suit::SuitType suit : suits) {
        PlayerState state = makeState(suit);
        Vec3<Length> const capsule_bottom{0.0 * mm, 0.0 * mm, suit::describe(suit).radius};
        Vec3<Length> const capsule_top{0.0 * mm, 0.0 * mm,
                                       suit::describe(suit).height - suit::describe(suit).radius};

        for (std::size_t slot_index = 0; slot_index < k_inventory_slot_count; ++slot_index) {
            if (state.loadout.weapons[slot_index] == weapon::WeaponType::k_none) continue;
            if (state.loadout.weapons[slot_index] == weapon::WeaponType::k_melee)
                continue;  // never fired
            state.slots.current = static_cast<std::uint8_t>(slot_index);

            for (Vec3<double> const& aim : aims) {
                Vec3<Length> const muzzle = muzzlePoint(state, aim);
                Vec3<double> normal{};
                Length penetration{};
                bool const overlaps =
                    sphereCapsuleOverlap(muzzle, 0.0 * mm, capsule_bottom, capsule_top,
                                         suit::describe(suit).radius, &normal, &penetration);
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
    PlayerState state = makeState(suit::SuitType::k_light);
    ASSERT_EQ(state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_4, WeaponMount::k_back);

    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.z);
    EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
}

// --- PLAN-weapon-presentation: muzzlePoint's chaingun ring offset ---

// "held.center + forward * half_extents.z + up * chaingunRingRadiusMm(type)" -- a chaingun round
// now leaves the top of the barrel ring instead of the envelope's own centre.
void expectChaingunMuzzleAddsRingRadiusAlongUp(weapon::WeaponType type, InventorySlot slot) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.loadout.weapons[static_cast<std::size_t>(slot)] = type;
    state.slots.current = static_cast<std::uint8_t>(slot);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.3, -0.1});

    WeaponBoxPose const held = heldWeaponPose(state, aim_dir);
    Vec3<Length> const expected =
        held.center + held.forward * held.half_extents.z + held.up * chaingunRingRadiusMm(type);
    Vec3<Length> const actual = muzzlePoint(state, aim_dir);

    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
    // Not vacuous: the ring offset is actually nonzero for every chaingun size.
    EXPECT_GT(magnitude(actual - (held.center + held.forward * held.half_extents.z)), 0.0 * mm);
}

TEST(MuzzlePointTest, ChaingunSMLMuzzleAddsTheRingRadiusAlongUpToTheHeldPoseFront) {
    expectChaingunMuzzleAddsRingRadiusAlongUp(weapon::WeaponType::k_chaingun_s,
                                              InventorySlot::k_weapon_2);
    expectChaingunMuzzleAddsRingRadiusAlongUp(weapon::WeaponType::k_chaingun_m,
                                              InventorySlot::k_weapon_3);
    expectChaingunMuzzleAddsRingRadiusAlongUp(weapon::WeaponType::k_chaingun_l,
                                              InventorySlot::k_weapon_4);
}

// muzzlePoint's own \brief: "0 for every other weapon, so the formula is unchanged for them" --
// pistol/mortar/disc launcher muzzles sit exactly at the held pose's own front face, no up offset.
void expectNonChaingunMuzzleHasNoRingOffset(weapon::WeaponType type, InventorySlot slot) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.loadout.weapons[static_cast<std::size_t>(slot)] = type;
    state.slots.current = static_cast<std::uint8_t>(slot);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.3, -0.1});

    WeaponBoxPose const held = heldWeaponPose(state, aim_dir);
    Vec3<Length> const expected = held.center + held.forward * held.half_extents.z;
    Vec3<Length> const actual = muzzlePoint(state, aim_dir);

    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

TEST(MuzzlePointTest, PistolMortarAndDiscLauncherMuzzlesHaveNoRingOffset) {
    expectNonChaingunMuzzleHasNoRingOffset(weapon::WeaponType::k_pistol, InventorySlot::k_weapon_1);
    expectNonChaingunMuzzleHasNoRingOffset(weapon::WeaponType::k_mortar, InventorySlot::k_weapon_4);
    expectNonChaingunMuzzleHasNoRingOffset(weapon::WeaponType::k_disc_launcher_m,
                                           InventorySlot::k_weapon_3);
}

// --- PLAN-weapon-presentation: grappleMuzzlePoint ---

// grappleMuzzlePoint's own \brief: "today's k_right_shoulder muzzle formula, read independently of
// whatever state.loadout.weapons[k_arm]/state.slots.current actually are" -- weaponPose's own
// k_right_shoulder muzzle (center + forward * half_extents.z) is muzzle-anchored, so it equals
// grappleMuzzlePoint for ANY weapon occupying the arm slot, and regardless of which slot is
// actually equipped.
void expectGrappleMuzzleEqualsRightShoulderMuzzle(suit::SuitType suit,
                                                  weapon::WeaponType arm_weapon,
                                                  Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);  // arm not equipped

    WeaponBoxPose const arm_pose =
        weaponPose(state, aim_dir, InventorySlot::k_arm, WeaponMount::k_right_shoulder);
    Vec3<Length> const expected_muzzle =
        arm_pose.center + arm_pose.forward * arm_pose.half_extents.z;
    Vec3<Length> const actual = grappleMuzzlePoint(state, aim_dir);

    EXPECT_QUANTITY_NEAR(expected_muzzle.x, actual.x, k_tol)
        << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(arm_weapon);
    EXPECT_QUANTITY_NEAR(expected_muzzle.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected_muzzle.z, actual.z, k_tol);
}

TEST(GrappleMuzzlePointTest,
     EqualsTheRightShoulderMuzzleForEverySuitEveryArmWeaponAndEveryAimRegardlessOfCurrentSlot) {
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<weapon::WeaponType, 2> const arm_weapons = {weapon::WeaponType::k_railgun,
                                                           weapon::WeaponType::k_none};
    std::array<Vec3<double>, 3> const aims = {Vec3<double>{1.0, 0.0, 0.0},
                                              normalized(Vec3<double>{0.3, -0.7, 0.2}),
                                              Vec3<double>{0.0, 0.0, 1.0}};
    for (suit::SuitType suit : suits) {
        for (weapon::WeaponType weapon : arm_weapons) {
            for (Vec3<double> const& aim : aims) {
                expectGrappleMuzzleEqualsRightShoulderMuzzle(suit, weapon, aim);
            }
        }
    }
}

// --- PLAN-arm-alternatives: weaponPose at WeaponMount::k_right_shoulder -- the k_shoulder
// formula mirrored about the aim plane (the lateral/"right" component negated, forward/up kept)
// ---

// Mirrors HeldMortarMuzzleForHeavyAtOriginAimingPositiveXIsAheadLeftAndAbove above, but for the
// arm slot's own mount: ahead, RIGHT (not left) and above the eye -- the "+" sign on the right
// offset where the shoulder mount uses "-".
void expectRightShoulderMirrorsShoulder(suit::SuitType suit, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
        weapon::WeaponType::k_railgun;

    WeaponBoxPose const arm_pose =
        weaponPose(state, aim_dir, InventorySlot::k_arm, WeaponMount::k_right_shoulder);
    Vec3<Length> const arm_muzzle = arm_pose.center + arm_pose.forward * arm_pose.half_extents.z;

    WeaponBoxPose const shoulder_pose =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_3, WeaponMount::k_shoulder);
    Vec3<Length> const shoulder_muzzle =
        shoulder_pose.center + shoulder_pose.forward * shoulder_pose.half_extents.z;

    Vec3<Length> const eye = eyePoint(state);
    Length const arm_forward = dot(arm_muzzle - eye, shoulder_pose.forward);
    Length const arm_right = dot(arm_muzzle - eye, shoulder_pose.right);
    Length const arm_up = dot(arm_muzzle - eye, shoulder_pose.up);
    Length const shoulder_forward = dot(shoulder_muzzle - eye, shoulder_pose.forward);
    Length const shoulder_right = dot(shoulder_muzzle - eye, shoulder_pose.right);
    Length const shoulder_up = dot(shoulder_muzzle - eye, shoulder_pose.up);

    EXPECT_QUANTITY_NEAR(shoulder_forward, arm_forward, k_tol);
    EXPECT_QUANTITY_NEAR(-shoulder_right, arm_right, k_tol);
    EXPECT_QUANTITY_NEAR(shoulder_up, arm_up, k_tol);
}

TEST(WeaponPoseTest, RightShoulderMirrorsTheShoulderMountForALevelAimOnEverySuit) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_light, aim_dir);
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_medium, aim_dir);
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_heavy, aim_dir);
}

TEST(WeaponPoseTest, RightShoulderMirrorsTheShoulderMountForAVerticalAim) {
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_medium, Vec3<double>{0.0, 0.0, 1.0});
}

// --- weaponPose: left/right side mounts and the back stack ---

TEST(WeaponPoseTest, SideMountsStandWithForwardEqualToWorldUp) {
    PlayerState state = makeState(suit::SuitType::k_heavy);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.5, 0.2});

    WeaponBoxPose const melee_idle =
        weaponPose(state, aim_dir, InventorySlot::k_melee, WeaponMount::k_left_side);
    WeaponBoxPose const sidearm_idle =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_1, WeaponMount::k_right_side);

    EXPECT_DOUBLE_EQ(melee_idle.forward.x, 0.0);
    EXPECT_DOUBLE_EQ(melee_idle.forward.y, 0.0);
    EXPECT_DOUBLE_EQ(melee_idle.forward.z, 1.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.x, 0.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.y, 0.0);
    EXPECT_DOUBLE_EQ(sidearm_idle.forward.z, 1.0);

    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Vec3<Length> const capsule_center =
        feet +
        Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(suit::SuitType::k_heavy).height * 0.5};

    // melee's centre is on the -side_right side, the sidearm's on +side_right -- side_right is
    // melee_idle.right (== sidearm_idle.right, both mounts share the same heading basis).
    Vec3<double> const side_right = melee_idle.right;
    Length const melee_lateral = dot(melee_idle.center - capsule_center, side_right);
    Length const sidearm_lateral = dot(sidearm_idle.center - capsule_center, side_right);
    EXPECT_LT(melee_lateral, 0.0 * mm);
    EXPECT_GT(sidearm_lateral, 0.0 * mm);

    Length const expected_distance = suit::describe(suit::SuitType::k_heavy).radius +
                                     weaponBoxHalfExtents(weapon::WeaponType::k_melee).x +
                                     k_side_mount_gap_mm;
    EXPECT_QUANTITY_NEAR(-expected_distance, melee_lateral, k_tol);

    // Heavy's own default loadout carries a shotgun in the sidearm slot (not a pistol).
    Length const expected_sidearm_distance = suit::describe(suit::SuitType::k_heavy).radius +
                                             weaponBoxHalfExtents(weapon::WeaponType::k_shotgun).x +
                                             k_side_mount_gap_mm;
    EXPECT_QUANTITY_NEAR(expected_sidearm_distance, sidearm_lateral, k_tol);
}

// Replaces the pre-plan BackMountsAreThreeSlotsWithTheMediumOnTheSpine: lateral placement and the
// spine distance are unchanged by the thruster-clearance raise (PLAN-visual-fidelity-weapons-arm).
TEST(WeaponPoseTest, BackMountLateralOffsetsAndSpineDistanceAreUnchanged) {
    PlayerState state = makeState(suit::SuitType::k_heavy);
    Vec3<double> const heading = normalized(Vec3<double>{1.0, 0.5, 0.2});
    Vec3<double> const horizontal = normalized(Vec3<double>{heading.x, heading.y, 0.0});

    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Vec3<Length> const capsule_center =
        feet +
        Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(suit::SuitType::k_heavy).height * 0.5};
    Length const radius = suit::describe(suit::SuitType::k_heavy).radius;

    WeaponBoxPose const small =
        weaponPose(state, heading, InventorySlot::k_weapon_2, WeaponMount::k_back);
    WeaponBoxPose const medium =
        weaponPose(state, heading, InventorySlot::k_weapon_3, WeaponMount::k_back);
    WeaponBoxPose const large =
        weaponPose(state, heading, InventorySlot::k_weapon_4, WeaponMount::k_back);

    Length const expected_spine_distance = radius + k_back_mount_offset_extra_mm;
    for (WeaponBoxPose const* pose : {&small, &medium, &large}) {
        Length const along_heading = dot(pose->center - capsule_center, horizontal);
        EXPECT_QUANTITY_NEAR(-expected_spine_distance, along_heading, k_tol);
    }

    Length const small_lateral = dot(small.center - capsule_center, small.right);
    Length const medium_lateral = dot(medium.center - capsule_center, medium.right);
    Length const large_lateral = dot(large.center - capsule_center, large.right);
    EXPECT_QUANTITY_NEAR(-k_back_mount_spacing_mm, small_lateral, k_tol);
    EXPECT_QUANTITY_NEAR(0.0 * mm, medium_lateral, k_tol);
    EXPECT_QUANTITY_NEAR(k_back_mount_spacing_mm, large_lateral, k_tol);
}

// The back stack stands above the back thruster sphere plus a gap, for every suit and every
// weapon that suit can actually carry there, and never pokes out above the capsule's own top
// (PLAN-visual-fidelity-weapons-arm, draft: "weapons stored on the back sometimes clip with the
// main booster jet"). The heavy carries every slot category, so it also stands in for "every
// weapon::WeaponType the catalogue has" (excluding the two never-mounted sentinels and the railgun,
// which PLAN-weapon-presentation grew into a 1.1m envelope now that it is held by the arm -- it is
// never validly carried in `k_small`/`k_medium`/`k_large`, only `InventorySlot::k_arm`, whose own
// idle presentation is the arm-held pose, not this mount).
TEST(WeaponPoseTest, BackMountBoxClearsTheThrusterAndFitsUnderTheCapsuleTopForEverySuitAndWeapon) {
    auto const check_fits = [](suit::SuitType suit, InventorySlot slot, weapon::WeaponType weapon) {
        PlayerState state;
        state.suit_type = suit;
        state.loadout.weapons[static_cast<std::size_t>(slot)] = weapon;
        Vec3<double> const heading = normalized(Vec3<double>{1.0, 0.5, 0.2});

        WeaponBoxPose const pose = weaponPose(state, heading, slot, WeaponMount::k_back);

        Length const radius = suit::describe(suit).radius;
        Length const half_segment = (suit::describe(suit).height - 2.0 * radius) * 0.5;
        Vec3<Length> const feet{state.body.position.x, state.body.position.y,
                                state.body.position.z};
        Vec3<Length> const capsule_center =
            feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(suit).height * 0.5};
        ThrusterSpec const& back = thrusterLayout(suit)[0];
        Length const thruster_top = capsule_center.z + back.offset_fraction.z * half_segment +
                                    back.radius_fraction * radius;

        Length const bottom = pose.center.z - pose.half_extents.z;
        Length const top = pose.center.z + pose.half_extents.z;
        EXPECT_GE(bottom, thruster_top + k_back_mount_thruster_gap_mm)
            << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(weapon);
        EXPECT_LE(top, feet.z + suit::describe(suit).height)
            << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(weapon);
    };

    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<InventorySlot, 3> const back_slots = {
        InventorySlot::k_weapon_2, InventorySlot::k_weapon_3, InventorySlot::k_weapon_4};
    for (suit::SuitType suit : suits) {
        Loadout const loadout = defaultLoadout(suit);
        for (InventorySlot slot : back_slots) {
            weapon::WeaponType const w = loadout.weapons[static_cast<std::size_t>(slot)];
            if (w == weapon::WeaponType::k_none) continue;
            check_fits(suit, slot, w);
        }
    }

    for (std::size_t i = 0; i < toUnderlying(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (w == weapon::k_default_arm_throw || w == weapon::WeaponType::k_none ||
            w == weapon::WeaponType::k_railgun) {
            continue;
        }
        check_fits(suit::SuitType::k_heavy, InventorySlot::k_weapon_4, w);
    }
}

// --- PLAN-weapon-presentation: WeaponMount::k_left_shoulder_stowed ---

// weaponPose's own \detail for k_left_shoulder_stowed: "forward tilted 20 degrees back from
// vertical"; "no corner of the box lies inside the capsule for any suit"; "centre pulled back ...
// left by radius * 0.55" (i.e. on the left of the capsule's own heading.right axis). Checked via
// relations off the box's own half extents and the suit's own radius, never a pinned coordinate, so
// a future stow retune (Design's own "no corner inside the capsule" acceptance line) never needs a
// test rewrite.
void expectLeftShoulderStowedClearsTheCapsuleTiltsTwentyDegreesAndSitsOnTheLeft(
    suit::SuitType suit, weapon::WeaponType weapon, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = weapon;

    WeaponBoxPose const pose =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_4, WeaponMount::k_left_shoulder_stowed);

    // Forward is 20 degrees off world up (either back or the mirror -- the box's own \detail names
    // the exact sign via heading.horizontal, but the ANGLE off vertical is what's pinned here).
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    double const angle_off_vertical_rad =
        std::acos(std::clamp(dot(pose.forward, world_up), -1.0, 1.0));
    EXPECT_NEAR(angle_off_vertical_rad, 20.0 * std::numbers::pi_v<double> / 180.0, 1e-6)
        << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(weapon);

    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suit::describe(suit).height * 0.5};
    Length const radius = suit::describe(suit).radius;

    // Centre on the left: negative along the box's own right axis from the capsule centre.
    EXPECT_LT(dot(pose.center - capsule_center, pose.right), 0.0 * mm)
        << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(weapon);

    // Every corner clears the capsule: its horizontal distance from the capsule's own vertical
    // axis is at least the suit radius.
    std::array<Vec3<Length>, 8> const corners = {
        pose.center + pose.right * pose.half_extents.x + pose.up * pose.half_extents.y +
            pose.forward * pose.half_extents.z,
        pose.center + pose.right * pose.half_extents.x + pose.up * pose.half_extents.y -
            pose.forward * pose.half_extents.z,
        pose.center + pose.right * pose.half_extents.x - pose.up * pose.half_extents.y +
            pose.forward * pose.half_extents.z,
        pose.center + pose.right * pose.half_extents.x - pose.up * pose.half_extents.y -
            pose.forward * pose.half_extents.z,
        pose.center - pose.right * pose.half_extents.x + pose.up * pose.half_extents.y +
            pose.forward * pose.half_extents.z,
        pose.center - pose.right * pose.half_extents.x + pose.up * pose.half_extents.y -
            pose.forward * pose.half_extents.z,
        pose.center - pose.right * pose.half_extents.x - pose.up * pose.half_extents.y +
            pose.forward * pose.half_extents.z,
        pose.center - pose.right * pose.half_extents.x - pose.up * pose.half_extents.y -
            pose.forward * pose.half_extents.z,
    };
    for (Vec3<Length> const& corner : corners) {
        Vec3<Length> const from_axis = corner - capsule_center;
        Length const axis_distance = magnitude(Vec3<Length>{from_axis.x, from_axis.y, 0.0 * mm});
        EXPECT_GE(axis_distance, radius - k_tol)
            << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(weapon);
    }
}

TEST(WeaponPoseTest,
     LeftShoulderStowedClearsTheCapsuleTiltsTwentyDegreesFromVerticalAndSitsOnTheLeftForEverySuit) {
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<weapon::WeaponType, 3> const large_weapons = {
        weapon::WeaponType::k_mortar, weapon::WeaponType::k_disc_launcher_l,
        weapon::WeaponType::k_grenade_launcher_l};
    std::array<Vec3<double>, 2> const aims = {Vec3<double>{1.0, 0.0, 0.0},
                                              normalized(Vec3<double>{0.4, 0.6, 0.1})};
    for (suit::SuitType suit : suits) {
        for (weapon::WeaponType weapon : large_weapons) {
            for (Vec3<double> const& aim : aims) {
                expectLeftShoulderStowedClearsTheCapsuleTiltsTwentyDegreesAndSitsOnTheLeft(
                    suit, weapon, aim);
            }
        }
    }
}

// --- throwOrigin ---

// throwOrigin no longer mirrors the shoulder muzzle (2026-09-07 developer finding, "the throwing
// position does not have to be too far forward" -- k_throw_origin_forward_mm's own doc): this pins
// only the formula itself now, off the named constants.
TEST(ThrowOriginTest, MatchesTheFormula) {
    PlayerState state = makeState(suit::SuitType::k_light);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    Vec3<Length> const origin = throwOrigin(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    // aim_dir == +x puts basis.right at world -y (see the held-pose test above), so the "+right"
    // offset lands at eye.y - k_throw_origin_right_mm, not +.
    EXPECT_QUANTITY_NEAR(eye.x + k_throw_origin_forward_mm, origin.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - k_throw_origin_right_mm, origin.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + k_throw_origin_up_mm, origin.z, k_tol);
}

TEST(ThrowOriginTest, DirectionFromEyeIsSuitInvariant) {
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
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
    std::array<suit::SuitType, 3> const suits = {suit::SuitType::k_light, suit::SuitType::k_medium,
                                                 suit::SuitType::k_heavy};
    std::array<Vec3<double>, 6> const aims = {
        Vec3<double>{1.0, 0.0, 0.0},  Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},  Vec3<double>{0.0, 0.0, -1.0},
    };
    Length const grenade_radius = 70.0 * mm;

    for (suit::SuitType suit : suits) {
        PlayerState state;
        state.suit_type = suit;
        Vec3<Length> const capsule_bottom{0.0 * mm, 0.0 * mm, suit::describe(suit).radius};
        Vec3<Length> const capsule_top{0.0 * mm, 0.0 * mm,
                                       suit::describe(suit).height - suit::describe(suit).radius};

        for (Vec3<double> const& aim : aims) {
            Vec3<Length> const origin = throwOrigin(state, aim);
            Vec3<double> normal{};
            Length penetration{};
            bool const overlaps =
                sphereCapsuleOverlap(origin, grenade_radius, capsule_bottom, capsule_top,
                                     suit::describe(suit).radius, &normal, &penetration);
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

TEST(SlotSwitchProgressTest, EmptyStampIsOne) {
    PlayerState const state;
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state, k_now), 1.0);
}

TEST(SlotSwitchProgressTest, ZeroOnTheSwitchTickOneAfterTheSwapTicks) {
    PlayerState state;
    state.slots.switched_at = k_now;
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state, k_now), 0.0);
    TickPoint const done =
        k_now + static_cast<std::int64_t>(k_slot_switch_ticks) * k_physics_tick_ns * ns;
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state, done), 1.0);
    EXPECT_DOUBLE_EQ(slotSwitchProgress(state, done + k_physics_tick_ns * ns), 1.0);
}

TEST(SlotSwitchProgressTest, RisesMonotonicallyThroughTheSwap) {
    PlayerState state;
    state.slots.switched_at = k_now;
    double previous = -1.0;
    for (int tick = 0; tick <= k_slot_switch_ticks; ++tick) {
        double const progress = slotSwitchProgress(
            state, k_now + static_cast<std::int64_t>(tick) * k_physics_tick_ns * ns);
        EXPECT_GT(progress, previous) << "tick " << tick;
        previous = progress;
    }
}

// --- PLAN-night7-melee-pitch: meleeSwingDirection / meleeSwingNormal ---

TEST(MeleeSwingDirectionTest, IsUnitLengthOverAGridOfYawPitchAndSweep) {
    for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
        for (int pitch_step = -2; pitch_step <= 2; ++pitch_step) {
            for (int sweep_step = -2; sweep_step <= 2; ++sweep_step) {
                double const yaw = yaw_step * std::numbers::pi_v<double> / 4.0;
                double const pitch = pitch_step * std::numbers::pi_v<double> / 4.0;
                double const sweep = sweep_step * std::numbers::pi_v<double> / 6.0;
                Vec3<double> const dir = meleeSwingDirection(yaw, pitch, sweep);
                EXPECT_NEAR(magnitude(dir), 1.0, 1e-9)
                    << "yaw=" << yaw << " pitch=" << pitch << " sweep=" << sweep;
            }
        }
    }
}

TEST(MeleeSwingDirectionTest, AtPitchZeroMatchesTheOldHorizontalFanFormula) {
    double const yaw = 0.7;
    double const sweep = -0.3;
    Vec3<double> const dir = meleeSwingDirection(yaw, 0.0, sweep);
    EXPECT_NEAR(dir.x, std::cos(yaw + sweep), 1e-9);
    EXPECT_NEAR(dir.y, std::sin(yaw + sweep), 1e-9);
    EXPECT_NEAR(dir.z, 0.0, 1e-9);
}

TEST(MeleeSwingDirectionTest, AtSweepZeroEqualsAimDirFromYawPitch) {
    double const yaw = -1.1;
    double const pitch = 0.5;
    Vec3<double> const dir = meleeSwingDirection(yaw, pitch, 0.0);
    Vec3<double> const aim = aimDirFromYawPitch(yaw, pitch);
    EXPECT_NEAR(dir.x, aim.x, 1e-9);
    EXPECT_NEAR(dir.y, aim.y, 1e-9);
    EXPECT_NEAR(dir.z, aim.z, 1e-9);
}

TEST(MeleeSwingDirectionTest, StaysFiniteAndUnitAtStraightUpAndDownPitch) {
    double const half_pi = std::numbers::pi_v<double> / 2.0;
    for (double pitch : {half_pi, -half_pi}) {
        for (double sweep : {-0.5, 0.0, 0.5}) {
            Vec3<double> const dir = meleeSwingDirection(0.3, pitch, sweep);
            EXPECT_TRUE(std::isfinite(dir.x));
            EXPECT_TRUE(std::isfinite(dir.y));
            EXPECT_TRUE(std::isfinite(dir.z));
            EXPECT_NEAR(magnitude(dir), 1.0, 1e-9) << "pitch=" << pitch << " sweep=" << sweep;
        }
    }
}

TEST(MeleeSwingNormalTest, IsUnitLengthOverAGridOfYawAndPitch) {
    for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
        for (int pitch_step = -2; pitch_step <= 2; ++pitch_step) {
            double const yaw = yaw_step * std::numbers::pi_v<double> / 4.0;
            double const pitch = pitch_step * std::numbers::pi_v<double> / 4.0;
            Vec3<double> const n = meleeSwingNormal(yaw, pitch);
            EXPECT_NEAR(magnitude(n), 1.0, 1e-9) << "yaw=" << yaw << " pitch=" << pitch;
        }
    }
}

TEST(MeleeSwingNormalTest, AtPitchZeroIsWorldUp) {
    Vec3<double> const n = meleeSwingNormal(0.9, 0.0);
    EXPECT_NEAR(n.x, 0.0, 1e-9);
    EXPECT_NEAR(n.y, 0.0, 1e-9);
    EXPECT_NEAR(n.z, 1.0, 1e-9);
}

// meleeSwingNormal's own \brief: unit length "since the two operands are always orthonormal" --
// checked here as what that orthonormality actually buys resolveMeleeHits' arc test: every point
// meleeSwingDirection can produce (any sweep, since it is a combination of the same f/l pair) is
// exactly in-plane, i.e. orthogonal to the normal.
TEST(MeleeSwingNormalTest, IsOrthogonalToTheSwingDirectionForEverySweep) {
    double const yaw = 0.4;
    double const pitch = 0.8;
    Vec3<double> const n = meleeSwingNormal(yaw, pitch);
    for (double sweep : {-1.0, -0.4, 0.0, 0.4, 1.0}) {
        Vec3<double> const dir = meleeSwingDirection(yaw, pitch, sweep);
        EXPECT_NEAR(dot(dir, n), 0.0, 1e-9) << "sweep=" << sweep;
    }
}

// --- meleeSwingProgress / meleeBladePose ---

TEST(MeleeSwingProgressTest, RestIsNulloptCommitIsZeroAndItStaysAValueThroughTheFade) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);

    PlayerState state;
    state.melee.cooldown_remaining = 0 * ns;
    EXPECT_FALSE(meleeSwingProgress(state).has_value());

    state.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_melee);
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 0.0, 1e-9);

    state.melee.cooldown_remaining = meleeCooldown(weapon::WeaponType::k_melee) - spec.swing;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);

    state.melee.cooldown_remaining = 1 * ns;
    ASSERT_TRUE(meleeSwingProgress(state).has_value());
    EXPECT_NEAR(*meleeSwingProgress(state), 1.0, 1e-9);
}

TEST(MeleeBladePoseTest, SweepsFromTheLeftEndToTheRightEndAndSpansPivotToRange) {
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));

    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.melee.swing_yaw = 0;

    WeaponBoxPose const at_start = meleeBladePose(state, 0.0);
    EXPECT_NEAR(at_start.forward.x, std::cos(half_angle), 1e-9);
    EXPECT_NEAR(at_start.forward.y, std::sin(half_angle), 1e-9);

    WeaponBoxPose const at_end = meleeBladePose(state, 1.0);
    EXPECT_NEAR(at_end.forward.x, std::cos(-half_angle), 1e-9);
    EXPECT_NEAR(at_end.forward.y, std::sin(-half_angle), 1e-9);

    EXPECT_QUANTITY_NEAR(spec.range * 0.5, at_start.half_extents.z, k_tol);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    EXPECT_QUANTITY_NEAR(spec.range * 0.5, magnitude(at_start.center - pivot), k_tol);
    EXPECT_QUANTITY_NEAR(eyeHeightMm(suit::SuitType::k_light) - k_melee_pivot_below_eye_mm, pivot.z,
                         k_tol);
}

// meleeBladePose's own \detail (PLAN-night8-shock-lance): "blade half width/height from
// weaponBoxHalfExtents of the melee slot's own occupant" -- reads state.loadout.weapons[k_melee],
// not a hardcoded k_melee. weaponBoxHalfExtents(k_shock_lance)/meleeOf(k_shock_lance) happen to
// share the blade's own numbers today (weapon_shape_test.cc/melee_table_test.cc pin that relation
// directly), so this test names the equipped weapon explicitly rather than a literal, to stay a
// real regression pin regardless.
TEST(MeleeBladePoseTest, UsesTheEquippedMeleeWeaponsOwnSpecAndBox) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] =
        weapon::WeaponType::k_shock_lance;
    state.melee.swing_yaw = 0;

    weapon::WeaponType const equipped =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(equipped);
    Vec3<Length> const silhouette = weaponBoxHalfExtents(equipped);

    WeaponBoxPose const pose = meleeBladePose(state, 0.5);
    EXPECT_QUANTITY_NEAR(spec.range * 0.5, pose.half_extents.z, k_tol);
    EXPECT_QUANTITY_EQ(silhouette.x, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(silhouette.y, pose.half_extents.y);
}

// meleeBladePose's own \detail: "at swing_pitch == 0 this reduces exactly to the old horizontal
// fan (up world up, right = (sin yaw, -cos yaw, 0))" -- pinned here as its own regression, on top
// of the pre-existing forward-sweep test above (which already runs at the default melee.swing_yaw
// == 0 and never sets melee.swing_pitch, i.e. also pitch 0).
TEST(MeleeBladePoseTest, AtPitchZeroUpIsWorldUpAndRightMatchesTheOldFormula) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.melee.swing_yaw = yawToQuantum(0.6);
    // melee.swing_pitch left at its default (0).

    WeaponBoxPose const pose = meleeBladePose(state, 0.5);  // sweep 0, the arc's centre

    EXPECT_NEAR(pose.up.x, 0.0, 1e-9);
    EXPECT_NEAR(pose.up.y, 0.0, 1e-9);
    EXPECT_NEAR(pose.up.z, 1.0, 1e-9);

    double const yaw = yawFromQuantum(state.melee.swing_yaw);
    EXPECT_NEAR(pose.right.x, std::sin(yaw), 1e-9);
    EXPECT_NEAR(pose.right.y, -std::cos(yaw), 1e-9);
    EXPECT_NEAR(pose.right.z, 0.0, 1e-9);
}

// meleeBladePose's own \detail: "up = meleeSwingNormal(swing_yaw, swing_pitch)" and "forward =
// meleeSwingDirection(...)" -- checked directly against those two functions for a genuinely
// tilted (nonzero-pitch) latched swing, not vacuously equal to the pitch-0 case above.
TEST(MeleeBladePoseTest, TiltsWithTheLatchedPitchAndUpMatchesMeleeSwingNormal) {
    PlayerState state;
    state.suit_type = suit::SuitType::k_light;
    state.melee.swing_yaw = yawToQuantum(0.2);
    state.melee.swing_pitch = pitchToQuantum(1.0);  // ~57 degrees up

    double const swing_yaw = yawFromQuantum(state.melee.swing_yaw);
    double const swing_pitch = pitchFromQuantum(state.melee.swing_pitch);

    WeaponBoxPose const pose = meleeBladePose(state, 0.5);  // sweep 0, the arc's centre

    Vec3<double> const expected_up = meleeSwingNormal(swing_yaw, swing_pitch);
    EXPECT_NEAR(pose.up.x, expected_up.x, 1e-9);
    EXPECT_NEAR(pose.up.y, expected_up.y, 1e-9);
    EXPECT_NEAR(pose.up.z, expected_up.z, 1e-9);
    // Not vacuous: the tilt actually moved `up` off world-up.
    EXPECT_GT(std::abs(pose.up.z - 1.0), 1e-3);

    Vec3<double> const expected_forward = meleeSwingDirection(swing_yaw, swing_pitch, 0.0);
    EXPECT_NEAR(pose.forward.x, expected_forward.x, 1e-9);
    EXPECT_NEAR(pose.forward.y, expected_forward.y, 1e-9);
    EXPECT_NEAR(pose.forward.z, expected_forward.z, 1e-9);
}

// --- weaponBoxPoses ---

TEST(WeaponBoxPosesTest, EmptySlotsAreNulloptAndSwapInProgressShowsBothEnds) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    ASSERT_EQ(state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);

    state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.slots.switched_at = switchStampWithTicksLeft(k_slot_switch_ticks);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir, k_now);
    EXPECT_FALSE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_4)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_2)].has_value());
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_1)].has_value());

    // On the switch tick, the new slot (small) is at its idle pose and the old one (sidearm) is
    // at its held pose.
    WeaponBoxPose const expected_small_idle =
        idleWeaponPose(state, aim_dir, InventorySlot::k_weapon_2);
    WeaponBoxPose const expected_sidearm_held =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_1,
                   heldMount(weapon::describe(weapon::WeaponType::k_pistol).category));
    EXPECT_QUANTITY_NEAR(expected_small_idle.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_weapon_2)]->center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_held.center.x,
                         poses[static_cast<std::size_t>(InventorySlot::k_weapon_1)]->center.x,
                         k_tol);

    state.slots.switched_at = switchStampWithTicksLeft(0);
    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const settled =
        weaponBoxPoses(state, aim_dir, k_now);
    WeaponBoxPose const expected_small_held =
        weaponPose(state, aim_dir, InventorySlot::k_weapon_2,
                   heldMount(weapon::describe(weapon::WeaponType::k_chaingun_s).category));
    WeaponBoxPose const expected_sidearm_idle =
        idleWeaponPose(state, aim_dir, InventorySlot::k_weapon_1);
    EXPECT_QUANTITY_NEAR(expected_small_held.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_weapon_2)]->center.x,
                         k_tol);
    EXPECT_QUANTITY_NEAR(expected_sidearm_idle.center.x,
                         settled[static_cast<std::size_t>(InventorySlot::k_weapon_1)]->center.x,
                         k_tol);
}

// weaponBoxPoses's own \detail: "every other slot -> its idle pose" -- an occupied slot that is
// neither the current slot, the previous slot (mid-swap), nor melee must sit exactly at its own
// idleWeaponPose while a DIFFERENT swap is in flight, not merely at the two tested endpoints.
TEST(WeaponBoxPosesTest, EveryOtherOccupiedSlotStaysAtItsIdlePoseDuringASwap) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    ASSERT_NE(state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)],
              weapon::WeaponType::k_none);
    state.slots.previous = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_2);
    state.slots.switched_at =
        switchStampWithTicksLeft(k_slot_switch_ticks / 2);  // mid-swap, not an endpoint
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir, k_now);

    WeaponBoxPose const melee_idle = idleWeaponPose(state, aim_dir, InventorySlot::k_melee);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const& melee_actual = *poses[static_cast<std::size_t>(InventorySlot::k_melee)];
    EXPECT_QUANTITY_NEAR(melee_idle.center.x, melee_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.y, melee_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(melee_idle.center.z, melee_actual.center.z, k_tol);

    WeaponBoxPose const medium_idle = idleWeaponPose(state, aim_dir, InventorySlot::k_weapon_3);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_weapon_3)].has_value());
    WeaponBoxPose const& medium_actual =
        *poses[static_cast<std::size_t>(InventorySlot::k_weapon_3)];
    EXPECT_QUANTITY_NEAR(medium_idle.center.x, medium_actual.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.y, medium_actual.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(medium_idle.center.z, medium_actual.center.z, k_tol);
}

TEST(WeaponBoxPosesTest, MeleeSlotFollowsTheBladePoseDuringASwing) {
    PlayerState state = makeState(suit::SuitType::k_light);
    weapon::Melee const& spec = meleeOf(weapon::WeaponType::k_melee);
    state.melee.cooldown_remaining =
        meleeCooldown(weapon::WeaponType::k_melee) - NanosecondI64{toNanos(spec.swing) / 2 * ns};
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    std::array<std::optional<WeaponBoxPose>, k_inventory_slot_count> const poses =
        weaponBoxPoses(state, aim_dir, k_now);
    ASSERT_TRUE(poses[static_cast<std::size_t>(InventorySlot::k_melee)].has_value());
    WeaponBoxPose const expected = meleeBladePose(state, 0.5);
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
                         weaponBoxHalfExtents(type)};
}

std::vector<Vec3<Length>> barrelCenters(WeaponBoxPose const& envelope, weapon::WeaponType type,
                                        double spin_rad) {
    WeaponPartPoses const poses = weaponPartPoses(envelope, type, spin_rad);
    std::span<WeaponPart const> const parts = weaponParts(type);
    std::vector<Vec3<Length>> centers;
    for (std::size_t i = 0; i < poses.count; ++i) {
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

TEST(WeaponPartPosesTest, SingleBoxWeaponReturnsExactlyOneBoxEqualToTheEnvelope) {
    WeaponBoxPose const envelope = makeAxisAlignedPose(
        Vec3<Length>{100.0 * mm, -50.0 * mm, 20.0 * mm}, Vec3<double>{0.0, 0.0, 1.0},
        Vec3<double>{1.0, 0.0, 0.0}, weaponBoxHalfExtents(weapon::WeaponType::k_pistol));

    WeaponPartPoses const result = weaponPartPoses(envelope, weapon::WeaponType::k_pistol, 0.0);

    ASSERT_EQ(result.count, 1u);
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
    state.suit_type = suit::SuitType::k_light;
    WeaponBoxPose const blade = meleeBladePose(state, 0.5);

    WeaponPartPoses const result = weaponPartPoses(blade, weapon::WeaponType::k_melee, 0.0);

    ASSERT_EQ(result.count, 1u);
    EXPECT_EQ(result.parts[0].shape, WeaponPartShape::k_box);
    EXPECT_QUANTITY_EQ(blade.half_extents.z, result.parts[0].pose.half_extents.z);
    EXPECT_NE(blade.half_extents.z.numerical_value_in(mm),
              weaponBoxHalfExtents(weapon::WeaponType::k_melee).z.numerical_value_in(mm));
}

TEST(WeaponPartPosesTest, ShotgunWithIdentityEnvelopeAtOriginPlacesTwoBoxesAtPlusMinus32mm) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_shotgun);

    WeaponPartPoses const result = weaponPartPoses(envelope, weapon::WeaponType::k_shotgun, 0.0);

    ASSERT_EQ(result.count, 2u);
    std::array<double, 2> xs = {result.parts[0].pose.center.x.numerical_value_in(mm),
                                result.parts[1].pose.center.x.numerical_value_in(mm)};
    std::sort(xs.begin(), xs.end());
    EXPECT_NEAR(xs[0], -32.0, 1e-6);
    EXPECT_NEAR(xs[1], 32.0, 1e-6);
    for (std::size_t i = 0; i < result.count; ++i) {
        EXPECT_EQ(result.parts[i].shape, WeaponPartShape::k_box);
        EXPECT_NEAR(result.parts[i].pose.center.y.numerical_value_in(mm), 0.0, 1e-9);
        EXPECT_NEAR(result.parts[i].pose.center.z.numerical_value_in(mm), 0.0, 1e-9);
    }
}

// The ring radius (how far "up" this barrel sits) is a tunable silhouette value
// (weapon_shape.hpp's k_chaingun_s_parts, grown by PLAN-protector-arm-mines-findings' chaingun
// barrel-size fix) -- pin the relation the design needs (a barrel directly above center, at the
// cluster's own forward offset, standing proud of the envelope's own center) rather than that
// exact figure.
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
    EXPECT_TRUE(centersMatchAsSet(at_zero, at_third, 1e-3 * mm));
}

TEST(WeaponPartPosesTest, ChaingunLBarrelsMapOntoTheSameSetAtAQuarterTurnAndTheBlockStaysPut) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_chaingun_l);
    std::vector<Vec3<Length>> const at_zero =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_l, 0.0);
    std::vector<Vec3<Length>> const at_quarter =
        barrelCenters(envelope, weapon::WeaponType::k_chaingun_l, std::numbers::pi_v<double> / 2.0);
    EXPECT_TRUE(centersMatchAsSet(at_zero, at_quarter, 1e-3 * mm));

    WeaponPartPoses const zero_poses =
        weaponPartPoses(envelope, weapon::WeaponType::k_chaingun_l, 0.0);
    WeaponPartPoses const quarter_poses = weaponPartPoses(
        envelope, weapon::WeaponType::k_chaingun_l, std::numbers::pi_v<double> / 2.0);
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
    WeaponBoxPose const envelope{Vec3<Length>{500.0 * mm, 0.0 * mm, 0.0 * mm},
                                 Vec3<double>{0.0, 1.0, 0.0}, Vec3<double>{1.0, 0.0, 0.0},
                                 Vec3<double>{0.0, 0.0, -1.0},
                                 weaponBoxHalfExtents(weapon::WeaponType::k_shotgun)};

    WeaponPartPoses const result = weaponPartPoses(envelope, weapon::WeaponType::k_shotgun, 0.0);

    ASSERT_EQ(result.count, 2u);
    for (std::size_t i = 0; i < result.count; ++i) {
        Length const along_right =
            dot(result.parts[i].pose.center - envelope.center, envelope.right);
        Length const along_forward =
            dot(result.parts[i].pose.center - envelope.center, envelope.forward);
        Length const along_up = dot(result.parts[i].pose.center - envelope.center, envelope.up);
        EXPECT_NEAR(std::abs(along_right.numerical_value_in(mm)), 32.0, 1e-6);
        EXPECT_NEAR(along_forward.numerical_value_in(mm), 0.0, 1e-6);
        EXPECT_NEAR(along_up.numerical_value_in(mm), 0.0, 1e-6);
    }
}

// --- weaponPartPoses: crossbow limbs (PLAN-impaler) ---

// Every limb's footprint (its box corners, projected through its own rolled basis) must stay
// inside the envelope's width/height at every additional spin angle -- checked directly off the
// posed corners, never a re-derived formula that could drift from the actual placement.
void expectLimbCornersInsideEnvelope(weapon::WeaponType type, double spin_rad) {
    Vec3<Length> const envelope_extents = weaponBoxHalfExtents(type);
    WeaponBoxPose const envelope = identityEnvelope(type);
    WeaponPartPoses const posed = weaponPartPoses(envelope, type, spin_rad);
    ASSERT_EQ(posed.count, weaponParts(type).size());
    std::span<WeaponPart const> const parts = weaponParts(type);
    for (std::size_t i = 0; i < posed.count; ++i) {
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
// limb rolled by pi/2 (no additional spin) has its `right` equal the envelope's own `up` (and
// `up` equal the envelope's own `-right`), the quarter-turn rotation formula applied directly.
TEST(WeaponPartPosesTest, RollRotatesTheLimbsOwnRightAndUpBasis) {
    WeaponBoxPose const envelope = identityEnvelope(weapon::WeaponType::k_impaler_m);
    WeaponPartPoses const posed = weaponPartPoses(envelope, weapon::WeaponType::k_impaler_m, 0.0);
    std::span<WeaponPart const> const parts = weaponParts(weapon::WeaponType::k_impaler_m);

    // Find the limb whose own roll_rad is pi/2 (the M family's second limb, per the design table).
    bool found = false;
    for (std::size_t i = 0; i < posed.count; ++i) {
        if (!parts[i].spins) continue;
        if (std::abs(parts[i].roll_rad - std::numbers::pi_v<double> / 2.0) > 1e-9) continue;
        found = true;
        WeaponBoxPose const& pose = posed.parts[i].pose;
        EXPECT_NEAR(pose.right.x, envelope.up.x, 1e-9);
        EXPECT_NEAR(pose.right.y, envelope.up.y, 1e-9);
        EXPECT_NEAR(pose.right.z, envelope.up.z, 1e-9);
        EXPECT_NEAR(pose.up.x, -envelope.right.x, 1e-9);
        EXPECT_NEAR(pose.up.y, -envelope.right.y, 1e-9);
        EXPECT_NEAR(pose.up.z, -envelope.right.z, 1e-9);
    }
    ASSERT_TRUE(found) << "test setup: impaler M must have a limb rolled by pi/2";
}

// A cylinder's shape is unaffected by the basis roll (its half_extents.x == .y) -- a chaingun
// barrel's own pose is unchanged from before PLAN-impaler for the same reason weaponPartPoses'
// own \detail gives: every barrel's roll_rad is 0.
TEST(WeaponPartPosesTest, EveryChaingunBarrelHasZeroRollRad) {
    for (weapon::WeaponType const type :
         {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
          weapon::WeaponType::k_chaingun_l}) {
        for (WeaponPart const& part : weaponParts(type)) {
            if (!part.spins) continue;
            EXPECT_EQ(part.roll_rad, 0.0) << static_cast<int>(type);
        }
    }
}

// --- chaingunSpinAngle ---

TEST(ChaingunSpinAngleTest, NonChaingunSlotIsZeroEvenWhileCycling) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        weapon::WeaponType::k_pistol;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
        10'000'000 * ns;
    EXPECT_DOUBLE_EQ(chaingunSpinAngle(state, InventorySlot::k_weapon_1, tickFromNanos(0)), 0.0);
}

TEST(ChaingunSpinAngleTest, IdleChaingunSlotIsZero) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = 0 * ns;
    EXPECT_DOUBLE_EQ(chaingunSpinAngle(state, InventorySlot::k_weapon_2, tickFromNanos(0)), 0.0);
}

TEST(ChaingunSpinAngleTest, CyclingChaingunSlotIsWithinAFullTurn) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_chaingun_s;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        10'000'000 * ns;
    double const angle =
        chaingunSpinAngle(state, InventorySlot::k_weapon_2, tickFromNanos(37'000'000));
    EXPECT_GE(angle, 0.0);
    EXPECT_LT(angle, 2.0 * std::numbers::pi_v<double>);
}

TEST(ChaingunSpinAngleTest, AdvancingByOneFireCooldownAdvancesByTwoPiOverBarrelsForEverySize) {
    std::array<std::pair<weapon::WeaponType, InventorySlot>, 3> const cases = {{
        {weapon::WeaponType::k_chaingun_s, InventorySlot::k_weapon_2},
        {weapon::WeaponType::k_chaingun_m, InventorySlot::k_weapon_3},
        {weapon::WeaponType::k_chaingun_l, InventorySlot::k_weapon_4},
    }};
    for (auto const& [type, slot] : cases) {
        PlayerState state;
        state.loadout.weapons[static_cast<std::size_t>(slot)] = type;
        state.slots.cooldown_remaining[static_cast<std::size_t>(slot)] = 10'000'000 * ns;
        TickPoint const before = tickFromNanos(1'000'000);  // arbitrary, not a period multiple

        double const angle_before = chaingunSpinAngle(state, slot, before);
        double const angle_after =
            chaingunSpinAngle(state, slot, before + weapon::describe(type).cooldown);

        double const two_pi = 2.0 * std::numbers::pi_v<double>;
        double const step = two_pi / chaingunBarrelCount(type);
        double const diff = std::fmod(angle_after - angle_before + two_pi, two_pi);
        EXPECT_NEAR(diff, step, 1e-6) << static_cast<int>(type);
    }
}

TEST(ChaingunSpinAngleTest, TimestampAtAMultipleOfThePeriodIsZero) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_chaingun_m;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        5'000'000 * ns;
    std::int64_t const period_ns =
        chaingunBarrelCount(weapon::WeaponType::k_chaingun_m) *
        toNanos(weapon::describe(weapon::WeaponType::k_chaingun_m).cooldown);
    EXPECT_NEAR(chaingunSpinAngle(state, InventorySlot::k_weapon_3, tickFromNanos(period_ns * 3)),
                0.0, 1e-9);
}

// --- crossbowSpinAngle (PLAN-impaler) ---

TEST(CrossbowSpinAngleTest, NonMagazineWeaponIsZero) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_pistol;
    EXPECT_EQ(crossbowSpinAngle(state, InventorySlot::k_weapon_2), 0.0);
}

TEST(CrossbowSpinAngleTest, FullMagazineIsZero) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(weapon::WeaponType::k_impaler_m);
    EXPECT_EQ(crossbowSpinAngle(state, InventorySlot::k_weapon_3), 0.0);
}

// One round fired, mid-cooldown (the burst interval not yet elapsed): the angle has advanced past
// the first step's start but not reached its end.
TEST(CrossbowSpinAngleTest, OneRoundFiredMidCooldownIsStrictlyBetweenZeroAndOneStep) {
    PlayerState state;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        magazineRounds(spec.type) - 1;
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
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
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = 0;
    state.slots.magazine_reload_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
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
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] =
        weapon::WeaponType::k_impaler_m;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_m);
    std::size_t const slot = static_cast<std::size_t>(InventorySlot::k_weapon_3);

    double previous_angle = -1.0;
    for (std::uint8_t fired = 1; fired < magazineRounds(spec.type); ++fired) {
        state.slots.magazine_rounds[slot] =
            static_cast<std::uint8_t>(magazineRounds(spec.type) - fired);
        for (int step10 = 0; step10 <= 10; ++step10) {
            std::int64_t const elapsed_ns = toNanos(spec.cooldown) * step10 / 10;
            state.slots.cooldown_remaining[slot] = spec.cooldown - NanosecondI64{elapsed_ns * ns};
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
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        weapon::WeaponType::k_impaler_s;
    weapon::WeaponDescription const& spec = weapon::describe(weapon::WeaponType::k_impaler_s);
    state.slots.magazine_rounds[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        magazineRounds(spec.type) - 1;
    // Just past the fire tick: almost the full cooldown still remaining, i.e. progress just above
    // 0 -- the very start of the first step.
    state.slots.cooldown_remaining[static_cast<std::size_t>(InventorySlot::k_weapon_2)] =
        spec.cooldown - NanosecondI64{1'000'000 * ns};

    EXPECT_GT(crossbowSpinAngle(state, InventorySlot::k_weapon_2), 0.0);
}

}  // namespace
}  // namespace unbound
