#include "src/unbound/physics/deployable_step.hpp"

#include <gtest/gtest.h>

#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/testing/map_fixtures.hpp"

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
    d.id = id;
    d.center =
        Vec3Point<ExactLength>{static_cast<Millimeters>(cx) * mm, static_cast<Millimeters>(cy) * mm,
                               static_cast<Millimeters>(cz) * mm};
    d.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.hitpoints = 100;
    d.hitpoints_max = 100;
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

// --- applyDeployableDamage ---
// \detail: shield absorbs first, overflow reaches hitpoints (floored at 0);
// last_damage set to `now` whenever `damage > 0`; damage <= 0 is a no-op
// (last_damage untouched); a fully-wasted hit (already 0/0) returns 0 but
// still touches last_damage. Returns hitpoints actually removed.

TEST(ApplyDeployableDamageTest, ZeroDamageIsANoOpIncludingLastDamage) {
    DeployableState d;
    d.shield = 50;
    d.shield_max = 100;
    d.hitpoints = 80;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 0, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.shield, 50);
    EXPECT_EQ(d.hitpoints, 80);
    EXPECT_FALSE(d.last_damage.has_value());
}

TEST(ApplyDeployableDamageTest, NegativeDamageIsANoOpIncludingLastDamage) {
    DeployableState d;
    d.shield = 50;
    d.shield_max = 100;
    d.hitpoints = 80;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(1'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, -10, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.shield, 50);
    EXPECT_EQ(d.hitpoints, 80);
    EXPECT_FALSE(d.last_damage.has_value());
}

TEST(ApplyDeployableDamageTest, DamageLessThanShieldOnlyReducesShield) {
    DeployableState d;
    d.shield = 100;
    d.shield_max = 100;
    d.hitpoints = 50;
    d.hitpoints_max = 50;
    TickPoint const now = tickFromNanos(2'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 30, now);
    EXPECT_EQ(removed, 30);
    EXPECT_EQ(d.shield, 70);
    EXPECT_EQ(d.hitpoints, 50);
    ASSERT_TRUE(d.last_damage.has_value());
    EXPECT_EQ(*d.last_damage, now);
}

// Boundary: damage == shield exactly drains the shield to 0 without touching
// hitpoints at all.
TEST(ApplyDeployableDamageTest, DamageExactlyEqualToShieldDrainsItWithoutTouchingHitpoints) {
    DeployableState d;
    d.shield = 40;
    d.shield_max = 100;
    d.hitpoints = 50;
    d.hitpoints_max = 50;
    TickPoint const now = tickFromNanos(3'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 40, now);
    EXPECT_EQ(removed, 40);
    EXPECT_EQ(d.shield, 0);
    EXPECT_EQ(d.hitpoints, 50);
}

TEST(ApplyDeployableDamageTest, DamageSpanningShieldIntoHitpointsSplitsAcrossBoth) {
    DeployableState d;
    d.shield = 50;
    d.shield_max = 100;
    d.hitpoints = 100;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(4'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 80, now);
    EXPECT_EQ(removed, 80);
    EXPECT_EQ(d.shield, 0);
    EXPECT_EQ(d.hitpoints, 70);  // 30 of the 80 overflowed past the shield
}

TEST(ApplyDeployableDamageTest,
     DamageBeyondBothFloorsHitpointsAtZeroAndReportsWhatWasActuallyLost) {
    DeployableState d;
    d.shield = 10;
    d.shield_max = 100;
    d.hitpoints = 20;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(5'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 1000, now);
    EXPECT_EQ(d.shield, 0);
    EXPECT_EQ(d.hitpoints, 0);
    EXPECT_EQ(removed, 30);  // shield (10) + hitpoints (20) actually removed, not the raw damage
}

TEST(ApplyDeployableDamageTest, ShieldMaxZeroSendsAllDamageStraightToHitpoints) {
    DeployableState d;
    d.shield = 0;
    d.shield_max = 0;
    d.hitpoints = 100;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(6'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 40, now);
    EXPECT_EQ(removed, 40);
    EXPECT_EQ(d.shield, 0);
    EXPECT_EQ(d.hitpoints, 60);
}

TEST(ApplyDeployableDamageTest, AlreadyEmptyHitTouchesLastDamageButRemovesNothing) {
    DeployableState d;
    d.shield = 0;
    d.shield_max = 0;
    d.hitpoints = 0;
    d.hitpoints_max = 100;
    TickPoint const now = tickFromNanos(7'000'000'000);
    std::int32_t const removed = applyDeployableDamage(d, 25, now);
    EXPECT_EQ(removed, 0);
    EXPECT_EQ(d.hitpoints, 0);
    ASSERT_TRUE(d.last_damage.has_value());
    EXPECT_EQ(*d.last_damage, now);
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
    d.shield = 0;
    d.shield_max = 500;
    // Never damaged (last_damage stays nullopt) throughout.
    TickPoint now = tickFromNanos(0);
    for (int i = 0; i < 500; ++i) {
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
        d = stepDeployableShield(d, now);
        ASSERT_LE(d.shield, d.shield_max);
        ASSERT_GE(d.shield, 0);
    }
    EXPECT_GT(d.shield, 0);
}

TEST(StepDeployableShieldTest, DamageExactlyAtNowBlocksRegen) {
    DeployableState d;
    d.shield = 100;
    d.shield_max = 500;
    TickPoint const now = tickFromNanos(10 * toNanos(k_shield_regen_delay));
    d.last_damage = now;  // 0 elapsed: well inside the gate
    DeployableState const next = stepDeployableShield(d, now);
    EXPECT_EQ(next.shield, 100);
}

// Inclusive boundary: elapsed == k_shield_regen_delay already counts as open
// (not "< delay" as still-gated). A single tick's growth right at the
// boundary can legitimately round to 0 (the curve's own shape, not this
// test's concern), so the gate being open is observed over many ticks of
// continued elapsed time instead.
TEST(StepDeployableShieldTest, ElapsedExactlyTheDelayAlreadyRegens) {
    DeployableState d;
    d.shield = 100;
    d.shield_max = 500;
    TickPoint const last_damage = tickFromNanos(0);
    d.last_damage = last_damage;
    TickPoint now = tickFromNanos(toNanos(last_damage) + toNanos(k_shield_regen_delay));
    for (int i = 0; i < 500; ++i) {
        d = stepDeployableShield(d, now);
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
    }
    EXPECT_GT(d.shield, 100);
}

TEST(StepDeployableShieldTest, AtShieldMaxStaysUnchanged) {
    DeployableState d;
    d.shield = 500;
    d.shield_max = 500;
    // Never damaged: the gate is wide open, so only the max clamp is under test.
    DeployableState const next = stepDeployableShield(d, tickFromNanos(50'000'000'000));
    EXPECT_EQ(next.shield, 500);
}

TEST(StepDeployableShieldTest, ShieldMaxZeroIsIdentity) {
    DeployableState d;
    d.shield = 0;
    d.shield_max = 0;
    d.hitpoints = 42;
    DeployableState const next = stepDeployableShield(d, tickFromNanos(999'000'000'000));
    EXPECT_EQ(next.shield, 0);
    EXPECT_EQ(next.hitpoints, d.hitpoints);
}

TEST(StepDeployableShieldTest, ResultNeverExceedsMaxOrDropsBelowZero) {
    DeployableState d;
    d.shield = 0;
    d.shield_max = 500;
    TickPoint now = tickFromNanos(0);
    for (int i = 0; i < 2000; ++i) {
        now = tickFromNanos(toNanos(now) + k_physics_tick_ns);
        d = stepDeployableShield(d, now);
        ASSERT_GE(d.shield, 0);
        ASSERT_LE(d.shield, d.shield_max);
    }
    EXPECT_EQ(d.shield, d.shield_max) << "should have fully regenerated by now";
}

}  // namespace
}  // namespace unbound
