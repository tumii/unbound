#include "src/unbound/physics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/loadout.hpp"

namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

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

// Light at the origin aiming +x with the default loadout, sidearm equipped: the sidearm fires
// from the right-hand firing position, and for a level +x aim the firing point is
// `eye + (o.forward, -o.right, o.up)` (firingPoint's own level +x identity).
TEST(WeaponPoseTest, HeldSidearmMuzzleForLightAtOriginAimingPositiveXIsTheHandFiringPoint) {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_pistol);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);
    EXPECT_DOUBLE_EQ(pose.right.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.y, -1.0);
    EXPECT_DOUBLE_EQ(pose.up.z, 1.0);

    FrameOffsetMm const o = firingOffset(suit::SuitType::k_light, FiringMount::k_hand);
    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, muzzle.z, k_tol);
}

// A Heavy with k_mortar equipped (its own large slot): fired from the left shoulder, ahead, LEFT
// and ABOVE the eye.
TEST(WeaponPoseTest, HeldMortarMuzzleForHeavyAtOriginAimingPositiveXIsAheadLeftAndAbove) {
    PlayerState state = makeState(suit::SuitType::k_heavy);
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_mortar);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FrameOffsetMm const o = firingOffset(suit::SuitType::k_heavy, FiringMount::k_left_shoulder);
    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, muzzle.z, k_tol);
    EXPECT_GT(muzzle.x, eye.x);
    EXPECT_GT(muzzle.y, eye.y);
    EXPECT_GT(muzzle.z, eye.z);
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

// firingWeaponPose's own \pre documents what happens when it's violated (an empty slot): the pose
// is still finite, with zero half extents (weaponBoxHalfExtents(k_none) == 0).
TEST(WeaponPoseTest, EmptySlotStillReturnsAFinitePoseWithZeroHalfExtents) {
    PlayerState state = makeState(suit::SuitType::k_light);
    ASSERT_EQ(state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = firingWeaponPose(state, aim_dir, InventorySlot::k_weapon_4);

    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.z);
    EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
}

// --- the held box is aligned to its firing point ---

// "held.center + forward * half_extents.z + up * weaponMuzzleOffset(type).up == muzzlePoint" -- a
// chaingun round leaves the top of the barrel ring, and the box is placed so that point is the
// firing point.
void expectChaingunMuzzleAddsRingRadiusAlongUp(weapon::WeaponType type, InventorySlot slot) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.loadout.weapons[static_cast<std::size_t>(slot)] = type;
    state.slots.current = static_cast<std::uint8_t>(slot);
    Vec3<double> const aim_dir = normalized(Vec3<double>{1.0, 0.3, -0.1});

    WeaponBoxPose const held = heldWeaponPose(state, aim_dir);
    Vec3<Length> const expected = held.center + held.forward * held.half_extents.z +
                                  held.up * MilliMeterF64{weaponMuzzleOffset(type).up};
    Vec3<Length> const actual = muzzlePoint(state, aim_dir);

    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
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

// weaponMuzzleOffset is zero for every other weapon: pistol/mortar/disc launcher muzzles sit
// exactly at the held pose's own front face.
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

// --- grappleMuzzlePoint ---

// grappleMuzzlePoint is the right-shoulder firing point whatever the arm slot holds and whichever
// slot is equipped; the arm slot's own held box (railgun, or an empty slot's zero box) has its
// front face exactly there.
void expectGrappleMuzzleEqualsRightShoulderMuzzle(suit::SuitType suit,
                                                  weapon::WeaponType arm_weapon,
                                                  Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;
    state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    state.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    WeaponBoxPose const arm_pose = firingWeaponPose(state, aim_dir, InventorySlot::k_arm);
    Vec3<Length> const expected_muzzle =
        arm_pose.center + arm_pose.forward * arm_pose.half_extents.z;
    Vec3<Length> const actual = grappleMuzzlePoint(state, aim_dir);
    Vec3<Length> const firing = firingPoint(state, aim_dir, FiringMount::k_right_shoulder);

    EXPECT_QUANTITY_NEAR(expected_muzzle.x, actual.x, k_tol)
        << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(arm_weapon);
    EXPECT_QUANTITY_NEAR(expected_muzzle.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected_muzzle.z, actual.z, k_tol);
    EXPECT_QUANTITY_NEAR(firing.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(firing.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(firing.z, actual.z, k_tol);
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

// --- the right shoulder mirrors the left shoulder in the aim frame ---

// firing[k_right_shoulder] == mirroredAcrossRight(firing[k_left_shoulder]): ahead and above the eye
// by the same amounts, on the other side.
void expectRightShoulderMirrorsShoulder(suit::SuitType suit, Vec3<double> const& aim_dir) {
    PlayerState state;
    state.suit_type = suit;

    Vec3<Length> const right_point = firingPoint(state, aim_dir, FiringMount::k_right_shoulder);
    Vec3<Length> const left_point = firingPoint(state, aim_dir, FiringMount::k_left_shoulder);
    detail::AimBasis const basis = detail::aimBasis(aim_dir);

    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(dot(left_point - eye, basis.forward),
                         dot(right_point - eye, basis.forward), k_tol);
    EXPECT_QUANTITY_NEAR(-dot(left_point - eye, basis.right), dot(right_point - eye, basis.right),
                         k_tol);
    EXPECT_QUANTITY_NEAR(dot(left_point - eye, basis.up), dot(right_point - eye, basis.up), k_tol);
}

TEST(WeaponPoseTest, RightShoulderMirrorsTheLeftShoulderForALevelAimOnEverySuit) {
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_light, aim_dir);
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_medium, aim_dir);
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_heavy, aim_dir);
}

TEST(WeaponPoseTest, RightShoulderMirrorsTheLeftShoulderForAVerticalAim) {
    expectRightShoulderMirrorsShoulder(suit::SuitType::k_medium, Vec3<double>{0.0, 0.0, 1.0});
}

// --- throwOrigin ---

TEST(ThrowOriginTest, IsTheThrowFiringPoint) {
    PlayerState state = makeState(suit::SuitType::k_light);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FrameOffsetMm const o = firingOffset(suit::SuitType::k_light, FiringMount::k_throw);
    Vec3<Length> const origin = throwOrigin(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, origin.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, origin.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, origin.z, k_tol);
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

}  // namespace
}  // namespace unbound
