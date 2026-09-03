#include "src/unbound/physics/weapon_pose.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>

#include "src/unbound/physics/collision.hpp"
#include "src/unbound/physics/loadout.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/suit.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

// A tolerance for comparisons that should be exact modulo double rounding
// across a unit conversion (mm literal vs. Length's own metre representation).
inline constexpr MilliMeterF64 k_tol = 1e-6 * mm;

// --- weaponBoxHalfExtents ---

TEST(WeaponBoxHalfExtentsTest, StrictlyIncreasingSToMToLInEveryComponent) {
    Vec3<Length> const small = weaponBoxHalfExtents(SlotCategory::k_small);
    Vec3<Length> const medium = weaponBoxHalfExtents(SlotCategory::k_medium);
    Vec3<Length> const large = weaponBoxHalfExtents(SlotCategory::k_large);

    EXPECT_LT(small.x, medium.x);
    EXPECT_LT(medium.x, large.x);
    EXPECT_LT(small.y, medium.y);
    EXPECT_LT(medium.y, large.y);
    EXPECT_LT(small.z, medium.z);
    EXPECT_LT(medium.z, large.z);
}

// --- heldWeaponPose / muzzlePoint ---

// Light suit at the origin, aiming down +x -- the plan's own worked example
// (PLAN-weapon-models.md's Test contract): right/up come out axis-aligned,
// and the center/muzzle land at the documented offsets from the eye.
TEST(WeaponPoseTest, HeldPoseForLightAtOriginAimingPositiveX) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    Vec3<double> const aim_dir{1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);

    EXPECT_DOUBLE_EQ(pose.right.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.y, -1.0);
    EXPECT_DOUBLE_EQ(pose.right.z, 0.0);
    EXPECT_DOUBLE_EQ(pose.up.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.up.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.up.z, 1.0);

    Length const half_length = pose.half_extents.z;
    EXPECT_QUANTITY_NEAR(k_held_forward_mm + half_length, pose.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(-1.0 * k_held_right_mm, pose.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(eyeHeightMm(SuitType::k_light) - k_held_down_mm, pose.center.z, k_tol);

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    EXPECT_QUANTITY_NEAR(pose.center.x + half_length, muzzle.x, k_tol);
    EXPECT_QUANTITY_NEAR(pose.center.y, muzzle.y, k_tol);
    EXPECT_QUANTITY_NEAR(pose.center.z, muzzle.z, k_tol);
}

// Aiming down -x mirrors the +x case across y (right flips, the y offset
// flips sign); z is unaffected since neither aim direction has a z component.
TEST(WeaponPoseTest, HeldPoseMirrorsAcrossYWhenAimingNegativeX) {
    PlayerState state;
    state.suit_type = SuitType::k_light;
    Vec3<double> const aim_dir{-1.0, 0.0, 0.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);

    EXPECT_DOUBLE_EQ(pose.right.x, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.y, 1.0);
    EXPECT_DOUBLE_EQ(pose.right.z, 0.0);

    Length const half_length = pose.half_extents.z;
    EXPECT_QUANTITY_NEAR(-1.0 * k_held_forward_mm - half_length, pose.center.x, k_tol);
    EXPECT_QUANTITY_NEAR(k_held_right_mm, pose.center.y, k_tol);
    EXPECT_QUANTITY_NEAR(eyeHeightMm(SuitType::k_light) - k_held_down_mm, pose.center.z, k_tol);
}

// A vertical aim direction is the documented degenerate case: cross(aim_dir,
// world_up) is too short to normalize, so `right` falls back to world +x
// instead of producing a NaN.
TEST(WeaponPoseTest, HeldPoseUsesWorldXAsRightWhenAimIsVerticalAndStaysFinite) {
    PlayerState state;
    state.suit_type = SuitType::k_medium;
    Vec3<double> const aim_dir{0.0, 0.0, 1.0};

    WeaponBoxPose const pose = heldWeaponPose(state, aim_dir);

    EXPECT_DOUBLE_EQ(pose.right.x, 1.0);
    EXPECT_DOUBLE_EQ(pose.right.y, 0.0);
    EXPECT_DOUBLE_EQ(pose.right.z, 0.0);

    // Orthonormal: up is unit length and perpendicular to right (not the
    // degenerate zero vector normalized() falls back to elsewhere).
    EXPECT_NEAR(magnitude(pose.up), 1.0, 1e-9);
    EXPECT_NEAR(dot(pose.right, pose.up), 0.0, 1e-9);

    Vec3<Length> const muzzle = muzzlePoint(state, aim_dir);
    EXPECT_TRUE(std::isfinite(pose.center.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(pose.center.z.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.x.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.y.numerical_value_in(mm)));
    EXPECT_TRUE(std::isfinite(muzzle.z.numerical_value_in(mm)));
}

// The muzzle (a fired round's spawn point) must never land inside the
// firer's own capsule, for every suit and every axis-aligned aim direction
// (PLAN-weapon-models.md's Test contract) -- checked the same way the
// existing thrown-projectile spawn-clearance tests do, via
// collision.hpp's sphereCapsuleOverlap with a zero-radius "sphere" (i.e. is
// the point itself inside the capsule).
TEST(WeaponPoseTest, MuzzleIsOutsideTheCapsuleForEverySuitAndEveryAxisAlignedAim) {
    std::array<SuitType, 3> const suits = {SuitType::k_light, SuitType::k_medium,
                                           SuitType::k_heavy};
    std::array<Vec3<double>, 6> const aims = {
        Vec3<double>{1.0, 0.0, 0.0},  Vec3<double>{-1.0, 0.0, 0.0}, Vec3<double>{0.0, 1.0, 0.0},
        Vec3<double>{0.0, -1.0, 0.0}, Vec3<double>{0.0, 0.0, 1.0},  Vec3<double>{0.0, 0.0, -1.0},
    };

    for (SuitType suit : suits) {
        PlayerState state;
        state.suit_type = suit;

        Vec3<Length> const capsule_bottom{0.0 * mm, 0.0 * mm, suitRadiusMm(suit)};
        Vec3<Length> const capsule_top{0.0 * mm, 0.0 * mm, suitHeightMm(suit) - suitRadiusMm(suit)};

        for (Vec3<double> const& aim : aims) {
            Vec3<Length> const muzzle = muzzlePoint(state, aim);
            Vec3<double> normal{};
            Length penetration{};
            bool const overlaps =
                sphereCapsuleOverlap(muzzle, 0.0 * mm, capsule_bottom, capsule_top,
                                     suitRadiusMm(suit), &normal, &penetration);
            EXPECT_FALSE(overlaps) << "suit=" << static_cast<int>(suit) << " aim=(" << aim.x << ", "
                                   << aim.y << ", " << aim.z << ")";
        }
    }
}

// --- holsteredWeaponPose ---

TEST(WeaponPoseTest, HolsteredSlotsSitBehindTheCapsuleWithForwardEqualToWorldUp) {
    PlayerState state;
    state.suit_type = SuitType::k_heavy;
    // A non-axis-aligned heading so the horizontal-projection step is
    // genuinely exercised, not accidentally already axis-aligned.
    Vec3<double> const heading = normalized(Vec3<double>{1.0, 0.5, 0.2});
    Vec3<double> const horizontal = normalized(Vec3<double>{heading.x, heading.y, 0.0});

    Vec3<Length> const feet{state.position.x, state.position.y, state.position.z};
    Vec3<Length> const capsule_center =
        feet + Vec3<Length>{0.0 * mm, 0.0 * mm, suitHeightMm(SuitType::k_heavy) * 0.5};

    std::array<InventorySlot, 4> const slots = {InventorySlot::k_sidearm, InventorySlot::k_small,
                                                InventorySlot::k_medium, InventorySlot::k_large};
    std::array<Vec3<Length>, 4> centers{};
    for (std::size_t i = 0; i < slots.size(); ++i) {
        WeaponBoxPose const pose = holsteredWeaponPose(state, heading, slots[i]);

        EXPECT_DOUBLE_EQ(pose.forward.x, 0.0);
        EXPECT_DOUBLE_EQ(pose.forward.y, 0.0);
        EXPECT_DOUBLE_EQ(pose.forward.z, 1.0);

        // Behind the capsule along the heading: the displacement from the
        // capsule center has a negative component along the (horizontal)
        // heading direction.
        Length const along_heading = dot(pose.center - capsule_center, horizontal);
        EXPECT_LT(along_heading, 0.0 * mm) << "slot " << static_cast<int>(slots[i]);

        centers[i] = pose.center;
    }

    // Slots 1..4 (sidearm/small/medium/large) sit at pairwise distinct
    // centers -- the lateral spread across the back.
    for (std::size_t i = 0; i < centers.size(); ++i) {
        for (std::size_t j = i + 1; j < centers.size(); ++j) {
            Length const separation = magnitude(centers[i] - centers[j]);
            EXPECT_GT(separation, 1.0 * mm) << "slot " << static_cast<int>(slots[i]) << " vs slot "
                                            << static_cast<int>(slots[j]);
        }
    }
}

}  // namespace
}  // namespace unbound
