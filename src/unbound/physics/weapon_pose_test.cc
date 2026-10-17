#include "unbound/kinematics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string>
#include <vector>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/collision.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/modelling/frame_offset.hpp"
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

// The point the non-throw firing offsets are laid out from (firingPoint's level-aim clause): the
// rest eye height on the capsule axis above the feet.
Vec3<Length> restEyeOnAxis(PlayerState const& state) {
    return Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                        state.live.body.position.z} +
           Vec3<Length>{0.0 * mm, 0.0 * mm, eyeHeightMm(state.spawn.suit_type)};
}

// Light at the origin aiming +x with the default loadout, sidearm equipped: the sidearm carrier
// fires from the stretched-arm sidearm position, and for a level +x aim the firing point is
// `eye + (o.forward, -o.right, o.up)` (firingPoint's own level +x identity).
TEST(WeaponPoseTest, HeldSidearmMuzzleForLightAtOriginAimingPositiveXIsTheSidearmFiringPoint) {
    PlayerState state = makeState(suit::SuitType::k_light);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_pistol);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, along(state, aim_dir));
    EXPECT_NEAR(pose.right.x, 0.0, 1e-3);
    EXPECT_NEAR(pose.right.y, -1.0, 1e-3);
    EXPECT_NEAR(pose.up.z, 1.0, 1e-3);

    FrameOffsetMm const o = firingOffset(suit::SuitType::k_light, FiringMount::k_sidearm);
    Vec3<Length> const muzzle = muzzlePoint(state, along(state, aim_dir), 0);
    Vec3<Length> const eye = restEyeOnAxis(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, muzzle.z, k_tol);
}

// A Heavy with k_mortar equipped (its own large slot): fired from the left shoulder, ahead, LEFT
// and ABOVE the eye.
TEST(WeaponPoseTest, HeldMortarMuzzleForHeavyAtOriginAimingPositiveXIsAheadLeftAndAbove) {
    PlayerState state = makeState(suit::SuitType::k_heavy);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
    ASSERT_EQ(currentWeapon(state), weapon::WeaponType::k_mortar);
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    FrameOffsetMm const o = firingOffset(suit::SuitType::k_heavy, FiringMount::k_left_shoulder);
    Vec3<Length> const muzzle = muzzlePoint(state, along(state, aim_dir), 0);
    Vec3<Length> const eye = restEyeOnAxis(state);
    EXPECT_QUANTITY_NEAR(eye.x + MilliMeterF64{o.forward}, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(eye.y - MilliMeterF64{o.right}, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(eye.z + MilliMeterF64{o.up}, muzzle.z, k_tol);
    EXPECT_GT(muzzle.x, eye.x);
    EXPECT_GT(muzzle.y, eye.y);
    EXPECT_GT(muzzle.z, eye.z);
}

// A vertical aim frame has no heading of its own: the basis takes headingBasis' fallback heading
// (+x), whose right is world -y. The barrel (roundDirection from the firing point) is only near
// vertical, so its right tends to that, not equals it; the pose stays orthonormal and finite.
TEST(WeaponPoseTest, HeldPoseTakesTheFallbackHeadingsRightWhenAimIsVerticalAndStaysFinite) {
    PlayerState state = makeState(suit::SuitType::k_medium);
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
    Vec3<double> const aim_dir{0.0, 0.0, 1.0};

    WeaponBoxPose const pose = heldWeaponPose(state, along(state, aim_dir));
    EXPECT_GT(dot(pose.right, Vec3<double>{0.0, -1.0, 0.0}), 0.99);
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

// --- the held box is aligned to its firing point ---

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

// grappleMuzzlePoint is the right-shoulder firing point whatever the arm slot holds and whichever
// slot is equipped; the arm slot's own held box (railgun, or an empty slot's zero box) has its
// muzzle anchor exactly there.
void expectGrappleMuzzleEqualsRightShoulderMuzzle(suit::SuitType suit,
                                                  weapon::WeaponType arm_weapon,
                                                  Vec3<double> const& aim_dir) {
    PlayerState state;
    state.spawn.suit_type = suit;
    state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
    state.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);

    WeaponBoxPose const arm_pose =
        firingWeaponPose(state, along(state, aim_dir), InventorySlot::k_arm);
    FrameOffsetMm const anchor = weaponMuzzleAnchor(arm_weapon);
    Vec3<Length> const expected_muzzle =
        arm_pose.center + arm_pose.forward * arm_pose.half_extents.z +
        arm_pose.right * MilliMeterF64{anchor.right} + arm_pose.up * MilliMeterF64{anchor.up} +
        arm_pose.forward * MilliMeterF64{anchor.forward};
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

// At the aim-frame cap (view pitch +-89 deg) the held gun's roll
// follows the view yaw the same way at every yaw, never a world axis.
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
            EXPECT_GT(d, 0.99);
            if (q == 0) {
                first_dot = d;
                first_z = pose.right.z;
            }
            EXPECT_NEAR(d, first_dot, 1e-6);
            EXPECT_NEAR(pose.right.z, first_z, 1e-6);
        }
    }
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

// --- firingPoint, firingMountForSlot, the aligned held box ---

constexpr std::array<suit::SuitType, 3> k_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr std::array<FiringMount, 5> k_mounts = {FiringMount::k_hand, FiringMount::k_left_shoulder,
                                                 FiringMount::k_right_shoulder,
                                                 FiringMount::k_throw, FiringMount::k_sidearm};

// Level aims at yaw 0/90/180/270, pitched +-45 degrees, and exactly vertical: every aim class
// firingPoint documents.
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

void expectPointNear(Vec3<Length> const& expected, Vec3<Length> const& actual) {
    EXPECT_QUANTITY_NEAR(expected.x, actual.x, k_tol);
    EXPECT_QUANTITY_NEAR(expected.y, actual.y, k_tol);
    EXPECT_QUANTITY_NEAR(expected.z, actual.z, k_tol);
}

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

TEST(FiringPointTest, ThrowDistanceFromTheEyeIsTheOffsetLengthForEverySuitAndAim) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        Length const expected = offsetLength(firingOffset(suit, FiringMount::k_throw));
        for (Vec3<double> const& aim : rigidAims()) {
            EXPECT_QUANTITY_NEAR(
                expected,
                magnitude(firingPoint(state, aim, FiringMount::k_throw) - eyePoint(state)), k_tol)
                << suit::name(suit);
        }
    }
}

// The shoulder joint centre on `side` (-1 left, +1 right) of `state`'s suit for an aim of yaw
// `yaw_rad`: feet + heading right * side * shoulder_half_width + up * shoulder_up.
Vec3<Length> shoulderJointCentre(PlayerState const& state, double yaw_rad, double side) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    Vec3<double> const right = detail::headingBasis(aimDirFromYawPitch(yaw_rad, 0.0)).right;
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    return feet + right * (side * MilliMeterF64{p.shoulder_half_width}) +
           Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{p.shoulder_up}};
}

/// `Q` of `firingPoint`'s contract: the point of `mount` for the aim `aim` of yaw `yaw_rad`
/// without its steep standoff term `heading * S * aim.z^2`.
Vec3<Length> pointWithoutStandoff(PlayerState const& state, Vec3<double> const& aim, double yaw_rad,
                                  FiringMount mount) {
    SteepStandoff const steep = lookSteepStandoff(state.spawn.suit_type, mount);
    MilliMeterF64 const standoff{aim.z >= 0.0 ? steep.up : steep.down};
    Vec3<double> const heading{std::cos(yaw_rad), std::sin(yaw_rad), 0.0};
    return firingPoint(state, aim, mount) - heading * (standoff * (aim.z * aim.z));
}

TEST(FiringPointTest, NonThrowMountsKeepTheirDistanceToBothShoulderJointsOverPitch) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{1200 * mm, -300 * mm, 450 * mm};
        for (FiringMount const mount : k_mounts) {
            if (mount == FiringMount::k_throw) continue;
            for (double const yaw : {0.0, 0.7, -2.1}) {
                for (double const side : {-1.0, 1.0}) {
                    Vec3<Length> const shoulder = shoulderJointCentre(state, yaw, side);
                    Length const level = magnitude(
                        firingPoint(state, aimDirFromYawPitch(yaw, 0.0), mount) - shoulder);
                    for (int pitch_deg = -80; pitch_deg <= 80; pitch_deg += 10) {
                        Vec3<double> const aim = aimDirFromYawPitch(yaw, pitch_deg * deg);
                        EXPECT_QUANTITY_NEAR(
                            level,
                            magnitude(pointWithoutStandoff(state, aim, yaw, mount) - shoulder),
                            k_tol)
                            << suit::name(suit) << " mount=" << static_cast<int>(mount)
                            << " yaw=" << yaw << " side=" << side << " pitch=" << pitch_deg;
                    }
                }
            }
        }
    }
}

// `firingPoint`'s documented non-throw formula without its standoff term:
// `pivot + b.right*o.right + b.up*(o.up + e - s) + b.forward*o.forward`.
Vec3<Length> formulaWithoutStandoff(PlayerState const& state, Vec3<double> const& aim,
                                    FiringMount mount) {
    detail::AimBasis const b = detail::aimBasis(aim, detail::headingBasis(aim).horizontal);
    FrameOffsetMm const o = firingOffset(state.spawn.suit_type, mount);
    MilliMeterF64 const s{suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up};
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    Vec3<Length> const pivot = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, s};
    return pivot + b.right * MilliMeterF64{o.right} +
           b.up * (MilliMeterF64{o.up} + eyeHeightMm(state.spawn.suit_type) - s) +
           b.forward * MilliMeterF64{o.forward};
}

// `lift = o.up + e - s` of `firingPoint`'s vertical-aim clause.
MilliMeterF64 liftOf(suit::SuitType suit, FiringMount mount) {
    return MilliMeterF64{firingOffset(suit, mount).up} + eyeHeightMm(suit) -
           MilliMeterF64{suitGeometry(suit).body_proportions.shoulder_up};
}

// `steepAimClear` for the class `lookSteepStandoff` documents for `mount`
// (hand or sidearm).
MilliMeterF64 clearOf(suit::SuitType suit, FiringMount mount) {
    weapon::WeaponCategoryType const c =
        mount == FiringMount::k_sidearm            ? weapon::WeaponCategoryType::k_side_arm
        : suit::describe(suit).capacity.medium > 0 ? weapon::WeaponCategoryType::k_medium
                                                   : weapon::WeaponCategoryType::k_small;
    return MilliMeterF64{weaponClassTarget(c).up + (2 * k_weapon_trigger_half_extents.up) +
                         k_steep_aim_margin};
}

MilliMeterI32 absMm(MilliMeterI32 v) { return v < 0 * mm ? -v : v; }
MilliMeterF64 abs(MilliMeterF64 v) { return v < 0.0 * mm ? -v : v; }

Vec3<Length> fromFeet(PlayerState const& state, Vec3<Length> const& point) {
    return point - Vec3<Length>{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
}

TEST(FiringPointTest, LevelAimsAtAnyYawEqualTheFormulaWithoutTheStandoff) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2200 * mm, 150 * mm};
        for (FiringMount const mount : k_mounts) {
            if (mount == FiringMount::k_throw) continue;
            for (double const yaw : {0.0, 0.7, 1.9, -2.1, 3.1}) {
                Vec3<double> const aim = aimDirFromYawPitch(yaw, 0.0);
                expectPointNear(formulaWithoutStandoff(state, aim, mount),
                                firingPoint(state, aim, mount));
            }
        }
    }
}

TEST(FiringPointTest, ShoulderMountsHaveNoStandoffAtAnyPitch) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (FiringMount const mount :
             {FiringMount::k_left_shoulder, FiringMount::k_right_shoulder}) {
            for (double const yaw : {0.0, 0.7, -2.1}) {
                for (int pitch_deg = -89; pitch_deg <= 89; pitch_deg += 4) {
                    Vec3<double> const aim = aimDirFromYawPitch(yaw, pitch_deg * deg);
                    expectPointNear(formulaWithoutStandoff(state, aim, mount),
                                    firingPoint(state, aim, mount));
                }
            }
            for (Vec3<double> const aim :
                 {Vec3<double>{0.0, 0.0, 1.0}, Vec3<double>{0.0, 0.0, -1.0}}) {
                expectPointNear(formulaWithoutStandoff(state, aim, mount),
                                firingPoint(state, aim, mount));
            }
        }
    }
}

TEST(FiringPointTest, HandHeldMountsStandOutAlongTheHeadingByAtMostTheirStandoff) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (FiringMount const mount : {FiringMount::k_hand, FiringMount::k_sidearm}) {
            SteepStandoff const steep = lookSteepStandoff(suit, mount);
            for (double const yaw : {0.0, 0.7, -2.1}) {
                Vec3<double> const heading{std::cos(yaw), std::sin(yaw), 0.0};
                Length previous_up = 0.0 * mm;
                Length previous_down = 0.0 * mm;
                for (int pitch_deg = 0; pitch_deg <= 89; ++pitch_deg) {
                    for (double const sign : {1.0, -1.0}) {
                        Vec3<double> const aim = aimDirFromYawPitch(yaw, sign * pitch_deg * deg);
                        Vec3<Length> const extra = firingPoint(state, aim, mount) -
                                                   formulaWithoutStandoff(state, aim, mount);
                        Length const along = dot(extra, heading);
                        EXPECT_QUANTITY_NEAR(0.0 * mm, magnitude(extra - heading * along), k_tol)
                            << suit::name(suit) << " pitch " << sign * pitch_deg;
                        MilliMeterF64 const full{sign > 0 ? steep.up : steep.down};
                        EXPECT_GE(along, -k_tol)
                            << suit::name(suit) << " pitch " << sign * pitch_deg;
                        EXPECT_LE(along, full + k_tol)
                            << suit::name(suit) << " pitch " << sign * pitch_deg;
                        Length& previous = sign > 0 ? previous_up : previous_down;
                        EXPECT_GE(along, previous - k_tol)
                            << suit::name(suit) << " grows with steepness, pitch "
                            << sign * pitch_deg;
                        previous = along;
                        if (pitch_deg == 0) EXPECT_QUANTITY_NEAR(0.0 * mm, along, k_tol);
                    }
                }
            }
        }
    }
}

TEST(FiringPointTest, VerticalAimsStandTheDocumentedDistanceInFrontOfTheAxisAndClearTheBody) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{300 * mm, -900 * mm, 1200 * mm};
        BodyProportions const& p = suitGeometry(suit).body_proportions;
        BodyLandmarks const land = bodyLandmarks(p);
        MilliMeterF64 const chest{land.chest_front};
        MilliMeterF64 const front_up{std::max(land.chest_front, land.head_front)};
        for (FiringMount const mount : k_mounts) {
            if (mount == FiringMount::k_throw) continue;
            SteepStandoff const steep = lookSteepStandoff(suit, mount);
            MilliMeterF64 const lift = liftOf(suit, mount);
            Vec3<Length> const down = firingPoint(state, {0.0, 0.0, -1.0}, mount);
            Vec3<Length> const up = firingPoint(state, {0.0, 0.0, 1.0}, mount);
            for (Vec3<Length> const& point : {down, up}) {
                EXPECT_TRUE(std::isfinite(point.x.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.y.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.z.numerical_value_in(mm)));
            }
            // The heading is headingBasis's fallback, world +x.
            EXPECT_QUANTITY_NEAR(lift + MilliMeterF64{steep.down}, fromFeet(state, down).x, k_tol)
                << suit::name(suit) << " mount " << static_cast<int>(mount);
            EXPECT_QUANTITY_NEAR(MilliMeterF64{steep.up} - lift, fromFeet(state, up).x, k_tol)
                << suit::name(suit) << " mount " << static_cast<int>(mount);
            if (mount == FiringMount::k_hand || mount == FiringMount::k_sidearm) {
                MilliMeterF64 const clear = clearOf(suit, mount);
                EXPECT_GE(fromFeet(state, down).x, chest + clear - k_tol) << suit::name(suit);
                EXPECT_GE(fromFeet(state, up).x, front_up + clear - k_tol) << suit::name(suit);
            }
        }
    }
}

TEST(FiringPointTest, AFinePitchSweepHasNoJumpIncludingAcrossLevel) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    double const step_rad = 0.01 * deg;
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (FiringMount const mount : k_mounts) {
            if (mount == FiringMount::k_throw) continue;
            FrameOffsetMm const o = firingOffset(suit, mount);
            SteepStandoff const steep = lookSteepStandoff(suit, mount);
            // The point turns about the pivot with a lever no longer than the sum of its parts, and
            // the standoff term moves no faster than its full standoff per radian.
            MilliMeterF64 const rate = MilliMeterF64{absMm(o.right) + absMm(o.forward)} +
                                       abs(liftOf(suit, mount)) +
                                       MilliMeterF64{std::max(steep.up, steep.down)};
            Length const allowed = 1.05 * rate * step_rad;
            for (double const yaw : {0.0, 0.7, -2.1}) {
                Vec3<Length> previous =
                    firingPoint(state, aimDirFromYawPitch(yaw, -89.0 * deg), mount);
                for (int i = 1; i <= 17800; ++i) {
                    double const pitch = (-89.0 * deg) + (i * step_rad);
                    Vec3<Length> const point =
                        firingPoint(state, aimDirFromYawPitch(yaw, pitch), mount);
                    EXPECT_LE(magnitude(point - previous), allowed)
                        << suit::name(suit) << " mount " << static_cast<int>(mount) << " yaw "
                        << yaw << " pitch " << pitch / deg;
                    previous = point;
                }
                // Just above and just below level: apart by no more than the lever turned through
                // 2e-9 rad (the standoff's switch between `up` and `down` adds nothing there).
                EXPECT_QUANTITY_NEAR(
                    0.0 * mm,
                    magnitude(firingPoint(state, aimDirFromYawPitch(yaw, 1e-9), mount) -
                              firingPoint(state, aimDirFromYawPitch(yaw, -1e-9), mount)),
                    1.05 * rate * 2e-9)
                    << suit::name(suit) << " mount " << static_cast<int>(mount);
            }
        }
    }
}

TEST(FiringPointTest, TurningTheAimsYawTurnsThePointAboutTheVerticalThroughTheFeet) {
    double const deg = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{800 * mm, 400 * mm, -250 * mm};
        for (FiringMount const mount : k_mounts) {
            if (mount == FiringMount::k_throw) continue;
            for (int const pitch_deg : {-89, -60, -20, 0, 35, 70, 89}) {
                Vec3<Length> const base = fromFeet(
                    state, firingPoint(state, aimDirFromYawPitch(0.3, pitch_deg * deg), mount));
                for (double const turn : {0.9, 2.5, -1.7}) {
                    Vec3<Length> const turned = fromFeet(
                        state,
                        firingPoint(state, aimDirFromYawPitch(0.3 + turn, pitch_deg * deg), mount));
                    double const c = std::cos(turn);
                    double const s = std::sin(turn);
                    EXPECT_QUANTITY_NEAR(c * base.x - s * base.y, turned.x, 1e-3 * mm)
                        << suit::name(suit) << " pitch " << pitch_deg << " turn " << turn;
                    EXPECT_QUANTITY_NEAR(s * base.x + c * base.y, turned.y, 1e-3 * mm)
                        << suit::name(suit) << " pitch " << pitch_deg << " turn " << turn;
                    EXPECT_QUANTITY_NEAR(base.z, turned.z, 1e-3 * mm)
                        << suit::name(suit) << " pitch " << pitch_deg << " turn " << turn;
                }
            }
        }
    }
}

TEST(FiringPointTest, TranslatingTheBodyTranslatesThePointByTheSameVector) {
    Vec3<Length> const shift{2.5 * m, -1.25 * m, 7.0 * m};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const at_origin = makeState(suit);
        PlayerState moved = at_origin;
        moved.live.body.position = Vec3Point<ExactLength>{2500 * mm, -1250 * mm, 7000 * mm};
        for (FiringMount const mount : k_mounts) {
            for (Vec3<double> const& aim : rigidAims()) {
                expectPointNear(firingPoint(at_origin, aim, mount) + shift,
                                firingPoint(moved, aim, mount));
            }
        }
    }
}

TEST(FiringPointTest, LevelPlusXAimIsEyePlusForwardMinusRightPlusUp) {
    Vec3<double> const aim{1.0, 0.0, 0.0};
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (FiringMount const mount : k_mounts) {
            FrameOffsetMm const o = firingOffset(suit, mount);
            Vec3<Length> const eye =
                mount == FiringMount::k_throw ? eyePoint(state) : restEyeOnAxis(state);
            expectPointNear(eye + Vec3<Length>{o.forward, -o.right, o.up},
                            firingPoint(state, aim, mount));
        }
    }
}

TEST(FiringPointTest, NearVerticalAimsInsideTheFallbackBandStayFinite) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (double const z : {0.9995, -0.9995}) {
            Vec3<double> const aim = normalized(Vec3<double>{std::sqrt(1.0 - (z * z)), 0.0, z});
            for (FiringMount const mount : k_mounts) {
                Vec3<Length> const point = firingPoint(state, aim, mount);
                EXPECT_TRUE(std::isfinite(point.x.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.y.numerical_value_in(mm)));
                EXPECT_TRUE(std::isfinite(point.z.numerical_value_in(mm)));
            }
        }
    }
}

TEST(FiringMountForSlotTest, ArmSlotAlwaysFiresFromTheRightShoulder) {
    for (weapon::WeaponType const arm_weapon :
         {weapon::WeaponType::k_railgun, weapon::k_default_arm_throw, weapon::WeaponType::k_grapple,
          weapon::WeaponType::k_none}) {
        SlotWeapons weapons = k_all_melee_weapons;
        weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = arm_weapon;
        for (suit::SuitType const suit : k_suits) {
            EXPECT_EQ(firingMountForSlot(suit, InventorySlot::k_arm, weapons),
                      FiringMount::k_right_shoulder)
                << weapon::name(arm_weapon);
        }
    }
}

TEST(FiringMountForSlotTest, ALoneWeaponFiresFromItsOwnCategorysCarrierInAnyPosition) {
    for (suit::SuitType const suit : k_suits) {
        for (InventorySlot const slot : {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2,
                                         InventorySlot::k_weapon_3, InventorySlot::k_weapon_4}) {
            for (weapon::WeaponType const w :
                 {weapon::WeaponType::k_pistol, weapon::WeaponType::k_chaingun_s,
                  weapon::WeaponType::k_disc_launcher_m, weapon::WeaponType::k_mortar}) {
                SlotWeapons weapons = k_all_melee_weapons;
                weapons[static_cast<std::size_t>(slot)] = w;
                EXPECT_EQ(firingMountForSlot(suit, slot, weapons), firingMount(weapon::category(w)))
                    << suit::name(suit) << " " << weapon::name(w)
                    << " slot=" << static_cast<int>(slot);
            }
        }
    }
    SlotWeapons weapons = k_all_melee_weapons;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = weapon::WeaponType::k_mortar;
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_mortar), weapon::WeaponCategoryType::k_large);
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_heavy, InventorySlot::k_weapon_1, weapons),
              FiringMount::k_left_shoulder);
}

TEST(FiringMountForSlotTest, EveryDefaultLoadoutSlotFiresFromItsCarriersMount) {
    for (suit::SuitType const suit : k_suits) {
        SlotWeapons const weapons = defaultLoadout(suit).weapons;
        for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
            auto const slot = static_cast<InventorySlot>(i);
            FiringMount const expected = slot == InventorySlot::k_arm
                                             ? FiringMount::k_right_shoulder
                                             : firingMount(carrierClass(suit, weapons, slot));
            EXPECT_EQ(firingMountForSlot(suit, slot, weapons), expected)
                << suit::name(suit) << " slot " << i;
        }
    }
}

TEST(FiringMountForSlotTest, HeavysSecondMediumRidesTheLargeCarrierAndFiresFromTheLeftShoulder) {
    SlotWeapons weapons = k_all_melee_weapons;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_3)] = weapon::WeaponType::k_chaingun_m;
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] =
        weapon::WeaponType::k_disc_launcher_m;
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_heavy, InventorySlot::k_weapon_3, weapons),
              FiringMount::k_hand);
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_heavy, InventorySlot::k_weapon_4, weapons),
              FiringMount::k_left_shoulder);
}

TEST(FiringMountForSlotTest, MediumsThreePistolsFireFromSidearmHandHand) {
    SlotWeapons weapons = k_all_melee_weapons;
    for (InventorySlot const slot :
         {InventorySlot::k_weapon_1, InventorySlot::k_weapon_2, InventorySlot::k_weapon_3}) {
        weapons[static_cast<std::size_t>(slot)] = weapon::WeaponType::k_pistol;
    }
    weapons[static_cast<std::size_t>(InventorySlot::k_weapon_4)] = weapon::WeaponType::k_none;
    weapons[static_cast<std::size_t>(InventorySlot::k_arm)] = weapon::WeaponType::k_none;
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_1, weapons),
              FiringMount::k_sidearm);
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_2, weapons),
              FiringMount::k_hand);
    EXPECT_EQ(firingMountForSlot(suit::SuitType::k_medium, InventorySlot::k_weapon_3, weapons),
              FiringMount::k_hand);
}

TEST(FiringPointTest, ExactlyVerticalAimsStayFiniteForEveryMount) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (double const z : {1.0, -1.0}) {
            for (FiringMount const mount : k_mounts) {
                Vec3<Length> const point = firingPoint(state, Vec3<double>{0.0, 0.0, z}, mount);
                EXPECT_TRUE(std::isfinite(point.x.numerical_value_in(mm))) << suit::name(suit);
                EXPECT_TRUE(std::isfinite(point.y.numerical_value_in(mm))) << suit::name(suit);
                EXPECT_TRUE(std::isfinite(point.z.numerical_value_in(mm))) << suit::name(suit);
            }
        }
    }
}

// For one slot: forward == roundDirection(firing point, aim), extents from the envelope, and the
// weapon's muzzle anchor (front-face centre plus the rotated anchor offset) exactly on the slot's
// firing point.
void expectFiringPoseAlignedToItsFiringPoint(PlayerState const& state, InventorySlot slot,
                                             Vec3<double> const& aim_dir) {
    weapon::WeaponType const w = state.spawn.loadout.weapons[static_cast<std::size_t>(slot)];
    WeaponAim const aim = along(state, aim_dir);
    WeaponBoxPose const pose = firingWeaponPose(state, aim, slot);
    Vec3<Length> const firing =
        firingPoint(state, aim.frame,
                    firingMountForSlot(state.spawn.suit_type, slot, state.spawn.loadout.weapons));
    Vec3<double> const forward = roundDirection(firing, aim);
    EXPECT_NEAR(pose.forward.x, forward.x, 1e-12);
    EXPECT_NEAR(pose.forward.y, forward.y, 1e-12);
    EXPECT_NEAR(pose.forward.z, forward.z, 1e-12);
    Vec3<Length> const extents = weaponFrameVec(weaponBoxHalfExtents(w));
    EXPECT_QUANTITY_EQ(extents.x, pose.half_extents.x);
    EXPECT_QUANTITY_EQ(extents.y, pose.half_extents.y);
    EXPECT_QUANTITY_EQ(extents.z, pose.half_extents.z);
    FrameOffsetMm const m = weaponMuzzleAnchor(w);
    Vec3<Length> const muzzle =
        pose.center + pose.forward * pose.half_extents.z + pose.right * MilliMeterF64{m.right} +
        pose.up * MilliMeterF64{m.up} + pose.forward * MilliMeterF64{m.forward};
    SCOPED_TRACE(std::string(suit::name(state.spawn.suit_type)) + " " +
                 std::string(weapon::name(w)));
    expectPointNear(firing, muzzle);
}

TEST(FiringWeaponPoseTest, EveryDefaultLoadoutWeaponsMuzzleSitsOnItsFiringPointInEverySuit) {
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
                expectFiringPoseAlignedToItsFiringPoint(state, slot, aim);
            }
        }
    }
}

TEST(FiringWeaponPoseTest, ChaingunMuzzleAnchorIsCarriedOntoTheFiringPointInEverySuit) {
    for (suit::SuitType const suit : k_suits) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_chaingun_s, weapon::WeaponType::k_chaingun_m,
              weapon::WeaponType::k_chaingun_l}) {
            PlayerState state = makeState(suit);
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_2)] = w;
            ASSERT_GT(weaponMuzzleAnchor(w).up, 0 * mm);
            for (Vec3<double> const& aim : rigidAims()) {
                expectFiringPoseAlignedToItsFiringPoint(state, InventorySlot::k_weapon_2, aim);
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

TEST(MuzzlePointTest, EqualsTheFiringPointOfTheCurrentSlotsMountForEverySingleMuzzleWeapon) {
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
                expectPointNear(firingPoint(state, aim,
                                            firingMountForSlot(state.spawn.suit_type, slot,
                                                               state.spawn.loadout.weapons)),
                                muzzlePoint(state, along(state, aim), 0));
            }
        }
    }
}

TEST(MuzzlePointTest, TwoWeaponsOnTheSameMountLeaveFromTheSamePoint) {
    ASSERT_EQ(weapon::category(weapon::WeaponType::k_disc_launcher_s),
              weapon::category(weapon::WeaponType::k_grenade_launcher_s));
    Vec3<double> const aim = normalized(Vec3<double>{0.2, 0.9, -0.3});
    for (suit::SuitType const suit : k_suits) {
        PlayerState disc = makeState(suit);
        disc.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
            weapon::WeaponType::k_disc_launcher_s;
        disc.live.slots.current = static_cast<std::uint8_t>(InventorySlot::k_weapon_1);
        PlayerState launcher = disc;
        launcher.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] =
            weapon::WeaponType::k_grenade_launcher_s;
        ASSERT_EQ(
            firingMountForSlot(suit, InventorySlot::k_weapon_1, disc.spawn.loadout.weapons),
            firingMountForSlot(suit, InventorySlot::k_weapon_1, launcher.spawn.loadout.weapons));
        expectPointNear(muzzlePoint(disc, along(disc, aim), 0),
                        muzzlePoint(launcher, along(launcher, aim), 0));
    }
}

TEST(ThrowOriginTest, IsTheThrowFiringPointForEverySuitAndAim) {
    for (suit::SuitType const suit : k_suits) {
        PlayerState const state = makeState(suit);
        for (Vec3<double> const& aim : rigidAims()) {
            expectPointNear(firingPoint(state, aim, FiringMount::k_throw), throwOrigin(state, aim));
        }
    }
}

// throwOrigin's Doxygen: at least `firingOffset(suit, k_throw).right` from the capsule axis for
// every aim, straight up and down included.
TEST(ThrowOriginTest, ClearsTheCapsuleAxisByTheThrowOffsetsRightForEverySuitAndAim) {
    double const deg_to_rad = std::numbers::pi_v<double> / 180.0;
    for (suit::SuitType const suit : k_suits) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{-700 * mm, 2500 * mm, 100 * mm};
        Length const clearance =
            MilliMeterF64{firingOffset(suit, FiringMount::k_throw).right} - 1e-6 * mm;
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

// For a single-muzzle side arm the muzzle is exactly the current slot's firing
// point on every suit, whatever the side arm's new envelope.
TEST(MuzzlePointTest, SingleMuzzleSideArmLeavesFromTheSlotsFiringPointOnEverySuit) {
    int checked = 0;
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        for (weapon::WeaponType const w :
             {weapon::WeaponType::k_pistol, weapon::WeaponType::k_shotgun,
              weapon::WeaponType::k_thumper, weapon::WeaponType::k_ball_launcher}) {
            if (weaponMuzzles(w).size() != 1) continue;
            PlayerState state = makeState(suit);
            state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_weapon_1)] = w;
            state.live.slots.current = static_cast<std::size_t>(InventorySlot::k_weapon_1);
            WeaponAim const aim = along(state, Vec3<double>{1.0, 0.0, 0.0});
            Vec3<Length> const firing =
                firingPoint(state, aim.frame,
                            firingMountForSlot(state.spawn.suit_type, InventorySlot::k_weapon_1,
                                               state.spawn.loadout.weapons));
            Vec3<Length> const muzzle = muzzlePoint(state, aim, 0);
            EXPECT_QUANTITY_NEAR(muzzle.x, firing.x, k_tol) << weapon::name(w);
            EXPECT_QUANTITY_NEAR(muzzle.y, firing.y, k_tol) << weapon::name(w);
            EXPECT_QUANTITY_NEAR(muzzle.z, firing.z, k_tol) << weapon::name(w);
            ++checked;
        }
    }
    EXPECT_GE(checked, 9);
}

// --- The factored mount point and boxes ---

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

// mountPoint with a suit's own arguments is firingPoint, and weaponPoseAt on that point is
// firingWeaponPose, bit for bit: every suit, non-throw mount, pitch of the set and three yaws.
TEST(MountPointTest, IsFiringPointAndWeaponPoseAtIsFiringWeaponPoseBitForBit) {
    std::array<double, 3> const yaws = {0.0, 1.9, -2.6};
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState state = makeState(suit);
        state.live.body.position = Vec3Point<ExactLength>{1300 * mm, -450 * mm, 200 * mm};
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_railgun;
        Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                                state.live.body.position.z};
        for (double const yaw : yaws) {
            for (int const pitch_deg : layoutPitches()) {
                Vec3<double> const dir =
                    aimDirFromYawPitch(yaw, pitch_deg * std::numbers::pi / 180.0);
                for (FiringMount const mount :
                     {FiringMount::k_hand, FiringMount::k_left_shoulder,
                      FiringMount::k_right_shoulder, FiringMount::k_sidearm}) {
                    expectSameBits(
                        detail::mountPoint(
                            feet, dir, firingOffset(suit, mount), eyeHeightMm(suit),
                            MilliMeterF64{suitGeometry(suit).body_proportions.shoulder_up},
                            lookSteepStandoff(suit, mount)),
                        firingPoint(state, dir, mount));
                }
                WeaponAim const aim = along(state, dir);
                for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
                    auto const slot = static_cast<InventorySlot>(i);
                    weapon::WeaponType const w = state.spawn.loadout.weapons[i];
                    if (w == weapon::WeaponType::k_none) continue;
                    Vec3<Length> const f =
                        firingPoint(state, aim.frame,
                                    firingMountForSlot(suit, slot, state.spawn.loadout.weapons));
                    expectSameBox(detail::weaponPoseAt(f, aim, w),
                                  firingWeaponPose(state, aim, slot));
                }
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
