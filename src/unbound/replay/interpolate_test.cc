/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/interpolate.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/testing/net_test_util.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// interpolate.hpp: interpolateWorld between two recorded worlds.
namespace unbound::replay {
namespace {

constexpr SnapshotSections k_sections = SnapshotSections::k_full | SnapshotSections::k_loadouts;

Vec3Point<ExactLength> pointMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3Point<ExactLength>{x * mm, y * mm, z * mm};
}

Vec3<ExactSpeed> speedMm(std::int64_t x, std::int64_t y, std::int64_t z) {
    return Vec3<ExactSpeed>{ExactSpeed{x * (mm / s)}, ExactSpeed{y * (mm / s)},
                            ExactSpeed{z * (mm / s)}};
}

void expectPoint(Vec3Point<ExactLength> const& expected, Vec3Point<ExactLength> const& actual) {
    EXPECT_QUANTITY_EQ(expected.x, actual.x);
    EXPECT_QUANTITY_EQ(expected.y, actual.y);
    EXPECT_QUANTITY_EQ(expected.z, actual.z);
}

PlayerState const* agentOf(WorldState const& w, std::uint64_t id) {
    for (PlayerState const& a : w.agents) {
        if (a.spawn.agent_id == id) return &a;
    }
    return nullptr;
}

ProjectileState const* projectileOf(WorldState const& w, std::uint64_t id) {
    for (ProjectileState const& p : w.projectiles) {
        if (p.spawn.id == id) return &p;
    }
    return nullptr;
}

ProjectileState projectile(std::uint64_t id, Vec3Point<ExactLength> at, Vec3<ExactSpeed> v) {
    ProjectileState p;
    p.spawn.id = id;
    p.live.position = at;
    p.live.prev_position = at;
    p.live.velocity = v;
    return p;
}

FlagState flag(FlagPhase phase, Vec3Point<ExactLength> at) {
    FlagState f;
    f.live.phase = phase;
    f.live.position = at;
    f.spawn.stand = at;
    return f;
}

// Agent 1 and projectile 7 in both; agent 2 and projectile 8 only in a; agent 3 and projectile 9
// only in b (spawned at b.tick, so it stays hidden between them). Flag 0 carried in a, flag 1 at
// home in both. Every difference in a moving field is even so the midpoint needs no rounding.
WorldState worldA() {
    WorldState w;
    w.tick = tickFromNanos(1'000'000'000);
    PlayerState one = makeAgent(0.0, 1000.0, 1);
    one.live.body.velocity = speedMm(1000, 0, 0);
    one.live.look.view_yaw = 65000;
    one.live.look.view_pitch = -100;
    one.live.vitals.armor = 50;
    one.live.slots.current = 1;
    one.spawn.team_id = 1;
    PlayerState two = makeAgent(500.0, 500.0, 2);
    w.agents = {one, two};
    w.projectiles = {projectile(7, pointMm(0, 0, 0), speedMm(0, 0, 0)),
                     projectile(8, pointMm(100, 0, 100), speedMm(10, 0, 0))};
    w.flags = {flag(FlagPhase::k_carried, pointMm(10, 0, 10)),
               flag(FlagPhase::k_home, pointMm(0, 0, 0))};
    return w;
}

WorldState worldB() {
    WorldState w;
    w.tick = tickFromNanos(1'020'000'000);
    PlayerState one = makeAgent(2000.0, 3000.0, 1);
    one.live.body.velocity = speedMm(3000, 0, -2000);
    one.live.look.view_yaw = 500;
    one.live.look.view_pitch = 300;
    one.live.vitals.armor = 10;
    one.live.slots.current = 2;
    one.spawn.team_id = 2;
    PlayerState three = makeAgent(-500.0, 500.0, 3);
    w.agents = {one, three};
    w.projectiles = {projectile(7, pointMm(400, 0, -200), speedMm(200, 0, 400)),
                     projectile(9, pointMm(900, 0, 900), speedMm(0, 0, 0))};
    w.projectiles[1].spawn.spawn_timestamp = w.tick;
    w.flags = {flag(FlagPhase::k_carried, pointMm(2000, 0, 2000)),
               flag(FlagPhase::k_home, pointMm(200, 0, 400))};
    return w;
}

TEST(InterpolateWorldTest, FractionsAtOrBelowZeroReturnAExactly) {
    WorldState const a = worldA();
    WorldState const b = worldB();
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, 0.0), k_sections),
              serializeWorldState(a, k_sections));
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, -0.5), k_sections),
              serializeWorldState(a, k_sections));
}

TEST(InterpolateWorldTest, FractionsAtOrAboveOneReturnBExactly) {
    WorldState const a = worldA();
    WorldState const b = worldB();
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, 1.0), k_sections),
              serializeWorldState(b, k_sections));
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, 2.0), k_sections),
              serializeWorldState(b, k_sections));
}

TEST(InterpolateWorldTest, HalfwayAgentPositionAndVelocityAreTheMidpoints) {
    WorldState const mid = interpolateWorld(worldA(), worldB(), 0.5);
    PlayerState const* one = agentOf(mid, 1);
    ASSERT_NE(one, nullptr);
    expectPoint(pointMm(1000, 0, 2000), one->live.body.position);
    EXPECT_QUANTITY_EQ(ExactSpeed{2000 * (mm / s)}, one->live.body.velocity.x);
    EXPECT_QUANTITY_EQ(ExactSpeed{-1000 * (mm / s)}, one->live.body.velocity.z);
}

TEST(InterpolateWorldTest, AnOddPositionDifferenceRoundsTheMidpointToANeighbouringMm) {
    WorldState a = worldA();
    WorldState b = worldB();
    a.agents[0].live.body.position = pointMm(0, 0, 0);
    b.agents[0].live.body.position = pointMm(3, 0, -3);
    PlayerState const* one = agentOf(interpolateWorld(a, b, 0.5), 1);
    ASSERT_NE(one, nullptr);
    // 1.5 mm and -1.5 mm: the nearest mm is either neighbour (the tie direction is not promised).
    std::int64_t const x = toMillimeters(one->live.body.position.x);
    std::int64_t const z = toMillimeters(one->live.body.position.z);
    EXPECT_TRUE(x == 1 || x == 2) << x;
    EXPECT_TRUE(z == -1 || z == -2) << z;
    // A quarter of the way is 0.75 mm, unambiguously 1 mm.
    PlayerState const* quarter = agentOf(interpolateWorld(a, b, 0.25), 1);
    ASSERT_NE(quarter, nullptr);
    expectPoint(pointMm(1, 0, -1), quarter->live.body.position);
}

TEST(InterpolateWorldTest, HalfwayTickIsTheMidpointTick) {
    WorldState const mid = interpolateWorld(worldA(), worldB(), 0.5);
    EXPECT_EQ(toNanos(mid.tick), 1'010'000'000);
}

TEST(InterpolateWorldTest, ATickResetKeepsATick) {
    WorldState const a = worldA();
    WorldState b = worldB();
    b.tick = tickFromNanos(10'000'000);
    WorldState const mid = interpolateWorld(a, b, 0.5);
    EXPECT_EQ(toNanos(mid.tick), toNanos(a.tick));
}

TEST(InterpolateWorldTest, YawAcrossTheWrapTakesTheShortArc) {
    WorldState const mid = interpolateWorld(worldA(), worldB(), 0.5);
    PlayerState const* one = agentOf(mid, 1);
    ASSERT_NE(one, nullptr);
    // 65000 -> 500 is +1036 units across the wrap, not -64500 through the middle.
    EXPECT_EQ(one->live.look.view_yaw, 65518);
    EXPECT_EQ(one->live.look.view_pitch, 100);

    WorldState a = worldA();
    WorldState b = worldB();
    a.agents[0].live.look.view_yaw = 100;
    // -400 across the wrap.
    b.agents[0].live.look.view_yaw = 65236;
    PlayerState const* back = agentOf(interpolateWorld(a, b, 0.5), 1);
    ASSERT_NE(back, nullptr);
    EXPECT_EQ(back->live.look.view_yaw, 65436);
}

TEST(InterpolateWorldTest, AnExactHalfCircleGoesTheIncreasingWay) {
    WorldState a = worldA();
    WorldState b = worldB();
    a.agents[0].live.look.view_yaw = 0;
    b.agents[0].live.look.view_yaw = 32768;
    EXPECT_EQ(agentOf(interpolateWorld(a, b, 0.5), 1)->live.look.view_yaw, 16384);
    a.agents[0].live.look.view_yaw = 32768;
    b.agents[0].live.look.view_yaw = 0;
    EXPECT_EQ(agentOf(interpolateWorld(a, b, 0.5), 1)->live.look.view_yaw, 49152);
}

TEST(InterpolateWorldTest, AimTargetIsLinearWhenBothAreSetElseA) {
    WorldState a = worldA();
    WorldState b = worldB();
    a.agents[0].live.look.aim_target = pointMm(0, 0, 0);
    b.agents[0].live.look.aim_target = pointMm(1000, 200, -400);
    std::optional<Vec3Point<ExactLength>> const both =
        agentOf(interpolateWorld(a, b, 0.5), 1)->live.look.aim_target;
    ASSERT_TRUE(both.has_value());
    expectPoint(pointMm(500, 100, -200), *both);

    b.agents[0].live.look.aim_target.reset();
    std::optional<Vec3Point<ExactLength>> const only_a =
        agentOf(interpolateWorld(a, b, 0.5), 1)->live.look.aim_target;
    ASSERT_TRUE(only_a.has_value());
    expectPoint(pointMm(0, 0, 0), *only_a);
}

TEST(InterpolateWorldTest, AnAgentOnlyInAIsUnchangedAndOneOnlyInBIsAbsent) {
    WorldState const a = worldA();
    WorldState const mid = interpolateWorld(a, worldB(), 0.5);
    PlayerState const* two = agentOf(mid, 2);
    ASSERT_NE(two, nullptr);
    expectPoint(agentOf(a, 2)->live.body.position, two->live.body.position);
    EXPECT_EQ(agentOf(mid, 3), nullptr);
}

TEST(InterpolateWorldTest, ProjectilesFollowTheSameRules) {
    WorldState const a = worldA();
    WorldState const mid = interpolateWorld(a, worldB(), 0.5);
    ProjectileState const* seven = projectileOf(mid, 7);
    ASSERT_NE(seven, nullptr);
    expectPoint(pointMm(200, 0, -100), seven->live.position);
    EXPECT_QUANTITY_EQ(ExactSpeed{100 * (mm / s)}, seven->live.velocity.x);
    EXPECT_QUANTITY_EQ(ExactSpeed{200 * (mm / s)}, seven->live.velocity.z);
    ProjectileState const* eight = projectileOf(mid, 8);
    ASSERT_NE(eight, nullptr);
    expectPoint(projectileOf(a, 8)->live.position, eight->live.position);
    EXPECT_EQ(projectileOf(mid, 9), nullptr);
}

TEST(InterpolateWorldTest, ACarriedFlagKeepsAsPositionAndAFreeOneIsLinear) {
    WorldState const a = worldA();
    WorldState const mid = interpolateWorld(a, worldB(), 0.5);
    ASSERT_EQ(mid.flags.size(), 2u);
    expectPoint(a.flags[0].live.position, mid.flags[0].live.position);
    expectPoint(pointMm(100, 0, 200), mid.flags[1].live.position);
}

TEST(InterpolateWorldTest, DiscreteFieldsAreAs) {
    WorldState const a = worldA();
    WorldState const mid = interpolateWorld(a, worldB(), 0.5);
    PlayerState const* one = agentOf(mid, 1);
    ASSERT_NE(one, nullptr);
    EXPECT_EQ(one->live.vitals.armor, 50);
    EXPECT_EQ(one->live.slots.current, 1);
    EXPECT_EQ(one->spawn.team_id, 1);
    expectPoint(agentOf(a, 1)->live.body.prev_position, one->live.body.prev_position);
}

// A b-only k_free chaingun round spawned at a.tick moving at (1000, 0, -2000) mm/s; at f = 0.5 the
// result tick is 10 ms before b.tick.
ProjectileState bOnlyRound(std::uint64_t id) {
    ProjectileState p = projectile(id, pointMm(5000, 0, 5000), speedMm(1000, 0, -2000));
    p.spawn.weapon = weapon::WeaponType::k_chaingun_m;
    p.spawn.spawn_timestamp = worldA().tick;
    p.live.prev_position = pointMm(4000, 0, 4000);
    return p;
}

WorldState worldBWith(ProjectileState const& extra) {
    WorldState b = worldB();
    b.projectiles.push_back(extra);
    return b;
}

TEST(InterpolateWorldTest, AFreeRoundOnlyInBShowsExtrapolatedBackAlongItsVelocity) {
    WorldState const mid = interpolateWorld(worldA(), worldBWith(bOnlyRound(10)), 0.5);
    ProjectileState const* ten = projectileOf(mid, 10);
    ASSERT_NE(ten, nullptr);
    expectPoint(pointMm(4990, 0, 5020), ten->live.position);
    expectPoint(ten->live.position, ten->live.prev_position);
    EXPECT_QUANTITY_EQ(ExactSpeed{1000 * (mm / s)}, ten->live.velocity.x);
}

TEST(InterpolateWorldTest, ARoundOnlyInBShowsFromItsSpawnTickOn) {
    WorldState const a = worldA();
    ProjectileState at_result = bOnlyRound(10);
    at_result.spawn.spawn_timestamp = tickFromNanos(1'010'000'000);
    EXPECT_NE(projectileOf(interpolateWorld(a, worldBWith(at_result), 0.5), 10), nullptr);
    ProjectileState one_tick_later = bOnlyRound(10);
    one_tick_later.spawn.spawn_timestamp = tickFromNanos(1'020'000'000);
    EXPECT_EQ(projectileOf(interpolateWorld(a, worldBWith(one_tick_later), 0.5), 10), nullptr);
}

TEST(InterpolateWorldTest, ABeamOrNonFreeRoundOnlyInBStaysAbsent) {
    ProjectileState beam = bOnlyRound(10);
    beam.spawn.weapon = weapon::WeaponType::k_railgun;
    EXPECT_EQ(projectileOf(interpolateWorld(worldA(), worldBWith(beam), 0.5), 10), nullptr);
    ProjectileState stuck = bOnlyRound(10);
    stuck.live.motion = ProjectileMotion::k_stuck;
    EXPECT_EQ(projectileOf(interpolateWorld(worldA(), worldBWith(stuck), 0.5), 10), nullptr);
}

TEST(InterpolateWorldTest, NoRoundOnlyInBShowsAcrossATickReset) {
    WorldState b = worldBWith(bOnlyRound(10));
    b.tick = tickFromNanos(10'000'000);
    b.projectiles.back().spawn.spawn_timestamp = tickFromNanos(0);
    EXPECT_EQ(projectileOf(interpolateWorld(worldA(), b, 0.5), 10), nullptr);
}

TEST(InterpolateWorldTest, TheEndFractionsStillReturnTheEndWorldsWithABOnlyRound) {
    WorldState const a = worldA();
    WorldState const b = worldBWith(bOnlyRound(10));
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, 0.0), k_sections),
              serializeWorldState(a, k_sections));
    EXPECT_EQ(serializeWorldState(interpolateWorld(a, b, 1.0), k_sections),
              serializeWorldState(b, k_sections));
}

TEST(InterpolateWorldTest, ShownBOnlyRoundsFollowAsProjectilesInBsOrder) {
    WorldState b = worldB();
    b.projectiles.push_back(bOnlyRound(12));
    b.projectiles.push_back(bOnlyRound(11));
    WorldState const mid = interpolateWorld(worldA(), b, 0.5);
    ASSERT_EQ(mid.projectiles.size(), 4u);
    EXPECT_EQ(mid.projectiles[0].spawn.id, 7u);
    EXPECT_EQ(mid.projectiles[1].spawn.id, 8u);
    EXPECT_EQ(mid.projectiles[2].spawn.id, 12u);
    EXPECT_EQ(mid.projectiles[3].spawn.id, 11u);
}

}  // namespace
}  // namespace unbound::replay
