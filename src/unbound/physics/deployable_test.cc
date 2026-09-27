#include "src/unbound/physics/deployable.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <numbers>
#include <vector>

#include "unbound/game/deployable.hpp"

namespace unbound {
namespace {

DeployableState makeDeployable() {
    DeployableState d;
    d.id = 1;
    d.center = Vec3Point<ExactLength>{1234 * mm, -567 * mm, 8901 * mm};
    d.half_extents = Vec3<ExactLength>{500 * mm, 600 * mm, 700 * mm};
    d.yaw = 0;
    d.hitpoints = 1;
    d.hitpoints_max = 1;
    return d;
}

// deployableSolid's own \brief: "a StructureKind::k_box at `center`, half
// extents ... copied over".
TEST(DeployableSolidTest, IsABoxAtTheDeployablesCentreAndHalfExtents) {
    DeployableState const d = makeDeployable();
    StructurePrimitive const solid = deployableSolid(d);

    EXPECT_EQ(solid.kind, StructureKind::k_box);
    EXPECT_EQ(solid.center_x_mm, toMillimeters(d.center.x));
    EXPECT_EQ(solid.center_y_mm, toMillimeters(d.center.y));
    EXPECT_EQ(solid.center_z_mm, toMillimeters(d.center.z));
    EXPECT_EQ(solid.half_x_mm, toMillimeters(d.half_extents.x));
    EXPECT_EQ(solid.half_y_mm, toMillimeters(d.half_extents.y));
    EXPECT_EQ(solid.half_z_mm, toMillimeters(d.half_extents.z));
}

// \detail: "yaw (yawFromQuantum) copied over" -- a quarter turn (16384 of
// 65536 units, core/angle.hpp) is exactly pi/2 radians.
TEST(DeployableSolidTest, YawQuantumConvertsToRadians) {
    DeployableState d = makeDeployable();
    d.yaw = 16384;
    StructurePrimitive const solid = deployableSolid(d);
    EXPECT_NEAR(solid.yaw_rad, std::numbers::pi / 2.0, 1e-9);
}

TEST(DeployableSolidTest, ZeroYawIsZeroRadians) {
    DeployableState const d = makeDeployable();  // yaw = 0
    EXPECT_NEAR(deployableSolid(d).yaw_rad, 0.0, 1e-9);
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

// --- liveMineCountForOwner (2026-09-07 developer finding "do not regenerate mines that are
// placed but cross out those fields"): count of `owner`'s own live (hitpoints > 0)
// DeployableKind::k_mine deployables. ---

DeployableState makeMineOwnedBy(std::uint64_t owner, std::int32_t hitpoints = 1) {
    DeployableState d;
    d.kind = DeployableKind::k_mine;
    d.owner = owner;
    d.hitpoints = hitpoints;
    d.hitpoints_max = 1;
    return d;
}

TEST(LiveMineCountForOwnerTest, ZeroForAnEmptyDeployablesList) {
    EXPECT_EQ(liveMineCountForOwner({}, 1), 0);
}

TEST(LiveMineCountForOwnerTest, CountsOnlyLiveMinesOwnedByTheGivenOwner) {
    std::vector<DeployableState> const deployables = {makeMineOwnedBy(1), makeMineOwnedBy(1),
                                                      makeMineOwnedBy(2)};
    EXPECT_EQ(liveMineCountForOwner(deployables, 1), 2u);
    EXPECT_EQ(liveMineCountForOwner(deployables, 2), 1u);
    EXPECT_EQ(liveMineCountForOwner(deployables, 3), 0u);
}

// A destroyed mine (hitpoints <= 0, still in the vector between the tick it died and the prune)
// no longer counts as live.
TEST(LiveMineCountForOwnerTest, ADestroyedMineDoesNotCount) {
    std::vector<DeployableState> const deployables = {makeMineOwnedBy(1, /*hitpoints=*/0),
                                                      makeMineOwnedBy(1, /*hitpoints=*/-5)};
    EXPECT_EQ(liveMineCountForOwner(deployables, 1), 0u);
}

// Every other DeployableKind, however owned, is excluded even if hitpoints > 0.
TEST(LiveMineCountForOwnerTest, NonMineKindsNeverCountRegardlessOfOwner) {
    DeployableState box;
    box.kind = DeployableKind::k_box;
    box.owner = 1;
    box.hitpoints = 100;
    DeployableState protector;
    protector.kind = DeployableKind::k_protector_turret;
    protector.owner = 1;
    protector.hitpoints = 100;
    EXPECT_EQ(liveMineCountForOwner({box, protector}, 1), 0u);
}

}  // namespace
}  // namespace unbound
