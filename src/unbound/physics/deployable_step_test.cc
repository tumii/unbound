#include "src/unbound/physics/deployable_step.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <numbers>

#include "src/unbound/core/angle.hpp"
#include "src/unbound/physics/sim_constants.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/testing/quantity_matchers.hpp"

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

// --- Sanity coverage for the coder's own steps (PLAN-deployables); the tester's contract
// covers the exhaustive cases -- these just pin the riskiest math so later steps can build on
// it with confidence. ---

// --- deployPlacement ---

PlayerState makePlacer(double x_mm, double y_mm, double z_mm) {
    PlayerState placer;
    placer.agent_id = 7;
    placer.team_id = 2;
    placer.suit_type = SuitType::k_heavy;
    placer.position = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm,
                                             static_cast<Millimeters>(y_mm) * mm,
                                             static_cast<Millimeters>(z_mm) * mm};
    return placer;
}

TEST(DeployPlacementTest, AimFiveMetersAheadReachesTheMaxReachAlongTheAim) {
    GameMap const map = flatFloor();
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState input;
    input.aim_target = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 900 * mm};
    Vec3Point<ExactLength> const center =
        deployPlacement(placer, input, map, DeployableKind::k_protector_turret);
    EXPECT_EQ(toMillimeters(center.x), 2000);
    EXPECT_EQ(toMillimeters(center.y), 0);
    // Ground at z=0, protector half-height 500mm.
    EXPECT_EQ(toMillimeters(center.z), 500);
}

TEST(DeployPlacementTest, NoHorizontalAimFallsBackToViewYaw) {
    GameMap const map = flatFloor();
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState input;
    input.aim_target = Vec3Point<ExactLength>{0 * mm, 0 * mm, -5000 * mm};  // straight down
    input.view_yaw = yawToQuantum(0.0);                                     // world +x
    Vec3Point<ExactLength> const center =
        deployPlacement(placer, input, map, DeployableKind::k_mine);
    EXPECT_GT(toMillimeters(center.x), 0);
    EXPECT_NEAR(static_cast<double>(toMillimeters(center.y)), 0.0, 1.0);
}

// --- placedDeployable / mineFromProjectile ---

TEST(PlacedDeployableTest, MineFieldsMatchTheDocumentedContract) {
    PlayerState placer = makePlacer(0.0, 0.0, 0.0);
    placer.grenade = GrenadeSpec{GrenadeChassis::k_ground_mine, GrenadePayload::k_kinetic};
    PlayerInputState input;
    input.view_yaw = 1234;
    Vec3Point<ExactLength> const center{1000 * mm, 2000 * mm, 300 * mm};
    DeployableState const d = placedDeployable(DeployableKind::k_mine, placer, input, center, 42);

    EXPECT_EQ(d.id, 42u);
    EXPECT_EQ(d.owner, placer.agent_id);
    EXPECT_EQ(d.team_id, placer.team_id);
    EXPECT_EQ(d.kind, DeployableKind::k_mine);
    EXPECT_EQ(d.hitpoints, k_mine_hitpoints);
    EXPECT_EQ(d.hitpoints_max, k_mine_hitpoints);
    EXPECT_EQ(d.shield_max, 0);
    EXPECT_EQ(d.payload, GrenadePayload::k_kinetic);
    EXPECT_EQ(d.damage_percent, weaponSpec(WeaponType::k_arm_throw).damage_percent / 2);
    EXPECT_EQ(d.yaw, 1234);
}

TEST(PlacedDeployableTest, ProtectorFieldsMatchTheDocumentedContract) {
    PlayerState const placer = makePlacer(0.0, 0.0, 0.0);
    PlayerInputState const input;
    Vec3Point<ExactLength> const center{0 * mm, 0 * mm, 0 * mm};
    DeployableState const d =
        placedDeployable(DeployableKind::k_protector_turret, placer, input, center, 9);

    EXPECT_EQ(d.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(d.hitpoints, k_protector_hitpoints);
    EXPECT_EQ(d.shield, k_protector_shield);
    EXPECT_EQ(d.shield_max, k_protector_shield);
}

TEST(MineFromProjectileTest, CopiesPositionOwnerTeamPayloadAndDamagePercent) {
    ProjectileState p;
    p.kind = ProjectileKind::k_grenade;
    p.chassis = GrenadeChassis::k_mine;
    p.owner = 3;
    p.owner_team = 1;
    p.position = Vec3Point<ExactLength>{500 * mm, -200 * mm, 4000 * mm};
    p.payload = GrenadePayload::k_kinetic;
    p.damage_percent = 55;

    DeployableState const d = mineFromProjectile(p, 11);
    EXPECT_EQ(d.id, 11u);
    EXPECT_EQ(d.owner, 3u);
    EXPECT_EQ(d.team_id, 1);
    EXPECT_EQ(d.kind, DeployableKind::k_mine);
    EXPECT_EQ(toMillimeters(d.center.x), 500);
    EXPECT_EQ(toMillimeters(d.center.y), -200);
    EXPECT_EQ(toMillimeters(d.center.z), 4000);
    EXPECT_EQ(d.payload, GrenadePayload::k_kinetic);
    EXPECT_EQ(d.damage_percent, 55);
}

// --- stepMine ---

DeployableState makeMine(double x_mm) {
    DeployableState mine;
    mine.kind = DeployableKind::k_mine;
    mine.hitpoints = k_mine_hitpoints;
    mine.hitpoints_max = k_mine_hitpoints;
    mine.center = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 900 * mm};
    return mine;
}

PlayerState makeAgentAt(double x_mm) {
    PlayerState agent;
    agent.agent_id = 1;
    agent.suit_type = SuitType::k_light;
    agent.position = Vec3Point<ExactLength>{static_cast<Millimeters>(x_mm) * mm, 0 * mm, 0 * mm};
    return agent;
}

TEST(StepMineTest, NoAgentsNeverArmsOrDetonates) {
    DeployableState const mine = makeMine(0.0);
    MineTick const tick = stepMine(mine, {});
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.mine_armed);
}

TEST(StepMineTest, ContactDetonatesEvenOnTheArmingTick) {
    DeployableState const mine = makeMine(0.0);
    std::vector<PlayerState> const agents = {makeAgentAt(0.0)};  // standing right on it
    MineTick const tick = stepMine(mine, agents);
    EXPECT_TRUE(tick.detonate);
}

TEST(StepMineTest, ArmsWithinTheArmRadiusAndDoesNotDetonateWhileApproaching) {
    DeployableState mine = makeMine(0.0);
    // Comfortably inside the arm radius (80% of the grenade's 6000mm blast radius = 4800mm) but
    // far outside contact distance.
    std::vector<PlayerState> const agents = {makeAgentAt(3000.0)};
    MineTick const tick = stepMine(mine, agents);
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.mine_armed);
    EXPECT_EQ(tick.next.mine_nearest_mm, 3000);
}

TEST(StepMineTest, ArmedThenDistanceRisingDetonates) {
    DeployableState mine = makeMine(0.0);
    mine.mine_armed = true;
    mine.mine_nearest_mm = 3000;
    std::vector<PlayerState> const agents = {makeAgentAt(3500.0)};  // moved farther away
    MineTick const tick = stepMine(mine, agents);
    EXPECT_TRUE(tick.detonate);
}

TEST(StepMineTest, ArmedThenAgentStandingStillNeverDetonates) {
    DeployableState mine = makeMine(0.0);
    mine.mine_armed = true;
    mine.mine_nearest_mm = 3000;
    std::vector<PlayerState> const agents = {makeAgentAt(3000.0)};  // unchanged distance
    MineTick const tick = stepMine(mine, agents);
    EXPECT_FALSE(tick.detonate);
}

// A mine with nothing nearby simply never detonates -- it has no lifetime of its own (2026-09-07
// developer finding "should stay alive until destroyed").
TEST(StepMineTest, NeverDetonatesOnItsOwnWithNothingEverNearby) {
    DeployableState const mine = makeMine(0.0);
    MineTick tick{mine, false};
    for (int i = 0; i < 200; ++i) tick = stepMine(tick.next, {});
    EXPECT_FALSE(tick.detonate);
}

// \detail: "no agent at all -> mine_armed = false, return" -- an armed mine whose only nearby
// agent leaves the field disarms instead of detonating.
TEST(StepMineTest, ArmedThenTheOnlyAgentRemovedDisarmsWithoutDetonating) {
    DeployableState mine = makeMine(0.0);
    mine.mine_armed = true;
    mine.mine_nearest_mm = 3000;
    MineTick const tick = stepMine(mine, {});
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.mine_armed);
}

// \detail: "mine_armed && d > mine_nearest_mm -> detonate" -- a jump clear past the blast radius
// R is still just a distance rise, and must detonate exactly like any smaller rise.
TEST(StepMineTest, ArmedThenAgentJumpingPastTheBlastRadiusInOneTickDetonates) {
    DeployableState mine = makeMine(0.0);
    mine.mine_armed = true;
    mine.mine_nearest_mm = 3000;
    std::vector<PlayerState> const agents = {makeAgentAt(9000.0)};  // well past R (6000mm)
    MineTick const tick = stepMine(mine, agents);
    EXPECT_TRUE(tick.detonate);
}

// \detail: arming over several ticks of a steadily approaching agent -- armed once d <= 4800mm,
// and never detonates while d keeps decreasing tick over tick.
TEST(StepMineTest, ArmsPartwayThroughAMultiTickApproachAndNeverDetonatesWhileClosing) {
    DeployableState mine = makeMine(0.0);
    bool armed_at_some_point = false;
    // Stops comfortably above contact distance (a light's own suit radius plus the mine's 300mm --
    // well under 1000mm either way): entering contact is its OWN documented detonation rule, not a
    // violation of "never detonates while closing".
    for (double x_mm = 10000.0; x_mm >= 1000.0; x_mm -= 500.0) {
        std::vector<PlayerState> const agents = {makeAgentAt(x_mm)};
        MineTick const tick = stepMine(mine, agents);
        ASSERT_FALSE(tick.detonate)
            << "must not detonate while the agent keeps closing (x=" << x_mm << ")";
        if (tick.next.mine_armed) armed_at_some_point = true;
        mine = tick.next;
    }
    EXPECT_TRUE(armed_at_some_point);
    EXPECT_TRUE(mine.mine_armed) << "well inside the arm radius by the end of the approach";
}

// 2026-09-07 developer playtest: "mines go into the placer's team, not triggering on any
// teammate; ... trigger on self when placing next to oneself -- both are circumvented by the
// friend-or-foe mechanism". The placer standing directly on their own mine never arms, contacts
// or detonates it, on the arming tick or any later one.
TEST(StepMineTest, PlacerStandingOnTheirOwnMineNeverDetonatesIt) {
    DeployableState mine = makeMine(0.0);
    mine.owner = 1;
    mine.team_id = 0;
    std::vector<PlayerState> const placer = {makeAgentAt(0.0)};  // agent_id 1, right on the mine
    MineTick const tick = stepMine(mine, placer);
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.mine_armed);
}

// The same scene with a teammate (same numbered team, different agent) standing on the mine:
// still no trigger.
TEST(StepMineTest, TeammateStandingOnThePlacersMineNeverDetonatesIt) {
    DeployableState mine = makeMine(0.0);
    mine.owner = 1;
    mine.team_id = 7;
    PlayerState teammate = makeAgentAt(0.0);
    teammate.agent_id = 2;
    teammate.team_id = 7;
    MineTick const tick = stepMine(mine, {teammate});
    EXPECT_FALSE(tick.detonate);
    EXPECT_FALSE(tick.next.mine_armed);
}

// An enemy (different owner, no teams numbered) standing on the same mine detonates it exactly
// like the pre-existing ContactDetonatesEvenOnTheArmingTick case.
TEST(StepMineTest, AnEnemyStandingOnThePlacersMineDetonatesIt) {
    DeployableState mine = makeMine(0.0);
    mine.owner = 1;
    PlayerState enemy = makeAgentAt(0.0);
    enemy.agent_id = 2;
    MineTick const tick = stepMine(mine, {enemy});
    EXPECT_TRUE(tick.detonate);
}

// An enemy on the placer's own numbered team's mine (different numbered team) also detonates it,
// while a friendly agent standing right beside the enemy is not what arms it -- only the enemy's
// own distance is ever considered.
TEST(StepMineTest, ArmsFromTheNearestEnemyOnlyIgnoringACloserTeammate) {
    DeployableState mine = makeMine(0.0);
    mine.owner = 1;
    mine.team_id = 7;
    PlayerState teammate = makeAgentAt(0.0);  // standing right on it, but on the placer's team
    teammate.agent_id = 2;
    teammate.team_id = 7;
    PlayerState enemy = makeAgentAt(3000.0);  // within the arm radius, not in contact
    enemy.agent_id = 3;
    enemy.team_id = 8;
    MineTick const tick = stepMine(mine, {teammate, enemy});
    EXPECT_FALSE(tick.detonate);
    EXPECT_TRUE(tick.next.mine_armed);
    EXPECT_EQ(tick.next.mine_nearest_mm, 3000);
}

// --- hostileToDeployable ---

TEST(HostileToDeployableTest, DifferentNumberedTeamsAreHostile) {
    ProjectileState p;
    p.owner_team = 1;
    DeployableState d;
    d.team_id = 2;
    EXPECT_TRUE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, SameNumberedTeamIsNotHostile) {
    ProjectileState p;
    p.owner_team = 1;
    DeployableState d;
    d.team_id = 1;
    EXPECT_FALSE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, FfaDifferentOwnerIsHostile) {
    ProjectileState p;
    p.owner = 5;
    DeployableState d;
    d.owner = 6;
    EXPECT_TRUE(hostileToDeployable(p, d));
}

TEST(HostileToDeployableTest, FfaSameOwnerIsNotHostile) {
    ProjectileState p;
    p.owner = 5;
    DeployableState d;
    d.owner = 5;
    EXPECT_FALSE(hostileToDeployable(p, d));
}

// The PlayerState overload applies the identical owner/team rule.
TEST(HostileToDeployableTest, AgentOverloadDifferentNumberedTeamsAreHostile) {
    PlayerState agent;
    agent.team_id = 1;
    DeployableState d;
    d.team_id = 2;
    EXPECT_TRUE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadSameNumberedTeamIsNotHostile) {
    PlayerState agent;
    agent.agent_id = 9;
    agent.team_id = 1;
    DeployableState d;
    d.owner = 1;
    d.team_id = 1;
    EXPECT_FALSE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadFfaDifferentOwnerIsHostile) {
    PlayerState agent;
    agent.agent_id = 5;
    DeployableState d;
    d.owner = 6;
    EXPECT_TRUE(hostileToDeployable(agent, d));
}

TEST(HostileToDeployableTest, AgentOverloadFfaSameOwnerIsNotHostile) {
    PlayerState agent;
    agent.agent_id = 5;
    DeployableState d;
    d.owner = 5;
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
    turret.id = 1;
    turret.owner = 4;
    turret.team_id = 1;
    turret.kind = DeployableKind::k_protector_turret;
    turret.center = Vec3Point<ExactLength>{0 * mm, 0 * mm, 1000 * mm};
    turret.hitpoints = k_protector_hitpoints;
    turret.hitpoints_max = k_protector_hitpoints;
    return turret;
}

TEST(StepProtectorTest, NoProjectilesDecaysCooldownAndFiresNothing) {
    DeployableState turret = makeTurret();
    turret.fire_cooldown_remaining_ns = 10'000'000 * ns;
    ProtectorTick const tick = stepProtector(turret, {}, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
    EXPECT_LT(tick.next.fire_cooldown_remaining_ns, turret.fire_cooldown_remaining_ns);
    EXPECT_EQ(tick.next.aim_yaw, turret.aim_yaw);
}

TEST(StepProtectorTest, HostileDiscWithinRangeFiresAChaingunRound) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner = 99;
    projectiles[0].owner_team = 2;  // hostile to the turret's team 1
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());
    EXPECT_EQ(tick.round->kind, ProjectileKind::k_chaingun_round);
    EXPECT_EQ(tick.round->weapon, WeaponType::k_chaingun_s);
    EXPECT_EQ(tick.round->owner, turret.owner);
    EXPECT_EQ(tick.round->owner_team, turret.team_id);
    EXPECT_EQ(tick.round->id, deployableProjectileId(turret.id, 0));
    EXPECT_EQ(tick.next.rounds_fired, 1u);
    EXPECT_GT(tick.next.fire_cooldown_remaining_ns, 0 * ns);
    // Muzzle sits k_protector_muzzle_mm from the centre, further out than the target's own
    // 4000mm remaining approach distance is close -- just check it moved off the exact centre
    // in the target's direction (+x).
    EXPECT_GT(toMillimeters(tick.round->position.x), 0);
}

// 2026-09-07 developer playtest, finding 2a ("let the turret fire as soon as a projectile is
// within a pi/4 cone"): a lead solution 30 degrees off the turret's still-cold aim (inside the
// pi/4 == 45 degree fire cone, but well outside the old, much tighter 0.4 rad ~= 22.9 degree
// convergence tolerance the fire gate used to require) fires on the very first tick.
TEST(StepProtectorTest, FiresAssoonAsTheLeadSolutionEntersTheWiderFireCone) {
    DeployableState const turret = makeTurret();  // aim_yaw 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 30.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_TRUE(tick.round.has_value());
}

TEST(StepProtectorTest, FriendlyDiscIsNeverATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 1;  // same team as the turret
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

TEST(StepProtectorTest, TargetBeyondTrackRadiusIsIgnored) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{11000 * mm, 0 * mm, 1000 * mm};  // > 10m

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

TEST(StepProtectorTest, SmallChaingunRoundIsNeverATarget) {
    DeployableState const turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_chaingun_round;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
}

// The fired round's own geometry/kinematics: muzzle offset exactly k_protector_muzzle_mm from the
// centre along the aim, |velocity| the chaingun-S muzzle speed, and the cooldown gate withholding
// a second round on the very next tick even though the same target is still there.
TEST(StepProtectorTest, FiredRoundSitsAtTheMuzzleAtMuzzleSpeedAndGatesTheNextTick) {
    DeployableState const turret = makeTurret();  // centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};  // straight +x

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());

    EXPECT_QUANTITY_NEAR(k_protector_muzzle_mm, tick.round->position.x - turret.center.x, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, tick.round->position.y - turret.center.y, 1.0 * mm);
    EXPECT_QUANTITY_NEAR(0.0 * mm, tick.round->position.z - turret.center.z, 1.0 * mm);

    Speed const round_speed = magnitude(Vec3<Speed>{tick.round->velocity});
    EXPECT_QUANTITY_NEAR(weaponSpec(WeaponType::k_chaingun_s).launch_speed_mm_per_second * mm / s,
                         round_speed, 1.0 * mm / s);
    EXPECT_EQ(tick.next.fire_cooldown_remaining_ns,
              weaponSpec(WeaponType::k_chaingun_s).fire_cooldown);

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

    projectiles[0].kind = ProjectileKind::k_disc;  // friendly (same team)
    projectiles[0].owner_team = 1;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[1].kind = ProjectileKind::k_chaingun_round;  // small
    projectiles[1].owner_team = 2;
    projectiles[1].motion = ProjectileMotion::k_free;
    projectiles[1].position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[2].kind = ProjectileKind::k_disc;  // past the track radius
    projectiles[2].owner_team = 2;
    projectiles[2].motion = ProjectileMotion::k_free;
    projectiles[2].position = Vec3Point<ExactLength>{11000 * mm, 0 * mm, 1000 * mm};

    projectiles[3].kind = ProjectileKind::k_disc;  // already despawning
    projectiles[3].owner_team = 2;
    projectiles[3].motion = ProjectileMotion::k_free;
    projectiles[3].should_despawn = true;
    projectiles[3].position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

    projectiles[4].kind = ProjectileKind::k_grenade;  // stuck, not k_free
    projectiles[4].chassis = GrenadeChassis::k_sticky;
    projectiles[4].owner_team = 2;
    projectiles[4].motion = ProjectileMotion::k_stuck;
    projectiles[4].position = Vec3Point<ExactLength>{4000 * mm, 0 * mm, 1000 * mm};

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
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{0 * mm, 8000 * mm, 1000 * mm};

    // The closer target: along +x, 3000mm out.
    projectiles[1].kind = ProjectileKind::k_disc;
    projectiles[1].owner_team = 2;
    projectiles[1].motion = ProjectileMotion::k_free;
    projectiles[1].position = Vec3Point<ExactLength>{3000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(tick.round.has_value());
    // Straight toward +x (yaw 0), not the +y target's 90-degree yaw -- well outside a 1-unit
    // quantization tolerance either way, so this really tells the two apart.
    std::uint16_t const expected_yaw = yawToQuantum(0.0);
    std::uint16_t const yaw_diff = tick.next.aim_yaw > expected_yaw
                                       ? tick.next.aim_yaw - expected_yaw
                                       : expected_yaw - tick.next.aim_yaw;
    EXPECT_LE(yaw_diff, 1) << "aim_yaw=" << tick.next.aim_yaw << " expected~" << expected_yaw;
}

// A target almost straight overhead pushes asin(dir.z) toward the +/-90-degree boundary; the
// quantized result must still land within the documented clamp, never past it.
TEST(StepProtectorTest, AimPitchNeverExceedsTheQuarterTurnClampForATargetNearlyOverhead) {
    DeployableState const turret = makeTurret();  // centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    // Directly above the centre -- the steepest pitch stepProtector can ever be asked for.
    projectiles[0].position = Vec3Point<ExactLength>{0 * mm, 0 * mm, 9000 * mm};

    ProtectorTick const tick =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_LE(tick.next.aim_pitch, k_pitch_quarter_turn_units);
    EXPECT_GE(tick.next.aim_pitch, -k_pitch_quarter_turn_units);
}

// --- stepProtector turn-rate/turn-acceleration limiting (2026-09-07 developer playtest) ---

// Runs the turret for up to `max_ticks` physics ticks against a single stationary target at
// `bearing_rad`, returning true the tick it actually fires (or false if it never catches up).
// `turret`/`now_ns` are advanced in place, mirroring one shot's worth of tracking time.
bool trackAndFireAtBearing(DeployableState* turret, std::int64_t* now_ns, double bearing_rad,
                           double range_mm, int max_ticks) {
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{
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
// (weaponSpec(k_disc_launcher_s).fire_cooldown apart) drifting by a "few tens of degrees" each
// time, all from the same side: the turret catches every one within that shot's own cooldown
// window.
TEST(StepProtectorTurnRateTest, TracksEverySuccessiveDiscFiredFromOneSideWithinItsOwnCooldown) {
    DeployableState turret = makeTurret();  // aim_yaw starts at 0
    std::int64_t now_ns = 0;
    int const ticks_per_shot = static_cast<int>(
        toNanos(weaponSpec(WeaponType::k_disc_launcher_s).fire_cooldown) / k_physics_tick_ns);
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
// one shot-launcher cooldown window (k_protector_turn_rate_max's own doc works the number out),
// so it "starts to struggle" -- at least one alternation is missed entirely.
// "such that it still hits all projectiles fired from the same side by one player but starts to
// struggle when besieged from multiple directions" (2026-09-07 developer playtest) -- run the same
// tick budget two ways: a target sitting on one bearing the whole time (so the turret only has to
// acquire it once and then keeps re-firing every cooldown), versus a target that swaps between two
// bearings 180 degrees apart on every single physics tick (so the ramp-limited yaw is asked to
// reverse before it has ever had a chance to settle on the previous lead solution). By relation,
// not a pinned count either side: continuous fire from one side lands strictly more shots than the
// same budget split between two opposite sides.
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

// "it does not move instantly, but it reaches the point + the speed is not instant" (2026-09-07
// developer note) -- from a cold start (aim_yaw/aim_yaw_rate both 0) against a target a quarter
// turn off its current bearing: the very first tick cannot possibly bring the aim within the fire
// tolerance (the ramp-limited yaw barely moves in one tick's worth of acceleration), so no round
// fires immediately; the turret still eventually reaches the target and fires, but only after more
// than one tick has passed -- the turn rate itself needed time to ramp up, it did not jump straight
// to the target.
TEST(StepProtectorTurnRateTest, AimIsNotInstantYetEventuallyReachesAColdTarget) {
    DeployableState turret = makeTurret();  // aim_yaw 0, aim_yaw_rate 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 90.0 * std::numbers::pi_v<double> / 180.0;  // a quarter turn away
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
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

// deployable.hpp's own DeployableState::aim_yaw_rate doc: "magnitude never exceeds
// angleUnitsPerSecondFromRadians(k_protector_turn_rate_max)". Driven hard by a target requiring
// close to a full reversal, so the trapezoidal profile spends most of the run cruising at (or
// ramping toward) the cap.
TEST(StepProtectorTurnRateTest, AimYawRateNeverExceedsTheDocumentedRateCap) {
    DeployableState turret = makeTurret();  // aim_yaw/aim_yaw_rate start at 0
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;  // near-full reversal
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const rate_cap_units = angleUnitsPerSecondFromRadians(k_protector_turn_rate_max);
    double const k_quantization_tolerance_units = 2.0;

    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        ASSERT_LE(std::abs(turret.aim_yaw_rate), rate_cap_units + k_quantization_tolerance_units)
            << "tick " << i << " aim_yaw_rate=" << turret.aim_yaw_rate;
    }
}

// stepProtector's own \detail: "accelerates at up to k_protector_turn_accel_max toward
// +/- k_protector_turn_rate_max ... else decelerates toward zero" -- aim_yaw_rate's own tick-to-
// tick change never exceeds the accel cap integrated over one physics tick, same drive as above.
TEST(StepProtectorTurnRateTest, AimYawRateNeverChangesFasterThanTheDocumentedAccelCapPerTick) {
    DeployableState turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const accel_cap_units = angleUnitsPerSecondFromRadians(k_protector_turn_accel_max);
    double const dt_s = static_cast<double>(k_physics_tick_ns) / 1e9;
    double const max_rate_delta_per_tick = accel_cap_units * dt_s;
    double const k_quantization_tolerance_units = 2.0;

    std::int32_t prev_rate = turret.aim_yaw_rate;
    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        double const rate_delta =
            std::abs(static_cast<double>(turret.aim_yaw_rate) - static_cast<double>(prev_rate));
        ASSERT_LE(rate_delta, max_rate_delta_per_tick + k_quantization_tolerance_units)
            << "tick " << i << " prev=" << prev_rate << " next=" << turret.aim_yaw_rate;
        prev_rate = turret.aim_yaw_rate;
    }
}

// The turn RATE cap bounds how far `aim_yaw` itself (the quantized barrel bearing, not the rate
// field) can move in a single tick: since `|aim_yaw_rate| <= rate_cap` at every instant
// (previous test), the tick's own yaw change can never exceed `rate_cap * dt` either, same drive.
TEST(StepProtectorTurnRateTest, AimYawPerTickChangeNeverExceedsTheRateCap) {
    DeployableState turret = makeTurret();
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 170.0 * std::numbers::pi_v<double> / 180.0;
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
        static_cast<Millimeters>(std::llround(range_mm * std::cos(bearing_rad))) * mm,
        static_cast<Millimeters>(std::llround(range_mm * std::sin(bearing_rad))) * mm, 1000 * mm};

    double const rate_cap_units = angleUnitsPerSecondFromRadians(k_protector_turn_rate_max);
    double const dt_s = static_cast<double>(k_physics_tick_ns) / 1e9;
    double const max_yaw_delta_per_tick = rate_cap_units * dt_s;
    double const k_quantization_tolerance_units = 2.0;

    std::uint16_t prev_yaw = turret.aim_yaw;
    for (int i = 0; i < 200; ++i) {
        ProtectorTick const tick = stepProtector(
            turret, projectiles, tickFromNanos(i * k_physics_tick_ns), k_physics_tick_ns * ns);
        turret = tick.next;

        // Shortest signed distance between consecutive quantized yaws, wrapping at the circle.
        std::int32_t raw_diff =
            static_cast<std::int32_t>(turret.aim_yaw) - static_cast<std::int32_t>(prev_yaw);
        if (raw_diff > 32768) raw_diff -= 65536;
        if (raw_diff < -32768) raw_diff += 65536;
        ASSERT_LE(std::abs(raw_diff), max_yaw_delta_per_tick + k_quantization_tolerance_units)
            << "tick " << i << " prev_yaw=" << prev_yaw << " next_yaw=" << turret.aim_yaw;
        prev_yaw = turret.aim_yaw;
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
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    double const bearing_rad = 90.0 * std::numbers::pi_v<double> / 180.0;  // a quarter turn away
    double const range_mm = 8000.0;
    projectiles[0].position = Vec3Point<ExactLength>{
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
        ASSERT_EQ(tick.next.fire_cooldown_remaining_ns, 0 * ns) << "tick " << i;
        turret = tick.next;
    }
    ASSERT_TRUE(fired) << "turret never caught up to the target within 200 ticks";
    EXPECT_EQ(turret.fire_cooldown_remaining_ns,
              weaponSpec(WeaponType::k_chaingun_s).fire_cooldown);
}

// --- stepProtector burst-after-target-lost (2026-09-07 developer playtest, finding 2b) ---
// "keep it firing even once the projectile is destroyed for like 3 shots ... target the last
// location where a projectile could have been hit."

// A live target directly ahead fires immediately (bearing 0 is already inside the fire cone),
// keeping burst_remaining topped up; once the target disappears entirely, the turret keeps firing
// at the frozen last-known aim -- exactly `k_protector_burst_shots_after_target_lost` more rounds,
// with the aim itself never moving -- and then goes fully idle.
TEST(StepProtectorBurstTest, KeepsFiringAtTheLastHittablePointForExactlyTheBurstCountThenStops) {
    DeployableState turret = makeTurret();  // aim_yaw 0, centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    int const ticks_per_shot = static_cast<int>(
        toNanos(weaponSpec(WeaponType::k_chaingun_s).fire_cooldown) / k_physics_tick_ns);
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
    ASSERT_EQ(turret.burst_remaining, k_protector_burst_shots_after_target_lost);

    std::uint16_t const frozen_yaw = turret.aim_yaw;
    std::int16_t const frozen_pitch = turret.aim_pitch;
    std::int32_t const frozen_rate = turret.aim_yaw_rate;

    int burst_fires = 0;
    for (int i = 0; i < ticks_per_shot * (k_protector_burst_shots_after_target_lost + 2); ++i) {
        ProtectorTick const tick =
            stepProtector(turret, {}, tickFromNanos(now_ns), k_physics_tick_ns * ns);
        turret = tick.next;
        now_ns += k_physics_tick_ns;
        if (tick.round.has_value()) ++burst_fires;
        EXPECT_EQ(turret.aim_yaw, frozen_yaw);
        EXPECT_EQ(turret.aim_pitch, frozen_pitch);
        EXPECT_EQ(turret.aim_yaw_rate, frozen_rate);
    }
    EXPECT_EQ(burst_fires, static_cast<int>(k_protector_burst_shots_after_target_lost));
    EXPECT_EQ(turret.burst_remaining, 0);
}

// A brand-new hostile target appearing partway through the burst is re-acquired immediately: the
// turret resumes turning toward it (the frozen rate does not stay frozen) and the burst allowance
// is topped back up rather than staying at its partially-spent count.
TEST(StepProtectorBurstTest, NewTargetMidBurstResetsTheBurstAndResumesTrackingImmediately) {
    DeployableState turret = makeTurret();  // aim_yaw 0, centre (0, 0, 1000)
    std::vector<ProjectileState> projectiles(1);
    projectiles[0].kind = ProjectileKind::k_disc;
    projectiles[0].owner_team = 2;
    projectiles[0].motion = ProjectileMotion::k_free;
    projectiles[0].position = Vec3Point<ExactLength>{5000 * mm, 0 * mm, 1000 * mm};

    ProtectorTick const first =
        stepProtector(turret, projectiles, tickFromNanos(0), k_physics_tick_ns * ns);
    ASSERT_TRUE(first.round.has_value());
    turret = first.next;
    ASSERT_EQ(turret.burst_remaining, k_protector_burst_shots_after_target_lost);

    int const ticks_per_shot = static_cast<int>(
        toNanos(weaponSpec(WeaponType::k_chaingun_s).fire_cooldown) / k_physics_tick_ns);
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
    ASSERT_EQ(turret.burst_remaining, k_protector_burst_shots_after_target_lost - 1);

    std::vector<ProjectileState> new_target(1);
    new_target[0].kind = ProjectileKind::k_disc;
    new_target[0].owner_team = 2;
    new_target[0].motion = ProjectileMotion::k_free;
    new_target[0].position = Vec3Point<ExactLength>{0 * mm, 8000 * mm, 1000 * mm};  // 90 deg away

    ProtectorTick const reacquired =
        stepProtector(turret, new_target, tickFromNanos(now_ns), k_physics_tick_ns * ns);
    EXPECT_EQ(reacquired.next.burst_remaining, k_protector_burst_shots_after_target_lost);
    EXPECT_NE(reacquired.next.aim_yaw_rate, 0)
        << "resumes turning toward the new target instead of staying frozen";
}

// Without ever having had a live target, there is no burst allowance to spend: the turret stays
// fully idle (matches the pre-existing NoProjectilesDecaysCooldownAndFiresNothing contract, now
// also asserting burst_remaining specifically).
TEST(StepProtectorBurstTest, NeverHavingATargetLeavesTheBurstAllowanceAtZero) {
    DeployableState const turret = makeTurret();
    ProtectorTick const tick = stepProtector(turret, {}, tickFromNanos(0), k_physics_tick_ns * ns);
    EXPECT_FALSE(tick.round.has_value());
    EXPECT_EQ(tick.next.burst_remaining, 0);
}

}  // namespace
}  // namespace unbound
