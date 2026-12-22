/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke: an enemy round flying into a teammate's sparse range over several updates, stepped the
// way the presentation steps it (stepKnowledge, then stepRoundKnowledge), on the flat map.

#include <gtest/gtest.h>

#include <cmath>
#include <cstdint>
#include <span>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/visibility/round_knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/knowledge.hpp"
#include "unbound/kinematics/round_knowledge.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/projectile.hpp"
#include "unbound/state/round_knowledge.hpp"
#include "unbound/state/world.hpp"

namespace unbound::visibility {
namespace {

double const k_r = k_agent_detection.sparse_range.numerical_value_in(mm);
double const k_cz = suit::describe(suit::SuitType::k_light).height.numerical_value_in(mm) / 2.0;

PlayerState agentAt(std::uint64_t id, std::uint8_t team, double x_mm, double y_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position =
        Vec3Point<ExactLength>{std::llround(x_mm) * mm, std::llround(y_mm) * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

Vec3Point<ExactLength> level(double x_mm) {
    return Vec3Point<ExactLength>{std::llround(x_mm) * mm, 0 * mm, std::llround(k_cz) * mm};
}

TEST(RoundKnowledgeSmokeTest, AnEnemyRoundIsShownFromItsCrossingUntilItHasBeenGoneForTheRetention) {
    GameMap const map = flatFloor();
    KnowledgeSide const side{1, 0};
    WorldState world;
    world.tick = tickFromNanos(10'000'000'000);
    // 2 vs 2: the side's agents 0 and 2 at and behind the origin, the enemies 1 and 3 far out.
    world.agents = {agentAt(0, 1, 0, 0), agentAt(1, 2, 40.0 * k_r, 0),
                    agentAt(2, 1, -10.0 * k_r, 0), agentAt(3, 2, 40.0 * k_r, 10.0 * k_r)};
    TeamKnowledge agents{side, world.tick, {}, 0};
    RoundKnowledge rounds{.side = side, .updated_at = world.tick};

    ProjectileState round;
    round.spawn.id = (std::uint64_t{1} << 32) | 1;
    round.spawn.owner = 1;
    round.spawn.owner_team = 2;
    round.spawn.origin = level(6.0 * k_r);
    round.live.position = round.spawn.origin;

    // The round flies toward agent 0 along +x at its sphere-centre height, 0.7 sparse ranges per
    // update: the segment meets the sphere at the first update ending within the range.
    bool crossed = false;
    TickPoint last_present = world.tick;
    for (int k = 1; k <= 8; ++k) {
        world.tick = world.tick + k_knowledge_period;
        double const x = 6.0 * k_r - 0.7 * k_r * k;
        round.live.position = level(x);
        world.projectiles = {round};
        agents = stepKnowledge(agents, world, map);
        rounds = stepRoundKnowledge(rounds, world, agents, std::span<ExplosionEvent const>{});
        crossed = crossed || x <= k_r;
        EXPECT_EQ(roundShown(rounds, round), crossed) << "update " << k << " at x " << x;
        last_present = world.tick;
    }
    ASSERT_TRUE(crossed);

    // The round is gone: shown while the kept entry lives, not once the retention has passed.
    world.projectiles.clear();
    while (world.tick + k_knowledge_period - last_present < k_round_knowledge_retention) {
        world.tick = world.tick + k_knowledge_period;
        agents = stepKnowledge(agents, world, map);
        rounds = stepRoundKnowledge(rounds, world, agents, std::span<ExplosionEvent const>{});
        EXPECT_TRUE(roundShown(rounds, round)) << "gone for " << toNanos(world.tick - last_present);
    }
    world.tick = last_present + k_round_knowledge_retention;
    agents = stepKnowledge(agents, world, map);
    rounds = stepRoundKnowledge(rounds, world, agents, std::span<ExplosionEvent const>{});
    EXPECT_FALSE(roundShown(rounds, round));
}

}  // namespace
}  // namespace unbound::visibility
