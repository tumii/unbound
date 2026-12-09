/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "unbound/kinematics/deployable.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <numbers>
#include <vector>

#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm_item.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

DeployableState makeDeployable() {
    DeployableState d;
    d.spawn.id = 1;
    d.live.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    d.spawn.half_extents = Vec3<ExactLength>{500 * mm, 600 * mm, 700 * mm};
    d.spawn.yaw = 0;
    d.live.hitpoints = 1;
    d.spawn.hitpoints_max = 1;
    return d;
}

// deployableSolid's own \brief: "a StructureKind::k_box at `center`, half
// extents ... copied over".
// ISSUE 26-09-20-15 Comment hygiene: physics inline comments
TEST(DeployableSolidTest, IsABoxAtTheDeployablesCentreAndHalfExtents) {
    DeployableState const d = makeDeployable();
    StructurePrimitive const solid = deployableSolid(d);

    EXPECT_EQ(solid.kind, StructureKind::k_box);
    EXPECT_EQ(solid.center_x_mm, toMillimeters(d.live.center.x));
    EXPECT_EQ(solid.center_y_mm, toMillimeters(d.live.center.y));
    EXPECT_EQ(solid.center_z_mm, toMillimeters(d.live.center.z));
    EXPECT_EQ(solid.half_x_mm, toMillimeters(d.spawn.half_extents.x));
    EXPECT_EQ(solid.half_y_mm, toMillimeters(d.spawn.half_extents.y));
    EXPECT_EQ(solid.half_z_mm, toMillimeters(d.spawn.half_extents.z));
}

// \detail: "yaw (yawFromQuantum) copied over" -- yaw 0 is 0 radians, and a quarter turn (16384
// of 65536 units, common/angle.hpp) is exactly pi/2 radians.
TEST(DeployableSolidTest, YawQuantumConvertsToRadians) {
    DeployableState d = makeDeployable();  // yaw = 0
    EXPECT_NEAR(deployableSolid(d).yaw_rad, 0.0, 1e-9);
    d.spawn.yaw = 16384;
    StructurePrimitive const solid = deployableSolid(d);
    EXPECT_NEAR(solid.yaw_rad, std::numbers::pi / 2.0, 1e-9);
}

// \detail: "every arc field left default" -- deployableSolid never touches
// the arc-only fields, so they stay at StructurePrimitive{}'s own defaults.
TEST(DeployableSolidTest, ArcOnlyFieldsAreLeftAtStructurePrimitivesDefault) {
    DeployableState const d = makeDeployable();
    StructurePrimitive const solid = deployableSolid(d);
    StructurePrimitive const default_primitive;

    EXPECT_EQ(solid.radius_mm, default_primitive.radius_mm);
    EXPECT_EQ(solid.sweep_start_rad, default_primitive.sweep_start_rad);
    EXPECT_EQ(solid.sweep_rad, default_primitive.sweep_rad);
    EXPECT_EQ(solid.length_mm, default_primitive.length_mm);
    EXPECT_EQ(solid.arc_concave, default_primitive.arc_concave);
    EXPECT_EQ(solid.thickness_mm, default_primitive.thickness_mm);
    EXPECT_EQ(solid.arc_edge, default_primitive.arc_edge);
}

// --- liveDeployableCountForOwner / livePlacedCountForArm ---

DeployableState makeOwned(DeployableKind kind, std::uint64_t owner, std::int32_t hitpoints = 1) {
    DeployableState d;
    d.spawn.kind = kind;
    d.spawn.owner = owner;
    d.live.hitpoints = hitpoints;
    return d;
}

TEST(LiveDeployableCountForOwnerTest, CountsOnlyTheAskedKindOfTheAskedOwner) {
    std::vector<DeployableState> const deployables = {
        makeOwned(DeployableKind::k_marker_turret, 1),
        makeOwned(DeployableKind::k_marker_turret, 1),
        makeOwned(DeployableKind::k_marker_turret, 2),
        makeOwned(DeployableKind::k_mine, 1),
        makeOwned(DeployableKind::k_protector_turret, 1),
        makeOwned(DeployableKind::k_box, 1)};
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_marker_turret), 2u);
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 2, DeployableKind::k_marker_turret), 1u);
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_mine), 1u);
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_protector_turret), 1u);
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_box), 1u);
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 3, DeployableKind::k_marker_turret), 0u);
}

TEST(LiveDeployableCountForOwnerTest, DeadOnesAreExcluded) {
    std::vector<DeployableState> const deployables = {
        makeOwned(DeployableKind::k_marker_turret, 1, 0),
        makeOwned(DeployableKind::k_marker_turret, 1, -3),
        makeOwned(DeployableKind::k_marker_turret, 1, 1)};
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_marker_turret), 1u);
}

TEST(LiveDeployableCountForOwnerTest, SaturatesAt255) {
    std::vector<DeployableState> const deployables(300,
                                                   makeOwned(DeployableKind::k_marker_turret, 1));
    EXPECT_EQ(liveDeployableCountForOwner(deployables, 1, DeployableKind::k_marker_turret), 255u);
}

TEST(LiveDeployableCountForOwnerTest, TheMineWrapperEqualsTheMineKindCount) {
    std::vector<DeployableState> const deployables = {
        makeOwned(DeployableKind::k_mine, 1), makeOwned(DeployableKind::k_mine, 1, 0),
        makeOwned(DeployableKind::k_mine, 2), makeOwned(DeployableKind::k_marker_turret, 1)};
    for (std::uint64_t const owner : {1u, 2u, 3u}) {
        EXPECT_EQ(liveMineCountForOwner(deployables, owner),
                  liveDeployableCountForOwner(deployables, owner, DeployableKind::k_mine))
            << "owner " << owner;
    }
}

TEST(LivePlacedCountForArmTest, AMineArmCountsMinesAMarkerArmCountsMarkersOthersCountNothing) {
    std::vector<DeployableState> const deployables = {
        makeOwned(DeployableKind::k_mine, 1), makeOwned(DeployableKind::k_mine, 1),
        makeOwned(DeployableKind::k_marker_turret, 1),
        makeOwned(DeployableKind::k_protector_turret, 1)};
    weapon::WeaponType const hover_mine =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_hover, weapon::PayloadType::k_explosive);
    weapon::WeaponType const ground_mine =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_explosive);
    weapon::WeaponType const bouncy =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_bouncy, weapon::PayloadType::k_explosive);
    EXPECT_EQ(livePlacedCountForArm(deployables, 1, ArmItem::k_grenade, hover_mine), 2u);
    EXPECT_EQ(livePlacedCountForArm(deployables, 1, ArmItem::k_grenade, ground_mine), 2u);
    EXPECT_EQ(livePlacedCountForArm(deployables, 1, ArmItem::k_marker_turret,
                                    weapon::WeaponType::k_marker),
              1u);
    EXPECT_EQ(livePlacedCountForArm(deployables, 1, ArmItem::k_grenade, bouncy), 0u);
    EXPECT_EQ(livePlacedCountForArm(deployables, 1, ArmItem::k_protector_turret,
                                    weapon::WeaponType::k_protector),
              0u);
    EXPECT_EQ(
        livePlacedCountForArm(deployables, 1, ArmItem::k_grapple, weapon::WeaponType::k_grapple),
        0u);
    EXPECT_EQ(livePlacedCountForArm(deployables, 2, ArmItem::k_marker_turret,
                                    weapon::WeaponType::k_marker),
              0u);
}

// --- deployableHalfExtents / markerEmitterPoint, marker case ---

TEST(DeployableHalfExtentsTest, MarkerIsWiderThanTallAndSmallerThanTheProtectorOnEveryAxis) {
    Vec3<ExactLength> const m = deployableHalfExtents(DeployableKind::k_marker_turret);
    Vec3<ExactLength> const p = deployableHalfExtents(DeployableKind::k_protector_turret);
    EXPECT_GT(m.x, m.z);
    EXPECT_GT(m.y, m.z);
    EXPECT_LT(m.x, p.x);
    EXPECT_LT(m.y, p.y);
    EXPECT_LT(m.z, p.z);
}

DeployableState markerAt(Vec3Point<ExactLength> center, ExactLength half_z) {
    DeployableState d;
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.live.center = center;
    d.spawn.half_extents = Vec3<ExactLength>{150 * mm, 150 * mm, half_z};
    return d;
}

TEST(MarkerEmitterPointTest, IsTheTopFaceCentreRaisedByTheEmitterRadius) {
    DeployableState const d =
        markerAt(Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm}, 321 * mm);
    Vec3<Length> const e = markerEmitterPoint(d);
    EXPECT_QUANTITY_EQ(1234 * mm, e.x);
    EXPECT_QUANTITY_EQ(-567 * mm, e.y);
    EXPECT_QUANTITY_NEAR(8901 * mm + 321 * mm + k_marker_emitter_radius_mm, e.z, 1e-9 * mm);
}

}  // namespace
}  // namespace unbound
