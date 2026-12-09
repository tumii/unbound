/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/deployable_step.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <vector>

#include "src/unbound/physics/constants.hpp"
#include "src/unbound/testing/agent_fixtures.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/marker.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/kinematics/deployable.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

StructurePrimitive box(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

DeployableState makeDeployable(std::uint64_t id, double cx, double cy, double cz) {
    DeployableState d;
    d.spawn.id = id;
    d.live.center =
        Vec3Point<ExactLength>{static_cast<Millimeters>(cx) * mm, static_cast<Millimeters>(cy) * mm,
                               static_cast<Millimeters>(cz) * mm};
    d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    return d;
}

// --- worldSolids ---

// \detail: "Index i < map.structures.size() is a map structure; index
// map.structures.size() + k is deployables[k]."
TEST(WorldSolidsTest, SizeIsStructuresPlusDeployablesInOrder) {
    GameMap map = flatFloor();
    map.structures.push_back(box(0, 0, 0, 100, 100, 100));
    map.structures.push_back(box(1000, 0, 0, 200, 200, 200));

    std::vector<DeployableState> const deployables = {makeDeployable(1, 5000, 0, 0),
                                                      makeDeployable(2, 6000, 0, 0)};

    std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);
    ASSERT_EQ(solids.size(), map.structures.size() + deployables.size());

    EXPECT_EQ(solids[0].center_x_mm, map.structures[0].center_x_mm);
    EXPECT_EQ(solids[0].half_x_mm, map.structures[0].half_x_mm);
    EXPECT_EQ(solids[1].center_x_mm, map.structures[1].center_x_mm);
    EXPECT_EQ(solids[1].half_x_mm, map.structures[1].half_x_mm);

    StructurePrimitive const expected_first_deployable = deployableSolid(deployables[0]);
    StructurePrimitive const expected_second_deployable = deployableSolid(deployables[1]);
    EXPECT_EQ(solids[2].center_x_mm, expected_first_deployable.center_x_mm);
    EXPECT_EQ(solids[2].half_x_mm, expected_first_deployable.half_x_mm);
    EXPECT_EQ(solids[3].center_x_mm, expected_second_deployable.center_x_mm);
    EXPECT_EQ(solids[3].half_x_mm, expected_second_deployable.half_x_mm);
}

TEST(WorldSolidsTest, NoDeployablesYieldsExactlyTheStructures) {
    GameMap map = flatFloor();
    map.structures.push_back(box(0, 0, 0, 100, 100, 100));
    std::vector<StructurePrimitive> const solids = worldSolids(map, {});
    ASSERT_EQ(solids.size(), 1u);
    EXPECT_EQ(solids[0].center_x_mm, map.structures[0].center_x_mm);
}

TEST(WorldSolidsTest, NoStructuresYieldsExactlyTheDeployables) {
    GameMap const map = flatFloor();
    std::vector<DeployableState> const deployables = {makeDeployable(1, 100, 0, 0)};
    std::vector<StructurePrimitive> const solids = worldSolids(map, deployables);
    ASSERT_EQ(solids.size(), 1u);
    EXPECT_EQ(solids[0].center_x_mm, deployableSolid(deployables[0]).center_x_mm);
}

// liveMineCountForOwner's own tests moved to deployable_test.cc (kinematics/deployable.hpp)
// alongside the function itself.

// --- applyDeployableDamage ---
// \detail: shield absorbs first, overflow reaches hitpoints (floored at 0);
// last_damage set to `now` whenever `damage > 0`; damage <= 0 is a no-op
// (last_damage untouched); a fully-wasted hit (already 0/0) returns 0 but
// still touches last_damage. Returns hitpoints actually removed.

TEST(ApplyDeployableDamageTest, ZeroDamageIsANoOpIncludingLastDamage) {
    DeployableState d;
    d.live.shield = 50;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 80;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 0, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.live.shield, 50);
    EXPECT_EQ(d.live.hitpoints, 80);
    EXPECT_FALSE(d.live.last_damage.has_value());
}

TEST(ApplyDeployableDamageTest, NegativeDamageIsANoOpIncludingLastDamage) {
    DeployableState d;
    d.live.shield = 50;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 80;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, -10, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.live.shield, 50);
    EXPECT_EQ(d.live.hitpoints, 80);
    EXPECT_FALSE(d.live.last_damage.has_value());
}

TEST(ApplyDeployableDamageTest, DamageLessThanShieldOnlyReducesShield) {
    DeployableState d;
    d.live.shield = 100;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 50;
    d.spawn.hitpoints_max = 50;
    TickPoint const now = tickFromNanos(2'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 30, now);
    EXPECT_EQ(removed, 30);
    EXPECT_EQ(d.live.shield, 70);
    EXPECT_EQ(d.live.hitpoints, 50);
    ASSERT_TRUE(d.live.last_damage.has_value());
    EXPECT_EQ(*d.live.last_damage, now);
}

// Boundary: damage == shield exactly drains the shield to 0 without touching
// hitpoints at all.
TEST(ApplyDeployableDamageTest, DamageExactlyEqualToShieldDrainsItWithoutTouchingHitpoints) {
    DeployableState d;
    d.live.shield = 40;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 50;
    d.spawn.hitpoints_max = 50;
    TickPoint const now = tickFromNanos(3'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 40, now);
    EXPECT_EQ(removed, 40);
    EXPECT_EQ(d.live.shield, 0);
    EXPECT_EQ(d.live.hitpoints, 50);
}

TEST(ApplyDeployableDamageTest, DamageSpanningShieldIntoHitpointsSplitsAcrossBoth) {
    DeployableState d;
    d.live.shield = 50;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(4'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 80, now);
    EXPECT_EQ(removed, 80);
    EXPECT_EQ(d.live.shield, 0);
    EXPECT_EQ(d.live.hitpoints, 70);  // 30 of the 80 overflowed past the shield
}

TEST(ApplyDeployableDamageTest,
     DamageBeyondBothFloorsHitpointsAtZeroAndReportsWhatWasActuallyLost) {
    DeployableState d;
    d.live.shield = 10;
    d.spawn.shield_max = 100;
    d.live.hitpoints = 20;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(5'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 1000, now);
    EXPECT_EQ(d.live.shield, 0);
    EXPECT_EQ(d.live.hitpoints, 0);
    EXPECT_EQ(removed, 30);  // shield (10) + hitpoints (20) actually removed, not the raw damage
}

TEST(ApplyDeployableDamageTest, ShieldMaxZeroSendsAllDamageStraightToHitpoints) {
    DeployableState d;
    d.live.shield = 0;
    d.spawn.shield_max = 0;
    d.live.hitpoints = 100;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(6'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 40, now);
    EXPECT_EQ(removed, 40);
    EXPECT_EQ(d.live.shield, 0);
    EXPECT_EQ(d.live.hitpoints, 60);
}

TEST(ApplyDeployableDamageTest, AlreadyEmptyHitTouchesLastDamageButRemovesNothing) {
    DeployableState d;
    d.live.shield = 0;
    d.spawn.shield_max = 0;
    d.live.hitpoints = 0;
    d.spawn.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(7'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 25, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.live.hitpoints, 0);
    ASSERT_TRUE(d.live.last_damage.has_value());
    EXPECT_EQ(*d.live.last_damage, now);
}

// --- stepDeployableShield ---
// \detail: gate/rate identical to an agent's; shield_max == 0 returns the
// input unchanged; result never exceeds shield_max, never below 0.

// A single tick's regen at t~0 can legitimately round to 0 (the curve
// integrates from a slow start -- not this test's concern, see the contract's
// "do not test the regen curve's values"), so growth is observed over many
// ticks of repeated integration instead of a single call.
TEST(StepDeployableShieldTest, NeverDamagedGrowsOverManyTicks) {
    DeployableState d;
    d.live.shield = 0;
    d.spawn.shield_max = 500;
    // Never damaged (last_damage stays nullopt) throughout.
    TickPoint now = tickFromNanos(0);
    for (int i = 0; i < 500; ++i) {
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
        d = stepDeployableShield(d, now);
        ASSERT_LE(d.live.shield, d.spawn.shield_max);
        ASSERT_GE(d.live.shield, 0);
    }
    EXPECT_GT(d.live.shield, 0);
}

TEST(StepDeployableShieldTest, DamageExactlyAtNowBlocksRegen) {
    DeployableState d;
    d.live.shield = 100;
    d.spawn.shield_max = 500;
    TickPoint const now = tickFromNanos(10 * toNanos(k_shield_regen_delay));
    d.live.last_damage = now;  // 0 elapsed: well inside the gate
    DeployableState const next = stepDeployableShield(d, now);
    EXPECT_EQ(next.live.shield, 100);
}

// Inclusive boundary: elapsed == k_shield_regen_delay already counts as open
// (not "< delay" as still-gated). A single tick's growth right at the
// boundary can legitimately round to 0 (the curve's own shape, not this
// test's concern), so the gate being open is observed over many ticks of
// continued elapsed time instead.
TEST(StepDeployableShieldTest, ElapsedExactlyTheDelayAlreadyRegens) {
    DeployableState d;
    d.live.shield = 100;
    d.spawn.shield_max = 500;
    TickPoint const last_damage = tickFromNanos(0);
    d.live.last_damage = last_damage;
    TickPoint now = tickFromNanos(toNanos(last_damage) + toNanos(k_shield_regen_delay));
    for (int i = 0; i < 500; ++i) {
        d = stepDeployableShield(d, now);
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
    }
    EXPECT_GT(d.live.shield, 100);
}

TEST(StepDeployableShieldTest, AtShieldMaxStaysUnchanged) {
    DeployableState d;
    d.live.shield = 500;
    d.spawn.shield_max = 500;
    // Never damaged: the gate is wide open, so only the max clamp is under test.
    DeployableState const next = stepDeployableShield(d, tickFromNanos(50'000'000'000));
    EXPECT_EQ(next.live.shield, 500);
}

TEST(StepDeployableShieldTest, ShieldMaxZeroIsIdentity) {
    DeployableState d;
    d.live.shield = 0;
    d.spawn.shield_max = 0;
    d.live.hitpoints = 42;
    DeployableState const next = stepDeployableShield(d, tickFromNanos(999'000'000'000));
    EXPECT_EQ(next.live.shield, 0);
    EXPECT_EQ(next.live.hitpoints, d.live.hitpoints);
}

TEST(StepDeployableShieldTest, ResultNeverExceedsMaxOrDropsBelowZero) {
    DeployableState d;
    d.live.shield = 0;
    d.spawn.shield_max = 500;
    TickPoint now = tickFromNanos(0);
    for (int i = 0; i < 2000; ++i) {
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
        d = stepDeployableShield(d, now);
        ASSERT_GE(d.live.shield, 0);
        ASSERT_LE(d.live.shield, d.spawn.shield_max);
    }
    EXPECT_EQ(d.live.shield, d.spawn.shield_max) << "should have fully regenerated by now";
}

// --- Sanity coverage for the coder's own steps; the tester's contract
// covers the exhaustive cases -- these just pin the riskiest math so later steps can build on
// it with confidence. ---

// --- deployPlacement ---

PlayerState makePlacer(double x_mm, double y_mm, double z_mm) {
    PlayerState placer = freshAgent();
    placer.spawn.agent_id = 7;
    placer.spawn.team_id = 2;
    placer.spawn.suit_type = suit::SuitType::k_heavy;
    placer.live.body.position = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm,
                                                       static_cast<Millimeters>(y_mm) * mm,
                                                       static_cast<Millimeters>(z_mm) * mm};
    return placer;
}

TEST(DeployPlacementTest, AimFiveMetersAheadReachesTheMaxReachAlongTheAim) {
    GameMap const map = flatFloor();
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState input;
    input.controls.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    Vec3Point<ExactLength> const center =
        deployPlacement(placer, *input.controls.aim_target, input.controls.view_yaw, map,
                        DeployableKind::k_protector_turret)
            .center;
    EXPECT_EQ(toMillimeters(center.x), 2000);
    EXPECT_EQ(toMillimeters(center.y), 0);
    // Ground at z=0, protector half-height 500mm.
    EXPECT_EQ(toMillimeters(center.z), 500);
}

TEST(DeployPlacementTest, NoHorizontalAimFallsBackToViewYaw) {
    GameMap const map = flatFloor();
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState input;
    input.controls.aim_target =
        Vec3Point<ExactLength>{0 * mm, 0 * mm, -5000 * mm};  // straight down
    input.controls.view_yaw = yawToQuantum(0.0);             // world +x
    Vec3Point<ExactLength> const center =
        deployPlacement(placer, *input.controls.aim_target, input.controls.view_yaw, map,
                        DeployableKind::k_mine)
            .center;
    EXPECT_GT(toMillimeters(center.x), 0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(center.y)), 0.0, 1.0);
}

// --- deployPlacement: the height at the feet ---

// Every kind placedDeployable accepts (its \pre excludes k_box).
constexpr std::array<DeployableKind, 3> k_placed_kinds = {
    DeployableKind::k_mine, DeployableKind::k_protector_turret, DeployableKind::k_marker_turret};

// The placement of `kind` by a heavy whose feet sit at (0, 0, feet_z_mm), aiming 5 m along +x at
// its own feet height: the spot is the reach along +x (k_deploy_reach_max_mm, the clamp's top).
Vec3Point<ExactLength> placeAlongX(GameMap const& map, double feet_z_mm, DeployableKind kind) {
    PlayerState const placer = makePlacer(0.0, 0.0, feet_z_mm);
    Vec3Point<ExactLength> const aim{5000 * mm, 0 * mm, static_cast<Millimeters>(feet_z_mm) * mm};
    return deployPlacement(placer, aim, 0, map, kind).center;
}

// The spot of placeAlongX: x = k_deploy_reach_max_mm (the reach clamp's upper bound), y = 0.
double spotXMm() { return k_deploy_reach_max_mm.numerical_value_in(mm); }

// A box over the spot column, 1 m wide on each side of it, spanning z = [bottom, top].
StructurePrimitive boxOverSpot(double bottom_mm, double top_mm) {
    return box(spotXMm(), 0.0, (bottom_mm + top_mm) / 2.0, 500.0, 500.0,
               (top_mm - bottom_mm) / 2.0);
}

// The ground height the centre of `kind` resting on `ground_mm` has.
ExactLength restingOn(double ground_mm, DeployableKind kind) {
    return static_cast<Millimeters>(ground_mm) * mm + deployableHalfExtents(kind).z;
}

// 9x9 cells 2000 mm apart, one layer per height in `heights_mm` (flat), no regions.
GameMap flatLayers(std::vector<double> const& heights_mm) {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    for (double h : heights_mm) {
        map.layers.push_back(
            map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

TEST(DeployPlacementTest, StartInsideAStructureKeepsTheFeetHeight) {
    GameMap map = flatFloor();
    map.structures.push_back(boxOverSpot(0.0, 30'000.0));
    for (DeployableKind const kind : k_placed_kinds) {
        EXPECT_QUANTITY_EQ(restingOn(20'000.0, kind), placeAlongX(map, 20'000.0, kind).z)
            << static_cast<int>(kind);
    }
}

// --- deployPlacement: the five height rows and `falls` ---

// placeAlongX's placement with the placer's `grounded` flag set as given.
DeployPlacement placementAlongX(GameMap const& map, double feet_z_mm, bool grounded,
                                DeployableKind kind) {
    PlayerState placer = makePlacer(0.0, 0.0, feet_z_mm);
    placer.live.body.grounded = grounded;
    Vec3Point<ExactLength> const aim{5000 * mm, 0 * mm, static_cast<Millimeters>(feet_z_mm) * mm};
    return deployPlacement(placer, aim, 0, map, kind);
}

TEST(DeployPlacementTest, StartInsideSolidKeepsTheFeetHeightWithoutAFallForEitherPlacer) {
    GameMap map = flatFloor();
    map.structures.push_back(boxOverSpot(0.0, 30'000.0));
    for (bool const grounded : {false, true}) {
        for (DeployableKind const kind : k_placed_kinds) {
            DeployPlacement const p = placementAlongX(map, 20'000.0, grounded, kind);
            EXPECT_QUANTITY_EQ(restingOn(20'000.0, kind), p.center.z) << static_cast<int>(kind);
            EXPECT_FALSE(p.falls) << static_cast<int>(kind);
        }
    }
}

// A grounded placer whose cast hits: the ground at the spot, as before falling placements existed.
TEST(DeployPlacementTest, GroundedPlacerWithTheGroundInTheCastSitsOnTheGroundWithoutAFall) {
    GameMap const map = flatFloor();
    for (double const feet : {0.0, 1000.0}) {
        for (DeployableKind const kind : k_placed_kinds) {
            DeployPlacement const p = placementAlongX(map, feet, true, kind);
            EXPECT_QUANTITY_EQ(restingOn(0.0, kind), p.center.z)
                << "feet " << feet << " kind " << static_cast<int>(kind);
            EXPECT_FALSE(p.falls);
            EXPECT_EQ(toMillimeters(p.center.x), static_cast<std::int64_t>(spotXMm()));
            EXPECT_EQ(toMillimeters(p.center.y), 0);
        }
    }
}

// Ground at the spot higher than the airborne placer's feet (a step up ahead): the ground.
TEST(DeployPlacementTest, AirbornePlacerWithTheGroundAboveTheFeetSitsOnTheGroundWithoutAFall) {
    GameMap map = flatFloor();
    map.structures.push_back(boxOverSpot(0.0, 500.0));
    for (DeployableKind const kind : k_placed_kinds) {
        DeployPlacement const p = placementAlongX(map, 200.0, false, kind);
        EXPECT_QUANTITY_EQ(restingOn(500.0, kind), p.center.z) << static_cast<int>(kind);
        EXPECT_FALSE(p.falls);
    }
}

// The boundary between rows three and four: ground exactly at the feet sits on it, 1 mm below falls
// from the feet.
TEST(DeployPlacementTest, AirborneGroundAtTheFeetSitsAndOneMillimetreBelowFalls) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind : k_placed_kinds) {
        DeployPlacement const at = placementAlongX(map, 0.0, false, kind);
        EXPECT_QUANTITY_EQ(restingOn(0.0, kind), at.center.z) << static_cast<int>(kind);
        EXPECT_FALSE(at.falls) << static_cast<int>(kind);

        DeployPlacement const below = placementAlongX(map, 1.0, false, kind);
        EXPECT_QUANTITY_EQ(restingOn(1.0, kind), below.center.z) << static_cast<int>(kind);
        EXPECT_TRUE(below.falls) << static_cast<int>(kind);
    }
}

TEST(DeployPlacementTest, AirbornePlacerAboveGroundInTheCastFallsFromTheFeet) {
    GameMap const map = flatFloor();
    for (DeployableKind const kind : k_placed_kinds) {
        DeployPlacement const p = placementAlongX(map, 1500.0, false, kind);
        EXPECT_QUANTITY_EQ(restingOn(1500.0, kind), p.center.z) << static_cast<int>(kind);
        EXPECT_TRUE(p.falls) << static_cast<int>(kind);
        EXPECT_EQ(toMillimeters(p.center.x), static_cast<std::int64_t>(spotXMm()));
    }
}

// No ground within the cast (feet far above the floor): the feet, falling, whatever `grounded`
// says.
TEST(DeployPlacementTest, CastMissFallsFromTheFeetForEitherPlacer) {
    GameMap const map = flatFloor();
    for (bool const grounded : {false, true}) {
        for (DeployableKind const kind : k_placed_kinds) {
            DeployPlacement const p = placementAlongX(map, 20'000.0, grounded, kind);
            EXPECT_QUANTITY_EQ(restingOn(20'000.0, kind), p.center.z) << static_cast<int>(kind);
            EXPECT_TRUE(p.falls) << "grounded " << grounded << " kind " << static_cast<int>(kind);
        }
    }
}

TEST(DeployPlacementTest, NoLayerAndNoStructureFallsFromTheFeetHeight) {
    GameMap const map = flatLayers({});
    for (DeployableKind const kind : k_placed_kinds) {
        for (bool const grounded : {false, true}) {
            DeployPlacement const placement = placementAlongX(map, 20'000.0, grounded, kind);
            EXPECT_TRUE(placement.falls) << static_cast<int>(kind) << " grounded " << grounded;
            EXPECT_QUANTITY_EQ(restingOn(20'000.0, kind), placement.center.z)
                << static_cast<int>(kind) << " grounded " << grounded;
        }
    }
}

// A grounded placer on a tall block, the spot beyond its edge over a floor far below the cast:
// a cliff edge, so the deployable falls from the feet.
TEST(DeployPlacementTest, GroundedPlacerAtACliffEdgeGetsAFallingDeployable) {
    GameMap map = flatFloor();
    double const cliff_top = 10'000.0;
    map.structures.push_back(box(0.0, 0.0, cliff_top / 2.0, 800.0, 800.0, cliff_top / 2.0));
    ASSERT_GT(spotXMm(), 800.0) << "the spot must lie beyond the block's edge";
    for (DeployableKind const kind : k_placed_kinds) {
        DeployPlacement const p = placementAlongX(map, cliff_top, true, kind);
        EXPECT_QUANTITY_EQ(restingOn(cliff_top, kind), p.center.z) << static_cast<int>(kind);
        EXPECT_TRUE(p.falls) << static_cast<int>(kind);
    }
}

// --- placedDeployable / mineFromProjectile ---

TEST(PlacedDeployableTest, MineFieldsMatchTheDocumentedContract) {
    PlayerState placer = makePlacer(0.0, 0.0, 0.0);
    placer.spawn.arm_weapon =
        weapon::armThrowWeapon(weapon::ImpactBehavior::k_placed, weapon::PayloadType::k_impulse);
    PlayerInputState input;
    input.controls.view_yaw = 1234;
    Vec3Point<ExactLength> const center{1000 * mm, 2000 * mm, 300 * mm};
    DeployableState const d =
        placedDeployable(DeployableKind::k_mine, placer, input.controls.view_yaw, center, 42);

    EXPECT_EQ(d.spawn.id, 42u);
    EXPECT_EQ(d.spawn.owner, placer.spawn.agent_id);
    // A mine is team-less regardless of the placer's own team.
    EXPECT_EQ(d.spawn.team_id, 0);
    EXPECT_EQ(d.spawn.kind, DeployableKind::k_mine);
    EXPECT_EQ(d.live.hitpoints, k_mine_hitpoints);
    EXPECT_EQ(d.spawn.hitpoints_max, k_mine_hitpoints);
    EXPECT_EQ(d.spawn.shield_max, 0);
    EXPECT_EQ(d.spawn.payload, weapon::PayloadType::k_impulse);
    EXPECT_EQ(d.spawn.yaw, 1234);
    // A placed mine starts unarmed with a fresh arm-delay countdown.
    EXPECT_EQ(d.live.mine_arm_remaining_ns, k_mine_arm_delay_ns);
    EXPECT_FALSE(d.live.mine_armed);
    // "placedDeployable always leaves it at its default false" -- a
    // placed mine is always a ground mine, never the two-disc hover figure.
    EXPECT_FALSE(d.spawn.mine_hovers);
}

TEST(PlacedDeployableTest, ProtectorFieldsMatchTheDocumentedContract) {
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState const input;
    Vec3Point<ExactLength> const center{0 * mm, 0 * mm, 0 * mm};
    DeployableState const d = placedDeployable(DeployableKind::k_protector_turret, placer,
                                               input.controls.view_yaw, center, 9);

    EXPECT_EQ(d.spawn.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(d.live.hitpoints,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints);
    EXPECT_EQ(d.live.shield, extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield);
    EXPECT_EQ(d.spawn.shield_max,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield);
}

TEST(MineFromProjectileTest, CopiesPositionAndOwnerButTeamIsAlwaysZero) {
    ProjectileState p;
    p.spawn.weapon = weapon::WeaponType::k_mine_impulse;
    p.spawn.owner = 3;
    p.spawn.owner_team = 1;
    p.live.position = Vec3Point<ExactLength>{500 * mm, -200 * mm, 4000 * mm};

    DeployableState const d = mineFromProjectile(p, 11);
    EXPECT_EQ(d.spawn.id, 11u);
    EXPECT_EQ(d.spawn.owner, 3u);
    // A mine is team-less regardless of the projectile's owner_team.
    EXPECT_EQ(d.spawn.team_id, 0);
    EXPECT_EQ(d.spawn.kind, DeployableKind::k_mine);
    EXPECT_EQ(toMillimeters(d.live.center.x), 500);
    EXPECT_EQ(toMillimeters(d.live.center.y), -200);
    EXPECT_EQ(toMillimeters(d.live.center.z), 4000);
    EXPECT_EQ(d.spawn.payload, weapon::PayloadType::k_impulse);
    // A settled hover mine starts unarmed with a fresh arm-delay countdown,
    // same as a placed ground mine.
    EXPECT_EQ(d.live.mine_arm_remaining_ns, k_mine_arm_delay_ns);
    EXPECT_FALSE(d.live.mine_armed);
    // "mine_hovers = the projectile's contact rule's hovers" --
    // derived from the rule rather than hardcoded, so this tracks it instead of pinning today's
    // k_mine row value directly.
    EXPECT_EQ(d.spawn.mine_hovers, contactRule(p, p.spawn.spawn_timestamp).hovers);
}

// "Kind mine -> team 0 for a team-1 and a team-0
// placer". MineFieldsMatchTheDocumentedContract above already covers a team-2 placer; this closes
// the other boundary -- a placer with no team of their own (FFA).
TEST(PlacedDeployableTest, MineIsTeamlessEvenForATeamZeroPlacer) {
    PlayerState placer = makePlacer(0.0, 0.0, 0.0);
    placer.spawn.team_id = 0;
    PlayerInputState const input;
    Vec3Point<ExactLength> const center{1000 * mm, 2000 * mm, 300 * mm};
    DeployableState const d =
        placedDeployable(DeployableKind::k_mine, placer, input.controls.view_yaw, center, 42);
    EXPECT_EQ(d.spawn.team_id, 0);
}

// "Kind turret/box -> placer's team" -- the OTHER half
// of placedDeployable's own ternary (\detail: "team_id is the placer's team for every kind EXCEPT
// k_mine"), not yet pinned at this level. `placedDeployable`'s own \pre forbids k_box (it is never
// player-placed through this function), so only k_protector_turret is exercised here.
TEST(PlacedDeployableTest, ProtectorKeepsThePlacersOwnTeamForATeamZeroAndATeamTwoPlacer) {
    PlayerInputState const input;
    Vec3Point<ExactLength> const center{0 * mm, 0 * mm, 0 * mm};
    for (std::uint8_t const placer_team : {std::uint8_t{0}, std::uint8_t{2}}) {
        PlayerState placer = makePlacer(0.0, 0.0, 0.0);
        placer.spawn.team_id = placer_team;
        DeployableState const turret = placedDeployable(DeployableKind::k_protector_turret, placer,
                                                        input.controls.view_yaw, center, 1);
        EXPECT_EQ(turret.spawn.team_id, placer_team)
            << "placer_team=" << static_cast<int>(placer_team);
    }
}

// --- mineSurfaceDistanceMm ---

// A mine center at (mine_x, 0, capsule_center_z) sees a purely horizontal axis distance to an
// agent whose feet sit at (agent_x, 0, 0): the z coordinates already match the capsule's own
// axis midpoint, so the closest axis point is the capsule center itself. `capsuleCenterZMm`
// mirrors capsuleAxisEndpoints' own "feet + half the suit height" rule (deployable_step.cpp)
// without depending on that file-local helper.
double capsuleCenterZMm(suit::SuitType suit) {
    return toMillimetersF64(suit::describe(suit).height) * 0.5;
}

PlayerState makeAgentOfSuitAt(suit::SuitType suit, double x_mm) {
    PlayerState agent = freshAgent();
    agent.spawn.agent_id = 1;
    agent.spawn.suit_type = suit;
    agent.live.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 0 * mm};
    return agent;
}

Vec3Point<ExactLength> mineCenterLevelWith(suit::SuitType suit, double x_mm) {
    return Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm,
                                  static_cast<Millimeters>(capsuleCenterZMm(suit)) * mm};
}

TEST(MineSurfaceDistanceMmTest, BesideTheMineBeyondTheRadiusReturnsAxisDistanceMinusRadius) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 2000.0);
    Vec3Point<ExactLength> const mine_center = mineCenterLevelWith(suit::SuitType::k_light, 0.0);
    std::int32_t const radius_mm = static_cast<std::int32_t>(
        std::llround(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius)));
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 2000 - radius_mm);
}

TEST(MineSurfaceDistanceMmTest, AboveTheHeadClampsToTheCapsuleTopBeforeSubtractingTheRadius) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 0.0);
    double const top_z_mm =
        capsuleCenterZMm(suit::SuitType::k_light) +
        0.5 * (toMillimetersF64(suit::describe(suit::SuitType::k_light).height) -
               2.0 * toMillimetersF64(suit::describe(suit::SuitType::k_light).radius));
    Vec3Point<ExactLength> const mine_center = Vec3Point<ExactLength>{
        0 * mm, 0 * mm, static_cast<Millimeters>(top_z_mm + 500.0) * mm};  // 500mm above the head
    std::int32_t const radius_mm = static_cast<std::int32_t>(
        std::llround(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius)));
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 500 - radius_mm);
}

TEST(MineSurfaceDistanceMmTest, BelowTheFeetClampsToTheCapsuleBottomBeforeSubtractingTheRadius) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 0.0);
    double const bottom_z_mm =
        capsuleCenterZMm(suit::SuitType::k_light) -
        0.5 * (toMillimetersF64(suit::describe(suit::SuitType::k_light).height) -
               2.0 * toMillimetersF64(suit::describe(suit::SuitType::k_light).radius));
    Vec3Point<ExactLength> const mine_center = Vec3Point<ExactLength>{
        0 * mm, 0 * mm,
        static_cast<Millimeters>(bottom_z_mm - 400.0) * mm};  // 400mm below the feet
    std::int32_t const radius_mm = static_cast<std::int32_t>(
        std::llround(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius)));
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 400 - radius_mm);
}

TEST(MineSurfaceDistanceMmTest, MineCenterInsideTheCapsuleReturnsZero) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 0.0);
    Vec3Point<ExactLength> const mine_center = mineCenterLevelWith(suit::SuitType::k_light, 0.0);
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 0);
}

TEST(MineSurfaceDistanceMmTest, MineCenterExactlyOnTheSurfaceReturnsZero) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 0.0);
    std::int32_t const radius_mm = static_cast<std::int32_t>(
        std::llround(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius)));
    Vec3Point<ExactLength> const mine_center =
        mineCenterLevelWith(suit::SuitType::k_light, static_cast<double>(radius_mm));
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 0);
}

TEST(MineSurfaceDistanceMmTest, EverySuitSubtractsItsOwnRadius) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        PlayerState const agent = makeAgentOfSuitAt(suit, 4000.0);
        Vec3Point<ExactLength> const mine_center = mineCenterLevelWith(suit, 0.0);
        std::int32_t const radius_mm =
            static_cast<std::int32_t>(std::llround(toMillimetersF64(suit::describe(suit).radius)));
        EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), 4000 - radius_mm)
            << "suit index " << static_cast<int>(suit);
    }
}

// Every geometry case above offsets the mine along a single axis, so the true distance is always
// already a whole number of mm and rounding is a no-op. A diagonal offset gives a genuinely
// irrational axis distance (700*sqrt(2) ~= 989.9495mm, fractional part ~0.95) so this actually
// exercises "rounded to the nearest mm" -- floor/trunc would report one whole mm less.
TEST(MineSurfaceDistanceMmTest, DiagonalOffsetRoundsToTheNearestWholeMillimetre) {
    PlayerState const agent = makeAgentOfSuitAt(suit::SuitType::k_light, 0.0);
    Vec3Point<ExactLength> const mine_center{
        700 * mm, 700 * mm,
        static_cast<Millimeters>(capsuleCenterZMm(suit::SuitType::k_light)) * mm};
    double const true_axis_distance_mm = std::sqrt(700.0 * 700.0 + 700.0 * 700.0);
    double const radius_mm = toMillimetersF64(suit::describe(suit::SuitType::k_light).radius);
    std::int32_t const expected =
        static_cast<std::int32_t>(std::llround(true_axis_distance_mm - radius_mm));
    EXPECT_EQ(mineSurfaceDistanceMm(mine_center, agent), expected);
}

// --- stepMine ---
//
// stepMine's contract: timed arming, no friend-or-foe, an alert flag plus retreat-after-alert
// detonation; the nearest pick, alert test and retreat test use `mineSurfaceDistanceMm` (surface
// distance, not capsule-axis distance) -- every
// test below either derives its expectation from
// `mineSurfaceDistanceMm`/`suit::describe(suit).radius` directly or from a scenario the
// surface-distance rule does not affect (the arming timer, contact, friend-or-foe absence).

constexpr NanosecondI64 k_mine_test_dt = k_physics_tick_ns * ns;

DeployableState makeMine(double x_mm) {
    DeployableState mine;
    mine.spawn.kind = DeployableKind::k_mine;
    mine.live.hitpoints = k_mine_hitpoints;
    mine.spawn.hitpoints_max = k_mine_hitpoints;
    mine.live.center =
        Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 900 * mm};
    mine.live.mine_arm_remaining_ns = k_mine_arm_delay_ns;
    return mine;
}

DeployableState makeArmedMine(double x_mm) {
    DeployableState mine = makeMine(x_mm);
    mine.live.mine_arm_remaining_ns = 0 * ns;
    mine.live.mine_armed = true;
    mine.live.mine_armed_at = tickFromNanos(0);
    return mine;
}

// Feet on the mine's own z-level plane isn't required (stepMine's mine sits at z=900mm, a light
// suit's own capsule center) -- every stepMine test below uses a light-suit agent unless it says
// otherwise, so `mineSurfaceDistanceMm(mine.live.center, makeAgentAt(x))` collapses to
// `x - suit::describe(k_light).radius`, matching the horizontal-only geometry
// `MineSurfaceDistanceMmTest` already pins.
PlayerState makeAgentAt(double x_mm) {
    PlayerState agent = freshAgent();
    agent.spawn.agent_id = 1;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 0 * mm};
    return agent;
}

// grenade blast radius * k_mine_arm_fraction_percent / 100 -- the exact formula stepMine's own
// doc gives for the alert/retreat capture radius, duplicated here (not pinned to a literal) so
// these tests track the constants rather than a snapshot of their current values.
double captureRadiusMm() {
    return toMillimetersF64(
               yieldPropertiesForWeapon(referenceWeapon(weapon::ProjectileType::k_grenade))
                   .explosion_radius_mm) *
           k_mine_arm_fraction_percent / 100.0;
}

std::int32_t lightSuitRadiusMm() {
    return static_cast<std::int32_t>(
        std::llround(toMillimetersF64(suit::describe(suit::SuitType::k_light).radius)));
}

TEST(StepMineTest, UnarmedMineIsInertOnContactByAnyoneBeforeItsArmDelayElapses) {
    DeployableState const mine = makeMine(0.0);
    std::vector<PlayerState> const agents = {makeAgentAt(0.0)};  // standing right on it
    MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.live.mine_armed);
    EXPECT_FALSE(tick.next.live.mine_alert);
    EXPECT_EQ(tick.next.live.mine_arm_remaining_ns, k_mine_arm_delay_ns - k_mine_test_dt);
}

TEST(StepMineTest, TheArmingTickArmsStampsMineArmedAtToNowAndNeverDetonatesEvenOnContact) {
    DeployableState mine = makeMine(0.0);
    mine.live.mine_arm_remaining_ns = k_mine_test_dt;            // one tick from arming
    std::vector<PlayerState> const agents = {makeAgentAt(0.0)};  // contact, even so
    TickPoint const now = tickFromNanos(5'000'000'000);
    MineTick const tick = stepMine(mine, agents, now, k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.live.mine_armed);
    EXPECT_EQ(tick.next.live.mine_armed_at, now);
    EXPECT_EQ(tick.next.live.mine_arm_remaining_ns, 0 * ns);
}

TEST(StepMineTest, ArmedWithNoAgentsAtAllClearsAlertAndNeverDetonates) {
    DeployableState mine = makeArmedMine(0.0);
    mine.live.mine_alert = true;
    mine.live.mine_nearest_mm = 3000;
    MineTick const tick = stepMine(mine, {}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.live.mine_armed);
    EXPECT_FALSE(tick.next.live.mine_alert);
    EXPECT_EQ(tick.next.live.mine_nearest_mm, 0);
}

TEST(StepMineTest, ArmedIgnoresASpawnHeldAgentEvenInContact) {
    DeployableState const mine = makeArmedMine(0.0);
    PlayerState agent = makeAgentAt(0.0);
    agent.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    MineTick const tick = stepMine(mine, {agent}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.live.mine_alert);
}

TEST(StepMineTest, ArmedIgnoresAZeroArmorAgentEvenInContact) {
    DeployableState const mine = makeArmedMine(0.0);
    PlayerState agent = makeAgentAt(0.0);
    agent.live.vitals.armor = 0;
    MineTick const tick = stepMine(mine, {agent}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
}

// No friend-or-foe: the mine's own placer standing on it detonates
// it exactly like any other agent would.
TEST(StepMineTest, ArmedDetonatesOnContactByItsOwnPlacer) {
    DeployableState mine = makeArmedMine(0.0);
    mine.spawn.owner = 1;
    PlayerState placer = makeAgentAt(0.0);
    placer.spawn.agent_id = 1;
    MineTick const tick = stepMine(mine, {placer}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick.detonate);
}

// No friend-or-foe: a teammate on the placer's own numbered team also detonates it on contact.
TEST(StepMineTest, ArmedDetonatesOnContactByATeammate) {
    DeployableState mine = makeArmedMine(0.0);
    mine.spawn.owner = 1;
    mine.spawn.team_id = 7;
    PlayerState teammate = makeAgentAt(0.0);
    teammate.spawn.agent_id = 2;
    teammate.spawn.team_id = 7;
    MineTick const tick = stepMine(mine, {teammate}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick.detonate);
}

TEST(StepMineTest, ArmedTeammateInsideTheCaptureRadiusSetsAlertWithoutDetonating) {
    DeployableState mine = makeArmedMine(0.0);
    mine.spawn.owner = 1;
    mine.spawn.team_id = 7;
    std::int32_t const ds_mm = 3000;  // inside 80% of 6000mm = 4800mm, not in contact
    PlayerState teammate = makeAgentAt(static_cast<double>(ds_mm + lightSuitRadiusMm()));
    teammate.spawn.agent_id = 2;
    teammate.spawn.team_id = 7;
    MineTick const tick = stepMine(mine, {teammate}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.live.mine_alert);
    EXPECT_EQ(tick.next.live.mine_nearest_mm, ds_mm);
}

TEST(StepMineTest, AlertThenDistanceRisingByOneMillimetreDetonates) {
    DeployableState mine = makeArmedMine(0.0);
    mine.live.mine_alert = true;
    mine.live.mine_nearest_mm = 3000;
    std::vector<PlayerState> const agents = {
        makeAgentAt(static_cast<double>(3001 + lightSuitRadiusMm()))};
    MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick.detonate);
}

TEST(StepMineTest, AlertThenDistanceFallingDoesNotDetonateAndUpdatesNearest) {
    DeployableState mine = makeArmedMine(0.0);
    mine.live.mine_alert = true;
    mine.live.mine_nearest_mm = 3000;
    std::vector<PlayerState> const agents = {
        makeAgentAt(static_cast<double>(2500 + lightSuitRadiusMm()))};
    MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.live.mine_alert);
    EXPECT_EQ(tick.next.live.mine_nearest_mm, 2500);
}

// The alert boundary sits exactly at the capture radius in SURFACE-distance terms: a light suit
// whose surface is exactly there sets the alert, one further millimetre does not.
TEST(StepMineTest, AlertTurnsOnExactlyAtCaptureRadiusAndNotOneMillimetreBeyond) {
    DeployableState const mine = makeArmedMine(0.0);
    std::int32_t const capture_radius_mm =
        static_cast<std::int32_t>(std::llround(captureRadiusMm()));

    PlayerState const at_radius =
        makeAgentAt(static_cast<double>(capture_radius_mm + lightSuitRadiusMm()));
    MineTick const tick_at_radius = stepMine(mine, {at_radius}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick_at_radius.next.live.mine_alert);
    EXPECT_EQ(tick_at_radius.next.live.mine_nearest_mm, capture_radius_mm);

    PlayerState const one_beyond =
        makeAgentAt(static_cast<double>(capture_radius_mm + 1 + lightSuitRadiusMm()));
    MineTick const tick_beyond = stepMine(mine, {one_beyond}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick_beyond.next.live.mine_alert);
    EXPECT_EQ(tick_beyond.next.live.mine_nearest_mm, 0);
}

// A heavy and a light whose capsule SURFACES sit at the
// same distance from the mine are equally near, even though the light's own capsule AXIS is
// nearer (a smaller suit radius means less is subtracted). The reported nearest distance is the
// tied surface value, never the light's raw (smaller) axis distance.
TEST(StepMineTest, HeavyAndLightWithEqualSurfaceDistanceAreATie) {
    DeployableState const mine = makeArmedMine(0.0);
    std::int32_t const ds_mm = 2700;
    PlayerState light =
        makeAgentOfSuitAt(suit::SuitType::k_light,
                          static_cast<double>(ds_mm) +
                              toMillimetersF64(suit::describe(suit::SuitType::k_light).radius));
    light.spawn.agent_id = 1;
    PlayerState heavy =
        makeAgentOfSuitAt(suit::SuitType::k_heavy,
                          static_cast<double>(ds_mm) +
                              toMillimetersF64(suit::describe(suit::SuitType::k_heavy).radius));
    heavy.spawn.agent_id = 2;
    ASSERT_LT(toMillimeters(light.live.body.position.x), toMillimeters(heavy.live.body.position.x))
        << "the light's own axis distance must be the nearer of the two";

    MineTick const tick = stepMine(mine, {light, heavy}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_EQ(tick.next.live.mine_nearest_mm, ds_mm);
}

// A heavy whose surface is nearer than a light's surface is
// the tracked agent even though its axis is farther (light's axis distance 2900mm < heavy's
// 3000mm, but the heavy's larger radius makes its surface the closer one: 2300mm < 2600mm).
TEST(StepMineTest, HeavyNearerBySurfaceIsTrackedEvenWhenFartherByAxis) {
    DeployableState const mine = makeArmedMine(0.0);
    PlayerState heavy = makeAgentOfSuitAt(suit::SuitType::k_heavy, 3000.0);
    heavy.spawn.agent_id = 1;
    PlayerState light = makeAgentOfSuitAt(suit::SuitType::k_light, 2900.0);
    light.spawn.agent_id = 2;
    ASSERT_LT(toMillimeters(light.live.body.position.x), toMillimeters(heavy.live.body.position.x))
        << "the light must be the nearer of the two by axis distance";

    std::int32_t const heavy_ds = mineSurfaceDistanceMm(mine.live.center, heavy);
    std::int32_t const light_ds = mineSurfaceDistanceMm(mine.live.center, light);
    ASSERT_LT(heavy_ds, light_ds) << "the heavy must be the nearer of the two by surface distance";

    MineTick const tick = stepMine(mine, {heavy, light}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_EQ(tick.next.live.mine_nearest_mm, heavy_ds);
}

// A stationary agent that
// stays the overall nearest masks a second agent's whole fly-by, provided the second agent's own
// surface distance never actually undercuts the first's -- no detonation, no alert change, over
// the whole pass in or out.
TEST(StepMineTest, NearerStationaryAgentMasksAFartherFlyByWithoutDetonating) {
    DeployableState mine = makeArmedMine(0.0);
    PlayerState placer = makeAgentAt(2000.0);  // ds well inside the capture radius, stays put
    placer.spawn.agent_id = 1;
    std::int32_t const placer_ds = mineSurfaceDistanceMm(mine.live.center, placer);

    for (double const flyby_x_mm : {5000.0, 4000.0, 3000.0, 4000.0, 5000.0}) {
        PlayerState flyby = makeAgentAt(flyby_x_mm);
        flyby.spawn.agent_id = 2;
        ASSERT_GT(mineSurfaceDistanceMm(mine.live.center, flyby), placer_ds)
            << "the fly-by must never come closer than the placer at x=" << flyby_x_mm;
        MineTick const tick = stepMine(mine, {placer, flyby}, tickFromNanos(0), k_mine_test_dt);
        ASSERT_FALSE(tick.detonate) << "at x=" << flyby_x_mm;
        EXPECT_TRUE(tick.next.live.mine_alert);
        EXPECT_EQ(tick.next.live.mine_nearest_mm, placer_ds);
        mine = tick.next;
    }
}

// A heavy that IS touching (its own, larger, contact threshold) detonates the
// mine even though a light stands nearer BY AXIS but is not itself touching (its own, smaller,
// contact threshold) -- contact is a per-agent test, never a function of which agent is nearest.
TEST(StepMineTest, TouchingHeavyDetonatesDespiteANearerByAxisNonTouchingLight) {
    DeployableState const mine = makeArmedMine(0.0);
    double const heavy_contact_axis_mm =
        toMillimetersF64(suit::describe(suit::SuitType::k_heavy).radius) +
        toMillimetersF64(k_mine_radius_mm);
    double const light_non_contact_axis_mm = heavy_contact_axis_mm - 100.0;
    double const light_contact_axis_mm =
        toMillimetersF64(suit::describe(suit::SuitType::k_light).radius) +
        toMillimetersF64(k_mine_radius_mm);
    ASSERT_LT(light_non_contact_axis_mm, heavy_contact_axis_mm)
        << "the light must be nearer by axis distance than the heavy";
    ASSERT_GT(light_non_contact_axis_mm, light_contact_axis_mm)
        << "the light itself must not be in contact at that axis distance";

    PlayerState light = makeAgentOfSuitAt(suit::SuitType::k_light, light_non_contact_axis_mm);
    light.spawn.agent_id = 1;
    PlayerState heavy = makeAgentOfSuitAt(suit::SuitType::k_heavy, heavy_contact_axis_mm);
    heavy.spawn.agent_id = 2;

    MineTick const tick = stepMine(mine, {light, heavy}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick.detonate);
}

// Rule 3's own doc: "Mathematically identical to comparing the agent's own capsule-axis distance
// against suit::describe(agent).radius + k_mine_radius_mm" -- exactly at that sum detonates, one mm
// beyond it never does, for every suit (not just the heavy/light pairing above).
TEST(StepMineTest, ContactBoundaryMatchesTheOldAxisRuleForEverySuit) {
    for (suit::SuitType const suit :
         {suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy}) {
        DeployableState mine;
        mine.spawn.kind = DeployableKind::k_mine;
        mine.live.hitpoints = k_mine_hitpoints;
        mine.spawn.hitpoints_max = k_mine_hitpoints;
        mine.live.center = mineCenterLevelWith(suit, 0.0);
        mine.live.mine_armed = true;
        mine.live.mine_arm_remaining_ns = 0 * ns;
        mine.live.mine_armed_at = tickFromNanos(0);

        double const contact_axis_mm =
            toMillimetersF64(suit::describe(suit).radius) + toMillimetersF64(k_mine_radius_mm);

        PlayerState const touching = makeAgentOfSuitAt(suit, contact_axis_mm);
        MineTick const touching_tick = stepMine(mine, {touching}, tickFromNanos(0), k_mine_test_dt);
        EXPECT_TRUE(touching_tick.detonate) << "suit index " << static_cast<int>(suit);

        PlayerState const just_beyond = makeAgentOfSuitAt(suit, contact_axis_mm + 1.0);
        MineTick const beyond_tick =
            stepMine(mine, {just_beyond}, tickFromNanos(0), k_mine_test_dt);
        EXPECT_FALSE(beyond_tick.detonate) << "suit index " << static_cast<int>(suit);
    }
}

// Retreat-after-alert is gated on ever having been alerted: an agent that stays OUTSIDE the
// capture radius the whole time, even while moving further away, never triggers it.
TEST(StepMineTest, AnAgentOutsideTheCaptureRadiusMovingAwayWithoutEverAlertingDoesNotDetonate) {
    DeployableState const mine = makeArmedMine(0.0);
    std::vector<PlayerState> const agents = {makeAgentAt(9000.0)};  // well past the 4800mm radius
    MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.live.mine_alert);
}

// The placer gets no grace: standing inside the capture radius through the arming tick, the
// owner is tracked like anyone else and sets the mine off by walking out.
TEST(StepMineTest, PlacerInsideTheCaptureRadiusWhenTheMineArmsSetsItOffByWalkingAway) {
    DeployableState mine = makeMine(0.0);
    mine.spawn.owner = 1;
    mine.live.mine_arm_remaining_ns = k_mine_test_dt;  // the next tick arms it
    double const inside_x = captureRadiusMm() / 2.0 + lightSuitRadiusMm();
    PlayerState const placer = makeAgentAt(inside_x);
    ASSERT_EQ(placer.spawn.agent_id, mine.spawn.owner);

    MineTick const arming = stepMine(mine, {placer}, tickFromNanos(0), k_mine_test_dt);
    ASSERT_TRUE(arming.next.live.mine_armed) << "test setup: this tick arms the mine";
    ASSERT_FALSE(arming.detonate);

    MineTick const alerted =
        stepMine(arming.next, {placer}, tickFromNanos(k_physics_tick_ns), k_mine_test_dt);
    EXPECT_TRUE(alerted.next.live.mine_alert) << "the placer is tracked like anyone else";
    EXPECT_FALSE(alerted.detonate);

    MineTick const walked_out = stepMine(alerted.next, {makeAgentAt(inside_x + 500.0)},
                                         tickFromNanos(2 * k_physics_tick_ns), k_mine_test_dt);
    EXPECT_TRUE(walked_out.detonate) << "walking away after the alert sets the mine off";
}

// The twin: a placer already outside the capture radius when the mine arms can walk away freely.
TEST(StepMineTest, PlacerOutsideTheCaptureRadiusWhenTheMineArmsWalksAwayWithoutAnAlert) {
    DeployableState mine = makeMine(0.0);
    mine.spawn.owner = 1;
    mine.live.mine_arm_remaining_ns = k_mine_test_dt;
    double const outside_x = captureRadiusMm() + lightSuitRadiusMm() + 100.0;

    MineTick const arming =
        stepMine(mine, {makeAgentAt(outside_x)}, tickFromNanos(0), k_mine_test_dt);
    ASSERT_TRUE(arming.next.live.mine_armed) << "test setup: this tick arms the mine";

    DeployableState current = arming.next;
    for (int t = 1; t <= 3; ++t) {
        MineTick const tick = stepMine(current, {makeAgentAt(outside_x + 500.0 * t)},
                                       tickFromNanos(t * k_physics_tick_ns), k_mine_test_dt);
        EXPECT_FALSE(tick.next.live.mine_alert) << "tick " << t;
        EXPECT_FALSE(tick.detonate) << "tick " << t;
        current = tick.next;
    }
}

TEST(StepMineTest, ArmedContactDetonatesRegardlessOfPriorAlertState) {
    DeployableState const mine = makeArmedMine(0.0);
    std::vector<PlayerState> const agents = {makeAgentAt(0.0)};  // standing right on it
    MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_TRUE(tick.detonate);
}

// A mine with nothing nearby simply never detonates -- it has no lifetime of its own.
TEST(StepMineTest, NeverDetonatesOnItsOwnWithNothingEverNearby) {
    DeployableState const mine = makeArmedMine(0.0);
    MineTick tick{mine, false};
    for (int i = 0; i < 200; ++i) tick = stepMine(tick.next, {}, tickFromNanos(0), k_mine_test_dt);
    EXPECT_FALSE(tick.detonate);
}

TEST(StepMineTest, ArmedNeverDetonatesWhileAnAgentKeepsClosingAndSetsAlertOnceInsideCaptureRadius) {
    DeployableState mine = makeArmedMine(0.0);
    bool alerted_at_some_point = false;
    // Stops comfortably above contact distance (a light's own suit radius plus the mine's 300mm --
    // well under 1000mm either way): entering contact is its OWN documented detonation rule, not a
    // violation of "never detonates while closing".
    for (double x_mm = 10000.0; x_mm >= 1000.0; x_mm -= 500.0) {
        std::vector<PlayerState> const agents = {makeAgentAt(x_mm)};
        MineTick const tick = stepMine(mine, agents, tickFromNanos(0), k_mine_test_dt);
        ASSERT_FALSE(tick.detonate)
            << "must not detonate while the agent keeps closing (x=" << x_mm << ")";
        if (tick.next.live.mine_alert) alerted_at_some_point = true;
        mine = tick.next;
    }
    EXPECT_TRUE(alerted_at_some_point);
    EXPECT_TRUE(mine.live.mine_alert)
        << "well inside the capture radius by the end of the approach";
}

// DeployableSpawn::mine_hovers's own \detail (state/deployable.hpp): "A pure render hint:
// stepMine and every other sim rule ignore it." Two otherwise- identical armed mines, one a settled
// hover mine and one a placed ground mine, in contact with the same agent must arm/alert/detonate
// identically.
TEST(StepMineTest, MineHoversNeverChangesArmingAlertOrDetonationBehaviour) {
    DeployableState ground_mine = makeArmedMine(0.0);
    ground_mine.spawn.mine_hovers = false;
    DeployableState hover_mine = makeArmedMine(0.0);
    hover_mine.spawn.mine_hovers = true;

    std::vector<PlayerState> const contact_agents = {makeAgentAt(0.0)};  // standing right on it
    MineTick const ground_contact_tick =
        stepMine(ground_mine, contact_agents, tickFromNanos(0), k_mine_test_dt);
    MineTick const hover_contact_tick =
        stepMine(hover_mine, contact_agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_EQ(ground_contact_tick.detonate, hover_contact_tick.detonate);
    EXPECT_TRUE(ground_contact_tick.detonate) << "sanity: this scenario must actually detonate";

    std::vector<PlayerState> const alert_agents = {makeAgentAt(3000.0)};  // inside capture, no
                                                                          // contact
    MineTick const ground_alert_tick =
        stepMine(ground_mine, alert_agents, tickFromNanos(0), k_mine_test_dt);
    MineTick const hover_alert_tick =
        stepMine(hover_mine, alert_agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_EQ(ground_alert_tick.detonate, hover_alert_tick.detonate);
    EXPECT_EQ(ground_alert_tick.next.live.mine_alert, hover_alert_tick.next.live.mine_alert);
    EXPECT_EQ(ground_alert_tick.next.live.mine_nearest_mm,
              hover_alert_tick.next.live.mine_nearest_mm);

    DeployableState unarmed_ground = makeMine(0.0);
    unarmed_ground.spawn.mine_hovers = false;
    DeployableState unarmed_hover = makeMine(0.0);
    unarmed_hover.spawn.mine_hovers = true;
    MineTick const ground_arm_tick =
        stepMine(unarmed_ground, contact_agents, tickFromNanos(0), k_mine_test_dt);
    MineTick const hover_arm_tick =
        stepMine(unarmed_hover, contact_agents, tickFromNanos(0), k_mine_test_dt);
    EXPECT_EQ(ground_arm_tick.next.live.mine_armed, hover_arm_tick.next.live.mine_armed);
    EXPECT_EQ(ground_arm_tick.next.live.mine_arm_remaining_ns,
              hover_arm_tick.next.live.mine_arm_remaining_ns);
}

// --- hostileToDeployable ---

TEST(HostileToDeployableTest, DifferentNumberedTeamsAreHostile) {
    ProjectileState p;
    p.spawn.owner_team = 1;
    DeployableState d;
    d.spawn.team_id = 2;
    EXPECT_TRUE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, SameNumberedTeamIsNotHostile) {
    ProjectileState p;
    p.spawn.owner_team = 1;
    DeployableState d;
    d.spawn.team_id = 1;
    EXPECT_FALSE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, FfaDifferentOwnerIsHostile) {
    ProjectileState p;
    p.spawn.owner = 5;
    DeployableState d;
    d.spawn.owner = 6;
    EXPECT_TRUE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, FfaSameOwnerIsNotHostile) {
    ProjectileState p;
    p.spawn.owner = 5;
    DeployableState d;
    d.spawn.owner = 5;
    EXPECT_FALSE(hostileToDeployable(p, d));
}

// The PlayerState overload applies the identical owner/team rule.
TEST(HostileToDeployableTest, AgentOverloadDifferentNumberedTeamsAreHostile) {
    PlayerState agent = freshAgent();
    agent.spawn.team_id = 1;
    DeployableState d;
    d.spawn.team_id = 2;
    EXPECT_TRUE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadSameNumberedTeamIsNotHostile) {
    PlayerState agent = freshAgent();
    agent.spawn.agent_id = 9;
    agent.spawn.team_id = 1;
    DeployableState d;
    d.spawn.owner = 1;
    d.spawn.team_id = 1;
    EXPECT_FALSE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadFfaDifferentOwnerIsHostile) {
    PlayerState agent = freshAgent();
    agent.spawn.agent_id = 5;
    DeployableState d;
    d.spawn.owner = 6;
    EXPECT_TRUE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadFfaSameOwnerIsNotHostile) {
    PlayerState agent = freshAgent();
    agent.spawn.agent_id = 5;
    DeployableState d;
    d.spawn.owner = 5;
    EXPECT_FALSE(hostileToDeployable(agent, d));
}

// --- protectorAimDirection ---

TEST(ProtectorAimDirectionTest, StaticTargetAimsAtItsDirectionFromOrigin) {
    Vec3<double> const origin{0.0, 0.0, 0.0};
    Vec3<double> const target{5000.0, 0.0, 0.0};
    Vec3<double> const zero_vel{0.0, 0.0, 0.0};
    Vec3<double> const dir = protectorAimDirection(origin, target, zero_vel, 833'333.33);
    EXPECT_NEAR(dir.x, 1.0, 1e-6);
    EXPECT_NEAR(dir.y, 0.0, 1e-6);
    EXPECT_NEAR(dir.z, 0.0, 1e-6);
}

TEST(ProtectorAimDirectionTest, ZeroDisplacementAimsAlongPlusX) {
    Vec3<double> const origin{100.0, 200.0, 0.0};
    Vec3<double> const target{100.0, 200.0, 0.0};
    Vec3<double> const zero_vel{0.0, 0.0, 0.0};
    Vec3<double> const dir = protectorAimDirection(origin, target, zero_vel, 833'333.33);
    EXPECT_EQ(dir.x, 1.0);
    EXPECT_EQ(dir.y, 0.0);
    EXPECT_EQ(dir.z, 0.0);
}

TEST(ProtectorAimDirectionTest, LeadsAMovingTargetSoTheRoundActuallyMeetsIt) {
    Vec3<double> const origin{0.0, 0.0, 0.0};
    Vec3<double> const target{5000.0, 0.0, 0.0};
    Vec3<double> const vel{0.0, 400'000.0, 0.0};  // perpendicular, well under the round's speed
    double const round_speed = 833'333.33;
    Vec3<double> const dir = protectorAimDirection(origin, target, vel, round_speed);

    // Solve the same quadratic to find the intercept time, then check the round (flying
    // straight at round_speed along dir) actually reaches the target's position at that time.
    double const a = vel.x * vel.x + vel.y * vel.y + vel.z * vel.z - round_speed * round_speed;
    double const b = 2.0 * (target.x * vel.x + target.y * vel.y + target.z * vel.z);
    double const c = target.x * target.x + target.y * target.y + target.z * target.z;
    double const discriminant = b * b - 4.0 * a * c;
    ASSERT_GE(discriminant, 0.0);
    double const t = (-b - std::sqrt(discriminant)) / (2.0 * a);
    ASSERT_GT(t, 0.0);

    double const round_x = origin.x + dir.x * round_speed * t;
    double const round_y = origin.y + dir.y * round_speed * t;
    double const round_z = origin.z + dir.z * round_speed * t;
    double const target_x = target.x + vel.x * t;
    double const target_y = target.y + vel.y * t;
    double const target_z = target.z + vel.z * t;
    double const error = std::sqrt((round_x - target_x) * (round_x - target_x) +
                                   (round_y - target_y) * (round_y - target_y) +
                                   (round_z - target_z) * (round_z - target_z));
    EXPECT_LT(error, 1.0);
}

// --- stepProtector ---

DeployableState makeTurret() {
    DeployableState turret;
    turret.spawn.id = 1;
    turret.spawn.owner = 4;
    turret.spawn.team_id = 1;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    turret.live.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    turret.live.hitpoints =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.spawn.hitpoints_max =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    return turret;
}

TEST(StepProtectorTest, NoProjectilesDecaysCooldownAndFiresNothing) {
    DeployableState turret = makeTurret();
    turret.live.fire_cooldown_remaining_ns = 10'000'000 * ns;
    ProtectorTick const tick = stepProtector(turret, {}, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
    EXPECT_LT(tick.next.live.fire_cooldown_remaining_ns, turret.live.fire_cooldown_remaining_ns);
    EXPECT_EQ(tick.next.live.aim_yaw, turret.live.aim_yaw);
}

TEST(StepProtectorTest, HostileDiscWithinRangeFiresAChaingunRound) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner = 99;
    projectiles[0].spawn.owner_team = 2;  // hostile to the turret's team 1
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());
    EXPECT_EQ(projectileBody(*tick.round), weapon::ProjectileType::k_bullet_light);
    EXPECT_EQ(tick.round->spawn.weapon, weapon::WeaponType::k_chaingun_s);
    EXPECT_EQ(tick.round->spawn.owner, turret.spawn.owner);
    EXPECT_EQ(tick.round->spawn.owner_team, turret.spawn.team_id);
    EXPECT_EQ(tick.round->spawn.id, deployableProjectileId(turret.spawn.id, 0));
    EXPECT_EQ(tick.next.live.rounds_fired, 1u);
    EXPECT_GT(tick.next.live.fire_cooldown_remaining_ns, 0 * ns);
    // Muzzle sits Protector::muzzle from the centre, further out than the target's own
    // 4000mm remaining approach distance is close -- just check it moved off the exact centre
    // in the target's direction (+x).
    EXPECT_GT(toMillimeters(tick.round->live.position.x), 0);
}

// The turret fires as soon as a projectile is within a pi/4 cone: a lead solution 30 degrees off
// the turret's still-cold aim (inside the pi/4 == 45 degree fire cone, but outside a tighter
// 0.4 rad ~= 22.9 degree convergence tolerance) fires on the very first tick.
TEST(StepProtectorTest, FiresAssoonAsTheLeadSolutionEntersTheWiderFireCone) {
    DeployableState const turret = makeTurret();  // aim_yaw 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 30.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_TRUE(tick.round.has_value());
}

// A flying flag (a k_landing round) is never a protector target,
// whatever team its round carries; a hostile disc at the same spot is (control).
TEST(StepProtectorTest, AFlyingFlagRoundIsNeverATarget) {
    DeployableState const turret = makeTurret();
    for (std::uint8_t team : {std::uint8_t{0}, std::uint8_t{2}}) {
        std::vector<ProjectileState> projectiles(1);
        projectiles[0].spawn.id = flagProjectileId(0, 1);
        projectiles[0].spawn.weapon = weapon::WeaponType::k_flag_throw;
        projectiles[0].spawn.owner = 99;
        projectiles[0].spawn.owner_team = team;
        projectiles[0].live.motion = ProjectileMotion::k_free;
        projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};
        projectiles[0].live.velocity = Vec3<ExactSpeed>{-3000 * mm / s, 0 * mm / s, 0 * mm / s};

        ProtectorTick const tick =
            stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
        EXPECT_FALSE(tick.round.has_value()) << "team " << int{team};

        projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
        projectiles[0].spawn.owner_team = 2;
        EXPECT_TRUE(stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns)
                        .round.has_value())
            << "setup: a hostile disc there is a target";
    }
}

// A shockwave part (a push wave, k_shockwave body) is never a protector target; a hostile disc at
// the same spot is (control).
TEST(StepProtectorTest, AShockwavePartIsNeverATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.id = 7;
    projectiles[0].spawn.weapon = weapon::WeaponType::k_boom_blaster;
    projectiles[0].spawn.owner = 99;
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};
    projectiles[0].live.velocity = Vec3<ExactSpeed>{-3000 * mm / s, 0 * mm / s, 0 * mm / s};
    EXPECT_FALSE(stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns)
                     .round.has_value());

    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    EXPECT_TRUE(stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns)
                    .round.has_value())
        << "setup: a hostile disc there is a target";
}

TEST(StepProtectorTest, HostileLauncherShellWithinRangeIsATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_launcher_grenade);
    projectiles[0].spawn.owner = 99;
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());
    EXPECT_GT(toMillimeters(tick.round->live.position.x), 0);
}

TEST(StepProtectorTest, FriendlyDiscIsNeverATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 1;  // same team as the turret
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

TEST(StepProtectorTest, TargetBeyondTrackRadiusIsIgnored) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{11000 * mm, 0 * mm, 1000 * mm};  // > 10m

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

TEST(StepProtectorTest, SmallChaingunRoundIsNeverATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

// The fired round's own geometry/kinematics: muzzle offset exactly Protector::muzzle from the
// centre along the aim, |velocity| the chaingun-S muzzle speed, and the cooldown gate withholding
// a second round on the very next tick even though the same target is still there.
TEST(StepProtectorTest, FiredRoundSitsAtTheMuzzleAtMuzzleSpeedAndGatesTheNextTick) {
    DeployableState const turret = makeTurret();  // centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position =
        Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};  // straight +x

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());

    EXPECT_QUANTITY_NEAR(extension<weapon::Protector>(weapon::WeaponType::k_protector)->muzzle,
                         tick.round->live.position.x - turret.live.center.x, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, tick.round->live.position.y - turret.live.center.y, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, tick.round->live.position.z - turret.live.center.z, 1.0 * mm);

    Speed const round_speed = magnitude(Vec3<Speed>{tick.round->live.velocity});
    EXPECT_QUANTITY_NEAR(launchSpeedMmPerSecond(weapon::WeaponType::k_chaingun_s) * mm / s,
                         round_speed, 1.0 * mm / s);
    EXPECT_EQ(tick.next.live.fire_cooldown_remaining_ns,
              weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown);

    // Same target still there, one tick later: the cooldown just spent must withhold a second
    // round.
    ProtectorTick const second = stepProtector(
        tick.next, projectiles, tickFromNanos(k_physics_tick_ns), k_physics_tick_ns * ns);
    EXPECT_FALSE(second.round.has_value());
}

// \detail's own rejection list, all present at once: a friendly disc, a hostile chaingun round
// (small), a hostile disc past the 10m track radius, a should_despawn hostile disc, and a k_stuck
// hostile sticky grenade -- none of these is a valid target, so no round fires.
TEST(StepProtectorTest, EveryDocumentedRejectionTogetherStillFiresNothing) {
    DeployableState const turret = makeTurret();  // owner 4, team 1, centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(5);

    projectiles[0].spawn.weapon =
        referenceWeapon(weapon::ProjectileType::k_disc);  // friendly (same team)
    projectiles[0].spawn.owner_team = 1;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_bullet_light);  // small
    projectiles[1].spawn.owner_team = 2;
    projectiles[1].live.motion = ProjectileMotion::k_free;
    projectiles[1].live.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[2].spawn.weapon =
        referenceWeapon(weapon::ProjectileType::k_disc);  // past the track radius
    projectiles[2].spawn.owner_team = 2;
    projectiles[2].live.motion = ProjectileMotion::k_free;
    projectiles[2].live.position = Vec3Point<ExactLength>{11000 * mm, 0 * mm, 1000 * mm};

    projectiles[3].spawn.weapon =
        referenceWeapon(weapon::ProjectileType::k_disc);  // already despawning
    projectiles[3].spawn.owner_team = 2;
    projectiles[3].live.motion = ProjectileMotion::k_free;
    projectiles[3].live.should_despawn = true;
    projectiles[3].live.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[4].spawn.weapon =
        weapon::WeaponType::k_grenade_sticky_explosive;  // stuck, not k_free
    projectiles[4].spawn.owner_team = 2;
    projectiles[4].live.motion = ProjectileMotion::k_stuck;
    projectiles[4].live.position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

// Ties by lowest index would still pick a target; with two DISTINCT candidates the closer one
// (by distance to the centre) must be the one aimed at, not merely "some" hostile.
TEST(StepProtectorTest, TwoHostileTargetsAimsAtTheCloserOne) {
    DeployableState const turret = makeTurret();  // centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(2);

    // The farther target, listed FIRST (index order must not matter): along +y, 8000mm out.
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{0 * mm, 8000 * mm, 1000 * mm};

    // The closer target: along +x, 3000mm out.
    projectiles[1].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[1].spawn.owner_team = 2;
    projectiles[1].live.motion = ProjectileMotion::k_free;
    projectiles[1].live.position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());
    // Straight toward +x (yaw 0), not the +y target's 90-degree yaw -- well outside a 1-unit
    // quantization tolerance either way, so this really tells the two apart.
    std::uint16_t const expected_yaw = yawToQuantum(0.0);
    std::uint16_t const yaw_diff = tick.next.live.aim_yaw > expected_yaw
                                       ? tick.next.live.aim_yaw - expected_yaw
                                       : expected_yaw - tick.next.live.aim_yaw;
    EXPECT_LE(yaw_diff, 1) << "aim_yaw=" << tick.next.live.aim_yaw << " expected~" << expected_yaw;
}

// A target almost straight overhead pushes asin(dir.z) toward the +/-90-degree boundary; the
// quantized result must still land within the documented clamp, never past it.
TEST(StepProtectorTest, AimPitchNeverExceedsTheQuarterTurnClampForATargetNearlyOverhead) {
    DeployableState const turret = makeTurret();  // centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    // Directly above the centre -- the steepest pitch stepProtector can ever be asked for.
    projectiles[0].live.position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 9000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_LE(tick.next.live.aim_pitch, k_pitch_quarter_turn_units);
    EXPECT_GE(tick.next.live.aim_pitch, -k_pitch_quarter_turn_units);
}

// --- stepProtector turn-rate/turn-acceleration limiting ---

// Runs the turret for up to `max_ticks` physics ticks against a single stationary target at
// `bearing_rad`, returning true the tick it actually fires (or false if it never catches up).
// `turret`/`now_ns` are advanced in place, mirroring one shot's worth of tracking time.
bool trackAndFireAtBearing(DeployableState* turret, std::int64_t* now_ns, double bearing_rad,
                           double range_mm, int max_ticks) {
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    for (int i = 0; i < max_ticks; ++i) {
        ProtectorTick const tick =
            stepProtector(*turret, projectiles, tickFromNanos(*now_ns), k_physics_tick_ns * ns);
        *turret = tick.next;
        *now_ns += k_physics_tick_ns;
        if (tick.round.has_value()) return true;
    }
    return false;
}

// "add a maximum turn rate plus maximum turn acceleration to the gun, ... such that it still
// hits all projectiles fired from the same side by one player but starts to struggle when
// besieged from multiple directions" -- a single player at 15m, successive disc-launcher shots
// (weapon::describe(k_disc_launcher_s).cooldown apart) drifting by a "few tens of degrees" each
// time, all from the same side: the turret catches every one within that shot's own cooldown
// window.
TEST(StepProtectorTurnRateTest, TracksEverySuccessiveDiscFiredFromOneSideWithinItsOwnCooldown) {
    DeployableState turret = makeTurret();  // aim_yaw starts at 0
    std::int64_t now_ns = 0;
    int const ticks_per_shot =
        static_cast<int>(toNanos(weapon::describe(weapon::WeaponType::k_disc_launcher_s).cooldown) /
                         k_physics_tick_ns);
    std::array<double, 4> const bearings_deg = {0.0, 22.0, 44.0,
                                                66.0};  // one side, tens of degrees

    int hits = 0;
    for (double bearing_deg : bearings_deg) {
        bool const fired = trackAndFireAtBearing(&turret, &now_ns,
                                                 bearing_deg * std::numbers::pi_v<double> / 180.0,
                                                 8000.0, ticks_per_shot);
        EXPECT_TRUE(fired) << "bearing_deg=" << bearing_deg;
        if (fired) ++hits;
    }
    EXPECT_EQ(hits, static_cast<int>(bearings_deg.size()));
}

// The same cadence, but two hostile discs 120 degrees apart, alternating which one is present:
// the turn-rate/turn-acceleration-limited gun cannot complete a full 120-degree reversal inside
// one shot-launcher cooldown window (Protector::turn_rate_max_rad_per_s's own doc works the number
// out), so it "starts to struggle" -- at least one alternation is missed entirely. "such that it
// still hits all projectiles fired from the same side by one player but starts to struggle when
// besieged from multiple directions" -- run the same tick budget
// two ways: a target sitting on one bearing the whole time (so the turret only has to acquire it
// once and then keeps re-firing every cooldown), versus a target that swaps between two bearings
// 180 degrees apart on every single physics tick (so the ramp-limited yaw is asked to reverse
// before it has ever had a chance to settle on the previous lead solution). By relation, not a
// pinned count either side: continuous fire from one side lands strictly more shots than the same
// budget split between two opposite sides.
TEST(StepProtectorTurnRateTest, TwoOppositeSidesEngageFewerShotsThanASingleSide) {
    int const total_ticks = 600;
    double const k_deg_to_rad = std::numbers::pi_v<double> / 180.0;

    DeployableState single_side_turret = makeTurret();
    std::int64_t single_side_now_ns = 0;
    int single_side_hits = 0;
    for (int i = 0; i < total_ticks; ++i) {
        if (trackAndFireAtBearing(&single_side_turret, &single_side_now_ns, 0.0, 8000.0, 1)) {
            ++single_side_hits;
        }
    }

    DeployableState two_sided_turret = makeTurret();
    std::int64_t two_sided_now_ns = 0;
    int two_sided_hits = 0;
    bool side = false;
    for (int i = 0; i < total_ticks; ++i) {
        double const bearing_deg = side ? 180.0 : 0.0;
        side = !side;
        if (trackAndFireAtBearing(&two_sided_turret, &two_sided_now_ns, bearing_deg * k_deg_to_rad,
                                  8000.0, 1)) {
            ++two_sided_hits;
        }
    }

    EXPECT_LT(two_sided_hits, single_side_hits);
}

// "it does not move instantly, but it reaches the point + the speed is not instant" -- from a
// cold start (aim_yaw/aim_yaw_rate both 0) against a target a quarter
// turn off its current bearing: the very first tick cannot possibly bring the aim within the fire
// tolerance (the ramp-limited yaw barely moves in one tick's worth of acceleration), so no round
// fires immediately; the turret still eventually reaches the target and fires, but only after more
// than one tick has passed -- the turn rate itself needed time to ramp up, it did not jump straight
// to the target.
TEST(StepProtectorTurnRateTest, AimIsNotInstantYetEventuallyReachesAColdTarget) {
    DeployableState turret = makeTurret();  // aim_yaw 0, aim_yaw_rate 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 90.0 * std::numbers::pi_v<double> / 180.0;  // a quarter turn away
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    ProtectorTick const first =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(first.round.has_value()) << "cannot already be on target the very first tick";

    int ticks_to_fire = 1;
    DeployableState running = first.next;
    std::int64_t now_ns = k_physics_tick_ns;
    bool fired = false;
    for (int i = 0; i < 200 && !fired; ++i) {
        ProtectorTick const tick =
            stepProtector(running, projectiles, tickFromNanos(now_ns), k_physics_tick_ns * ns);
        running = tick.next;
        now_ns += k_physics_tick_ns;
        ++ticks_to_fire;
        fired = tick.round.has_value();
    }
    EXPECT_TRUE(fired) << "the turret never reached the target within the tick budget";
    EXPECT_GT(ticks_to_fire, 1) << "the turn rate reached the target in a single tick, not a ramp";
}

// deployable.hpp's own DeployableLive::aim_yaw_rate doc: "magnitude never exceeds
// angleUnitsPerSecondFromRadians(Protector::turn_rate_max_rad_per_s)". Driven hard by a target
// requiring close to a full reversal, so the trapezoidal profile spends most of the run cruising at
// (or ramping toward) the cap.
TEST(StepProtectorTurnRateTest, AimYawRateNeverExceedsTheDocumentedRateCap) {
    DeployableState turret = makeTurret();  // aim_yaw/aim_yaw_rate start at 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;  // near-full reversal
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const rate_cap_units = angleUnitsPerSecondFromRadians(
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->turn_rate_max_rad_per_s);
    double const k_quantization_tolerance_units = 2.0;

    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        ASSERT_LE(std::abs(turret.live.aim_yaw_rate),
                  rate_cap_units + k_quantization_tolerance_units)
            << "tick " << i << " aim_yaw_rate=" << turret.live.aim_yaw_rate;
    }
}

// stepProtector's own \detail: "accelerates at up to Protector::turn_accel_max_rad_per_s2 toward
// +/- Protector::turn_rate_max_rad_per_s ... else decelerates toward zero" -- aim_yaw_rate's own
// tick-to-tick change never exceeds the accel cap integrated over one physics tick, same drive as
// above.
TEST(StepProtectorTurnRateTest, AimYawRateNeverChangesFasterThanTheDocumentedAccelCapPerTick) {
    DeployableState turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const accel_cap_units = angleUnitsPerSecondFromRadians(
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->turn_accel_max_rad_per_s2);
    double const dt_s = static_cast<double>(k_physics_tick_ns) / 1e9;
    double const max_rate_delta_per_tick = accel_cap_units * dt_s;
    double const k_quantization_tolerance_units = 2.0;

    std::int32_t prev_rate = turret.live.aim_yaw_rate;
    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        double const rate_delta = std::abs(static_cast<double>(turret.live.aim_yaw_rate) -
                                           static_cast<double>(prev_rate));
        ASSERT_LE(rate_delta, max_rate_delta_per_tick + k_quantization_tolerance_units)
            << "tick " << i << " prev=" << prev_rate << " next=" << turret.live.aim_yaw_rate;
        prev_rate = turret.live.aim_yaw_rate;
    }
}

// The turn RATE cap bounds how far `aim_yaw` itself (the quantized barrel bearing, not the rate
// field) can move in a single tick: since `|aim_yaw_rate| <= rate_cap` at every instant
// (previous test), the tick's own yaw change can never exceed `rate_cap * dt` either, same drive.
TEST(StepProtectorTurnRateTest, AimYawPerTickChangeNeverExceedsTheRateCap) {
    DeployableState turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const rate_cap_units = angleUnitsPerSecondFromRadians(
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->turn_rate_max_rad_per_s);
    double const dt_s = static_cast<double>(k_physics_tick_ns) / 1e9;
    double const max_yaw_delta_per_tick = rate_cap_units * dt_s;
    double const k_quantization_tolerance_units = 2.0;

    std::uint16_t prev_yaw = turret.live.aim_yaw;
    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;

        // Shortest signed distance between consecutive quantized yaws, wrapping at the circle.
        std::int32_t raw_diff =
            static_cast<std::int32_t>(turret.live.aim_yaw) - static_cast<std::int32_t>(prev_yaw);
        if (raw_diff > 32768) raw_diff -= 65536;
        if (raw_diff < -32768) raw_diff += 65536;
        ASSERT_LE(std::abs(raw_diff), max_yaw_delta_per_tick + k_quantization_tolerance_units)
            << "tick " << i << " prev_yaw=" << prev_yaw << " next_yaw=" << turret.live.aim_yaw;
        prev_yaw = turret.live.aim_yaw;
    }
}

// stepProtector's own \detail: "Reaching the cooldown with the yaw still outside the fire
// tolerance withholds the shot WITHOUT spending the cooldown (it stays clamped at 0, so the very
// next tick the aim is within tolerance fires immediately)". A target requiring the turret to
// turn from a cold start (yaw 0, cooldown already 0, so it is otherwise ready) cannot be within
// the fire cone on tick 0; the cooldown must stay at 0 -- never jump to a full reload -- until
// the ramp-limited yaw actually catches up, and the very first tick it does, a round fires.
TEST(StepProtectorTurnRateTest,
     CooldownStaysZeroWhileYawCatchesUpThenFiresTheInstantItIsInTheCone) {
    DeployableState turret = makeTurret();  // aim_yaw 0, fire_cooldown_remaining_ns 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    double const bearing_rad = 90.0 * std::numbers::pi_v<double> / 180.0;  // a quarter turn away
    double const range_mm = 8000.0;
    projectiles[0].live.position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    bool fired = false;
    for (int i = 0; i < 200 && !fired; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        if (tick.round.has_value()) {
            fired = true;
            turret = tick.next;
            break;
        }
        // No round this tick: the cooldown must stay clamped at 0, never a full reload, while the
        // turret is still turning to catch up.
        ASSERT_EQ(tick.next.live.fire_cooldown_remaining_ns, 0 * ns) << "tick " << i;
        turret = tick.next;
    }
    ASSERT_TRUE(fired) << "turret never caught up to the target within 200 ticks";
    EXPECT_EQ(turret.live.fire_cooldown_remaining_ns,
              weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown);
}

// --- stepProtector burst-after-target-lost ---
// The turret keeps firing for a few shots even once the projectile is destroyed, at the last
// location where a projectile could have been hit.

// A live target directly ahead fires immediately (bearing 0 is already inside the fire cone),
// keeping burst_remaining topped up; once the target disappears entirely, the turret keeps firing
// at the frozen last-known aim -- exactly `Protector::burst_shots_after_target_lost` more rounds,
// with the aim itself never moving -- and then goes fully idle.
TEST(StepProtectorBurstTest, KeepsFiringAtTheLastHittablePointForExactlyTheBurstCountThenStops) {
    DeployableState turret = makeTurret();  // aim_yaw 0, centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    int const ticks_per_shot = static_cast<int>(
        toNanos(weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown) / k_physics_tick_ns);
    std::int64_t now_ns = 0;
    int live_fires = 0;
    for (int i = 0; i < ticks_per_shot * 3; ++i) {
        ProtectorTick const tick =
            stepProtector(turret, projectiles, tickFromNanos(now_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        now_ns += k_physics_tick_ns;
        if (tick.round.has_value()) ++live_fires;
    }
    ASSERT_GT(live_fires, 0);
    ASSERT_EQ(turret.live.burst_remaining,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)
                  ->burst_shots_after_target_lost);

    std::uint16_t const frozen_yaw = turret.live.aim_yaw;
    std::int16_t const frozen_pitch = turret.live.aim_pitch;
    std::int32_t const frozen_rate = turret.live.aim_yaw_rate;

    int burst_fires = 0;
    for (int i = 0;
         i < ticks_per_shot * (extension<weapon::Protector>(weapon::WeaponType::k_protector)
                                   ->burst_shots_after_target_lost +
                               2);
         ++i) {
        ProtectorTick const tick =
            stepProtector(turret, {}, tickFromNanos(now_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        now_ns += k_physics_tick_ns;
        if (tick.round.has_value()) ++burst_fires;
        EXPECT_EQ(turret.live.aim_yaw, frozen_yaw);
        EXPECT_EQ(turret.live.aim_pitch, frozen_pitch);
        EXPECT_EQ(turret.live.aim_yaw_rate, frozen_rate);
    }
    EXPECT_EQ(burst_fires,
              static_cast<int>(extension<weapon::Protector>(weapon::WeaponType::k_protector)
                                   ->burst_shots_after_target_lost));
    EXPECT_EQ(turret.live.burst_remaining, 0);
}

// A brand-new hostile target appearing partway through the burst is re-acquired immediately: the
// turret resumes turning toward it (the frozen rate does not stay frozen) and the burst allowance
// is topped back up rather than staying at its partially-spent count.
TEST(StepProtectorBurstTest, NewTargetMidBurstResetsTheBurstAndResumesTrackingImmediately) {
    DeployableState turret = makeTurret();  // aim_yaw 0, centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const first =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(first.round.has_value());
    turret = first.next;
    ASSERT_EQ(turret.live.burst_remaining,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)
                  ->burst_shots_after_target_lost);

    int const ticks_per_shot = static_cast<int>(
        toNanos(weapon::describe(weapon::WeaponType::k_chaingun_s).cooldown) / k_physics_tick_ns);
    std::int64_t now_ns = k_physics_tick_ns;
    bool burst_fired = false;
    for (int i = 0; i < ticks_per_shot + 2 && !burst_fired; ++i) {
        ProtectorTick const tick =
            stepProtector(turret, {}, tickFromNanos(now_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        now_ns += k_physics_tick_ns;
        burst_fired = tick.round.has_value();
    }
    ASSERT_TRUE(burst_fired);
    ASSERT_EQ(turret.live.burst_remaining,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)
                      ->burst_shots_after_target_lost -
                  1);

    std::vector<ProjectileState> new_target(1);
    new_target[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    new_target[0].spawn.owner_team = 2;
    new_target[0].live.motion = ProjectileMotion::k_free;
    new_target[0].live.position =
        Vec3Point<ExactLength>{0 * mm, 8000 * mm, 1000 * mm};  // 90 deg away

    ProtectorTick const reacquired =
        stepProtector(turret, new_target, tickFromNanos(now_ns), k_physics_tick_ns * ns);
    EXPECT_EQ(reacquired.next.live.burst_remaining,
              extension<weapon::Protector>(weapon::WeaponType::k_protector)
                  ->burst_shots_after_target_lost);
    EXPECT_NE(reacquired.next.live.aim_yaw_rate, 0)
        << "resumes turning toward the new target instead of staying frozen";
}

// Without ever having had a live target, there is no burst allowance to spend: the turret stays
// fully idle (matches the pre-existing NoProjectilesDecaysCooldownAndFiresNothing contract, now
// also asserting burst_remaining specifically).
TEST(StepProtectorBurstTest, NeverHavingATargetLeavesTheBurstAllowanceAtZero) {
    DeployableState const turret = makeTurret();
    ProtectorTick const tick = stepProtector(turret, {}, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
    EXPECT_EQ(tick.next.live.burst_remaining, 0);
}

// --- turnYawLimited ---

constexpr double k_test_rate_max = 4.0 * std::numbers::pi;
constexpr double k_test_accel_max = 8.0 * std::numbers::pi;
NanosecondI64 const k_tick = k_physics_tick_ns * ns;
double const k_tick_s = static_cast<double>(k_physics_tick_ns) / 1e9;

// One quantized yaw unit in radians (common/angle.hpp: 65536 units per turn).
constexpr double k_yaw_unit_rad = 2.0 * std::numbers::pi / k_angle_units_per_turn;

double degrees(double d) { return d * std::numbers::pi / 180.0; }

// The shortest signed angle from quantized yaw a to quantized yaw b, in radians, in (-pi, pi].
double signedYawError(std::uint16_t from, std::uint16_t to) {
    double e = yawFromQuantum(to) - yawFromQuantum(from);
    while (e > std::numbers::pi) e -= 2.0 * std::numbers::pi;
    while (e <= -std::numbers::pi) e += 2.0 * std::numbers::pi;
    return e;
}

TEST(TurnYawLimitedTest, RateNeverExceedsTheRateLimit) {
    YawStep s{0, 0};
    double const cap_units = angleUnitsPerSecondFromRadians(k_test_rate_max);
    for (int i = 0; i < 400; ++i) {
        s = turnYawLimited(s.yaw, s.yaw_rate, yawToQuantum(degrees(170.0)), k_test_rate_max,
                           k_test_accel_max, k_tick);
        ASSERT_LE(std::abs(s.yaw_rate), cap_units + 1.0) << "tick " << i;
    }
}

TEST(TurnYawLimitedTest, RateNeverChangesFasterThanTheAccelLimitPerTick) {
    YawStep s{0, 0};
    double const max_delta = angleUnitsPerSecondFromRadians(k_test_accel_max) * k_tick_s;
    for (int i = 0; i < 400; ++i) {
        YawStep const next = turnYawLimited(s.yaw, s.yaw_rate, yawToQuantum(degrees(170.0)),
                                            k_test_rate_max, k_test_accel_max, k_tick);
        ASSERT_LE(std::abs(static_cast<double>(next.yaw_rate) - s.yaw_rate), max_delta + 1.0)
            << "tick " << i;
        s = next;
    }
}

TEST(TurnYawLimitedTest, YawMovesNoFurtherPerTickThanTheRateLimitAllows) {
    YawStep s{0, 0};
    for (int i = 0; i < 400; ++i) {
        YawStep const next = turnYawLimited(s.yaw, s.yaw_rate, yawToQuantum(degrees(170.0)),
                                            k_test_rate_max, k_test_accel_max, k_tick);
        ASSERT_LE(std::abs(signedYawError(s.yaw, next.yaw)),
                  k_test_rate_max * k_tick_s + 2.0 * k_yaw_unit_rad)
            << "tick " << i;
        s = next;
    }
}

TEST(TurnYawLimitedTest, TurnsTheShorterWayAcrossTheWrap) {
    YawStep const up = turnYawLimited(yawToQuantum(degrees(350.0)), 0, yawToQuantum(degrees(10.0)),
                                      k_test_rate_max, k_test_accel_max, k_tick);
    EXPECT_GT(up.yaw_rate, 0);
    YawStep const down =
        turnYawLimited(yawToQuantum(degrees(10.0)), 0, yawToQuantum(degrees(350.0)),
                       k_test_rate_max, k_test_accel_max, k_tick);
    EXPECT_LT(down.yaw_rate, 0);
}

TEST(TurnYawLimitedTest, OnTheTargetWhileStillTurningTheRateOnlyDecaysByTheAccelStep) {
    std::uint16_t const yaw = yawToQuantum(degrees(45.0));
    std::int32_t const rate =
        static_cast<std::int32_t>(angleUnitsPerSecondFromRadians(k_test_rate_max) / 2.0);
    double const max_delta = angleUnitsPerSecondFromRadians(k_test_accel_max) * k_tick_s;
    YawStep const s = turnYawLimited(yaw, rate, yaw, k_test_rate_max, k_test_accel_max, k_tick);
    EXPECT_GE(s.yaw_rate, 0);
    EXPECT_LT(s.yaw_rate, rate);
    EXPECT_LE(rate - s.yaw_rate, max_delta + 1.0);
}

TEST(TurnYawLimitedTest, WithoutATargetTheRateDecaysToZeroWithoutReversing) {
    std::int32_t const start_rate =
        static_cast<std::int32_t>(angleUnitsPerSecondFromRadians(k_test_rate_max));
    YawStep s{0, start_rate};
    double const max_delta = angleUnitsPerSecondFromRadians(k_test_accel_max) * k_tick_s;
    int const max_ticks = static_cast<int>(k_test_rate_max / k_test_accel_max / k_tick_s) + 3;
    for (int i = 0; i < max_ticks && s.yaw_rate != 0; ++i) {
        YawStep const next = turnYawLimited(s.yaw, s.yaw_rate, std::nullopt, k_test_rate_max,
                                            k_test_accel_max, k_tick);
        ASSERT_GE(next.yaw_rate, 0) << "reversed, tick " << i;
        ASSERT_LT(next.yaw_rate, s.yaw_rate) << "did not decay, tick " << i;
        ASSERT_LE(s.yaw_rate - next.yaw_rate, max_delta + 1.0) << "tick " << i;
        s = next;
    }
    EXPECT_EQ(s.yaw_rate, 0);
    YawStep const rest =
        turnYawLimited(s.yaw, 0, std::nullopt, k_test_rate_max, k_test_accel_max, k_tick);
    EXPECT_EQ(rest.yaw, s.yaw);
    EXPECT_EQ(rest.yaw_rate, 0);
}

// --- turnYawLimited with the Protector and Marker rows' limits ---

struct TurnLimits {
    char const* name;
    double rate_max;
    double accel_max;
};

std::array<TurnLimits, 2> rowLimits() {
    weapon::Protector const& p = *extension<weapon::Protector>(weapon::WeaponType::k_protector);
    weapon::Marker const& m = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
    return {TurnLimits{"protector", p.turn_rate_max_rad_per_s, p.turn_accel_max_rad_per_s2},
            TurnLimits{"marker", m.turn_rate_max_rad_per_s, m.turn_accel_max_rad_per_s2}};
}

// The documented settle bound T = 2 rate_max / accel_max + 2 sqrt(2 pi / accel_max) + 0.5 s, in
// ticks (rounded up).
int settleBoundTicks(TurnLimits const& l) {
    double const t_s = 2.0 * l.rate_max / l.accel_max +
                       2.0 * std::sqrt(2.0 * std::numbers::pi / l.accel_max) + 0.5;
    return static_cast<int>(std::ceil(t_s / k_tick_s));
}

// Arrival: for each row's limits, a 120 degree turn from rest reaches the target within the
// documented settle bound T and then rests exactly on it at rate 0 on every further call.
TEST(TurnYawLimitedTest, ArrivesOnTheTargetWithinTheSettleBoundAndThenRestsExactlyOnIt) {
    std::uint16_t const target = yawToQuantum(degrees(120.0));
    for (TurnLimits const& l : rowLimits()) {
        YawStep s{0, 0};
        int const bound = settleBoundTicks(l);
        int tick = 0;
        for (; tick < bound && !(s.yaw == target && s.yaw_rate == 0); ++tick) {
            s = turnYawLimited(s.yaw, s.yaw_rate, target, l.rate_max, l.accel_max, k_tick);
        }
        EXPECT_EQ(s.yaw, target) << l.name;
        EXPECT_EQ(s.yaw_rate, 0) << l.name;
        for (int i = 0; i < 100; ++i) {
            s = turnYawLimited(s.yaw, s.yaw_rate, target, l.rate_max, l.accel_max, k_tick);
            ASSERT_EQ(s.yaw, target) << l.name << " tick " << i;
            ASSERT_EQ(s.yaw_rate, 0) << l.name << " tick " << i;
        }
    }
}

TEST(TurnYawLimitedTest, AtRestOneQuantumOffTheTargetItLandsOnTheTarget) {
    std::uint16_t const yaw = yawToQuantum(degrees(45.0));
    for (TurnLimits const& l : rowLimits()) {
        for (std::uint16_t const target :
             {static_cast<std::uint16_t>(yaw + 1), static_cast<std::uint16_t>(yaw - 1)}) {
            YawStep const s = turnYawLimited(yaw, 0, target, l.rate_max, l.accel_max, k_tick);
            EXPECT_EQ(s.yaw, target) << l.name << " target " << target;
            EXPECT_EQ(s.yaw_rate, 0) << l.name << " target " << target;
        }
    }
}

// The largest whole rate (angle units/s) within +/- rate_max.
std::int32_t rateCapUnits(TurnLimits const& l) {
    return static_cast<std::int32_t>(std::floor(angleUnitsPerSecondFromRadians(l.rate_max)));
}

// From every start class (target ahead, behind, half a turn away, across the wrap; at rest, at
// full rate toward, at full rate away) both rows' limits reach exactly {target, 0} within the
// documented T and then return it unchanged on every further call.
TEST(TurnYawLimitedTest, BothRowsSettleExactlyOnTheTargetWithinTheDocumentedBoundThenStay) {
    std::uint16_t const target = yawToQuantum(degrees(5.0));  // near the wrap
    for (TurnLimits const& l : rowLimits()) {
        std::int32_t const cap = rateCapUnits(l);
        for (double const start_deg : {5.0, 5.01, 30.0, -60.0, 120.0, -150.0, 184.0, 186.0}) {
            std::uint16_t const yaw0 = yawToQuantum(degrees(start_deg));
            for (std::int32_t const rate0 : {0, cap, -cap, cap / 3}) {
                YawStep s{yaw0, rate0};
                int const bound = settleBoundTicks(l);
                int ticks = 0;
                while (ticks < bound && !(s.yaw == target && s.yaw_rate == 0)) {
                    s = turnYawLimited(s.yaw, s.yaw_rate, target, l.rate_max, l.accel_max, k_tick);
                    ++ticks;
                }
                ASSERT_EQ(s.yaw, target)
                    << l.name << " start " << start_deg << " deg, rate " << rate0;
                ASSERT_EQ(s.yaw_rate, 0) << l.name << " start " << start_deg << " rate " << rate0;
                for (int i = 0; i < 50; ++i) {
                    s = turnYawLimited(s.yaw, s.yaw_rate, target, l.rate_max, l.accel_max, k_tick);
                    ASSERT_EQ(s.yaw, target) << l.name << " left the target, call " << i;
                    ASSERT_EQ(s.yaw_rate, 0) << l.name << " call " << i;
                }
            }
        }
    }
}

// The three per-call promises hold on every call of a settle, LAND included, for both rows.
TEST(TurnYawLimitedTest, BothRowsKeepThePerCallLimitsOnEveryCall) {
    for (TurnLimits const& l : rowLimits()) {
        double const cap_units = angleUnitsPerSecondFromRadians(l.rate_max);
        double const max_delta = angleUnitsPerSecondFromRadians(l.accel_max) * k_tick_s;
        double const max_step = l.rate_max * k_tick_s + k_yaw_unit_rad;
        std::int32_t const cap = rateCapUnits(l);
        for (std::int32_t const rate0 : {0, cap, -cap}) {
            std::uint16_t const target = yawToQuantum(degrees(100.0));
            YawStep s{yawToQuantum(degrees(-30.0)), rate0};
            for (int i = 0; i < settleBoundTicks(l) + 20; ++i) {
                YawStep const next =
                    turnYawLimited(s.yaw, s.yaw_rate, target, l.rate_max, l.accel_max, k_tick);
                ASSERT_LE(std::abs(next.yaw_rate), cap_units + 1.0) << l.name << " tick " << i;
                ASSERT_LE(std::abs(static_cast<double>(next.yaw_rate) - s.yaw_rate),
                          max_delta + 1.0)
                    << l.name << " tick " << i;
                ASSERT_LE(std::abs(signedYawError(s.yaw, next.yaw)), max_step + k_yaw_unit_rad)
                    << l.name << " tick " << i;
                s = next;
            }
        }
    }
}

// LAND's window: at rest with the error within accel_max * dt_s^2 the call lands exactly on the
// target; just outside it, it does not land (it starts turning toward the target).
TEST(TurnYawLimitedTest, AtRestInsideTheLandingWindowItLandsJustOutsideItTurns) {
    for (TurnLimits const& l : rowLimits()) {
        double const window_quanta = l.accel_max * k_tick_s * k_tick_s / k_yaw_unit_rad;
        ASSERT_GE(window_quanta, 1.0) << l.name << ": the window holds no whole quantum";
        auto const inside = static_cast<std::uint16_t>(std::floor(window_quanta));
        auto const outside = static_cast<std::uint16_t>(std::floor(window_quanta) + 2);
        std::uint16_t const yaw = yawToQuantum(degrees(45.0));
        for (int const sign : {1, -1}) {
            auto const target_in = static_cast<std::uint16_t>(yaw + sign * inside);
            YawStep const landed =
                turnYawLimited(yaw, 0, target_in, l.rate_max, l.accel_max, k_tick);
            EXPECT_EQ(landed.yaw, target_in) << l.name << " sign " << sign;
            EXPECT_EQ(landed.yaw_rate, 0) << l.name << " sign " << sign;

            auto const target_out = static_cast<std::uint16_t>(yaw + sign * outside);
            YawStep const turned =
                turnYawLimited(yaw, 0, target_out, l.rate_max, l.accel_max, k_tick);
            EXPECT_NE(turned.yaw, target_out) << l.name << " sign " << sign;
            EXPECT_GT(turned.yaw_rate * sign, 0) << l.name << " turns toward, sign " << sign;
        }
    }
}

// Step-ahead braking: turning toward the target, a step-ahead error within the braking
// distance r^2 / (2 accel_max) brakes (the rate magnitude drops); one well beyond it does not slow
// down. Both directions.
TEST(TurnYawLimitedTest, TurningTowardTheTargetItBrakesOnlyOnceTheStepAheadErrorIsWithinReach) {
    for (TurnLimits const& l : rowLimits()) {
        // A rate toward the target with a braking distance of at most one radian (the full
        // rate's may exceed half a turn), still above the landing rate.
        auto const cap = static_cast<std::int32_t>(std::min<double>(
            rateCapUnits(l),
            std::floor(angleUnitsPerSecondFromRadians(std::sqrt(2.0 * l.accel_max)))));
        double const r = radiansFromAngleUnitsPerSecond(cap);
        ASSERT_GT(r, l.accel_max * k_tick_s) << l.name;
        double const braking = r * r / (2.0 * l.accel_max);
        std::uint16_t const yaw = yawToQuantum(degrees(10.0));
        for (int const sign : {1, -1}) {
            // e_next = e - r dt = braking - r dt < braking: brake.
            double const e_brake = braking;
            // e_next = braking + 10 quanta: cruise.
            double const e_cruise = braking + r * k_tick_s + 10.0 * k_yaw_unit_rad;
            ASSERT_LT(e_cruise, std::numbers::pi) << l.name;
            std::uint16_t const near = yawToQuantum(yawFromQuantum(yaw) + sign * e_brake);
            std::uint16_t const far = yawToQuantum(yawFromQuantum(yaw) + sign * e_cruise);
            YawStep const braked =
                turnYawLimited(yaw, sign * cap, near, l.rate_max, l.accel_max, k_tick);
            EXPECT_LT(std::abs(braked.yaw_rate), cap) << l.name << " sign " << sign;
            EXPECT_GT(braked.yaw_rate * sign, 0) << l.name << " still turning toward";
            YawStep const cruised =
                turnYawLimited(yaw, sign * cap, far, l.rate_max, l.accel_max, k_tick);
            EXPECT_GE(std::abs(cruised.yaw_rate), cap - 1) << l.name << " sign " << sign;
            EXPECT_GT(cruised.yaw_rate * sign, 0) << l.name << " sign " << sign;
        }
    }
}

// Already past the target while still turning the same way (moving away): it decelerates and
// turns back rather than accelerating away.
TEST(TurnYawLimitedTest, AtFullRateAwayFromTheTargetItDeceleratesTowardIt) {
    for (TurnLimits const& l : rowLimits()) {
        std::int32_t const cap = rateCapUnits(l);
        std::uint16_t const yaw = yawToQuantum(degrees(10.0));
        std::uint16_t const behind = yawToQuantum(degrees(-20.0));
        YawStep const s = turnYawLimited(yaw, cap, behind, l.rate_max, l.accel_max, k_tick);
        EXPECT_LT(s.yaw_rate, cap) << l.name;
    }
}

// --- stepProtector: a hovering projectile is held still ---

TEST(StepProtectorTest, AStillHostileProjectileIsTrackedToAConstantAimAfterTheSettleTime) {
    weapon::Protector const& p = *extension<weapon::Protector>(weapon::WeaponType::k_protector);
    TurnLimits const limits{"protector", p.turn_rate_max_rad_per_s, p.turn_accel_max_rad_per_s2};
    DeployableState turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].spawn.weapon = referenceWeapon(weapon::ProjectileType::k_disc);
    projectiles[0].spawn.owner = 99;
    projectiles[0].spawn.owner_team = 2;
    projectiles[0].live.motion = ProjectileMotion::k_free;
    projectiles[0].live.position = Vec3Point<ExactLength>{-3000 * mm, 4000 * mm, 1000 * mm};
    projectiles[0].live.prev_position = projectiles[0].live.position;
    NanosecondI64 const dt = k_physics_tick_ns * ns;
    int tick = 0;
    for (; tick < settleBoundTicks(limits); ++tick) {
        turret =
            stepProtector(turret, projectiles, tickFromNanos(tick * k_physics_tick_ns), dt).next;
    }
    std::uint16_t const settled = turret.live.aim_yaw;
    EXPECT_EQ(turret.live.aim_yaw_rate, 0);
    for (int i = 0; i < 50; ++i, ++tick) {
        turret =
            stepProtector(turret, projectiles, tickFromNanos(tick * k_physics_tick_ns), dt).next;
        ASSERT_EQ(turret.live.aim_yaw, settled) << "aim moved, tick " << i;
        ASSERT_EQ(turret.live.aim_yaw_rate, 0) << "tick " << i;
    }
}

// --- placementBlocked ---

DeployableState liveOfKind(DeployableKind kind, std::uint64_t owner, Vec3Point<ExactLength> c) {
    DeployableState d;
    d.spawn.id = 50;
    d.spawn.kind = kind;
    d.spawn.owner = owner;
    d.spawn.team_id = 1;
    d.spawn.half_extents = deployableHalfExtents(kind);
    d.live.center = c;
    d.live.hitpoints = 10;
    d.spawn.hitpoints_max = 10;
    return d;
}

Vec3Point<ExactLength> const k_spot{10'000 * mm, -4'000 * mm, 500 * mm};

TEST(PlacementBlockedTest, AnEmptyListNeverBlocks) {
    for (DeployableKind const kind : k_placed_kinds) {
        EXPECT_FALSE(placementBlocked(kind, k_spot, {}, std::nullopt));
    }
}

TEST(PlacementBlockedTest, EveryKindAtTheSameSpotIsBlockedByEveryLiveKindAnyOwner) {
    for (DeployableKind const placed : k_placed_kinds) {
        for (DeployableKind const existing :
             {DeployableKind::k_box, DeployableKind::k_mine, DeployableKind::k_protector_turret,
              DeployableKind::k_marker_turret}) {
            DeployableState d = liveOfKind(existing, 3, k_spot);
            if (existing == DeployableKind::k_box) {
                d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
            }
            d.spawn.team_id = 2;
            EXPECT_TRUE(placementBlocked(placed, k_spot, {d}, std::nullopt))
                << static_cast<int>(placed) << " on " << static_cast<int>(existing);
        }
    }
}

// The same kind on both sides, offset by twice the plan-view half extents (x, y):
// the centre distance is exactly the sum of the two bounding radii (not blocked); 1 mm closer in x
// it is blocked.
TEST(PlacementBlockedTest, TouchingBoundingCirclesDoNotBlockOneMillimetreInsideDoes) {
    for (DeployableKind const kind : k_placed_kinds) {
        Vec3<ExactLength> const h = deployableHalfExtents(kind);
        std::vector<DeployableState> const existing = {liveOfKind(kind, 3, k_spot)};
        Vec3Point<ExactLength> const touching{k_spot.x + h.x + h.x, k_spot.y + h.y + h.y, k_spot.z};
        EXPECT_FALSE(placementBlocked(kind, touching, existing, std::nullopt))
            << static_cast<int>(kind);
        Vec3Point<ExactLength> const inside{touching.x - 1 * mm, touching.y, touching.z};
        EXPECT_TRUE(placementBlocked(kind, inside, existing, std::nullopt))
            << static_cast<int>(kind);
    }
}

TEST(PlacementBlockedTest, AVerticalGapOfTheHalfHeightSumDoesNotBlockOneMillimetreLessDoes) {
    for (DeployableKind const kind : k_placed_kinds) {
        Vec3<ExactLength> const h = deployableHalfExtents(kind);
        std::vector<DeployableState> const existing = {liveOfKind(kind, 3, k_spot)};
        Vec3Point<ExactLength> const stacked{k_spot.x, k_spot.y, k_spot.z + h.z + h.z};
        EXPECT_FALSE(placementBlocked(kind, stacked, existing, std::nullopt))
            << static_cast<int>(kind);
        Vec3Point<ExactLength> const overlapping{k_spot.x, k_spot.y, stacked.z - 1 * mm};
        EXPECT_TRUE(placementBlocked(kind, overlapping, existing, std::nullopt))
            << static_cast<int>(kind);
    }
}

TEST(PlacementBlockedTest, ADeadDeployableDoesNotBlock) {
    for (DeployableKind const kind : k_placed_kinds) {
        DeployableState dead = liveOfKind(kind, 3, k_spot);
        dead.live.hitpoints = 0;
        EXPECT_FALSE(placementBlocked(kind, k_spot, {dead}, std::nullopt))
            << static_cast<int>(kind);
    }
}

// replaced_owner skips only that owner's protector: not their marker or mine, not another
// owner's protector.
TEST(PlacementBlockedTest, TheReplacedOwnerSkipsOnlyThatOwnersProtector) {
    std::uint64_t const owner = 3;
    DeployableKind const placed = DeployableKind::k_protector_turret;
    EXPECT_FALSE(placementBlocked(
        placed, k_spot, {liveOfKind(DeployableKind::k_protector_turret, owner, k_spot)}, owner));
    EXPECT_TRUE(placementBlocked(placed, k_spot,
                                 {liveOfKind(DeployableKind::k_protector_turret, owner, k_spot)},
                                 std::nullopt));
    EXPECT_TRUE(placementBlocked(
        placed, k_spot, {liveOfKind(DeployableKind::k_marker_turret, owner, k_spot)}, owner));
    EXPECT_TRUE(placementBlocked(placed, k_spot,
                                 {liveOfKind(DeployableKind::k_mine, owner, k_spot)}, owner));
    EXPECT_TRUE(placementBlocked(
        placed, k_spot, {liveOfKind(DeployableKind::k_protector_turret, owner + 1, k_spot)},
        owner));
}

// --- placedDeployable, marker case ---

TEST(PlacedDeployableTest, MarkerFieldsMatchTheDocumentedContract) {
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    weapon::Marker const& marker = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
    Vec3Point<ExactLength> const center{1000 * mm, 0 * mm, 500 * mm};
    DeployableState const d =
        placedDeployable(DeployableKind::k_marker_turret, placer, 4321, center, 17);
    EXPECT_EQ(d.spawn.id, 17u);
    EXPECT_EQ(d.spawn.kind, DeployableKind::k_marker_turret);
    EXPECT_EQ(d.spawn.owner, placer.spawn.agent_id);
    EXPECT_EQ(d.spawn.team_id, placer.spawn.team_id);
    EXPECT_EQ(d.spawn.yaw, 4321);
    EXPECT_EQ(d.live.aim_yaw, 4321);
    EXPECT_EQ(d.live.aim_pitch, 0);
    EXPECT_EQ(d.live.aim_yaw_rate, 0);
    EXPECT_FALSE(d.live.marked_agent.has_value());
    EXPECT_EQ(d.live.hitpoints, marker.hitpoints);
    EXPECT_EQ(d.spawn.hitpoints_max, marker.hitpoints);
    EXPECT_EQ(d.live.shield, marker.shield);
    EXPECT_EQ(d.spawn.shield_max, marker.shield);
}

// --- stepMarker ---

// A flat floor wide enough to hold agents on both sides of Marker::range (5 x 5 cells, 60 m apart:
// 240 m square centred on the origin).
GameMap wideFlatFloor() {
    constexpr std::uint32_t k_n = 5;
    constexpr double k_cell = 60'000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

double markerRangeMm() {
    return extension<weapon::Marker>(weapon::WeaponType::k_marker)->range.numerical_value_in(mm);
}

// A team-1 marker owned by agent 4, standing on the floor at the origin, aiming along +x.
DeployableState makeMarker(std::uint8_t team = 1) {
    DeployableState m;
    m.spawn.id = 2;
    m.spawn.owner = 4;
    m.spawn.team_id = team;
    m.spawn.kind = DeployableKind::k_marker_turret;
    m.spawn.half_extents = deployableHalfExtents(DeployableKind::k_marker_turret);
    m.live.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, m.spawn.half_extents.z};
    m.live.hitpoints = 100;
    m.spawn.hitpoints_max = 100;
    return m;
}

PlayerState markerAgent(std::uint64_t id, std::uint8_t team, double x_mm, double y_mm,
                        double z_mm = 0.0) {
    PlayerState a = freshAgent();
    a.spawn.agent_id = id;
    a.spawn.team_id = team;
    a.spawn.suit_type = suit::SuitType::k_light;
    a.live.body.position =
        Vec3Point<ExactLength>{static_cast<Millimeters>(std::llround(x_mm)) * mm,
                               static_cast<Millimeters>(std::llround(y_mm)) * mm,
                               static_cast<Millimeters>(std::llround(z_mm)) * mm};
    return a;
}

// How many ticks a half turn takes under the marker's own limits, plus a second of margin.
int markerConvergeTicks() {
    weapon::Marker const& m = *extension<weapon::Marker>(weapon::WeaponType::k_marker);
    double const s = std::numbers::pi / m.turn_rate_max_rad_per_s +
                     m.turn_rate_max_rad_per_s / m.turn_accel_max_rad_per_s2 + 1.0;
    return static_cast<int>(s / k_tick_s);
}

// Steps until the turret marks someone (or the bound runs out); returns the last state.
DeployableState stepMarkerUntilMarked(DeployableState turret,
                                      std::vector<PlayerState> const& agents, GameMap const& map) {
    for (int i = 0; i < markerConvergeTicks() && !turret.live.marked_agent.has_value(); ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
    }
    return turret;
}

// Steps the whole bound and asserts nothing is ever marked and the aim never turns.
void expectNeverTargets(DeployableState turret, std::vector<PlayerState> const& agents,
                        GameMap const& map) {
    std::uint16_t const yaw0 = turret.live.aim_yaw;
    for (int i = 0; i < markerConvergeTicks(); ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
        ASSERT_FALSE(turret.live.marked_agent.has_value()) << "tick " << i;
        ASSERT_EQ(turret.live.aim_yaw, yaw0) << "turned toward a non-candidate, tick " << i;
        ASSERT_EQ(turret.live.aim_yaw_rate, 0) << "tick " << i;
    }
}

TEST(StepMarkerTest, AVisibleEnemyInsideRangeOffTheBarrelIsTurnedOntoAndMarked) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(9, 2, 0.0, 10'000.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_TRUE(marked.live.marked_agent.has_value());
    EXPECT_EQ(*marked.live.marked_agent, 9u);
}

TEST(StepMarkerTest, AnEnemyJustInsideRangeIsMarked) {
    GameMap const map = wideFlatFloor();
    double const x = markerRangeMm() - 1000.0;
    std::vector<PlayerState> const agents{markerAgent(9, 2, x, 0.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_TRUE(marked.live.marked_agent.has_value());
    EXPECT_EQ(*marked.live.marked_agent, 9u);
}

TEST(StepMarkerTest, AnEnemyJustOutsideRangeIsIgnored) {
    GameMap const map = wideFlatFloor();
    double const y = markerRangeMm() + 1000.0;
    expectNeverTargets(makeMarker(), {markerAgent(9, 2, 0.0, y)}, map);
}

TEST(StepMarkerTest, ATeammateIsIgnored) {
    GameMap const map = wideFlatFloor();
    expectNeverTargets(makeMarker(1), {markerAgent(9, 1, 0.0, 10'000.0)}, map);
}

TEST(StepMarkerTest, InATeamlessModeTheOwnerIsIgnoredAndAnyoneElseIsMarked) {
    GameMap const map = wideFlatFloor();
    DeployableState const turret = makeMarker(0);
    expectNeverTargets(turret, {markerAgent(turret.spawn.owner, 0, 0.0, 10'000.0)}, map);
    DeployableState const marked =
        stepMarkerUntilMarked(turret, {markerAgent(turret.spawn.owner + 1, 0, 0.0, 10'000.0)}, map);
    ASSERT_TRUE(marked.live.marked_agent.has_value());
    EXPECT_EQ(*marked.live.marked_agent, turret.spawn.owner + 1);
}

TEST(StepMarkerTest, AnEnemyBehindAStructureIsIgnored) {
    GameMap map = wideFlatFloor();
    // A wall across the line from the turret to the enemy on +y, taller than both.
    map.structures.push_back(box(0.0, 5'000.0, 2'500.0, 3'000.0, 250.0, 2'500.0));
    expectNeverTargets(makeMarker(), {markerAgent(9, 2, 0.0, 10'000.0)}, map);
}

TEST(StepMarkerTest, ADeadEnemyIsIgnored) {
    GameMap const map = wideFlatFloor();
    PlayerState dead = markerAgent(9, 2, 0.0, 10'000.0);
    dead.live.vitals.armor = 0;
    expectNeverTargets(makeMarker(), {dead}, map);
}

TEST(StepMarkerTest, AnEnemyInSpawnHoldIsIgnored) {
    GameMap const map = wideFlatFloor();
    PlayerState held = markerAgent(9, 2, 0.0, 10'000.0);
    held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    expectNeverTargets(makeMarker(), {held}, map);
}

// Step 4's own filter: an enemy the aim already rests on loses its mark on the tick it dies
// or enters spawn hold, even though the beam still hits it.
TEST(StepMarkerTest, AnEnemyOnTheBeamIsUnmarkedOnceItsArmorIsZero) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> agents{markerAgent(9, 2, 10'000.0, 0.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_EQ(marked.live.marked_agent, std::optional<std::uint64_t>{9u});
    agents[0].live.vitals.armor = 0;
    EXPECT_FALSE(stepMarker(marked, agents, map, k_tick).live.marked_agent.has_value());
}

TEST(StepMarkerTest, AnEnemyOnTheBeamIsUnmarkedOnceItIsInSpawnHold) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> agents{markerAgent(9, 2, 10'000.0, 0.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_EQ(marked.live.marked_agent, std::optional<std::uint64_t>{9u});
    agents[0].live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    EXPECT_FALSE(stepMarker(marked, agents, map, k_tick).live.marked_agent.has_value());
}

TEST(StepMarkerTest, TheNearerOfTwoVisibleEnemiesWins) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(3, 2, 0.0, 20'000.0),
                                          markerAgent(8, 2, 0.0, -8'000.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_TRUE(marked.live.marked_agent.has_value());
    EXPECT_EQ(*marked.live.marked_agent, 8u);
}

TEST(StepMarkerTest, AnEqualDistanceTieGoesToTheLowerAgentId) {
    GameMap const map = wideFlatFloor();
    // Mirror images about the aim's own axis, so neither side is favoured by the start yaw.
    std::vector<PlayerState> const agents{markerAgent(7, 2, 0.0, 10'000.0),
                                          markerAgent(3, 2, 0.0, -10'000.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_TRUE(marked.live.marked_agent.has_value());
    EXPECT_EQ(*marked.live.marked_agent, 3u);
}

TEST(StepMarkerTest, TheTargetSwitchesWhenANearerEnemyAppears) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> agents{markerAgent(9, 2, 20'000.0, 0.0)};
    DeployableState turret = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_EQ(turret.live.marked_agent, std::optional<std::uint64_t>{9u});
    agents.push_back(markerAgent(5, 2, 0.0, 8'000.0));
    bool switched = false;
    for (int i = 0; i < markerConvergeTicks() && !switched; ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
        switched = turret.live.marked_agent == std::optional<std::uint64_t>{5u};
    }
    EXPECT_TRUE(switched);
}

TEST(StepMarkerTest, NoMarkWhileTheBarrelStillTurnsOntoATargetBehindIt) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(9, 2, -10'000.0, 0.0)};
    DeployableState turret = stepMarker(makeMarker(), agents, map, k_tick);
    EXPECT_FALSE(turret.live.marked_agent.has_value()) << "marked on the tick the target appeared";
    EXPECT_NE(turret.live.aim_yaw_rate, 0) << "did not start turning";
    turret = stepMarkerUntilMarked(turret, agents, map);
    ASSERT_TRUE(turret.live.marked_agent.has_value()) << "never converged within the turn limits";
    EXPECT_EQ(*turret.live.marked_agent, 9u);
}

TEST(StepMarkerTest, ATeammateBetweenTheBeamAndTheEnemyBlocksTheMark) {
    GameMap const map = wideFlatFloor();
    // Both on the aim's own +x axis, the teammate nearer.
    std::vector<PlayerState> const agents{markerAgent(6, 1, 5'000.0, 0.0),
                                          markerAgent(9, 2, 10'000.0, 0.0)};
    DeployableState turret = makeMarker(1);
    for (int i = 0; i < markerConvergeTicks(); ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
        ASSERT_FALSE(turret.live.marked_agent.has_value()) << "tick " << i;
    }
}

TEST(StepMarkerTest, ADeadAgentBetweenTheBeamAndTheEnemyBlocksIt) {
    GameMap const map = wideFlatFloor();
    PlayerState dead = markerAgent(6, 2, 5'000.0, 0.0);
    dead.live.vitals.armor = 0;
    expectNeverTargets(makeMarker(1), {dead, markerAgent(9, 2, 10'000.0, 0.0)}, map);
}

TEST(StepMarkerTest, ASpawnHeldAgentBetweenTheBeamAndTheEnemyBlocksIt) {
    GameMap const map = wideFlatFloor();
    PlayerState held = markerAgent(6, 2, 5'000.0, 0.0);
    held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    expectNeverTargets(makeMarker(1), {held, markerAgent(9, 2, 10'000.0, 0.0)}, map);
}

TEST(StepMarkerTest, AimPitchStaysWithinTheQuarterTurnClampForANearlyOverheadTarget) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(9, 2, 100.0, 0.0, 30'000.0)};
    DeployableState turret = makeMarker();
    for (int i = 0; i < 10; ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
        ASSERT_LE(std::abs(static_cast<int>(turret.live.aim_pitch)), k_pitch_quarter_turn_units);
    }
    EXPECT_GT(turret.live.aim_pitch, 0) << "an overhead target pitches the aim up";
}

TEST(StepMarkerTest, YawRateNeverExceedsTheMarkersTurnRateLimit) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(9, 2, -10'000.0, 500.0)};
    double const cap_units = angleUnitsPerSecondFromRadians(
        extension<weapon::Marker>(weapon::WeaponType::k_marker)->turn_rate_max_rad_per_s);
    DeployableState turret = makeMarker();
    for (int i = 0; i < markerConvergeTicks(); ++i) {
        turret = stepMarker(turret, agents, map, k_tick);
        ASSERT_LE(std::abs(turret.live.aim_yaw_rate), cap_units + 1.0) << "tick " << i;
    }
}

// --- stepMarker: tracked_agent ---

// Step 2 sets tracked_agent to the target on the first tick, before the aim has turned (the
// enemy is off the aim, so it is not yet marked).
TEST(StepMarkerTrackedTest, TrackedAgentIsTheNearestVisibleHostileFromTheFirstTick) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> const agents{markerAgent(3, 2, 0.0, 20'000.0),
                                          markerAgent(8, 2, -8'000.0, 0.0)};
    DeployableState const first = stepMarker(makeMarker(), agents, map, k_tick);
    EXPECT_EQ(first.live.tracked_agent, std::optional<std::uint64_t>{8u});
    EXPECT_FALSE(first.live.marked_agent.has_value());
    DeployableState const marked = stepMarkerUntilMarked(first, agents, map);
    EXPECT_EQ(marked.live.tracked_agent, std::optional<std::uint64_t>{8u});
    EXPECT_EQ(marked.live.marked_agent, std::optional<std::uint64_t>{8u});
}

TEST(StepMarkerTrackedTest, NoCandidateLeavesTrackedAgentEmpty) {
    GameMap const map = wideFlatFloor();
    GameMap walled = wideFlatFloor();
    walled.structures.push_back(box(0.0, 5'000.0, 2'500.0, 3'000.0, 250.0, 2'500.0));
    PlayerState beyond = markerAgent(9, 2, 0.0, markerRangeMm() + 1000.0);
    PlayerState dead = markerAgent(9, 2, 0.0, 10'000.0);
    dead.live.vitals.armor = 0;
    PlayerState held = markerAgent(9, 2, 0.0, 10'000.0);
    held.live.vitals.spawn_hold_remaining_ns = 1'000'000'000 * ns;
    DeployableState was_tracking = makeMarker();
    was_tracking.live.tracked_agent = 9;
    struct Case {
        char const* name;
        PlayerState agent;
        GameMap const* map;
    };
    for (Case const& c : {Case{"beyond range", beyond, &map}, Case{"dead", dead, &map},
                          Case{"spawn held", held, &map},
                          Case{"behind a solid", markerAgent(9, 2, 0.0, 10'000.0), &walled}}) {
        EXPECT_FALSE(
            stepMarker(was_tracking, {c.agent}, *c.map, k_tick).live.tracked_agent.has_value())
            << c.name;
    }
    EXPECT_FALSE(stepMarker(was_tracking, {}, map, k_tick).live.tracked_agent.has_value())
        << "nobody";
}

// The target losing candidacy clears tracked_agent on that tick.
TEST(StepMarkerTrackedTest, TrackedAgentClearsWhenTheTargetDies) {
    GameMap const map = wideFlatFloor();
    std::vector<PlayerState> agents{markerAgent(9, 2, 10'000.0, 0.0)};
    DeployableState const marked = stepMarkerUntilMarked(makeMarker(), agents, map);
    ASSERT_EQ(marked.live.tracked_agent, std::optional<std::uint64_t>{9u});
    agents[0].live.vitals.armor = 0;
    EXPECT_FALSE(stepMarker(marked, agents, map, k_tick).live.tracked_agent.has_value());
}

}  // namespace
}  // namespace unbound
