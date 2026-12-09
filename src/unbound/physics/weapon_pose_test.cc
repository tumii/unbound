/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/physics/collision.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/hold_table.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

// The tick every pose below is evaluated at.
constexpr TickPoint k_now = tickFromNanos(1'000'000'000);

using namespace mp_units::si::unit_symbols;

// A tolerance for comparisons that should be exact modulo double rounding
// across a unit conversion (mm literal vs. Length's own metre representation).
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

// An aim along `dir` from `state`'s eye: `frame == dir` exactly, the target 1 km out along it (the
// aim of an agent without an aim point).
WeaponAim along(PlayerState const& state, Vec3<double> const& dir) {
    return WeaponAim{dir, eyePoint(state) + dir * k_view_aim_distance_mm};
}

PlayerState makeState(suit::SuitType suit) {
    PlayerState state;
    state.spawn.suit_type = suit;
    Loadout const loadout = defaultLoadout(suit);
    state.spawn.loadout.weapons = loadout.weapons;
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
    state.live.look.view_yaw = yawToQuantum(1.234);
    state.live.look.view_pitch = pitchToQuantum(-0.4);

    Vec3<double> const actual = aimDirFromViewAngles(state);
    Vec3<double> const expected = aimDirFromYawPitch(yawFromQuantum(state.live.look.view_yaw),
                                                     pitchFromQuantum(state.live.look.view_pitch));
    EXPECT_NEAR(actual.x, expected.x, 1e-12);
    EXPECT_NEAR(actual.y, expected.y, 1e-12);
    EXPECT_NEAR(actual.z, expected.z, 1e-12);
}

// --- heldWeaponPose / muzzlePoint ---

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

// Light at the origin aiming +x with the default loadout, sidearm equipped: the side-arm carrier
// holds the pistol by its own hold curve, its barrel along the level view, and the single-muzzle
// pistol fires from the held gun's muzzle anchor.
TEST(WeaponPoseTest, HeldSidearmMuzzleForLightAtOriginAimingPositiveXIsTheHeldGunsMuzzleAnchor) {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_pistol);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, along(state, aim_dir));
    EXPECT_GT(dot(pose.right, Vec3<double>{0.0, -1.0, 0.0}), 0.95);
    EXPECT_GT(pose.up.z, 0.95);

    HeldGun const held =
        heldGunMuzzleAnchor(state, aim_dir, weapon::WeaponType::k_pistol, HoldClass::k_side_arm);
    expectPointNear(held.muzzle_anchor, muzzlePoint(state, along(state, aim_dir), 0));
}

// A Heavy with k_mortar equipped (its own large slot): held by the large carrier's curve, on the
// left of the eye.
TEST(WeaponPoseTest, HeldMortarMuzzleForHeavyAtOriginAimingPositiveXIsTheLargeHoldOnTheLeft) {
    PlayerState state = makeState(suit::SuitType::k_heavy);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_mortar);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    Vec3<Length> const muzzle = muzzlePoint(state, along(state, aim_dir), 0);
    expectPointNear(
        heldGunMuzzleAnchor(state, aim_dir, weapon::WeaponType::k_mortar, HoldClass::k_large)
            .muzzle_anchor,
        muzzle);
    EXPECT_GT(muzzle.y, eyePoint(state).y);
}

// A vertical aim frame has no heading of its own: the hold frame takes headingBasis' fallback
// heading (+x), whose right is world -y, and the held gun's right follows it; the pose stays
// orthonormal and finite.
TEST(WeaponPoseTest, HeldPoseTakesTheFallbackHeadingsRightWhenAimIsVerticalAndStaysFinite) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    Vec3<double> const aim_dir{0.0, 0.0, 1.0};

    WeaponBoxPose const pose = heldWeaponPose(state, along(state, aim_dir));
    EXPECT_GT(dot(pose.right, Vec3<double>{0.0, -1.0, 0.0}), 0.95);
    EXPECT_NEAR(magnitude(pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9);

    Vec3<Length> const muzzle = muzzlePoint(state, along(state, aim_dir), 0);
    EXPECT_TRUE(std::isfinite(muzzle.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.z.numerical_value_in(mm)));
}

// firingWeaponPose's own \pre documents what happens when it's violated (an empty slot): the pose
// is still finite, with zero half extents (weaponBoxHalfExtents(k_none) == 0).
TEST(WeaponPoseTest, EmptySlotStillReturnsAFinitePoseWithZeroHalfExtents) {
    PlayerState state = makeState(suit::SuitType::k_light);
    ASSERT_EQ(state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)],
              weapon::WeaponType::k_none);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose =
        firingWeaponPose(state, along(state, aim_dir), InventorySlot::k_weapon_4);

    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(0.0 * mm, pose.half_extents.z);
    EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
}

// --- the held box is aligned to its muzzle ---

// muzzlePoint is the drawn point `held.center + forward * half_extents.z + right * m.right + up *
// m.up + forward * m.forward` of the held box, `m` the muzzle the shot's spawn count picks -- a
// chaingun round leaves the top of the barrel ring (off the box's front-face centre along `up`).
void expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType type, InventorySlot slot,
                                       std::uint64_t spawned_before) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] = type;
    state.live.slots.current = static_cast<std::uint8_t>(slot);
    WeaponAim const aim = along(state, normalized(Vec3<double>{1.0, 0.3, -0.1}));

    WeaponBoxPose const held = heldWeaponPose(state, aim);
    FrameOffsetMm const m = weaponMuzzles(type)[muzzleIndexForShot(type, spawned_before)];
    Vec3<Length> const expected =
        held.center + held.forward * held.half_extents.z + held.right * MilliMeterF64{m.right} +
        held.up * MilliMeterF64{m.up} + held.forward * MilliMeterF64{m.forward};
    Vec3<Length> const actual = muzzlePoint(state, aim, spawned_before);

    SCOPED_TRACE(std::string(weapon::name(type)));
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

TEST(MuzzlePointTest, ChaingunSMLMuzzleSitsOnTheDrawnBarrelRingOfTheHeldPose) {
    for (std::uint64_t const spawned_before : {0ULL, 1ULL}) {
        expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_chaingun_s,
                                          InventorySlot::k_weapon_2, spawned_before);
        expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_chaingun_m,
                                          InventorySlot::k_weapon_3, spawned_before);
        expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_chaingun_l,
                                          InventorySlot::k_weapon_4, spawned_before);
    }
}

TEST(MuzzlePointTest, PistolMortarAndDiscLauncherMuzzlesSitOnTheDrawnMuzzleOfTheHeldPose) {
    expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_pistol, InventorySlot::k_weapon_1, 0);
    expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_mortar, InventorySlot::k_weapon_4, 0);
    expectMuzzlePointIsTheDrawnMuzzle(weapon::WeaponType::k_disc_launcher_m,
                                      InventorySlot::k_weapon_3, 0);
}

// --- grappleMuzzlePoint ---

// grappleMuzzlePoint is the muzzle anchor of the grapple launcher held by the arm's hold curve,
// whatever the arm slot holds and whichever slot is equipped.
void expectGrappleMuzzleIsTheHeldLaunchersMuzzle(suit::SuitType suit, weapon::WeaponType arm_weapon,
                                                 Vec3<double> const& aim_dir) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    Vec3<Length> const expected =
        heldGunMuzzleAnchor(state, aim_dir, weapon::WeaponType::k_grapple, HoldClass::k_arm)
            .muzzle_anchor;
    Vec3<Length> const actual = grappleMuzzlePoint(state, aim_dir);
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol)
        << "suit=" << static_cast<int>(suit) << " weapon=" << static_cast<int>(arm_weapon);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

TEST(GrappleMuzzlePointTest,
     IsTheArmHeldLaunchersMuzzleForEverySuitEveryArmWeaponAndEveryAimRegardlessOfCurrentSlot) {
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
                expectGrappleMuzzleIsTheHeldLaunchersMuzzle(suit, weapon, aim);
            }
        }
    }
}

// --- aimBasis(aim_dir, heading): the near-vertical roll follows the heading ---

void expectBasisOrthonormal(detail::AimBasis const& b) {
    EXPECT_NEAR(magnitude(b.right), 1.0, 1e-9);
    EXPECT_NEAR(magnitude(b.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.right), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.forward, b.up), 0.0, 1e-9);
    EXPECT_NEAR(dot(b.right, b.up), 0.0, 1e-9);
}

Vec3<double> headingRight(double yaw) {
    return cross(Vec3<double>{std::cos(yaw), std::sin(yaw), 0.0}, Vec3<double>{0.0, 0.0, 1.0});
}

TEST(AimBasisWithHeadingTest, UpToTheNearVerticalThresholdItIsThePlainBasis) {
    double const z_max = k_weapon_pose_near_vertical_dot;
    for (double const z : {0.0, 0.5, -0.9, z_max, -z_max}) {
        for (double const az : {0.0, 1.0, -2.5}) {
            double const s = std::sqrt(1.0 - z * z);
            Vec3<double> const aim{s * std::cos(az), s * std::sin(az), z};
            for (double const heading_yaw : {0.0, 2.0, az}) {
                Vec3<double> const heading{std::cos(heading_yaw), std::sin(heading_yaw), 0.0};
                detail::AimBasis const got = detail::aimBasis(aim, heading);
                detail::AimBasis const plain = detail::aimBasis(aim);
                EXPECT_EQ(got.right.x, plain.right.x);
                EXPECT_EQ(got.right.y, plain.right.y);
                EXPECT_EQ(got.right.z, plain.right.z);
                EXPECT_EQ(got.up.x, plain.up.x);
                EXPECT_EQ(got.up.y, plain.up.y);
                EXPECT_EQ(got.up.z, plain.up.z);
            }
        }
    }
}

TEST(AimBasisWithHeadingTest, IsContinuousAcrossTheNearVerticalThreshold) {
    double const z0 = k_weapon_pose_near_vertical_dot;
    double const az = 0.3;
    for (double const sign : {1.0, -1.0}) {
        for (double const heading_off : {0.0, 0.7, -1.4}) {
            Vec3<double> const heading{std::cos(az + heading_off), std::sin(az + heading_off), 0.0};
            auto const at = [&](double z) {
                double const s = std::sqrt(1.0 - z * z);
                return detail::aimBasis(Vec3<double>{s * std::cos(az), s * std::sin(az), sign * z},
                                        heading);
            };
            detail::AimBasis const below = at(z0 - 1e-10);
            detail::AimBasis const above = at(z0 + 1e-10);
            SCOPED_TRACE(std::to_string(sign) + " " + std::to_string(heading_off));
            EXPECT_LT(magnitude(above.right - below.right), 1e-5);
            EXPECT_LT(magnitude(above.up - below.up), 1e-5);
        }
    }
}

TEST(AimBasisWithHeadingTest, ForAnAimAlongTheHeadingRightIsTheHeadingsRightAtEveryPitch) {
    for (double const yaw : {0.0, 1.2, 3.0, -2.2}) {
        Vec3<double> const heading{std::cos(yaw), std::sin(yaw), 0.0};
        for (double const pitch_deg : {0.0, 60.0, 87.5, 89.0, 89.99, -88.0, -89.0}) {
            detail::AimBasis const b = detail::aimBasis(
                aimDirFromYawPitch(yaw, pitch_deg * std::numbers::pi / 180.0), heading);
            SCOPED_TRACE(std::to_string(yaw) + " " + std::to_string(pitch_deg));
            expectBasisOrthonormal(b);
            Vec3<double> const h = headingRight(yaw);
            EXPECT_NEAR(b.right.x, h.x, 1e-9);
            EXPECT_NEAR(b.right.y, h.y, 1e-9);
            EXPECT_NEAR(b.right.z, h.z, 1e-9);
        }
    }
}

TEST(AimBasisWithHeadingTest, AVerticalAimTakesExactlyTheHeadingsRight) {
    for (double const yaw : {0.0, 0.9, -2.7}) {
        for (double const z : {1.0, -1.0}) {
            detail::AimBasis const b = detail::aimBasis(
                Vec3<double>{0.0, 0.0, z}, Vec3<double>{std::cos(yaw), std::sin(yaw), 0.0});
            Vec3<double> const h = headingRight(yaw);
            EXPECT_NEAR(b.right.x, h.x, 1e-12);
            EXPECT_NEAR(b.right.y, h.y, 1e-12);
            EXPECT_NEAR(b.right.z, h.z, 1e-12);
            expectBasisOrthonormal(b);
        }
    }
}

// At the aim-frame cap (view pitch +-89 deg) the held gun's roll follows the view yaw the same way
// at every yaw (on the heading's right side, never flipped), never a world axis.
TEST(WeaponPoseTest, AtTheElevationCapTheHeldPosesRightFollowsTheViewYawAtEveryYaw) {
    for (double const pitch_deg : {89.0, -89.0}) {
        double first_dot = 0.0;
        double first_z = 0.0;
        for (int q = 0; q < 65536; q += 1024) {
            PlayerState state = makeState(suit::SuitType::k_medium);
            state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
            state.live.look.view_yaw = static_cast<std::uint16_t>(q);
            state.live.look.view_pitch = pitchToQuantum(pitch_deg * std::numbers::pi / 180.0);
            WeaponBoxPose const pose = heldWeaponPose(state, weaponAimOf(state));
            double const d =
                dot(pose.right, headingRight(yawFromQuantum(state.live.look.view_yaw)));
            SCOPED_TRACE(std::to_string(pitch_deg) + " " + std::to_string(q));
            EXPECT_GT(d, 0.0);
            EXPECT_NEAR(pose.right.z, 0.0, 1e-9);
            if (q == 0) {
                first_dot = d;
                first_z = pose.right.z;
            }
            EXPECT_NEAR(d, first_dot, 1e-6);
            EXPECT_NEAR(pose.right.z, first_z, 1e-6);
        }
    }
}

// The hand-held gun's roll about its barrel turns continuously with the pitch where it turns
// fastest, looking steeply down (-75 to -89 degrees): between view pitches 0.05 degrees apart its
// `right` and `up` turn by less than 1 degree (measured: at most 0.4; a roll flip would turn
// them by up to 180), for every suit and every hand-held slot of its default loadout.
TEST(WeaponPoseTest, TheHandHeldGunsRollTurnsContinuouslyLookingSteeplyDown) {
    constexpr double k_step_deg = 0.05;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const state = makeState(suit);
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            if (state.spawn.loadout.weapons[i] == weapon::WeaponType::k_none) continue;
            HoldClass const cls = holdClassForSlot(suit, slot, state.spawn.loadout.weapons);
            if (cls != HoldClass::k_side_arm && cls != HoldClass::k_small &&
                cls != HoldClass::k_medium) {
                continue;
            }
            auto const pose = [&](double pitch_deg) {
                return firingWeaponPose(
                    state,
                    along(state, aimDirFromYawPitch(0.0, pitch_deg * std::numbers::pi / 180.0)),
                    slot);
            };
            WeaponBoxPose previous = pose(-75.0);
            for (int k = 1; -75.0 - k * k_step_deg >= -89.0 - 1e-9; ++k) {
                double const pitch_deg = -75.0 - k * k_step_deg;
                WeaponBoxPose const current = pose(pitch_deg);
                double const right_turn_deg =
                    std::acos(std::clamp(dot(previous.right, current.right), -1.0, 1.0)) * 180.0 /
                    std::numbers::pi;
                double const up_turn_deg =
                    std::acos(std::clamp(dot(previous.up, current.up), -1.0, 1.0)) * 180.0 /
                    std::numbers::pi;
                SCOPED_TRACE(std::string(suit::name(suit)) + " slot " + std::to_string(i) +
                             " pitch " + std::to_string(pitch_deg));
                EXPECT_LT(right_turn_deg, 1.0);
                EXPECT_LT(up_turn_deg, 1.0);
                previous = current;
            }
        }
    }
}

// --- throwOrigin ---

TEST(ThrowOriginTest, LevelPlusXForTheLightIsTheEyePlusTheOffset) {
    PlayerState state = makeState(suit::SuitType::k_light);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FrameOffsetMm const o = throwOffset(suit::SuitType::k_light);
    Vec3<Length> const origin = throwOrigin(state, aim_dir);
    Vec3<Length> const eye = eyePoint(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, origin.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, origin.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, origin.z, k_tol);
}

// --- meleeSwingDirection / meleeSwingNormal ---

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

// --- throwOrigin, muzzlePoint, holdClassForSlot, the held box ---

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// Level aims at yaw 0/90/180/270, pitched +-45 degrees, and exactly vertical.
std::array<Vec3<double>, 8> rigidAims() {
    double const half_pi = std::numbers::pi_v<double> / 2.0;
    double const quarter_pi = std::numbers::pi_v<double> / 4.0;
    return {aimDirFromYawPitch(0.0, 0.0),
            aimDirFromYawPitch(half_pi, 0.0),
            aimDirFromYawPitch(2.0 * half_pi, 0.0),
            aimDirFromYawPitch(3.0 * half_pi, 0.0),
            aimDirFromYawPitch(0.7, quarter_pi),
            aimDirFromYawPitch(-2.1, -quarter_pi),
            Vec3<double>{0.0, 0.0, 1.0},
            Vec3<double>{0.0, 0.0, -1.0}};
}

Length offsetLength(FrameOffsetMm o) { return magnitude(weaponFrameVec(o)); }

TEST(EyePointTest, AtALevelLookIsTheEyeRestPointAboveTheFeetInsideTheUpperHalf) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{1500 * mm, -2000 * mm, 3000 * mm};
        ASSERT_EQ(state.live.look.view_pitch, 0);
        ASSERT_EQ(state.live.look.view_yaw, 0);
        Vec3<Length> const eye = eyePoint(state);
        MilliMeterF64 const ahead{eyeRestPoint(suitGeometry(suit).body_proportions).forward};
        EXPECT_GT(ahead, 0.0 * mm);
        EXPECT_QUANTITY_NEAR(1500.0 * mm + ahead, eye.x, k_tol);
        EXPECT_QUANTITY_NEAR(-2000.0 * mm, eye.y, k_tol);
        EXPECT_QUANTITY_NEAR(3000.0 * mm + eyeHeightMm(suit), eye.z, k_tol);
        MilliMeterF64 const height{suit::describe(suit).height};
        EXPECT_GT(eyeHeightMm(suit), height / 2.0);
        EXPECT_LT(eyeHeightMm(suit), height);
    }
}

TEST(ThrowOriginTest, DistanceFromTheEyeIsTheOffsetLengthForEverySuitAndAim) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        Length const expected = offsetLength(throwOffset(suit));
        for (Vec3<double> const& aim : rigidAims()) {
            EXPECT_QUANTITY_NEAR(expected, magnitude(throwOrigin(state, aim) - eyePoint(state)),
                                 k_tol)
                << suit::name(suit);
        }
    }
}

Vec3<Length> fromFeet(PlayerState const& state, Vec3<Length> const& point) {
    return point - Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
}

// A single-muzzle weapon's round leaves the current slot's held gun's muzzle anchor.
TEST(MuzzlePointTest, ASingleMuzzleWeaponLeavesTheCurrentSlotsHeldGunsMuzzleAnchor) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2200 * mm, 150 * mm};
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_arm}) {
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            weapon::WeaponType const w =
                state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
            if (w == weapon::WeaponType::k_none || weaponMuzzles(w).size() != 1) continue;
            HoldClass const cls = holdClassForSlot(suit, slot, state.spawn.loadout.weapons);
            for (Vec3<double> const& aim : rigidAims()) {
                expectPointNear(heldGunMuzzleAnchor(state, aim, w, cls).muzzle_anchor,
                                muzzlePoint(state, along(state, aim), 0));
            }
        }
    }
}

// Between whole-degree aims the point moves less than 30 mm (no jump at a key or across level).
TEST(MuzzlePointTest, AWholeDegreePitchSweepHasNoJumpIncludingAcrossLevel) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_arm}) {
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            for (double const yaw : {0.0, 0.7, -2.1}) {
                Vec3<Length> previous =
                    muzzlePoint(state, along(state, aimDirFromYawPitch(yaw, -89.0 * deg)), 0);
                for (int pitch_deg = -88; pitch_deg <= 89; ++pitch_deg) {
                    Vec3<Length> const point = muzzlePoint(
                        state, along(state, aimDirFromYawPitch(yaw, pitch_deg * deg)), 0);
                    EXPECT_LT(magnitude(point - previous), 30.0 * mm)
                        << suit::name(suit) << " slot " << static_cast<int>(slot) << " pitch "
                        << pitch_deg;
                    previous = point;
                }
            }
        }
    }
}

TEST(ThrowOriginTest, TranslatingTheBodyTranslatesThePointByTheSameVector) {
    Vec3<Length> const shift{2.5 * m, -1.25 * m, 7.0 * m};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const at_origin = makeState(suit);
        PlayerState moved = at_origin;
        moved.live.body.position = Vec3Point<ExactLength>{2500 * mm, -1250 * mm, 7000 * mm};
        for (Vec3<double> const& aim : rigidAims()) {
            expectPointNear(throwOrigin(at_origin, aim) + shift, throwOrigin(moved, aim));
        }
    }
}

TEST(ThrowOriginTest, LevelPlusXIsEyePlusForwardMinusRightPlusUp) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        FrameOffsetMm const o = throwOffset(suit);
        expectPointNear(eyePoint(state) + Vec3<Length>{o.forward, -o.right, o.up},
                        throwOrigin(state, aim));
    }
}

// At a level aim the release point projects inside the first-person frame (throwOrigin: "a point
// inside the first-person frame, right of and above the view centre"): in the aim basis
// right / forward <= 0.8 and up / forward <= 0.5, on every suit and at several yaws.
TEST(ThrowOriginTest, AtALevelAimTheReleasePointProjectsInsideTheFirstPersonFrame) {
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (double const yaw : {0.0, 1.0, 2.5, -2.0}) {
            Vec3<double> const forward = aimDirFromYawPitch(yaw, 0.0);
            Vec3<double> const right = normalized(cross(forward, world_up));
            Vec3<Length> const d = throwOrigin(state, forward) - eyePoint(state);
            Length const ahead = dot(forward, d);
            Length const to_right = dot(right, d);
            Length const above = dot(world_up, d);
            ASSERT_GT(ahead, 0.0 * mm) << suit::name(suit);
            EXPECT_GT(to_right, 0.0 * mm) << suit::name(suit);
            EXPECT_GE(above, -k_tol) << suit::name(suit);
            EXPECT_LE(to_right, 0.8 * ahead + k_tol) << suit::name(suit) << " yaw " << yaw;
            EXPECT_LE(above, 0.5 * ahead + k_tol) << suit::name(suit) << " yaw " << yaw;
        }
    }
}

TEST(MuzzlePointTest, NearVerticalAimsStayFinite) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (double const z : {0.9995, -0.9995}) {
            Vec3<double> const aim = normalized(Vec3<double>{std::sqrt(1.0 - (z * z)), 0.0, z});
            for (Vec3<Length> const& point :
                 {throwOrigin(state, aim), muzzlePoint(state, along(state, aim), 0)}) {
                EXPECT_TRUE(std::isfinite(point.x.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.y.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.z.numerical_value_in(mm)));
            }
        }
    }
}

TEST(HoldClassForSlotTest, ArmSlotAlwaysHoldsByTheArmCurve) {
    for (weapon::WeaponType const arm_weapon :
         {weapon::WeaponType::k_railgun, weapon::k_default_arm_throw, weapon::WeaponType::k_grapple,
          weapon::WeaponType::k_none}) {
        SlotWeapons weapons = k_all_melee_weapons;
        weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
        for (suit::SuitType const suit : k_suits) {
            EXPECT_EQ(holdClassForSlot(suit, InventorySlot::k_arm, weapons), HoldClass::k_arm)
                << weapon::name(arm_weapon);
        }
    }
}

TEST(HoldClassForSlotTest, ALoneWeaponIsHeldByItsOwnCategorysCarrierInAnyPosition) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            for (weapon::WeaponType const w :
                 {weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_s,
                  weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_mortar}) {
                SlotWeapons weapons = k_all_melee_weapons;
                weapons[static_cast<std::size_t>(slot)] = w;
                EXPECT_EQ(holdClassForSlot(suit, slot, weapons), *holdClass(weapon::category(w)))
                    << suit::name(suit) << " " << weapon::name(w)
                    << " slot=" << static_cast<int>(slot);
            }
        }
    }
}

TEST(HoldClassForSlotTest, EveryDefaultLoadoutSlotIsHeldByItsCarriersClass) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            HoldClass const expected =
                slot == InventorySlot::k_arm
                    ? HoldClass::k_arm
                    : holdClass(carrierClass(suit, weapons, slot)).value_or(HoldClass::k_small);
            EXPECT_EQ(holdClassForSlot(suit, slot, weapons), expected)
                << suit::name(suit) << " slot " << i;
        }
    }
}

TEST(HoldClassForSlotTest, HeavysSecondMediumRidesTheLargeCarrier) {
    SlotWeapons weapons = k_all_melee_weapons;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = weapon::WeaponType::k_chaingun_m;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_m;
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    EXPECT_EQ(holdClassForSlot(suit::SuitType::k_heavy, InventorySlot::k_weapon_3, weapons),
              HoldClass::k_medium);
    EXPECT_EQ(holdClassForSlot(suit::SuitType::k_heavy, InventorySlot::k_weapon_4, weapons),
              HoldClass::k_large);
}

TEST(HoldClassForSlotTest, MediumsThreePistolsAreHeldBySideArmSmallMedium) {
    SlotWeapons weapons = k_all_melee_weapons;
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_pistol;
    }
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    EXPECT_EQ(holdClassForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_1, weapons),
              HoldClass::k_side_arm);
    EXPECT_EQ(holdClassForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_2, weapons),
              HoldClass::k_small);
    EXPECT_EQ(holdClassForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_3, weapons),
              HoldClass::k_medium);
}

TEST(ThrowOriginTest, ExactlyVerticalAimsStayFinite) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (double const z : {1.0, -1.0}) {
            Vec3<Length> const point = throwOrigin(state, Vec3<double>{0.0, 0.0, z});
            EXPECT_TRUE(std::isfinite(point.x.numerical_value_in(mm))) << suit::name(suit);
            EXPECT_TRUE(std::isfinite(point.y.numerical_value_in(mm))) << suit::name(suit);
            EXPECT_TRUE(std::isfinite(point.z.numerical_value_in(mm))) << suit::name(suit);
        }
    }
}

// For one slot: the axes are the held gun's basis, extents from the envelope, and the weapon's
// muzzle anchor (front-face centre plus the rotated anchor offset) exactly on the held gun's
// muzzle anchor.
void expectFiringPoseIsTheHeldGun(PlayerState const& state, InventorySlot slot,
                                  Vec3<double> const& aim_dir) {
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponAim const aim = along(state, aim_dir);
    WeaponBoxPose const pose = firingWeaponPose(state, aim, slot);
    HeldGun const held = heldGunMuzzleAnchor(
        state, aim.frame, w,
        holdClassForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons));
    EXPECT_NEAR(pose.forward.x, held.basis.forward.x, 1e-12);
    EXPECT_NEAR(pose.forward.y, held.basis.forward.y, 1e-12);
    EXPECT_NEAR(pose.forward.z, held.basis.forward.z, 1e-12);
    Vec3<Length> const extents = w == weapon::WeaponType::k_grapple
                                     ? weaponFrameVec(k_grapple_launcher_half_extents)
                                     : weaponFrameVec(weaponBoxHalfExtents(w));
    EXPECT_QUANTITY_EQ(extents.x, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(extents.y, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(extents.z, pose.half_extents.z);
    FrameOffsetMm const m = weaponMuzzleAnchor(w);
    Vec3<Length> const muzzle =
        pose.center + pose.forward * pose.half_extents.z + pose.right * MilliMeterF64{m.right} +
        pose.up * MilliMeterF64{m.up} + pose.forward * MilliMeterF64{m.forward};
    SCOPED_TRACE(std::string(suit::name(state.spawn.suit_type)) + " " +
                 std::string(weapon::name(w)));
    expectPointNear(held.muzzle_anchor, muzzle);
}

TEST(FiringWeaponPoseTest, EveryDefaultLoadoutWeaponIsTheHeldGunInEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
              InventorySlot::k_weapon_4, InventorySlot::k_arm}) {
            if (state.spawn.loadout.weapons[static_cast<std::size_t>(slot)] ==
                weapon::WeaponType::k_none) {
                continue;
            }
            for (Vec3<double> const& aim : rigidAims()) {
                expectFiringPoseIsTheHeldGun(state, slot, aim);
            }
        }
    }
}

TEST(FiringWeaponPoseTest, ChaingunMuzzleAnchorIsCarriedOntoTheHeldGunsAnchorInEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
              weapon::WeaponType::k_chaingun_l}) {
            PlayerState state = makeState(suit);
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
            ASSERT_GT(weaponMuzzleAnchor(w).up, 0 * mm);
            for (Vec3<double> const& aim : rigidAims()) {
                expectFiringPoseIsTheHeldGun(state, InventorySlot::k_weapon_2, aim);
            }
        }
    }
}

TEST(HeldWeaponPoseTest, IsTheFiringPoseOfTheCurrentSlot) {
    Vec3<double> const aim = normalized(Vec3<double>{0.4, -0.8, 0.3});
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_arm}) {
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            WeaponBoxPose const held = heldWeaponPose(state, along(state, aim));
            WeaponBoxPose const firing = firingWeaponPose(state, along(state, aim), slot);
            expectPointNear(firing.center, held.center);
            expectPointNear(firing.half_extents, held.half_extents);
            EXPECT_NEAR(dot(held.forward, firing.forward), 1.0, 1e-12);
            EXPECT_NEAR(dot(held.right, firing.right), 1.0, 1e-12);
            EXPECT_NEAR(dot(held.up, firing.up), 1.0, 1e-12);
        }
    }
}

TEST(MuzzlePointTest, ForEverySingleMuzzleDefaultWeaponIsTheHeldGunsAnchor) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        for (InventorySlot const slot :
             {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3,
              InventorySlot::k_weapon_4, InventorySlot::k_arm}) {
            weapon::WeaponType const w =
                state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
            if (w == weapon::WeaponType::k_none ||
                weapon::category(w) == weapon::WeaponCategoryType::k_melee ||
                weaponMuzzles(w).size() != 1) {
                continue;
            }
            state.live.slots.current = static_cast<std::uint8_t>(slot);
            for (Vec3<double> const& aim : rigidAims()) {
                expectPointNear(
                    heldGunMuzzleAnchor(state, aim, w,
                                        holdClassForSlot(suit, slot, state.spawn.loadout.weapons))
                        .muzzle_anchor,
                    muzzlePoint(state, along(state, aim), 0));
            }
        }
    }
}

// Two guns on the same carrier are held by the same curve: their holder contact points
// (`weaponGripPoint`) sit on the same world grip, whatever their lengths.
TEST(MuzzlePointTest, TwoWeaponsOnTheSameCarrierAreHeldAtTheSameGrip) {
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_disc_launcher_s),
              weapon::category(weapon::WeaponType::k_grenade_launcher_s));
    Vec3<double> const aim = normalized(Vec3<double>{0.2, 0.9, -0.3});
    for (suit::SuitType const suit : k_suits) {
        PlayerState disc = makeState(suit);
        auto const grip = [&](weapon::WeaponType w) {
            HeldGun const held = heldGunMuzzleAnchor(disc, aim, w, HoldClass::k_small);
            FrameOffsetMm const c = weaponGripPoint(w, weapon::WeaponCategoryType::k_small);
            return held.muzzle_anchor + held.basis.right * MilliMeterF64{c.right} +
                   held.basis.forward * MilliMeterF64{c.forward} +
                   held.basis.up * MilliMeterF64{c.up};
        };
        expectPointNear(grip(weapon::WeaponType::k_disc_launcher_s),
                        grip(weapon::WeaponType::k_grenade_launcher_s));
    }
}

// throwOrigin's Doxygen: at least `throwOffset(suit).right` from the capsule axis for
// every aim, straight up and down included.
TEST(ThrowOriginTest, ClearsTheCapsuleAxisByTheThrowOffsetsRightForEverySuitAndAim) {
    double const deg_to_rad = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2500 * mm, 100 * mm};
        Length const clearance = MilliMeterF64{throwOffset(suit).right} - 1e-6 * mm;
        for (int yaw_step = 0; yaw_step < 8; ++yaw_step) {
            for (double const pitch_deg : {-90.0, -60.0, -39.0, -10.0, 0.0, 25.0, 39.0, 90.0}) {
                Vec3<double> const aim =
                    aimDirFromYawPitch(yaw_step * 45.0 * deg_to_rad, pitch_deg * deg_to_rad);
                Vec3<Length> const from_eye = throwOrigin(state, aim) - eyePoint(state);
                Length const axis_distance =
                    magnitude(Vec3<Length>{from_eye.x, from_eye.y, 0.0 * mm});
                EXPECT_GE(axis_distance, clearance)
                    << suit::name(suit) << " yaw_step " << yaw_step << " pitch " << pitch_deg;
            }
        }
    }
}

TEST(GrappleMuzzlePointTest, IsUnchangedWhenTheArmSlotsContentChanges) {
    Vec3<double> const aim = normalized(Vec3<double>{-0.5, 0.5, 0.4});
    for (suit::SuitType const suit : k_suits) {
        PlayerState railgun = makeState(suit);
        railgun.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        PlayerState thrower = railgun;
        thrower.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::k_default_arm_throw;
        PlayerState grapple = railgun;
        grapple.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_grapple;
        expectPointNear(grappleMuzzlePoint(railgun, aim), grappleMuzzlePoint(thrower, aim));
        expectPointNear(grappleMuzzlePoint(railgun, aim), grappleMuzzlePoint(grapple, aim));
    }
}

// For a single-muzzle side arm the muzzle is exactly the side-arm hold's muzzle anchor on every
// suit, whatever the side arm's envelope.
TEST(MuzzlePointTest, SingleMuzzleSideArmLeavesFromTheSlotsFiringPointOnEverySuit) {
    int checked = 0;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
              weapon::WeaponType::k_thumper, weapon::WeaponType::k_ball_launcher,
              weapon::WeaponType::k_impaler_xs, weapon::WeaponType::k_imploder_xs}) {
            if (weaponMuzzles(w).size() != 1) continue;
            PlayerState state = makeState(suit);
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
            state.live.slots.current = static_cast<std::size_t>(InventorySlot::k_weapon_1);
            WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
            Vec3<Length> const firing =
                heldGunMuzzleAnchor(state, aim.frame, w, HoldClass::k_side_arm).muzzle_anchor;
            Vec3<Length> const muzzle = muzzlePoint(state, aim, 0);
            EXPECT_QUANTITY_NEAR(muzzle.x, firing.x, k_tol) << weapon::name(w);
            EXPECT_QUANTITY_NEAR(muzzle.y, firing.y, k_tol) << weapon::name(w);
            EXPECT_QUANTITY_NEAR(muzzle.z, firing.z, k_tol) << weapon::name(w);
            ++checked;
        }
    }
    EXPECT_GE(checked, 15);
}

// --- The factored held gun and boxes ---

void expectSameBits(Vec3<Length> const& a, Vec3<Length> const& b) {
    EXPECT_EQ(a.x.numerical_value_in(mm), b.x.numerical_value_in(mm));
    EXPECT_EQ(a.y.numerical_value_in(mm), b.y.numerical_value_in(mm));
    EXPECT_EQ(a.z.numerical_value_in(mm), b.z.numerical_value_in(mm));
}

void expectSameBits(Vec3<double> const& a, Vec3<double> const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

void expectSameBox(WeaponBoxPose const& a, WeaponBoxPose const& b) {
    expectSameBits(a.center, b.center);
    expectSameBits(a.forward, b.forward);
    expectSameBits(a.right, b.right);
    expectSameBits(a.up, b.up);
    expectSameBits(a.half_extents, b.half_extents);
}

// The layout's pitch set (-89, -85, -80, ..., 85, 89 degrees).
std::vector<int> layoutPitches() {
    std::vector<int> pitches{-89};
    for (int p = -85; p <= 85; p += 5) pitches.push_back(p);
    pitches.push_back(89);
    return pitches;
}

// heldGunBox on heldGunMuzzleAnchor of a slot's gun and hold class is firingWeaponPose, bit for
// bit: every suit, slot, pitch of the set and three yaws.
TEST(HeldGunTest, HeldGunBoxOfTheSlotsHeldGunIsFiringWeaponPoseBitForBit) {
    std::array<double, 3> const yaws = {0.0, 1.9, -2.6};
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        for (double const yaw : yaws) {
            for (int const pitch_deg : layoutPitches()) {
                Vec3<double> const dir =
                    aimDirFromYawPitch(yaw, pitch_deg * std::numbers::pi / 180.0);
                WeaponAim const aim = along(state, dir);
                for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                    auto const slot = static_cast<InventorySlot>(i);
                    weapon::WeaponType const w = state.spawn.loadout.weapons[i];
                    if (w == weapon::WeaponType::k_none) continue;
                    HeldGun const held = heldGunMuzzleAnchor(
                        state, aim.frame, w,
                        holdClassForSlot(suit, slot, state.spawn.loadout.weapons));
                    expectSameBox(detail::heldGunBox(held, w), firingWeaponPose(state, aim, slot));
                }
            }
        }
    }
}

// --- heldGunMuzzleAnchor / holdElbowPole ---

constexpr std::array<HoldClass, 5> k_hold_classes = {HoldClass::k_side_arm, HoldClass::k_small,
                                                     HoldClass::k_medium, HoldClass::k_large,
                                                     HoldClass::k_arm};

// A gun each hold class carries (pistol, small and medium hand guns, mortar, railgun).
weapon::WeaponType gunFor(HoldClass cls) {
    switch (cls) {
        case HoldClass::k_side_arm:
            return weapon::WeaponType::k_pistol;
        case HoldClass::k_small:
            return weapon::WeaponType::k_chaingun_s;
        case HoldClass::k_medium:
            return weapon::WeaponType::k_disc_launcher_m;
        case HoldClass::k_large:
            return weapon::WeaponType::k_mortar;
        default:
            return weapon::WeaponType::k_railgun;
    }
}

// The grip contact of a held gun, `muzzle_anchor + B * weaponGripPoint`.
Vec3<Length> heldContact(HeldGun const& held, weapon::WeaponType w, HoldClass cls) {
    FrameOffsetMm const c = weaponGripPoint(w, holdClassCarrier(cls));
    return held.muzzle_anchor + held.basis.right * MilliMeterF64{c.right} +
           held.basis.forward * MilliMeterF64{c.forward} + held.basis.up * MilliMeterF64{c.up};
}

TEST(HeldGunMuzzleAnchorTest, PutsTheGunsContactOnTheHoldsGripAndItsBarrelAlongTheHold) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-350 * mm, 1200 * mm, 640 * mm};
        for (HoldClass const cls : k_hold_classes) {
            weapon::WeaponType const w = gunFor(cls);
            for (Vec3<double> const& aim : rigidAims()) {
                detail::HoldFrame const frame = detail::holdFrame(state, aim);
                HoldSample const hold = holdAt(suit, cls, detail::aimElevationDeg(aim));
                HeldGun const held = heldGunMuzzleAnchor(state, aim, w, cls);
                SCOPED_TRACE(std::string(suit::name(suit)) + " " + std::string(weapon::name(w)));
                expectPointNear(detail::holdFramePoint(frame, hold.grip_mm),
                                heldContact(held, w, cls));
                Vec3<double> const barrel = frame.right * hold.barrel.x +
                                            frame.forward * hold.barrel.y +
                                            frame.up * hold.barrel.z;
                EXPECT_NEAR(dot(held.basis.forward, barrel), 1.0, 1e-12);
                expectBasisOrthonormal(held.basis);
                EXPECT_NEAR(held.basis.right.z, 0.0, 1e-9);
            }
        }
    }
}

TEST(HeldGunMuzzleAnchorTest, TranslatingTheBodyTranslatesTheGunAndThePole) {
    Vec3<Length> const shift{-4.5 * m, 3.25 * m, 11.0 * m};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const at_origin = makeState(suit);
        PlayerState moved = at_origin;
        moved.live.body.position = Vec3Point<ExactLength>{-4500 * mm, 3250 * mm, 11000 * mm};
        for (HoldClass const cls : k_hold_classes) {
            for (Vec3<double> const& aim : rigidAims()) {
                HeldGun const a = heldGunMuzzleAnchor(at_origin, aim, gunFor(cls), cls);
                HeldGun const b = heldGunMuzzleAnchor(moved, aim, gunFor(cls), cls);
                expectPointNear(a.muzzle_anchor + shift, b.muzzle_anchor);
                EXPECT_NEAR(dot(a.basis.forward, b.basis.forward), 1.0, 1e-12);
                EXPECT_NEAR(dot(a.basis.right, b.basis.right), 1.0, 1e-12);
                expectPointNear(holdElbowPole(at_origin, aim, cls) + shift,
                                holdElbowPole(moved, aim, cls));
            }
        }
    }
}

// The view and the target play no part: only the aim frame does.
TEST(HeldGunMuzzleAnchorTest, IgnoresTheCommittedLook) {
    Vec3<double> const aim = aimDirFromYawPitch(0.4, 0.3);
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        PlayerState looked = state;
        looked.live.look.view_yaw = yawToQuantum(-2.0);
        looked.live.look.view_pitch = pitchToQuantum(-1.1);
        for (HoldClass const cls : k_hold_classes) {
            expectPointNear(heldGunMuzzleAnchor(state, aim, gunFor(cls), cls).muzzle_anchor,
                            heldGunMuzzleAnchor(looked, aim, gunFor(cls), cls).muzzle_anchor);
            expectPointNear(holdElbowPole(state, aim, cls), holdElbowPole(looked, aim, cls));
        }
    }
}

// The hold frame's pivot moves with the hips of the look-posed body: the pole and the grip contact
// lie on the hold frame built from the hip offset of the look at the aim's elevation, at every
// whole degree (whatever the schedule's hip share).
TEST(HeldGunMuzzleAnchorTest, ThePoleAndTheGripFollowTheHipsOfTheLookPose) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-350 * mm, 1200 * mm, 640 * mm};
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        MilliMeterF64 const shoulder_up{suitGeometry(suit).body_proportions.shoulder_up};
        for (double const yaw : {0.3, -2.4}) {
            for (int pitch_deg = -89; pitch_deg <= 89; ++pitch_deg) {
                Vec3<double> const aim = aimDirFromYawPitch(yaw, pitch_deg * deg);
                double const e = std::asin(std::clamp(aim.z, -1.0, 1.0));
                LookOffset const o = lookHipOffset(suit, lookPose(e).hip_back);
                Vec3<double> const right = detail::headingBasis(aim).right;
                Vec3<double> const forward = detail::headingBasis(aim).horizontal;
                Vec3<Length> const pivot = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, shoulder_up} +
                                           forward * o.forward +
                                           Vec3<Length>{0.0 * mm, 0.0 * mm, o.up};
                auto const on_frame = [&](Vec3<double> const& g) {
                    return pivot + right * (g.x * mm) + forward * (g.y * mm) +
                           Vec3<Length>{0.0 * mm, 0.0 * mm, g.z * mm};
                };
                for (HoldClass const cls : k_hold_classes) {
                    HoldSample const hold = holdAt(suit, cls, e / deg);
                    SCOPED_TRACE(std::string(suit::name(suit)) + " pitch " +
                                 std::to_string(pitch_deg) + " class " +
                                 std::to_string(static_cast<int>(cls)));
                    expectPointNear(on_frame(hold.elbow_hint_mm), holdElbowPole(state, aim, cls));
                    weapon::WeaponType const w = gunFor(cls);
                    expectPointNear(on_frame(hold.grip_mm),
                                    heldContact(heldGunMuzzleAnchor(state, aim, w, cls), w, cls));
                }
            }
        }
    }
}

TEST(HeldGunMuzzleAnchorTest, TurningTheAimsYawTurnsTheGunAndThePoleAboutTheFeet) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{600 * mm, -900 * mm, 75 * mm};
        auto const rotated = [](Vec3<Length> v, double turn) {
            double const c = std::cos(turn);
            double const s = std::sin(turn);
            return Vec3<Length>{c * v.x - s * v.y, s * v.x + c * v.y, v.z};
        };
        for (HoldClass const cls : k_hold_classes) {
            for (int const pitch_deg : {-89, -45, 0, 15, 89}) {
                Vec3<double> const base_aim = aimDirFromYawPitch(-0.2, pitch_deg * deg);
                Vec3<Length> const gun = fromFeet(
                    state, heldGunMuzzleAnchor(state, base_aim, gunFor(cls), cls).muzzle_anchor);
                Vec3<Length> const pole = fromFeet(state, holdElbowPole(state, base_aim, cls));
                for (double const turn : {1.1, -2.8}) {
                    Vec3<double> const aim = aimDirFromYawPitch(-0.2 + turn, pitch_deg * deg);
                    SCOPED_TRACE(std::to_string(pitch_deg) + " " + std::to_string(turn));
                    Vec3<Length> const g = fromFeet(
                        state, heldGunMuzzleAnchor(state, aim, gunFor(cls), cls).muzzle_anchor);
                    Vec3<Length> const want = rotated(gun, turn);
                    EXPECT_QUANTITY_NEAR(want.x, g.x, 1e-3 * mm);
                    EXPECT_QUANTITY_NEAR(want.y, g.y, 1e-3 * mm);
                    EXPECT_QUANTITY_NEAR(want.z, g.z, 1e-3 * mm);
                    Vec3<Length> const p = fromFeet(state, holdElbowPole(state, aim, cls));
                    Vec3<Length> const want_pole = rotated(pole, turn);
                    EXPECT_QUANTITY_NEAR(want_pole.x, p.x, 1e-3 * mm);
                    EXPECT_QUANTITY_NEAR(want_pole.y, p.y, 1e-3 * mm);
                    EXPECT_QUANTITY_NEAR(want_pole.z, p.z, 1e-3 * mm);
                }
            }
        }
    }
}

TEST(HoldElbowPoleTest, IsTheHoldsElbowHintInTheHoldFrame) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{250 * mm, 250 * mm, -500 * mm};
        for (HoldClass const cls : k_hold_classes) {
            for (Vec3<double> const& aim : rigidAims()) {
                expectPointNear(detail::holdFramePoint(
                                    detail::holdFrame(state, aim),
                                    holdAt(suit, cls, detail::aimElevationDeg(aim)).elbow_hint_mm),
                                holdElbowPole(state, aim, cls));
            }
        }
    }
}

// --- eyePointForLook / eyePoint ---

TEST(EyePointForLookTest, IsTheFeetPlusTheLookEyeOffsetAlongTheYaw) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2300 * mm, 410 * mm};
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double const yaw : {0.0, 0.9, -2.6}) {
            for (double const pitch_deg : {-89.0, -60.0, -20.0, 0.0, 40.0, 89.0}) {
                double const pitch = pitch_deg * std::numbers::pi / 180.0;
                LookOffset const o = lookEyeOffset(suit, pitch);
                Vec3<Length> const expected =
                    feet + Vec3<Length>{o.forward * std::cos(yaw), o.forward * std::sin(yaw), o.up};
                expectPointNear(expected, eyePointForLook(state, yaw, pitch));
            }
        }
    }
}

TEST(EyePointForLookTest, TurningTheYawTurnsTheEyeAboutTheVerticalThroughTheFeet) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{900 * mm, -400 * mm, 120 * mm};
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double const pitch : {-1.4, 0.0, 0.7}) {
            Vec3<Length> const a = eyePointForLook(state, 0.0, pitch) - feet;
            for (double const yaw : {0.5, 2.0, -1.3}) {
                Vec3<Length> const b = eyePointForLook(state, yaw, pitch) - feet;
                EXPECT_QUANTITY_NEAR(a.x * std::cos(yaw) - a.y * std::sin(yaw), b.x, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(a.x * std::sin(yaw) + a.y * std::cos(yaw), b.y, 1e-9 * mm);
                EXPECT_QUANTITY_NEAR(a.z, b.z, 1e-9 * mm);
            }
        }
    }
}

TEST(EyePointForLookTest, TranslatesWithTheBodyAndIgnoresTheCommittedLook) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        PlayerState moved = state;
        moved.live.body.position = Vec3Point<ExactLength>{31'415 * mm, -27'182 * mm, 1'618 * mm};
        moved.live.look.view_yaw = yawToQuantum(2.0);
        moved.live.look.view_pitch = pitchToQuantum(-1.0);
        Vec3<Length> const shift{31'415.0 * mm, -27'182.0 * mm, 1'618.0 * mm};
        expectPointNear(eyePointForLook(state, 0.4, -0.8) + shift,
                        eyePointForLook(moved, 0.4, -0.8));
    }
}

TEST(EyePointTest, IsEyePointForLookOfTheCommittedLookExactly) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{123 * mm, 456 * mm, 789 * mm};
        for (double const yaw : {0.0, 1.0, -2.5}) {
            for (double const pitch : {-1.5, -0.3, 0.0, 0.9, 1.5}) {
                state.live.look.view_yaw = yawToQuantum(yaw);
                state.live.look.view_pitch = pitchToQuantum(pitch);
                Vec3<Length> const expected =
                    eyePointForLook(state, yawFromQuantum(state.live.look.view_yaw),
                                    pitchFromQuantum(state.live.look.view_pitch));
                Vec3<Length> const eye = eyePoint(state);
                EXPECT_QUANTITY_EQ(expected.x, eye.x);
                EXPECT_QUANTITY_EQ(expected.y, eye.y);
                EXPECT_QUANTITY_EQ(expected.z, eye.z);
            }
        }
    }
}

}  // namespace
}  // namespace unbound
