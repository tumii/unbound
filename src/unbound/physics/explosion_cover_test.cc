/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Blast cover against its headers: the agent and deployable cover columns, blastCoverage's 9-line
// share, and applyExplosionForce's `cover_map` (push, damage, overcharge, deployables, free
// rounds). Walls are boxes on a flat floor; no tuning literal is pinned, only relations to the
// documented rule and to the same call without cover.
#include "src/unbound/physics/explosion_cover.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

#include "src/unbound/physics/explosion.hpp"
#include "src/unbound/physics/flag_hit_volume.hpp"
#include "src/unbound/world/flat_map.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/damage.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/game/shield.hpp"
#include "unbound/game/shock.hpp"
#include "unbound/kinematics/explosion.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/events.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_all_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};

// A box wall (axis aligned) standing on the floor or hanging at [z0, z1].
StructurePrimitive wallBox(double cx, double cy, double half_x, double half_y, double z0,
                           double z1) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = 0.5 * (z0 + z1);
    s.half_x_mm = half_x;
    s.half_y_mm = half_y;
    s.half_z_mm = 0.5 * (z1 - z0);
    return s;
}

GameMap floorWith(std::vector<StructurePrimitive> structures) {
    GameMap map = flatGroundMap();
    map.structures = std::move(structures);
    return map;
}

void expectNinths(double c) {
    double const k = c * 9.0;
    EXPECT_NEAR(k, std::round(k), 1e-9) << "coverage " << c << " is not a multiple of 1/9";
    EXPECT_GE(c, 0.0);
    EXPECT_LE(c, 1.0);
}

double coverage(GameMap const& map, V const& centre, CoverColumn const& column) {
    double const c = blastCoverage(map, centre, column);
    expectNinths(c);
    return c;
}

Vec3Point<ExactLength> pointAt(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

double mmOf(ExactLength q) { return static_cast<double>(toMillimeters(q)); }

// A column standing 3 m out along +x from a centre at the origin: bottom 500, top 1500, 300 wide.
constexpr double k_col_x = 3000.0;
CoverColumn columnAt(double x, double bottom_z = 500.0, double top_z = 1500.0,
                     double half_width = 300.0) {
    return CoverColumn{V{x, 0.0, bottom_z}, V{x, 0.0, top_z}, half_width};
}

}  // namespace

// --- cover columns ----------------------------------------------------------------------------

TEST(AgentCoverColumnTest, IsTheUprightCapsuleAxisAndRadiusOfEachSuit) {
    for (suit::SuitType const suit : k_all_suits) {
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.body.position = pointAt(1234.0, -567.0, 89.0);
        Capsule const cap = suitCapsule(suit);
        double const r = toMillimetersF64(cap.radius_mm);
        double const h = toMillimetersF64(cap.heightMm());
        CoverColumn const col = agentCoverColumn(agent);
        EXPECT_DOUBLE_EQ(col.bottom_mm.x, 1234.0);
        EXPECT_DOUBLE_EQ(col.bottom_mm.y, -567.0);
        EXPECT_DOUBLE_EQ(col.bottom_mm.z - 89.0, r);
        EXPECT_DOUBLE_EQ(col.top_mm.x, col.bottom_mm.x);
        EXPECT_DOUBLE_EQ(col.top_mm.y, col.bottom_mm.y);
        EXPECT_NEAR(col.top_mm.z - col.bottom_mm.z, h - 2.0 * r, 1e-9);
        EXPECT_DOUBLE_EQ(col.half_width_mm, r);
    }
}

TEST(DeployableCoverColumnTest, SpansHalfTheBoxHeightAndHalfItsNarrowerHalfExtent) {
    DeployableState d;
    d.live.center = pointAt(-400.0, 2500.0, 300.0);
    d.spawn.half_extents = Vec3<ExactLength>{700 * mm, 260 * mm, 300 * mm};
    CoverColumn const col = deployableCoverColumn(d);
    double const hz = mmOf(d.spawn.half_extents.z);
    EXPECT_DOUBLE_EQ(col.bottom_mm.x, mmOf(d.live.center.x));
    EXPECT_DOUBLE_EQ(col.bottom_mm.y, mmOf(d.live.center.y));
    EXPECT_DOUBLE_EQ(col.top_mm.x, mmOf(d.live.center.x));
    EXPECT_DOUBLE_EQ(col.top_mm.y, mmOf(d.live.center.y));
    EXPECT_DOUBLE_EQ(col.bottom_mm.z, mmOf(d.live.center.z) - hz / 2.0);
    EXPECT_DOUBLE_EQ(col.top_mm.z, mmOf(d.live.center.z) + hz / 2.0);
    EXPECT_DOUBLE_EQ(col.half_width_mm,
                     std::min(mmOf(d.spawn.half_extents.x), mmOf(d.spawn.half_extents.y)) / 2.0);
    // A box resting on the floor keeps its whole column above the floor.
    EXPECT_GT(col.bottom_mm.z, mmOf(d.live.center.z) - hz);
}

// --- blastCoverage ----------------------------------------------------------------------------

TEST(BlastCoverageTest, EverySuitIsFullInTheOpenAndNothingBehindAWall) {
    GameMap const open = flatGroundMap();
    GameMap const walled = floorWith({wallBox(1500, 0, 100, 3000, 0, 4000)});
    V const centre{0, 0, 600};
    for (suit::SuitType const suit : k_all_suits) {
        PlayerState agent;
        agent.spawn.suit_type = suit;
        agent.live.body.position = pointAt(k_col_x, 0, 0);
        CoverColumn const col = agentCoverColumn(agent);
        EXPECT_DOUBLE_EQ(coverage(open, centre, col), 1.0) << static_cast<int>(suit);
        EXPECT_DOUBLE_EQ(coverage(walled, centre, col), 0.0) << static_cast<int>(suit);
    }
}

TEST(BlastCoverageTest, WallBelowTheTopRowLeavesOnlyTheTopThreeLines) {
    // Centre level with the top points; the wall's top sits between the middle and top heights
    // where the lines cross it.
    GameMap const map = floorWith({wallBox(1500, 0, 100, 2000, 0, 1400)});
    EXPECT_NEAR(coverage(map, V{0, 0, 1500}, columnAt(k_col_x)), 3.0 / 9.0, 1e-12);
}

TEST(BlastCoverageTest, PillarNarrowerThanTheColumnHidesOnlyTheMiddleLines) {
    // The j = 1 points lie on the centre's own vertical plane (y = 0); the side lines pass the
    // pillar at |y| = half_width / 2.
    GameMap const map = floorWith({wallBox(1500, 0, 100, 40, 0, 3000)});
    EXPECT_NEAR(coverage(map, V{0, 0, 1000}, columnAt(k_col_x)), 6.0 / 9.0, 1e-12);
}

TEST(BlastCoverageTest, CentreSeatedInTheFloorStillReachesAnOpenColumn) {
    GameMap const map = flatGroundMap();
    EXPECT_DOUBLE_EQ(coverage(map, V{0, 0, -2}, columnAt(800.0)), 1.0);
}

TEST(BlastCoverageTest, ThinWallBelowTheThresholdDoesNotBlockAndAThickOneDoes) {
    double const thin_half = 0.2 * k_cover_min_solid_mm;  // crossed for well under the threshold
    double const thick_half = 3.0 * k_cover_min_solid_mm;
    GameMap const thin = floorWith({wallBox(1500, 0, thin_half, 2000, 0, 3000)});
    GameMap const thick = floorWith({wallBox(1500, 0, thick_half, 2000, 0, 3000)});
    EXPECT_DOUBLE_EQ(coverage(thin, V{0, 0, 1000}, columnAt(k_col_x)), 1.0);
    EXPECT_DOUBLE_EQ(coverage(thick, V{0, 0, 1000}, columnAt(k_col_x)), 0.0);
}

TEST(BlastCoverageTest, CoverPointInsideAWallTheBodyLeansOnStaysClear) {
    // The column's back leans 4 mm into a wall behind it: every line enters that wall only for a
    // few mm at its far end.
    GameMap const map = floorWith({wallBox(k_col_x + 98.0, 0, 102, 2000, 0, 3000)});
    EXPECT_DOUBLE_EQ(coverage(map, V{0, 0, 1000}, columnAt(k_col_x)), 1.0);
}

TEST(BlastCoverageTest, CentreStraightAboveSpreadsThePointsAlongX) {
    // Centre above the column (|w| = 0): u = +x, so the side points sit at x = col_x -+ 300.
    // Two hanging blocks hide only the lines to those side points; the middle lines pass between.
    GameMap const map = floorWith({wallBox(k_col_x - 350, 0, 250, 500, 2000, 2500),
                                   wallBox(k_col_x + 350, 0, 250, 500, 2000, 2500)});
    V const above{k_col_x, 0, 4000};
    EXPECT_NEAR(coverage(map, above, columnAt(k_col_x)), 3.0 / 9.0, 1e-12);
    // Within 1 mm of straight above it is the same rule.
    EXPECT_NEAR(coverage(map, V{k_col_x + 0.6, 0.5, 4000}, columnAt(k_col_x)), 3.0 / 9.0, 1e-12);
}

TEST(BlastCoverageTest, ZeroWidthColumnHasThreeDistinctHeights) {
    // half_width 0: all three points of a row coincide, so a wall hiding the bottom row hides
    // 3 lines, never a fraction of a row.
    GameMap const map = floorWith({wallBox(1500, 0, 100, 2000, 0, 1400)});
    EXPECT_NEAR(coverage(map, V{0, 0, 1500}, columnAt(k_col_x, 500, 1500, 0.0)), 3.0 / 9.0, 1e-12);
}

// --- applyExplosionForce with cover_map -------------------------------------------------------

namespace {

constexpr weapon::WeaponType k_explosive = weapon::WeaponType::k_disc_launcher_m;
constexpr weapon::WeaponType k_shock = weapon::WeaponType::k_grenade_sticky_shock;
constexpr double k_blast_z_mm = 300.0;

Explosion blastAtOrigin(weapon::WeaponType w) {
    Explosion e;
    e.position = pointAt(0, 0, k_blast_z_mm);
    e.source_weapon = w;
    e.spawn_timestamp = tickFromNanos(1'000'000'000);
    return e;
}

double radiusMm(weapon::WeaponType w) {
    return toMillimetersF64(explosionRadius(blastAtOrigin(w)));
}

// A target distance inside the falloff plateau, with room for a wall between.
double targetX(weapon::WeaponType w) { return std::min(0.45 * radiusMm(w), 3000.0); }

PlayerState agentAt(suit::SuitType suit, double x, std::int32_t energy = 0) {
    PlayerState a;
    a.spawn.agent_id = 7;
    a.spawn.suit_type = suit;
    a.live.vitals.energy = energy;
    a.live.vitals.armor = suit::describe(suit).armor;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.body.position = pointAt(x, 0, 0);
    return a;
}

struct Outcome {
    PlayerState agent;
    std::vector<ProjectileState> projectiles;
    std::vector<DeployableState> deployables;
    std::vector<DamageEvent> damage;
    std::vector<DeployableDamageEvent> deployable_damage;
    std::vector<BucklerBlockEvent> blocks;
};

Outcome blast(weapon::WeaponType w, PlayerState const& agent, GameMap const* cover,
              std::vector<ProjectileState> projectiles = {},
              std::vector<DeployableState> deployables = {}) {
    auto const yield = yieldPropertiesForWeapon(w);
    std::vector<PlayerState> agents = {agent};
    Outcome out;
    out.projectiles = std::move(projectiles);
    out.deployables = std::move(deployables);
    applyExplosionForce(blastAtOrigin(w), yield.explosion_peak_impulse, yield.explosion_blast_yield,
                        /*source_owner=*/0, /*source_team=*/0, &agents, &out.projectiles,
                        &out.damage, /*friendly_fire=*/false, &out.deployables,
                        &out.deployable_damage, &out.blocks, cover);
    out.agent = agents[0];
    return out;
}

V velocityOf(Vec3<ExactSpeed> const& v) {
    return V{static_cast<double>(v.x.numerical_value_in(mm / s)),
             static_cast<double>(v.y.numerical_value_in(mm / s)),
             static_cast<double>(v.z.numerical_value_in(mm / s))};
}

std::int32_t hitpoints(PlayerState const& p) { return p.live.vitals.shield + p.live.vitals.armor; }

DeployableState deployableAt(double x) {
    DeployableState d;
    d.spawn.id = 3;
    d.live.center = pointAt(x, 0, 300);
    d.spawn.half_extents = Vec3<ExactLength>{300 * mm, 300 * mm, 300 * mm};
    d.live.hitpoints = 100'000;
    d.spawn.hitpoints_max = 100'000;
    return d;
}

ProjectileState freeRoundAt(weapon::WeaponType w, double x, double z, std::uint64_t id) {
    ProjectileState p;
    p.spawn.id = id;
    p.spawn.weapon = w;
    p.live.motion = ProjectileMotion::k_free;
    p.live.position = pointAt(x, 0, z);
    return p;
}

V mmV(Vec3<Length> const& v) {
    return V{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm), v.z.numerical_value_in(mm)};
}

// The cover column applyExplosionForce documents for a flag round.
CoverColumn flagColumnOf(ProjectileState const& p) {
    Vec3Point<ExactLength> const b = flagPoleBaseOf(p.live.position);
    return flagCoverColumn(Vec3<Length>{Length{b.x}, Length{b.y}, Length{b.z}});
}

// A wall halfway to the target, wider and taller than any column.
GameMap walledAt(double x) { return floorWith({wallBox(x, 0, 50, 3000, 0, 4000)}); }

void expectSameAgent(PlayerState const& a, PlayerState const& b) {
    EXPECT_EQ(a.live.body.velocity.x, b.live.body.velocity.x);
    EXPECT_EQ(a.live.body.velocity.y, b.live.body.velocity.y);
    EXPECT_EQ(a.live.body.velocity.z, b.live.body.velocity.z);
    EXPECT_EQ(a.live.vitals.shield, b.live.vitals.shield);
    EXPECT_EQ(a.live.vitals.armor, b.live.vitals.armor);
    EXPECT_EQ(a.live.vitals.overcharge_remaining_ns, b.live.vitals.overcharge_remaining_ns);
}

}  // namespace

TEST(ApplyExplosionForceCoverTest, NullCoverMapMatchesTheCallWithoutIt) {
    double const x = targetX(k_explosive);
    PlayerState const agent = agentAt(suit::SuitType::k_medium, x);
    auto const yield = yieldPropertiesForWeapon(k_explosive);
    std::vector<PlayerState> agents = {agent};
    std::vector<ProjectileState> projectiles = {
        freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 500, 1)};
    std::vector<DeployableState> deployables = {deployableAt(-x)};
    std::vector<DamageEvent> damage;
    std::vector<DeployableDamageEvent> dd;
    std::vector<BucklerBlockEvent> blocks;
    applyExplosionForce(blastAtOrigin(k_explosive), yield.explosion_peak_impulse,
                        yield.explosion_blast_yield, 0, 0, &agents, &projectiles, &damage, false,
                        &deployables, &dd, &blocks);

    Outcome const got =
        blast(k_explosive, agent, nullptr,
              {freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 500, 1)},
              {deployableAt(-x)});
    expectSameAgent(got.agent, agents[0]);
    EXPECT_EQ(got.damage.size(), damage.size());
    EXPECT_EQ(got.blocks.size(), blocks.size());
    ASSERT_EQ(got.deployable_damage.size(), dd.size());
    for (std::size_t i = 0; i < dd.size(); ++i) {
        EXPECT_EQ(got.deployable_damage[i].amount, dd[i].amount);
    }
    EXPECT_EQ(got.projectiles[0].live.velocity.x, projectiles[0].live.velocity.x);
    EXPECT_EQ(got.projectiles[0].live.velocity.z, projectiles[0].live.velocity.z);
}

TEST(ApplyExplosionForceCoverTest, OpenMapCoverMatchesNoCover) {
    double const x = targetX(k_explosive);
    GameMap const open = flatGroundMap();
    for (suit::SuitType const suit : k_all_suits) {
        PlayerState const agent = agentAt(suit, x);
        Outcome const with = blast(k_explosive, agent, &open, {}, {deployableAt(-x)});
        Outcome const without = blast(k_explosive, agent, nullptr, {}, {deployableAt(-x)});
        expectSameAgent(with.agent, without.agent);
        EXPECT_EQ(with.damage.size(), without.damage.size());
        ASSERT_EQ(with.deployable_damage.size(), without.deployable_damage.size());
        ASSERT_EQ(with.deployable_damage.size(), 1u) << "setup: the exposed deployable is hit";
        EXPECT_EQ(with.deployable_damage[0].amount, without.deployable_damage[0].amount);
    }
}

TEST(ApplyExplosionForceCoverTest, FullyCoveredAgentIsNeitherPushedNorDamaged) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0) << "setup: room for a wall between blast and agent";
    GameMap const walled = walledAt(x / 2.0);
    PlayerState const agent = agentAt(suit::SuitType::k_light, x);
    ASSERT_DOUBLE_EQ(blastCoverage(walled, V{0, 0, k_blast_z_mm}, agentCoverColumn(agent)), 0.0);

    Outcome const open = blast(k_explosive, agent, nullptr);
    ASSERT_LT(hitpoints(open.agent), hitpoints(agent)) << "setup: the open blast hurts";

    Outcome const got = blast(k_explosive, agent, &walled);
    expectSameAgent(got.agent, agent);
    EXPECT_TRUE(got.damage.empty());
    EXPECT_TRUE(got.blocks.empty());
}

TEST(ApplyExplosionForceCoverTest, FullyCoveredAgentIsNotOverchargedByAShockBlast) {
    double const x = targetX(k_shock);
    ASSERT_GT(x, 1200.0) << "setup: room for a wall between blast and agent";
    GameMap const walled = walledAt(x / 2.0);
    PlayerState const agent = agentAt(suit::SuitType::k_medium, x, /*energy=*/800);

    Outcome const open = blast(k_shock, agent, nullptr);
    ASSERT_EQ(open.agent.live.vitals.overcharge_remaining_ns, k_overcharge_ns)
        << "setup: the open shock blast overcharges";

    Outcome const got = blast(k_shock, agent, &walled);
    expectSameAgent(got.agent, agent);
    EXPECT_EQ(got.agent.live.vitals.overcharge_remaining_ns, 0 * ns);
    EXPECT_TRUE(got.damage.empty());
    EXPECT_TRUE(got.blocks.empty());
}

TEST(ApplyExplosionForceCoverTest, PartialCoverScalesThePushAndTheDemandedDamage) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    // A narrow pillar halfway: hides the middle lines only.
    GameMap const pillar = floorWith({wallBox(x / 2.0, 0, 50, 30, 0, 4000)});
    for (suit::SuitType const suit : k_all_suits) {
        SCOPED_TRACE(static_cast<int>(suit));
        PlayerState const agent = agentAt(suit, x);
        double const c = blastCoverage(pillar, V{0, 0, k_blast_z_mm}, agentCoverColumn(agent));
        ASSERT_GT(c, 0.0);
        ASSERT_LT(c, 1.0);

        Outcome const open = blast(k_explosive, agent, nullptr);
        Outcome const got = blast(k_explosive, agent, &pillar);
        V const dv_open = velocityOf(open.agent.live.body.velocity);
        V const dv = velocityOf(got.agent.live.body.velocity);
        EXPECT_NEAR(dv.x, c * dv_open.x, 1.0);
        EXPECT_NEAR(dv.y, c * dv_open.y, 1.0);
        EXPECT_NEAR(dv.z, c * dv_open.z, 1.0);

        double const f = explosionFalloff(blastAtOrigin(k_explosive), Vec3d{x, 0.0, 0.0});
        std::int64_t const demand = std::llround(f * c * blastCentreHitpoints(k_explosive));
        std::int64_t const overflow = std::max<std::int64_t>(0, demand - k_shield_max_hitpoints);
        std::int64_t const armor_loss =
            std::max<std::int64_t>(0, overflow - suit::describe(suit).armor_damage_reduction);
        EXPECT_EQ(hitpoints(agent) - hitpoints(got.agent), demand - overflow + armor_loss);
    }
}

TEST(ApplyExplosionForceCoverTest, CoveredDeployableTakesNoDamageAndRaisesNoEvent) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    GameMap const walled = walledAt(x / 2.0);
    PlayerState const far_agent = agentAt(suit::SuitType::k_light, -50'000.0);
    Outcome const open = blast(k_explosive, far_agent, nullptr, {}, {deployableAt(x)});
    ASSERT_EQ(open.deployable_damage.size(), 1u) << "setup: the open blast damages it";

    Outcome const got = blast(k_explosive, far_agent, &walled, {}, {deployableAt(x)});
    EXPECT_TRUE(got.deployable_damage.empty());
    EXPECT_EQ(got.deployables[0].live.hitpoints, deployableAt(x).live.hitpoints);
}

TEST(ApplyExplosionForceCoverTest, ExposedDeployableBesideACoveredOneTakesItsUncoveredDamage) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    GameMap const walled = walledAt(x / 2.0);  // on the +x side only
    PlayerState const far_agent = agentAt(suit::SuitType::k_light, -50'000.0);
    Outcome const open = blast(k_explosive, far_agent, nullptr, {}, {deployableAt(-x)});
    Outcome const got = blast(k_explosive, far_agent, &walled, {}, {deployableAt(-x)});
    ASSERT_EQ(open.deployable_damage.size(), 1u);
    ASSERT_EQ(got.deployable_damage.size(), 1u);
    EXPECT_EQ(got.deployable_damage[0].amount, open.deployable_damage[0].amount);
    EXPECT_EQ(got.deployables[0].live.hitpoints, open.deployables[0].live.hitpoints);
}

TEST(ApplyExplosionForceCoverTest, FreeRoundsAndFlagsBehindAWallKeepTheirVelocity) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    GameMap const walled = walledAt(x / 2.0);
    PlayerState const far_agent = agentAt(suit::SuitType::k_light, -50'000.0);
    double const flag_r =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    std::vector<ProjectileState> const rounds = {
        freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 500, 1),
        freeRoundAt(weapon::WeaponType::k_flag_throw, x, flag_r, 2)};
    ASSERT_FALSE(blastLineClear(walled, V{0, 0, k_blast_z_mm}, V{x, 0, 500}))
        << "setup: the wall blocks the ball's line";
    ASSERT_DOUBLE_EQ(blastCoverage(walled, V{0, 0, k_blast_z_mm}, flagColumnOf(rounds[1])), 0.0)
        << "setup: the wall hides the whole pole";
    Outcome const open = blast(k_explosive, far_agent, nullptr, rounds);
    Outcome const got = blast(k_explosive, far_agent, &walled, rounds);
    for (std::size_t i = 0; i < rounds.size(); ++i) {
        SCOPED_TRACE(i);
        V const v_open = velocityOf(open.projectiles[i].live.velocity);
        ASSERT_GT(std::abs(v_open.x) + std::abs(v_open.z), 0.0) << "setup: the round is pushed";
        EXPECT_EQ(got.projectiles[i].live.velocity.x, rounds[i].live.velocity.x);
        EXPECT_EQ(got.projectiles[i].live.velocity.y, rounds[i].live.velocity.y);
        EXPECT_EQ(got.projectiles[i].live.velocity.z, rounds[i].live.velocity.z);
    }
}

// --- blastLineClear ---------------------------------------------------------------------------

namespace {

// A slab of `thickness` mm across x = 1500, crossed square-on by a level line along +x.
GameMap slabOf(double thickness) {
    return floorWith({wallBox(1500, 0, 0.5 * thickness, 2000, 0, 3000)});
}

bool lineClearBothWays(GameMap const& map, V const& a, V const& b) {
    bool const ab = blastLineClear(map, a, b);
    EXPECT_EQ(ab, blastLineClear(map, b, a)) << "blastLineClear is symmetric";
    return ab;
}

}  // namespace

TEST(BlastLineClearTest, OpenLineIsClear) {
    EXPECT_TRUE(lineClearBothWays(flatGroundMap(), V{0, 0, 1000}, V{k_col_x, 300, 800}));
}

TEST(BlastLineClearTest, SlabJustThinnerThanTheThresholdIsClearAndJustThickerBlocks) {
    V const a{0, 0, 1000};
    V const b{k_col_x, 0, 1000};
    EXPECT_TRUE(lineClearBothWays(slabOf(k_cover_min_solid_mm - 1.0), a, b));
    EXPECT_FALSE(lineClearBothWays(slabOf(k_cover_min_solid_mm + 1.0), a, b));
}

TEST(BlastLineClearTest, CentreSeatedInTheFloorRisingStraightUpIsClear) {
    EXPECT_TRUE(lineClearBothWays(flatGroundMap(), V{100, 0, -2}, V{100, 0, 2000}));
}

TEST(BlastLineClearTest, CentreEqualToThePointIsClear) {
    GameMap const map = slabOf(3.0 * k_cover_min_solid_mm);
    EXPECT_TRUE(blastLineClear(map, V{0, 0, 1000}, V{0, 0, 1000}));
    // Even a point inside the wall itself.
    EXPECT_TRUE(blastLineClear(map, V{1500, 0, 1000}, V{1500, 0, 1000}));
}

TEST(BlastLineClearTest, BlastCoverageCountsTheClearLinesOverItsNinePoints) {
    // A pillar hiding the middle lines and a low wall hiding the bottom row.
    GameMap const map =
        floorWith({wallBox(1500, 0, 100, 40, 0, 3000), wallBox(2000, 0, 50, 2000, 0, 500)});
    V const centre{0, 0, 1500};
    CoverColumn const col = columnAt(k_col_x);
    // The documented points, with u = (0, 1, 0) for a column straight along +x.
    int clear = 0;
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            V const p{col.bottom_mm.x, (j - 1) * col.half_width_mm,
                      col.bottom_mm.z + (col.top_mm.z - col.bottom_mm.z) * i / 2.0};
            if (blastLineClear(map, centre, p)) ++clear;
        }
    }
    ASSERT_GT(clear, 0) << "setup: some lines are clear";
    ASSERT_LT(clear, 9) << "setup: some lines are blocked";
    EXPECT_DOUBLE_EQ(blastCoverage(map, centre, col), clear / 9.0);
}

// --- flagCoverColumn --------------------------------------------------------------------------

TEST(FlagCoverColumnTest, IsThePoleAboveTheBase) {
    Vec3<Length> const base{1234.0 * mm, -567.0 * mm, 89.0 * mm};
    CoverColumn const col = flagCoverColumn(base);
    V const b = mmV(base);
    double const r = k_flag_pole_radius_mm.numerical_value_in(mm);
    double const h = k_flag_pole_height_mm.numerical_value_in(mm);
    EXPECT_DOUBLE_EQ(col.bottom_mm.x, b.x);
    EXPECT_DOUBLE_EQ(col.bottom_mm.y, b.y);
    EXPECT_DOUBLE_EQ(col.top_mm.x, b.x);
    EXPECT_DOUBLE_EQ(col.top_mm.y, b.y);
    EXPECT_NEAR(col.bottom_mm.z - b.z, r, 1e-9);
    EXPECT_NEAR(col.top_mm.z - b.z, h, 1e-9);
    EXPECT_DOUBLE_EQ(col.half_width_mm, r);
}

// --- applyExplosionForce: free rounds and flags under cover ------------------------------------

namespace {

PlayerState farAgent() { return agentAt(suit::SuitType::k_light, -50'000.0); }

ProjectileState flagRoundAt(double x, std::uint64_t id) {
    double const flag_r =
        weapon::describe(weapon::ProjectileType::k_flag).radius.numerical_value_in(mm);
    return freeRoundAt(weapon::WeaponType::k_flag_throw, x, flag_r, id);
}

void expectSameVelocity(ProjectileState const& a, ProjectileState const& b) {
    EXPECT_EQ(a.live.velocity.x, b.live.velocity.x);
    EXPECT_EQ(a.live.velocity.y, b.live.velocity.y);
    EXPECT_EQ(a.live.velocity.z, b.live.velocity.z);
}

double norm(V const& v) { return std::hypot(v.x, v.y, v.z); }

}  // namespace

TEST(ApplyExplosionForceCoverTest, RoundBehindAWallIsPushedWithoutACoverMap) {
    double const x = targetX(k_explosive);
    std::vector<ProjectileState> const rounds = {
        freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 500, 1)};
    Outcome const got = blast(k_explosive, farAgent(), nullptr, rounds);
    EXPECT_GT(velocityOf(got.projectiles[0].live.velocity).x, 0.0) << "pushed away from the blast";
}

TEST(ApplyExplosionForceCoverTest, RoundInTheOpenOnAWalledMapGetsTheOpenPush) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    GameMap const walled = walledAt(x / 2.0);  // on the +x side only
    std::vector<ProjectileState> const rounds = {
        freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), -x, 500, 1)};
    ASSERT_TRUE(blastLineClear(walled, V{0, 0, k_blast_z_mm}, V{-x, 0, 500}));
    Outcome const open = blast(k_explosive, farAgent(), nullptr, rounds);
    Outcome const got = blast(k_explosive, farAgent(), &walled, rounds);
    ASSERT_LT(velocityOf(open.projectiles[0].live.velocity).x, 0.0) << "setup: pushed";
    expectSameVelocity(got.projectiles[0], open.projectiles[0]);
}

TEST(ApplyExplosionForceCoverTest, DeployableBetweenBlastAndRoundDoesNotShieldIt) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    GameMap const open_map = flatGroundMap();
    std::vector<ProjectileState> const rounds = {
        freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 300, 1)};
    Outcome const without = blast(k_explosive, farAgent(), nullptr, rounds, {deployableAt(x / 2)});
    Outcome const with = blast(k_explosive, farAgent(), &open_map, rounds, {deployableAt(x / 2)});
    ASSERT_GT(velocityOf(without.projectiles[0].live.velocity).x, 0.0) << "setup: pushed";
    expectSameVelocity(with.projectiles[0], without.projectiles[0]);
}

TEST(ApplyExplosionForceCoverTest, ArmedShockwaveAndNonFreeRoundsStayUnpushedWithOrWithoutCover) {
    double const x = targetX(k_explosive);
    GameMap const open_map = flatGroundMap();
    GameMap const walled = walledAt(x / 2.0);
    ProjectileState armed = freeRoundAt(weapon::WeaponType::k_grenade_sticky_shock, x, 500, 1);
    armed.live.armed_remaining_ns = 500'000'000 * ns;
    ASSERT_EQ(weapon::projectile(weapon::WeaponType::k_boom_blaster),
              weapon::ProjectileType::k_shockwave);
    ProjectileState const wave = freeRoundAt(weapon::WeaponType::k_boom_blaster, x, 500, 2);
    ProjectileState stuck = freeRoundAt(referenceWeapon(weapon::ProjectileType::k_ball), x, 500, 3);
    stuck.live.motion = ProjectileMotion::k_stuck;
    std::vector<ProjectileState> const rounds = {armed, wave, stuck};
    for (GameMap const* cover : {static_cast<GameMap const*>(nullptr), &open_map, &walled}) {
        Outcome const got = blast(k_explosive, farAgent(), cover, rounds);
        for (std::size_t i = 0; i < rounds.size(); ++i) {
            SCOPED_TRACE(i);
            expectSameVelocity(got.projectiles[i], rounds[i]);
        }
    }
}

TEST(ApplyExplosionForceCoverTest, FlagInTheOpenGetsTheOpenPush) {
    double const x = targetX(k_explosive);
    GameMap const walled = walledAt(x / 2.0);  // on the +x side only
    std::vector<ProjectileState> const rounds = {flagRoundAt(-x, 1)};
    ASSERT_DOUBLE_EQ(blastCoverage(walled, V{0, 0, k_blast_z_mm}, flagColumnOf(rounds[0])), 1.0);
    Outcome const open = blast(k_explosive, farAgent(), nullptr, rounds);
    Outcome const got = blast(k_explosive, farAgent(), &walled, rounds);
    ASSERT_GT(norm(velocityOf(open.projectiles[0].live.velocity)), 0.0) << "setup: pushed";
    expectSameVelocity(got.projectiles[0], open.projectiles[0]);
}

TEST(ApplyExplosionForceCoverTest, FlagBehindALowWallKeepsTheOpenDirectionAtASmallerPush) {
    double const x = targetX(k_explosive);
    ASSERT_GT(x, 1200.0);
    // A wall halfway that hides the lower part of the pole only.
    GameMap const low = floorWith({wallBox(x / 2.0, 0, 50, 3000, 0, 1300)});
    std::vector<ProjectileState> const rounds = {flagRoundAt(x, 1)};
    double const c = blastCoverage(low, V{0, 0, k_blast_z_mm}, flagColumnOf(rounds[0]));
    ASSERT_GT(c, 0.0) << "setup: the top of the pole shows";
    ASSERT_LT(c, 1.0) << "setup: the wall hides part of the pole";

    V const open =
        velocityOf(blast(k_explosive, farAgent(), nullptr, rounds).projectiles[0].live.velocity);
    V const got =
        velocityOf(blast(k_explosive, farAgent(), &low, rounds).projectiles[0].live.velocity);
    ASSERT_GT(norm(open), 0.0) << "setup: pushed in the open";
    EXPECT_GT(norm(got), 0.0);
    EXPECT_LT(norm(got), norm(open));
    EXPECT_GT(got.x * open.x + got.y * open.y + got.z * open.z, 0.0) << "same direction";
    V const cross{got.y * open.z - got.z * open.y, got.z * open.x - got.x * open.z,
                  got.x * open.y - got.y * open.x};
    EXPECT_LT(norm(cross), 0.02 * norm(got) * norm(open)) << "parallel up to mm/s rounding";
    EXPECT_NEAR(norm(got), c * norm(open), 2.0) << "c times the open magnitude";
}

// --- agentBlastDistanceMm and applyExplosionForce's agent pass, per suit ----------------------
// Relations only: no radius, impulse, mass or speed literal is pinned.

namespace {
namespace agent_blast {

using namespace mp_units::si::unit_symbols;
using V = Vec3<double>;

constexpr std::array<suit::SuitType, 3> k_all_suits = {
    suit::SuitType::k_light, suit::SuitType::k_medium, suit::SuitType::k_heavy};
constexpr weapon::WeaponType k_explosive = weapon::WeaponType::k_disc_launcher_m;

Vec3Point<ExactLength> pointAt(double x, double y, double z) {
    return Vec3Point<ExactLength>{exactLengthFromMm(std::llround(x)),
                                  exactLengthFromMm(std::llround(y)),
                                  exactLengthFromMm(std::llround(z))};
}

double radiusOf(suit::SuitType s) { return toMillimetersF64(suitCapsule(s).radius_mm); }
double heightOf(suit::SuitType s) { return toMillimetersF64(suitCapsule(s).heightMm()); }

double length(V const& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); }

// --- agentBlastDistanceMm ---------------------------------------------------------------------

constexpr double k_fx = 1234.0;
constexpr double k_fy = -567.0;
constexpr double k_fz = 89.0;

PlayerState standing(suit::SuitType s, double x = k_fx, double y = k_fy, double z = k_fz) {
    PlayerState a;
    a.spawn.suit_type = s;
    a.live.body.position = pointAt(x, y, z);
    return a;
}

TEST(AgentBlastDistanceTest, IsZeroAtTheCapsuleCentreAndOnItsSurface) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const h = heightOf(s);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx + r, k_fy, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy - r, k_fz + h / 2}), 0.0, 1e-6);
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz}), 0.0, 1e-6) << "feet";
        EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz + h}), 0.0, 1e-6) << "head";
    }
}

TEST(AgentBlastDistanceTest, BesideTheBodyIsHorizontalDistanceMinusRadius) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const h = heightOf(s);
        for (double const x : {r + 1.0, r + 700.0, 3.0 * r + 2500.0}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx + x, k_fy, k_fz + h / 2}), x - r, 1e-6);
            // Anywhere between the axis ends counts the same.
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy - x, k_fz + r}), x - r, 1e-6);
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy + x, k_fz + h - r}), x - r, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, StraightBelowTheFeetIsTheDepth) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        for (double const d : {2.0, 400.0, 3000.0}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, k_fz - d}), d, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, AboveTheTopAxisEndIsHeightOverItMinusRadius) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        double const r = radiusOf(s);
        double const top = k_fz + heightOf(s) - r;
        for (double const e : {r + 1.0, r + 500.0, 4.0 * r}) {
            EXPECT_NEAR(agentBlastDistanceMm(a, V{k_fx, k_fy, top + e}), e - r, 1e-6);
        }
    }
}

TEST(AgentBlastDistanceTest, NeverExceedsTheDistanceToTheFeet) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        for (double dx = -4000.0; dx <= 4000.0; dx += 650.0) {
            for (double dy = -3000.0; dy <= 3000.0; dy += 1100.0) {
                for (double dz = -2500.0; dz <= 4500.0; dz += 450.0) {
                    double const d = agentBlastDistanceMm(a, V{k_fx + dx, k_fy + dy, k_fz + dz});
                    EXPECT_GE(d, 0.0);
                    EXPECT_LE(d, length(V{dx, dy, dz}) + 1e-9) << dx << " " << dy << " " << dz;
                }
            }
        }
    }
}

TEST(AgentBlastDistanceTest, IsTranslationInvariant) {
    V const shift{5000.0, -3000.0, 700.0};
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = standing(s);
        PlayerState const moved = standing(s, k_fx + shift.x, k_fy + shift.y, k_fz + shift.z);
        for (V const c : {V{k_fx + 900, k_fy, k_fz + 300}, V{k_fx - 200, k_fy + 2500, k_fz - 800},
                          V{k_fx, k_fy, k_fz + 4000}, V{k_fx + 100, k_fy + 50, k_fz + 600}}) {
            V const c2{c.x + shift.x, c.y + shift.y, c.z + shift.z};
            EXPECT_NEAR(agentBlastDistanceMm(a, c), agentBlastDistanceMm(moved, c2), 1e-9);
        }
    }
}

// --- applyExplosionForce, agent pass ---------------------------------------------------------

Explosion blastAt(V const& p) {
    Explosion e;
    e.position = pointAt(p.x, p.y, p.z);
    e.source_weapon = k_explosive;
    e.spawn_timestamp = tickFromNanos(1'000'000'000);
    return e;
}

double blastRadiusMm() { return toMillimetersF64(explosionRadius(blastAt(V{0, 0, 0}))); }

PlayerState target(suit::SuitType s) {
    PlayerState a;
    a.spawn.agent_id = 7;
    a.spawn.suit_type = s;
    a.live.vitals.armor = suit::describe(s).armor;
    a.live.vitals.shield = k_shield_max_hitpoints;
    a.live.body.position = pointAt(0, 0, 0);
    return a;
}

struct Outcome {
    V velocity;
    std::int32_t hitpoints = 0;
    std::size_t damage_events = 0;
};

std::int32_t hitpointsOf(PlayerState const& p) {
    return p.live.vitals.shield + p.live.vitals.armor;
}

Outcome blast(PlayerState const& agent, V const& centre, GameMap const* cover = nullptr) {
    auto const yield = yieldPropertiesForWeapon(k_explosive);
    std::vector<PlayerState> agents = {agent};
    std::vector<ProjectileState> projectiles;
    std::vector<DamageEvent> damage;
    std::vector<DeployableState> deployables;
    std::vector<DeployableDamageEvent> deployable_damage;
    std::vector<BucklerBlockEvent> blocks;
    applyExplosionForce(blastAt(centre), yield.explosion_peak_impulse, yield.explosion_blast_yield,
                        /*source_owner=*/0, /*source_team=*/0, &agents, &projectiles, &damage,
                        /*friendly_fire=*/false, &deployables, &deployable_damage, &blocks, cover);
    Vec3<ExactSpeed> const& v = agents[0].live.body.velocity;
    Outcome out;
    out.velocity = V{static_cast<double>(v.x.numerical_value_in(mm / s)),
                     static_cast<double>(v.y.numerical_value_in(mm / s)),
                     static_cast<double>(v.z.numerical_value_in(mm / s))};
    out.hitpoints = hitpointsOf(agents[0]);
    out.damage_events = damage.size();
    return out;
}

TEST(AgentBlastPushTest, BurstJustBelowTheFeetGivesTheFullPushStraightUp) {
    ASSERT_DOUBLE_EQ(explosionFalloffAt(blastRadiusMm() * mm, 2.0 * mm), 1.0)
        << "setup: 2 mm lies inside the full-falloff distance";
    for (suit::SuitType const s : k_all_suits) {
        Outcome const t2 = blast(target(s), V{0, 0, -2});
        EXPECT_EQ(t2.velocity.x, 0.0);
        EXPECT_EQ(t2.velocity.y, 0.0);
        EXPECT_GT(t2.velocity.z, 0.0);
    }
}

TEST(AgentBlastPushTest, BurstLevelWithTheCapsuleCentrePushesHorizontally) {
    for (suit::SuitType const s : k_all_suits) {
        double const x = radiusOf(s) + 0.25 * blastRadiusMm();
        Outcome const t2 = blast(target(s), V{-x, 0, heightOf(s) / 2});
        EXPECT_GT(t2.velocity.x, 0.0) << static_cast<int>(s);
        EXPECT_EQ(t2.velocity.z, 0.0) << static_cast<int>(s);
    }
}

TEST(AgentBlastPushTest, BurstAboveTheCapsuleCentrePushesDown) {
    for (suit::SuitType const s : k_all_suits) {
        double const x = radiusOf(s) + 0.25 * blastRadiusMm();
        Outcome const t2 = blast(target(s), V{-x, 0, heightOf(s) / 2 + 300.0});
        EXPECT_GT(t2.velocity.x, 0.0) << static_cast<int>(s);
        EXPECT_LT(t2.velocity.z, 0.0) << static_cast<int>(s);
    }
}

TEST(AgentBlastPushTest, BurstInsideTheCapsuleDealsTheSameDamageAsOneAtTheFeet) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        Outcome const inside = blast(a, V{0.3 * radiusOf(s), 0, heightOf(s) / 2});
        Outcome const at_feet = blast(a, V{0, 0, 0});
        EXPECT_LT(at_feet.hitpoints, hitpointsOf(a)) << "setup: the burst hurts";
        EXPECT_EQ(inside.hitpoints, at_feet.hitpoints) << static_cast<int>(s);
    }
}

TEST(AgentBlastPushTest, BurstBesideBeyondRadiusPlusCapsuleRadiusDoesNothing) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        double const x = blastRadiusMm() + radiusOf(s) + 200.0;
        Outcome const t2 = blast(a, V{-x, 0, heightOf(s) / 2});
        EXPECT_EQ(length(t2.velocity), 0.0) << static_cast<int>(s);
        EXPECT_EQ(t2.hitpoints, hitpointsOf(a)) << static_cast<int>(s);
        EXPECT_EQ(t2.damage_events, 0u) << static_cast<int>(s);
    }
}

StructurePrimitive wallBox(double cx, double half_x, double half_y, double z0, double z1) {
    StructurePrimitive w;
    w.kind = StructureKind::k_box;
    w.center_x_mm = cx;
    w.center_z_mm = 0.5 * (z0 + z1);
    w.half_x_mm = half_x;
    w.half_y_mm = half_y;
    w.half_z_mm = 0.5 * (z1 - z0);
    return w;
}

TEST(AgentBlastPushTest, FullyCoveredAgentIsNeitherPushedNorHurt) {
    GameMap const open = flatGroundMap();
    GameMap walled = flatGroundMap();
    // Burst at x = 0, agent beside it at x = 3000, a wall wider and taller than any suit between.
    walled.structures = {wallBox(-1500, 100, 3000, 0, 4000)};
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        V const centre{-3000.0, 0, 300.0};
        Outcome const in_open = blast(a, centre, &open);
        ASSERT_GT(length(in_open.velocity), 0.0) << "setup: the open burst reaches the agent";
        Outcome const covered = blast(a, centre, &walled);
        EXPECT_EQ(length(covered.velocity), 0.0) << static_cast<int>(s);
        EXPECT_EQ(covered.hitpoints, hitpointsOf(a)) << static_cast<int>(s);
    }
}

// The documented full push of `s` for the test weapon, mm/s: peak_impulse / suit mass.
double fullPushMmS(suit::SuitType suit_type) {
    auto const yield = yieldPropertiesForWeapon(k_explosive);
    return (yield.explosion_peak_impulse / suit::describe(suit_type).mass)
        .numerical_value_in(mm / s);
}

TEST(AgentBlastPushTest, BurstOnTheSurfaceOrInsideGivesTheFullPushAndTheCentreDamage) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        double const r = radiusOf(s);
        double const mid = heightOf(s) / 2;
        Outcome const at_feet = blast(a, V{0, 0, 0});
        for (V const c : {V{-r, 0, mid}, V{0, -r, mid}, V{-0.5 * r, 0, mid}, V{0, 0, mid - 1.0}}) {
            Outcome const o = blast(a, c);
            EXPECT_NEAR(length(o.velocity), fullPushMmS(s), 1.0) << static_cast<int>(s);
            EXPECT_EQ(o.hitpoints, at_feet.hitpoints) << static_cast<int>(s);
            EXPECT_EQ(o.damage_events, 1u) << static_cast<int>(s);
        }
        EXPECT_NEAR(length(at_feet.velocity), fullPushMmS(s), 1.0) << static_cast<int>(s);
        EXPECT_LT(at_feet.hitpoints, hitpointsOf(a)) << "setup: the burst hurts";
    }
}

TEST(AgentBlastPushTest, BurstBesideAtExactlyRadiusPlusCapsuleRadiusDoesNothing) {
    for (suit::SuitType const s : k_all_suits) {
        PlayerState const a = target(s);
        Outcome const o = blast(a, V{-(blastRadiusMm() + radiusOf(s)), 0, heightOf(s) / 2});
        EXPECT_EQ(length(o.velocity), 0.0) << static_cast<int>(s);
        EXPECT_EQ(o.hitpoints, hitpointsOf(a)) << static_cast<int>(s);
        EXPECT_EQ(o.damage_events, 0u) << static_cast<int>(s);
    }
}

TEST(AgentBlastPushTest, BurstBelowTheCapsuleCentreBesideTheBodyPushesUpAndAway) {
    for (suit::SuitType const s : k_all_suits) {
        double const x = radiusOf(s) + 0.25 * blastRadiusMm();
        Outcome const o = blast(target(s), V{-x, 0, heightOf(s) / 2 - 300.0});
        EXPECT_GT(o.velocity.x, 0.0) << static_cast<int>(s);
        EXPECT_GT(o.velocity.z, 0.0) << static_cast<int>(s);
    }
}

TEST(AgentBlastPushTest, PushMagnitudeIsTheFalloffAtTheCapsuleSurfaceTimesTheFullPush) {
    double const radius = blastRadiusMm();
    for (suit::SuitType const s : k_all_suits) {
        for (double const frac : {0.25, 0.5, 0.75}) {
            double const d = frac * radius;
            V const centre{-(radiusOf(s) + d), 0, heightOf(s) / 2};
            PlayerState const a = target(s);
            ASSERT_NEAR(agentBlastDistanceMm(a, centre), d, 1e-6) << "setup";
            Outcome const o = blast(a, centre);
            double const f = explosionFalloffAt(radius * mm, d * mm);
            EXPECT_NEAR(length(o.velocity), f * fullPushMmS(s), 1.0)
                << static_cast<int>(s) << " at " << frac << " R";
        }
    }
}

}  // namespace agent_blast
}  // namespace

}  // namespace unbound
