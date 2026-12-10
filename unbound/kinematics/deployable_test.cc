/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/deployable.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "unbound/kinematics/arm_pouch.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;

DeployableState deployable(DeployableKind kind, std::uint64_t owner, std::int32_t hitpoints) {
    DeployableState d;
    d.spawn.kind = kind;
    d.spawn.owner = owner;
    d.spawn.half_extents = deployableHalfExtents(kind);
    d.live.hitpoints = hitpoints;
    return d;
}

// The first catalogue weapon an arm holding `ArmItem::k_grenade` lays mines with, if any.
std::optional<weapon::WeaponType> mineLayingWeapon() {
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (armCarriesMines(ArmItem::k_grenade, w)) return w;
    }
    return std::nullopt;
}

std::optional<weapon::WeaponType> nonMineWeapon() {
    for (std::size_t i = 1; i < static_cast<std::size_t>(weapon::WeaponType::k_count); ++i) {
        auto const w = static_cast<weapon::WeaponType>(i);
        if (!armCarriesMines(ArmItem::k_grenade, w)) return w;
    }
    return std::nullopt;
}

TEST(DeployableHalfExtentsTest, SolidKindsHavePositiveExtentsAndBoxHasNone) {
    for (DeployableKind kind : {DeployableKind::k_mine, DeployableKind::k_protector_turret,
                                DeployableKind::k_marker_turret}) {
        Vec3<ExactLength> const e = deployableHalfExtents(kind);
        EXPECT_GT(e.x, exactLengthFromMm(0));
        EXPECT_GT(e.y, exactLengthFromMm(0));
        EXPECT_GT(e.z, exactLengthFromMm(0));
    }
    Vec3<ExactLength> const box = deployableHalfExtents(DeployableKind::k_box);
    EXPECT_QUANTITY_EQ(exactLengthFromMm(0), box.x);
    EXPECT_QUANTITY_EQ(exactLengthFromMm(0), box.y);
    EXPECT_QUANTITY_EQ(exactLengthFromMm(0), box.z);
}

TEST(DeployableHalfExtentsTest, ShapesMatchTheirDescription) {
    Vec3<ExactLength> const mine = deployableHalfExtents(DeployableKind::k_mine);
    EXPECT_QUANTITY_EQ(mine.x, mine.y);
    EXPECT_LT(mine.z, mine.x);
    Vec3<ExactLength> const protector = deployableHalfExtents(DeployableKind::k_protector_turret);
    EXPECT_QUANTITY_EQ(protector.x, protector.y);
    EXPECT_QUANTITY_EQ(protector.x, protector.z);
    Vec3<ExactLength> const marker = deployableHalfExtents(DeployableKind::k_marker_turret);
    EXPECT_QUANTITY_EQ(marker.x, marker.y);
    EXPECT_LT(marker.z, marker.x);
    EXPECT_LT(marker.x, protector.x);
}

TEST(MarkerEmitterPointTest, BallRestsOnTheTopFaceAboveTheCentre) {
    DeployableState turret = deployable(DeployableKind::k_marker_turret, 1, 1);
    turret.live.center = Vec3Point<ExactLength>{exactLengthFromMm(1200), exactLengthFromMm(-300),
                                                exactLengthFromMm(4000)};
    Vec3<Length> const p = markerEmitterPoint(turret);
    EXPECT_QUANTITY_NEAR(1200.0 * mm, p.x, 1e-6 * mm);
    EXPECT_QUANTITY_NEAR(-300.0 * mm, p.y, 1e-6 * mm);
    Length const expected_z =
        turret.live.center.z + turret.spawn.half_extents.z + k_marker_emitter_radius_mm;
    EXPECT_QUANTITY_NEAR(expected_z, p.z, 1e-6 * mm);
    EXPECT_GT(p.z, Length{turret.live.center.z + turret.spawn.half_extents.z});
}

TEST(MarkerAimDirectionTest, ZeroAnglesPointAlongPlusX) {
    DeployableState const turret = deployable(DeployableKind::k_marker_turret, 1, 1);
    Vec3<double> const d = markerAimDirection(turret);
    EXPECT_NEAR(d.x, 1.0, 1e-9);
    EXPECT_NEAR(d.y, 0.0, 1e-9);
    EXPECT_NEAR(d.z, 0.0, 1e-9);
}

TEST(MarkerAimDirectionTest, IsUnitLengthAndPositivePitchPointsUp) {
    DeployableState turret = deployable(DeployableKind::k_marker_turret, 1, 1);
    turret.live.aim_yaw = yawToQuantum(std::numbers::pi / 2.0);
    turret.live.aim_pitch = pitchToQuantum(0.4);
    Vec3<double> const d = markerAimDirection(turret);
    EXPECT_NEAR(std::sqrt(d.x * d.x + d.y * d.y + d.z * d.z), 1.0, 1e-9);
    EXPECT_GT(d.z, 0.0);
    EXPECT_GT(d.y, 0.0);
    EXPECT_NEAR(d.x, 0.0, 1e-3);
    EXPECT_NEAR(d.z, std::sin(pitchFromQuantum(turret.live.aim_pitch)), 1e-9);
}

TEST(LiveDeployableCountTest, CountsOnlyLiveDeployablesOfKindAndOwner) {
    std::vector<DeployableState> const ds{
        deployable(DeployableKind::k_mine, 1, 5),          deployable(DeployableKind::k_mine, 1, 1),
        deployable(DeployableKind::k_mine, 1, 0),          deployable(DeployableKind::k_mine, 2, 5),
        deployable(DeployableKind::k_marker_turret, 1, 5),
    };
    EXPECT_EQ(liveDeployableCountForOwner(ds, 1, DeployableKind::k_mine), 2);
    EXPECT_EQ(liveDeployableCountForOwner(ds, 1, DeployableKind::k_marker_turret), 1);
    EXPECT_EQ(liveDeployableCountForOwner(ds, 3, DeployableKind::k_mine), 0);
    EXPECT_EQ(liveMineCountForOwner(ds, 1),
              liveDeployableCountForOwner(ds, 1, DeployableKind::k_mine));
}

TEST(LiveDeployableCountTest, SaturatesAt255) {
    std::vector<DeployableState> const ds(300, deployable(DeployableKind::k_mine, 1, 1));
    EXPECT_EQ(liveDeployableCountForOwner(ds, 1, DeployableKind::k_mine), 255);
}

TEST(LivePlacedCountForArmTest, MineArmCountsMinesMarkerArmCountsMarkersElseZero) {
    std::vector<DeployableState> const ds{
        deployable(DeployableKind::k_mine, 1, 1),
        deployable(DeployableKind::k_marker_turret, 1, 1),
        deployable(DeployableKind::k_marker_turret, 1, 1),
        deployable(DeployableKind::k_protector_turret, 1, 1),
    };
    std::optional<weapon::WeaponType> const mine_weapon = mineLayingWeapon();
    ASSERT_TRUE(mine_weapon.has_value());
    EXPECT_EQ(livePlacedCountForArm(ds, 1, ArmItem::k_grenade, *mine_weapon),
              liveDeployableCountForOwner(ds, 1, DeployableKind::k_mine));
    std::optional<weapon::WeaponType> const plain = nonMineWeapon();
    ASSERT_TRUE(plain.has_value());
    EXPECT_EQ(livePlacedCountForArm(ds, 1, ArmItem::k_marker_turret, *plain),
              liveDeployableCountForOwner(ds, 1, DeployableKind::k_marker_turret));
    EXPECT_EQ(livePlacedCountForArm(ds, 1, ArmItem::k_grenade, *plain), 0);
    EXPECT_EQ(livePlacedCountForArm(ds, 2, ArmItem::k_marker_turret, *plain), 0);
}

}  // namespace
}  // namespace unbound
