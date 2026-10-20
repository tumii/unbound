#include <gtest/gtest.h>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::visibility {
namespace {

constexpr int k_pairs = 8;
constexpr double k_distance_mm = 240'000.0;  // close to the vision range: rays run long
constexpr double k_spacing_mm = 5000.0;
constexpr int k_steps = 100;
constexpr double k_bound_ms = 2.0;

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
    return agent;  // view yaw 0: looking along +x, at the enemies
}

// A wall-clock probe, not a correctness test: the knowledge update's documented cost bound.
// Eight sensors face eight enemies about 240 m away on a flat floor, each enemy behind a box just
// in front of it, so every vision ray marches nearly its full length before it is blocked.
// ISSUE 26-09-19-08 Make slow and flaky tests cheap and load-independent
TEST(KnowledgePerformanceTest, StepKnowledgeOverEightLongBlockedSightLinesFitsItsBound) {
    GameMap map = flatFloor();
    WorldState world;
    world.tick = tickFromNanos(10'000'000'000);
    for (int i = 0; i < k_pairs; ++i) {
        double const y = static_cast<double>(i) * k_spacing_mm;
        world.agents.push_back(agentAt(100 + static_cast<std::uint64_t>(i), 1, 0.0, y));
        world.agents.push_back(agentAt(1 + static_cast<std::uint64_t>(i), 2, k_distance_mm, y));
        StructurePrimitive box;
        box.kind = StructureKind::k_box;
        box.center_x_mm = k_distance_mm - 1500.0;
        box.center_y_mm = y;
        box.center_z_mm = 2500.0;
        box.half_x_mm = 500.0;
        box.half_y_mm = 2000.0;
        box.half_z_mm = 2500.0;
        map.structures.push_back(box);
    }
    TeamKnowledge knowledge;
    knowledge.side = KnowledgeSide{1, 100};
    knowledge.updated_at = world.tick;

    double total_ms = 0.0;
    for (int s = 0; s < k_steps; ++s) {
        world.tick = world.tick + std::int64_t{100'000'000} * ns;
        auto const begin = std::chrono::steady_clock::now();
        knowledge = stepKnowledge(knowledge, world, map);
        total_ms +=
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - begin)
                .count();
    }
    double const mean_ms = total_ms / k_steps;

    // The scene is what it claims: every enemy is a subject and stays unseen behind its box.
    ASSERT_EQ(knowledge.agents.size(), static_cast<std::size_t>(k_pairs));
    for (AgentKnowledge const& e : knowledge.agents) {
        EXPECT_FALSE(e.seen) << e.agent_id;
        EXPECT_EQ(e.gathered, 0 * ns) << e.agent_id;
    }

    std::cerr << "[KnowledgePerformanceTest] mean stepKnowledge over " << k_steps
              << " steps: " << mean_ms << " ms (bound " << k_bound_ms << " ms)\n";
    EXPECT_LT(mean_ms, k_bound_ms);
}

}  // namespace
}  // namespace unbound::visibility
