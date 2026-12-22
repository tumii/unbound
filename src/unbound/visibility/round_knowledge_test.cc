/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/visibility/round_knowledge.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::visibility {
namespace {

// The side is team 1; its teammate (agent 0) stands at the origin, the enemy (agent 1, team 2)
// far outside every sphere. Positions are placed by the agent sphere's own sparse range.
constexpr KnowledgeSide k_side{1, 0};
constexpr std::uint64_t k_mate = 0;
constexpr std::uint64_t k_enemy = 1;
TickPoint const k_t0 = tickFromNanos(10'000'000'000);
double const k_r = k_agent_detection.sparse_range.numerical_value_in(mm);
// The height of a light suit's capsule centre over its feet: the sphere centre's height.
double const k_cz = suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;

Vec3Point<ExactLength> pointAt(double x_mm, double y_mm, double z_mm) {
    return Vec3Point<ExactLength>{std::llround(x_mm) * mm, std::llround(y_mm) * mm,
                                  std::llround(z_mm) * mm};
}

// A point at the teammate's sphere-centre height, `x` along +x from it.
Vec3Point<ExactLength> level(double x_mm, double y_mm = 0.0) { return pointAt(x_mm, y_mm, k_cz); }

PlayerState agentAt(std::uint64_t id, std::uint8_t team, double x_mm, double y_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = pointAt(x_mm, y_mm, 0.0);
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

ProjectileState roundOf(std::uint64_t id, std::uint64_t owner, std::uint8_t team,
                        Vec3Point<ExactLength> origin, Vec3Point<ExactLength> position) {
    ProjectileState round;
    round.spawn.id = id;
    round.spawn.owner = owner;
    round.spawn.owner_team = team;
    round.spawn.origin = origin;
    round.live.position = position;
    round.live.prev_position = position;
    return round;
}

DeployableState deployableOf(std::uint64_t id, DeployableKind kind, std::uint64_t owner,
                             std::uint8_t team, Vec3Point<ExactLength> center) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.kind = kind;
    d.spawn.owner = owner;
    d.spawn.team_id = team;
    d.live.center = center;
    return d;
}

ExplosionEvent blastOf(std::uint64_t projectile_id, std::uint64_t owner,
                       Vec3Point<ExactLength> position, TickPoint tick) {
    ExplosionEvent e;
    e.tick = tick;
    e.owner = owner;
    e.projectile_id = projectile_id;
    e.position = position;
    return e;
}

ObjectKnowledge const* entryIn(std::vector<ObjectKnowledge> const& entries, std::uint64_t id) {
    auto const it = std::ranges::find(entries, id, &ObjectKnowledge::id);
    return it == entries.end() ? nullptr : &*it;
}

// A world with the teammate at the origin and the enemy far out, the side's agent knowledge
// (empty: the enemy has no quarters) and the round knowledge stepped so far.
struct Scene {
    GameMap map = flatFloor();
    WorldState world;
    TeamKnowledge agents;
    RoundKnowledge knowledge;
    Scene() {
        world.tick = k_t0;
        world.agents = {agentAt(k_mate, 1, 0, 0), agentAt(k_enemy, 2, 20.0 * k_r, 0)};
        agents.side = k_side;
        agents.updated_at = k_t0;
        knowledge.side = k_side;
        knowledge.updated_at = k_t0;
    }
    // Steps the agent knowledge for the current world (so sphere floors count).
    void stepAgents() { agents = stepKnowledge(agents, world, map); }
    RoundKnowledge const& step(std::span<ExplosionEvent const> blasts = {}) {
        knowledge = stepRoundKnowledge(knowledge, world, agents, blasts);
        return knowledge;
    }
    void advance(NanosecondI64 dt) { world.tick = world.tick + dt; }
};

// Vec3Point has no operator==: compare by components.
bool samePoint(Vec3Point<ExactLength> const& a, Vec3Point<ExactLength> const& b) {
    return a.x == b.x && a.y == b.y && a.z == b.z;
}

std::vector<std::uint64_t> idsOf(std::vector<ObjectKnowledge> const& entries) {
    std::vector<std::uint64_t> ids;
    for (ObjectKnowledge const& e : entries) ids.push_back(e.id);
    return ids;
}

// --- result frame ---

TEST(StepRoundKnowledgeTest, TheResultCarriesTheAgentsSideAndTheWorldTick) {
    Scene scene;
    scene.advance(std::int64_t{1'000} * ns);
    RoundKnowledge const& k = scene.step();
    EXPECT_EQ(k.side, k_side);
    EXPECT_EQ(k.updated_at, scene.world.tick);
}

// --- own round ---

TEST(StepRoundKnowledgeTest, AnOwnRoundIsANonSubjectAndKnown) {
    Scene scene;
    scene.world.projectiles = {roundOf(10, k_mate, 1, level(30.0 * k_r), level(40.0 * k_r))};
    RoundKnowledge const& k = scene.step();
    ObjectKnowledge const* entry = entryIn(k.rounds, 10);
    ASSERT_NE(entry, nullptr);
    EXPECT_FALSE(entry->subject);
    EXPECT_TRUE(entry->known);
    EXPECT_EQ(entry->owner, k_mate);
    EXPECT_EQ(entry->team_id, 1);
    EXPECT_TRUE(samePoint(entry->last_position, level(40.0 * k_r)));
    EXPECT_EQ(entry->last_seen, scene.world.tick);
    EXPECT_TRUE(roundShown(k, scene.world.projectiles[0]));
}

// --- enemy round through its owner ---

TEST(StepRoundKnowledgeTest, AnEnemyRoundWhoseOwnerHasQuartersIsKnown) {
    Scene scene;
    scene.world.agents[1] = agentAt(k_enemy, 2, k_r / 2.0, 0);
    scene.stepAgents();
    ASSERT_GE(infoFor(scene.agents, scene.world.agents[1])->quarters, 1);
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(30.0 * k_r), level(40.0 * k_r))};
    RoundKnowledge const& k = scene.step();
    ASSERT_NE(entryIn(k.rounds, 10), nullptr);
    EXPECT_TRUE(entryIn(k.rounds, 10)->subject);
    EXPECT_TRUE(entryIn(k.rounds, 10)->known);
    EXPECT_TRUE(roundShown(k, scene.world.projectiles[0]));
}

TEST(StepRoundKnowledgeTest, AnEnemyRoundOutsideEverySphereWithAnUnknownOwnerIsNotKnown) {
    Scene scene;
    scene.stepAgents();
    ASSERT_EQ(infoFor(scene.agents, scene.world.agents[1])->quarters, 0);
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(30.0 * k_r), level(40.0 * k_r))};
    RoundKnowledge const& k = scene.step();
    ASSERT_NE(entryIn(k.rounds, 10), nullptr);
    EXPECT_TRUE(entryIn(k.rounds, 10)->subject);
    EXPECT_FALSE(entryIn(k.rounds, 10)->known);
    EXPECT_FALSE(roundShown(k, scene.world.projectiles[0]));
}

TEST(StepRoundKnowledgeTest, AnEnemyRoundOfADeadOwnerWithQuartersIsNotKnownThroughIt) {
    Scene scene;
    scene.world.agents[1] = agentAt(k_enemy, 2, k_r / 2.0, 0);
    scene.stepAgents();
    scene.world.agents[1].live.vitals.armor = 0;
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(30.0 * k_r), level(40.0 * k_r))};
    EXPECT_FALSE(entryIn(scene.step().rounds, 10)->known);
}

// --- enemy round entering a sphere ---

TEST(StepRoundKnowledgeTest, AnEnemyRoundEnteringASphereIsKnownFromThenOnAndStaysKnown) {
    Scene scene;
    ProjectileState round = roundOf(10, k_enemy, 2, level(4.0 * k_r), level(3.0 * k_r));
    scene.world.projectiles = {round};
    EXPECT_FALSE(roundShown(scene.step(), round)) << "outside";

    scene.advance(k_knowledge_period);
    round.live.position = level(k_r / 2.0);
    scene.world.projectiles = {round};
    EXPECT_TRUE(roundShown(scene.step(), round)) << "inside";

    scene.advance(k_knowledge_period);
    round.live.position = level(k_r / 2.0, 5.0 * k_r);
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    EXPECT_TRUE(roundShown(k, round)) << "outside again: sticky";
    EXPECT_TRUE(samePoint(entryIn(k.rounds, 10)->last_position, round.live.position));
}

// --- crossing between calls ---

TEST(StepRoundKnowledgeTest, ARoundCrossingASphereBetweenTwoCallsIsKnown) {
    Scene scene;
    ProjectileState round =
        roundOf(10, k_enemy, 2, level(-3.0 * k_r, k_r / 2.0), level(-2.0 * k_r, k_r / 2.0));
    scene.world.projectiles = {round};
    ASSERT_FALSE(roundShown(scene.step(), round));

    scene.advance(k_knowledge_period);
    round.live.position = level(2.0 * k_r, k_r / 2.0);
    scene.world.projectiles = {round};
    EXPECT_TRUE(roundShown(scene.step(), round));
}

TEST(StepRoundKnowledgeTest, ARoundPassingBesideASphereBetweenTwoCallsIsNotKnown) {
    Scene scene;
    ProjectileState round =
        roundOf(10, k_enemy, 2, level(-3.0 * k_r, 2.0 * k_r), level(-2.0 * k_r, 2.0 * k_r));
    scene.world.projectiles = {round};
    ASSERT_FALSE(roundShown(scene.step(), round));
    scene.advance(k_knowledge_period);
    round.live.position = level(2.0 * k_r, 2.0 * k_r);
    scene.world.projectiles = {round};
    EXPECT_FALSE(roundShown(scene.step(), round));
}

// --- first sight from the origin ---

TEST(StepRoundKnowledgeTest, ARoundFirstSeenOutsideButFiredFromInsideASphereIsKnown) {
    Scene scene;
    ProjectileState const round = roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r));
    scene.world.projectiles = {round};
    EXPECT_TRUE(roundShown(scene.step(), round));
}

TEST(StepRoundKnowledgeTest, ABeamFromInsideASphereToFarAwayIsKnown) {
    Scene scene;
    ProjectileState const beam =
        roundOf(10, k_enemy, 2, level(0.0, k_r / 2.0), level(50.0 * k_r, k_r / 2.0));
    scene.world.projectiles = {beam};
    EXPECT_TRUE(roundShown(scene.step(), beam));
}

TEST(StepRoundKnowledgeTest, ARoundFiredAndFirstSeenOutsideEverySphereIsNotKnown) {
    Scene scene;
    ProjectileState const round =
        roundOf(10, k_enemy, 2, level(5.0 * k_r, k_r), level(3.0 * k_r, k_r * 2.0));
    scene.world.projectiles = {round};
    EXPECT_FALSE(roundShown(scene.step(), round));
}

// --- turret rounds ---

TEST(StepRoundKnowledgeTest, AKnownTurretsRoundIsKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_protector_turret, k_enemy, 2, level(k_r / 2.0))};
    ProjectileState const round =
        roundOf(deployableProjectileId(7, 3), k_enemy, 2, level(10.0 * k_r), level(12.0 * k_r));
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    ASSERT_TRUE(deployableShown(k, scene.world.deployables[0]));
    EXPECT_TRUE(roundShown(k, round));
}

TEST(StepRoundKnowledgeTest, AnUnknownTurretsRoundIsNotKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_protector_turret, k_enemy, 2, level(8.0 * k_r))};
    ProjectileState const round =
        roundOf(deployableProjectileId(7, 3), k_enemy, 2, level(10.0 * k_r), level(12.0 * k_r));
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    ASSERT_FALSE(deployableShown(k, scene.world.deployables[0]));
    EXPECT_FALSE(roundShown(k, round));
}

// --- deployables ---

TEST(StepRoundKnowledgeTest, AnEnemyMineInsideASphereIsKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(k_r / 2.0, 0.0, 0.0))};
    RoundKnowledge const& k = scene.step();
    ObjectKnowledge const* entry = entryIn(k.deployables, 7);
    ASSERT_NE(entry, nullptr);
    EXPECT_TRUE(entry->subject);
    EXPECT_TRUE(entry->known);
    EXPECT_TRUE(samePoint(entry->last_position, scene.world.deployables[0].live.center));
    EXPECT_TRUE(deployableShown(k, scene.world.deployables[0]));
}

TEST(StepRoundKnowledgeTest, AnEnemyMineOutsideWithAnUnknownOwnerIsNotKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(3.0 * k_r, 0.0, 0.0))};
    RoundKnowledge const& k = scene.step();
    ASSERT_NE(entryIn(k.deployables, 7), nullptr);
    EXPECT_FALSE(entryIn(k.deployables, 7)->known);
    EXPECT_FALSE(deployableShown(k, scene.world.deployables[0]));
}

TEST(StepRoundKnowledgeTest, AKnownMineStaysKnownAfterTheTeammateLeaves) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(k_r / 2.0, 0.0, 0.0))};
    ASSERT_TRUE(deployableShown(scene.step(), scene.world.deployables[0]));
    scene.advance(k_knowledge_period);
    scene.world.agents[0] = agentAt(k_mate, 1, -10.0 * k_r, 0);
    EXPECT_TRUE(deployableShown(scene.step(), scene.world.deployables[0]));
}

// --- an id given out again, an owner that changes ---

// Whether the enemy mine `next`, which has the id of `first`, is known one step after `first` was.
bool knownAfter(DeployableState const& first, DeployableState const& next) {
    Scene scene;
    scene.world.deployables = {first};
    EXPECT_TRUE(deployableShown(scene.step(), first)) << "test setup: the first one is known";
    scene.advance(k_knowledge_period);
    scene.world.deployables = {next};
    ObjectKnowledge const* const entry = entryIn(scene.step().deployables, next.spawn.id);
    if (entry == nullptr) {
        ADD_FAILURE() << "no entry for the deployable";
        return false;
    }
    EXPECT_EQ(entry->owner, next.spawn.owner);
    EXPECT_EQ(entry->team_id, next.spawn.team_id);
    EXPECT_TRUE(entry->subject);
    return entry->known;
}

DeployableState mineAt(double x_mm, std::uint64_t owner, std::uint8_t team) {
    return deployableOf(7, DeployableKind::k_mine, owner, team, pointAt(x_mm, 0.0, 0.0));
}

TEST(StepRoundKnowledgeTest, AnEnemyMineWithTheIdOfAnOwnOneIsKnownOnlyInsideASphere) {
    DeployableState const own = mineAt(k_r / 2.0, k_mate, 1);
    EXPECT_FALSE(knownAfter(own, mineAt(3.0 * k_r, k_enemy, 2)));
    EXPECT_TRUE(knownAfter(own, mineAt(k_r / 2.0, k_enemy, 2)));
}

TEST(StepRoundKnowledgeTest, AMineTakesOverAKnownOnesIdOnlyWithItsOwnerAndTeam) {
    DeployableState const known = mineAt(k_r / 2.0, k_enemy, 2);
    EXPECT_FALSE(knownAfter(known, mineAt(3.0 * k_r, 99, 2))) << "another owner";
    EXPECT_FALSE(knownAfter(known, mineAt(3.0 * k_r, k_enemy, 3))) << "another team";
    EXPECT_TRUE(knownAfter(known, mineAt(3.0 * k_r, k_enemy, 2))) << "the same owner and team";
}

TEST(StepRoundKnowledgeTest, AKnownRoundThatChangesItsOwnerStaysKnown) {
    Scene scene;
    ProjectileState round = roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r));
    scene.world.projectiles = {round};
    ASSERT_TRUE(roundShown(scene.step(), round));
    scene.advance(k_knowledge_period);
    round.spawn.owner = 99;
    round.live.position = level(4.0 * k_r);
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    ASSERT_NE(entryIn(k.rounds, 10), nullptr);
    EXPECT_EQ(entryIn(k.rounds, 10)->owner, 99u);
    EXPECT_TRUE(roundShown(k, round));
}

TEST(StepRoundKnowledgeTest, AnOwnDeployableIsShown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_mate, 1, pointAt(30.0 * k_r, 0.0, 0.0))};
    RoundKnowledge const& k = scene.step();
    EXPECT_TRUE(deployableShown(k, scene.world.deployables[0]));
    ASSERT_NE(entryIn(k.deployables, 7), nullptr);
    EXPECT_FALSE(entryIn(k.deployables, 7)->subject);
    EXPECT_TRUE(entryIn(k.deployables, 7)->known);
}

// --- retention ---

TEST(StepRoundKnowledgeTest, AGoneRoundIsKeptUnchangedUntilTheRetentionThenDropped) {
    Scene scene;
    ProjectileState const round = roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r));
    scene.world.projectiles = {round};
    ObjectKnowledge const seen = *entryIn(scene.step().rounds, 10);
    ASSERT_TRUE(seen.known);
    EndedRound ended;
    ended.id = 10;
    ended.owner = k_enemy;
    ended.owner_team = 2;

    scene.world.projectiles.clear();
    scene.world.tick = seen.last_seen + (k_round_knowledge_retention - std::int64_t{1} * ns);
    RoundKnowledge const& kept = scene.step();
    ASSERT_NE(entryIn(kept.rounds, 10), nullptr);
    EXPECT_EQ((*entryIn(kept.rounds, 10)), seen);
    EXPECT_TRUE(endedRoundShown(kept, ended));

    scene.world.tick = seen.last_seen + k_round_knowledge_retention;
    RoundKnowledge const& dropped = scene.step();
    EXPECT_EQ(entryIn(dropped.rounds, 10), nullptr);
    EXPECT_FALSE(endedRoundShown(dropped, ended));
}

TEST(StepRoundKnowledgeTest, AGoneDeployableIsKeptUntilTheRetentionThenDropped) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(k_r / 2.0, 0.0, 0.0))};
    ObjectKnowledge const seen = *entryIn(scene.step().deployables, 7);
    scene.world.deployables.clear();
    scene.world.tick = seen.last_seen + (k_round_knowledge_retention - std::int64_t{1} * ns);
    ASSERT_NE(entryIn(scene.step().deployables, 7), nullptr);
    EXPECT_EQ((*entryIn(scene.knowledge.deployables, 7)), seen);
    scene.world.tick = seen.last_seen + k_round_knowledge_retention;
    EXPECT_EQ(entryIn(scene.step().deployables, 7), nullptr);
}

// --- explosions ---

TEST(StepRoundKnowledgeTest, AnExplosionOfAKnownRoundIsKnown) {
    Scene scene;
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r))};
    std::vector<ExplosionEvent> const blasts = {
        blastOf(10, k_enemy, level(30.0 * k_r), scene.world.tick)};
    RoundKnowledge const& k = scene.step(blasts);
    ASSERT_NE(entryIn(k.explosions, 10), nullptr);
    EXPECT_TRUE(entryIn(k.explosions, 10)->subject);
    EXPECT_TRUE(explosionShown(k, 10));
    EXPECT_TRUE(samePoint(entryIn(k.explosions, 10)->last_position, level(30.0 * k_r)));
}

TEST(StepRoundKnowledgeTest, AnExplosionOfAKnownRoundGoneFromTheWorldIsKnown) {
    Scene scene;
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r))};
    (void)scene.step();
    scene.advance(k_knowledge_period);
    scene.world.projectiles.clear();
    std::vector<ExplosionEvent> const blasts = {
        blastOf(10, k_enemy, level(30.0 * k_r), scene.world.tick)};
    EXPECT_TRUE(explosionShown(scene.step(blasts), 10)) << "linked through the kept entry";
}

TEST(StepRoundKnowledgeTest, AnExplosionOfAnUnknownRoundOutsideWithAnUnknownOwnerIsNotKnown) {
    Scene scene;
    scene.world.projectiles = {roundOf(10, k_enemy, 2, level(30.0 * k_r), level(40.0 * k_r))};
    std::vector<ExplosionEvent> const blasts = {
        blastOf(10, k_enemy, level(40.0 * k_r), scene.world.tick)};
    RoundKnowledge const& k = scene.step(blasts);
    ASSERT_NE(entryIn(k.explosions, 10), nullptr);
    EXPECT_FALSE(explosionShown(k, 10));
}

TEST(StepRoundKnowledgeTest, AMineBlastOfAKnownMineIsKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(k_r / 2.0, 0.0, 0.0))};
    std::uint64_t const blast_id = deployableProjectileId(7, 0);
    std::vector<ExplosionEvent> const blasts = {
        blastOf(blast_id, k_enemy, level(30.0 * k_r), scene.world.tick)};
    EXPECT_TRUE(explosionShown(scene.step(blasts), blast_id));
}

TEST(StepRoundKnowledgeTest, AMineBlastOfAKnownMineGoneFromTheWorldIsKnown) {
    Scene scene;
    scene.world.deployables = {
        deployableOf(7, DeployableKind::k_mine, k_enemy, 2, pointAt(k_r / 2.0, 0.0, 0.0))};
    ASSERT_TRUE(deployableShown(scene.step(), scene.world.deployables[0]));
    scene.advance(k_knowledge_period);
    scene.world.deployables.clear();
    std::uint64_t const blast_id = deployableProjectileId(7, 0);
    std::vector<ExplosionEvent> const blasts = {
        blastOf(blast_id, k_enemy, level(30.0 * k_r), scene.world.tick)};
    EXPECT_TRUE(explosionShown(scene.step(blasts), blast_id)) << "linked through the kept entry";
}

TEST(StepRoundKnowledgeTest, AnUnlinkedExplosionOfALivingTeammateIsAKnownNonSubject) {
    Scene scene;
    std::vector<ExplosionEvent> const blasts = {
        blastOf(55, k_mate, level(30.0 * k_r), scene.world.tick)};
    RoundKnowledge const& k = scene.step(blasts);
    ASSERT_NE(entryIn(k.explosions, 55), nullptr);
    EXPECT_FALSE(entryIn(k.explosions, 55)->subject);
    EXPECT_EQ(entryIn(k.explosions, 55)->team_id, 1);
    EXPECT_TRUE(explosionShown(k, 55));
}

TEST(StepRoundKnowledgeTest, AnUnlinkedExplosionOfAnAbsentOwnerIsKnownOnlyInsideASphere) {
    Scene inside;
    std::vector<ExplosionEvent> const in_blasts = {
        blastOf(55, 99, level(k_r / 2.0), inside.world.tick)};
    RoundKnowledge const& k_in = inside.step(in_blasts);
    ASSERT_NE(entryIn(k_in.explosions, 55), nullptr);
    EXPECT_TRUE(entryIn(k_in.explosions, 55)->subject);
    EXPECT_TRUE(explosionShown(k_in, 55));

    Scene outside;
    std::vector<ExplosionEvent> const out_blasts = {
        blastOf(55, 99, level(3.0 * k_r), outside.world.tick)};
    EXPECT_FALSE(explosionShown(outside.step(out_blasts), 55));
}

TEST(StepRoundKnowledgeTest, AnExplosionWithoutAnEntryIsNotShown) {
    Scene scene;
    EXPECT_FALSE(explosionShown(scene.step(), 55));
}

TEST(StepRoundKnowledgeTest, AnExplosionEntryIsKeptUntilTheRetentionThenDropped) {
    Scene scene;
    TickPoint const blast_tick = scene.world.tick;
    std::vector<ExplosionEvent> const blasts = {blastOf(55, k_mate, level(30.0 * k_r), blast_tick)};
    ObjectKnowledge const seen = *entryIn(scene.step(blasts).explosions, 55);
    scene.world.tick = blast_tick + (k_round_knowledge_retention - std::int64_t{1} * ns);
    ASSERT_NE(entryIn(scene.step().explosions, 55), nullptr);
    EXPECT_EQ((*entryIn(scene.knowledge.explosions, 55)), seen);
    scene.world.tick = blast_tick + k_round_knowledge_retention;
    EXPECT_EQ(entryIn(scene.step().explosions, 55), nullptr);
}

TEST(StepRoundKnowledgeTest, OfSeveralEventsWithOneIdTheLastGivesTheEntry) {
    Scene scene;
    std::vector<ExplosionEvent> const blasts = {
        blastOf(55, 99, level(k_r / 2.0), scene.world.tick),
        blastOf(55, 99, level(3.0 * k_r), scene.world.tick)};
    RoundKnowledge const& k = scene.step(blasts);
    EXPECT_EQ(std::ranges::count(idsOf(k.explosions), 55u), 1);
    EXPECT_TRUE(samePoint(entryIn(k.explosions, 55)->last_position, level(3.0 * k_r)));
    EXPECT_FALSE(explosionShown(k, 55));
}

// --- start over ---

TEST(StepRoundKnowledgeTest, AnotherSideInPrevStartsOver) {
    Scene scene;
    ProjectileState round = roundOf(10, k_enemy, 2, level(k_r / 2.0), level(k_r / 2.0));
    scene.world.projectiles = {round};
    ASSERT_TRUE(roundShown(scene.step(), round));

    KnowledgeSide const other{1, 5};
    scene.agents = TeamKnowledge{};
    scene.agents.side = other;
    scene.agents.updated_at = scene.world.tick;
    scene.advance(k_knowledge_period);
    round.live.position = level(3.0 * k_r, 3.0 * k_r);
    round.spawn.origin = round.live.position;
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    EXPECT_EQ(k.side, other);
    EXPECT_FALSE(roundShown(k, round));
}

TEST(StepRoundKnowledgeTest, AnEarlierTickThanPrevStartsOver) {
    Scene scene;
    ProjectileState round = roundOf(10, k_enemy, 2, level(k_r / 2.0), level(k_r / 2.0));
    scene.world.projectiles = {round};
    ASSERT_TRUE(roundShown(scene.step(), round));

    scene.world.tick = k_t0 - k_knowledge_period;
    round.live.position = level(3.0 * k_r, 3.0 * k_r);
    round.spawn.origin = round.live.position;
    scene.world.projectiles = {round};
    RoundKnowledge const& k = scene.step();
    EXPECT_EQ(k.updated_at, scene.world.tick);
    EXPECT_FALSE(roundShown(k, round));
}

// --- order ---

TEST(StepRoundKnowledgeTest, EveryVectorIsSortedByIdForUnsortedWorlds) {
    Scene scene;
    scene.world.projectiles = {roundOf(30, k_enemy, 2, level(5.0 * k_r), level(5.0 * k_r)),
                               roundOf(10, k_mate, 1, level(5.0 * k_r), level(5.0 * k_r)),
                               roundOf(20, k_enemy, 2, level(0.0), level(0.0))};
    scene.world.deployables = {
        deployableOf(9, DeployableKind::k_mine, k_enemy, 2, pointAt(5.0 * k_r, 0.0, 0.0)),
        deployableOf(3, DeployableKind::k_box, k_mate, 1, pointAt(5.0 * k_r, 0.0, 0.0))};
    std::vector<ExplosionEvent> const blasts = {blastOf(50, 99, level(0.0), scene.world.tick),
                                                blastOf(40, k_mate, level(0.0), scene.world.tick)};
    RoundKnowledge const& k = scene.step(blasts);
    EXPECT_EQ(idsOf(k.rounds), (std::vector<std::uint64_t>{10, 20, 30}));
    EXPECT_EQ(idsOf(k.deployables), (std::vector<std::uint64_t>{3, 9}));
    EXPECT_EQ(idsOf(k.explosions), (std::vector<std::uint64_t>{40, 50}));
}

TEST(StepRoundKnowledgeTest, EqualInputsGiveEqualOutputs) {
    Scene a;
    a.world.projectiles = {roundOf(10, k_enemy, 2, level(k_r / 2.0), level(3.0 * k_r))};
    Scene b = a;
    EXPECT_EQ(a.step(), b.step());
}

}  // namespace
}  // namespace unbound::visibility
