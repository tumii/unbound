/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// buckler.hpp: bucklerUp (the melee slot's weapon and `deployed` together, nothing else),
// bucklerBlocking's setup boundary, bucklerCentreMm and bucklerCovers' half space.
#include "unbound/kinematics/buckler.hpp"

#include <gtest/gtest.h>

#include <cstddef>
#include <numbers>
#include <optional>

#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/buckler.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {
namespace {

using weapon::WeaponType;

PlayerState withMelee(WeaponType w, bool deployed) {
    PlayerState p;
    p.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] = w;
    p.live.melee.deployed = deployed;
    return p;
}

TEST(BucklerUpTest, ADeployedBucklerIsUp) {
    EXPECT_TRUE(bucklerUp(withMelee(WeaponType::k_buckler, true)));
}

TEST(BucklerUpTest, AnUndeployedBucklerIsDown) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_buckler, false)));
}

TEST(BucklerUpTest, ADeployedLanceIsNoBuckler) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_speed_lance, true)));
}

TEST(BucklerUpTest, ASwordForcedDeployedIsNoBuckler) {
    EXPECT_FALSE(bucklerUp(withMelee(WeaponType::k_sword, true)));
}

// --- bucklerBlocking ---

NanosecondI64 const k_tick = k_physics_tick_ns * ns;
TickPoint const k_deploy = tickFromNanos(1'000'000'000);

PlayerState raisedAt(WeaponType w, std::optional<TickPoint> at) {
    PlayerState p = withMelee(w, true);
    p.live.melee.deployed_at = at;
    return p;
}

TEST(BucklerBlockingTest, ADownBucklerDoesNotBlock) {
    PlayerState p = raisedAt(WeaponType::k_buckler, k_deploy);
    p.live.melee.deployed = false;
    EXPECT_FALSE(bucklerBlocking(p, k_deploy + k_buckler_setup * 10));
}

TEST(BucklerBlockingTest, OneTickBeforeTheSetupEndsItDoesNotBlock) {
    EXPECT_FALSE(bucklerBlocking(raisedAt(WeaponType::k_buckler, k_deploy),
                                 k_deploy + k_buckler_setup - k_tick));
}

TEST(BucklerBlockingTest, AtTheSetupItBlocks) {
    EXPECT_TRUE(
        bucklerBlocking(raisedAt(WeaponType::k_buckler, k_deploy), k_deploy + k_buckler_setup));
}

TEST(BucklerBlockingTest, FarPastTheSetupItBlocks) {
    EXPECT_TRUE(bucklerBlocking(raisedAt(WeaponType::k_buckler, k_deploy),
                                k_deploy + k_buckler_setup * 1000));
}

TEST(BucklerBlockingTest, AtTheCommitTickAndBeforeItDoesNotBlock) {
    PlayerState const p = raisedAt(WeaponType::k_buckler, k_deploy);
    EXPECT_FALSE(bucklerBlocking(p, k_deploy));
    EXPECT_FALSE(bucklerBlocking(p, k_deploy - k_buckler_setup * 2));
}

TEST(BucklerBlockingTest, NoDeployTimeDoesNotBlock) {
    EXPECT_FALSE(bucklerBlocking(raisedAt(WeaponType::k_buckler, std::nullopt),
                                 k_deploy + k_buckler_setup * 10));
}

TEST(BucklerBlockingTest, ADeployedLanceDoesNotBlock) {
    EXPECT_FALSE(bucklerBlocking(raisedAt(WeaponType::k_speed_lance, k_deploy),
                                 k_deploy + k_buckler_setup * 10));
}

// --- bucklerCentreMm ---

TEST(BucklerCentreTest, IsTheFeetRaisedByHalfTheSuitCapsule) {
    for (suit::SuitDescription const& row : suit::k_suits) {
        PlayerState p;
        p.spawn.suit_type = row.type;
        p.live.body.position.x = exactLengthFromMm(1234);
        p.live.body.position.y = exactLengthFromMm(-5678);
        p.live.body.position.z = exactLengthFromMm(910);
        Vec3<double> const c = bucklerCentreMm(p);
        EXPECT_DOUBLE_EQ(c.x, 1234.0) << row.name;
        EXPECT_DOUBLE_EQ(c.y, -5678.0) << row.name;
        EXPECT_DOUBLE_EQ(c.z, 910.0 + suitCapsule(row.type).heightMm().numerical_value_in(mm) / 2)
            << row.name;
    }
}

// --- bucklerCovers ---

PlayerState looking(double yaw_rad, double pitch_rad) {
    PlayerState p = withMelee(WeaponType::k_buckler, true);
    p.live.look.view_yaw = yawToQuantum(yaw_rad);
    p.live.look.view_pitch = pitchToQuantum(pitch_rad);
    return p;
}

TEST(BucklerCoversTest, InFrontIsCovered) {
    EXPECT_TRUE(bucklerCovers(looking(0, 0), {1000.0, 0.0, 0.0}));
}

TEST(BucklerCoversTest, BehindIsNotCovered) {
    EXPECT_FALSE(bucklerCovers(looking(0, 0), {-1000.0, 0.0, 0.0}));
}

TEST(BucklerCoversTest, TheBoundaryPlaneIsNotCovered) {
    EXPECT_FALSE(bucklerCovers(looking(0, 0), {0.0, 1000.0, 0.0}));
}

TEST(BucklerCoversTest, OneMillimetreEitherSideOfTheBoundary) {
    EXPECT_TRUE(bucklerCovers(looking(0, 0), {1.0, 1000.0, 0.0}));
    EXPECT_FALSE(bucklerCovers(looking(0, 0), {-1.0, 1000.0, 0.0}));
}

TEST(BucklerCoversTest, BelowOneMillimetreIsNotCovered) {
    EXPECT_FALSE(bucklerCovers(looking(0, 0), {0.5, 0.0, 0.0}));
    EXPECT_TRUE(bucklerCovers(looking(0, 0), {1.0, 0.0, 0.0}));
}

TEST(BucklerCoversTest, StraightAboveIsCoveredOnlyWhenLookingUp) {
    EXPECT_FALSE(bucklerCovers(looking(0, 0), {0.0, 0.0, 1000.0}));
    EXPECT_TRUE(bucklerCovers(looking(0, 0.3), {0.0, 0.0, 1000.0}));
}

TEST(BucklerCoversTest, FollowsTheYaw) {
    double const quarter = std::numbers::pi / 2;
    EXPECT_TRUE(bucklerCovers(looking(quarter, 0), {0.0, 1000.0, 0.0}));
    EXPECT_FALSE(bucklerCovers(looking(quarter, 0), {0.0, -1000.0, 0.0}));
}

TEST(BucklerCoversTest, DoesNotReadDeployed) {
    PlayerState p = looking(0, 0);
    p.live.melee.deployed = false;
    EXPECT_TRUE(bucklerCovers(p, {1000.0, 0.0, 0.0}));
}

}  // namespace
}  // namespace unbound
