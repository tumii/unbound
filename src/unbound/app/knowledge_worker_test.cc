/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/knowledge_worker.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/visibility/knowledge.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/profile/profile_data.hpp"
#include "unbound/profile/thread_profile.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/knowledge.hpp"
#include "unbound/state/world.hpp"

// KnowledgeWorker's contract: collected knowledge equals a KnowledgeTracker updated with the same
// submitted (world, side) pairs; a reset epoch is never picked up; knowledgeFor falls back to an
// empty knowledge; one profile frame with one `knowledge.step` scope per step. Every test waits
// idle before it observes, so nothing depends on thread timing.
namespace unbound::app {
namespace {

constexpr KnowledgeSide k_team_one{1, 0};
constexpr KnowledgeSide k_team_two{2, 1};
TickPoint const k_t0 = tickFromNanos(5'000'000'000);

PlayerState agentAt(std::uint64_t id, std::uint8_t team, std::int64_t x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.team_id = team;
    agent.spawn.suit_type = suit::SuitType::k_light;
    agent.live.vitals.energy = suit::describe(agent.spawn.suit_type).energy;
    agent.live.vitals.armor = suit::describe(agent.spawn.suit_type).armor;
    agent.live.body.position = Vec3Point<ExactLength>{x_mm * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    agent.live.body.grounded = true;
    return agent;
}

// Team 1's agent at the origin, a team 2 enemy near it and another far away.
WorldState worldAt(TickPoint tick) {
    WorldState world;
    world.tick = tick;
    world.agents = {agentAt(0, 1, 0), agentAt(1, 2, 6'000), agentAt(2, 2, 60'000)};
    return world;
}

std::shared_ptr<GameMap const> flatMap() { return std::make_shared<GameMap const>(flatFloor()); }

profile::ThreadProfileSettings settings() {
    return profile::ThreadProfileSettings{"knowledge-test", std::nullopt, 0, std::nullopt};
}

TeamKnowledge emptyKnowledge(KnowledgeSide side, TickPoint tick) {
    return TeamKnowledge{side, tick, {}, 0};
}

}  // namespace

TEST(KnowledgeWorkerTest, BeforeAnyCollectNothingIsHeldAndTheKnowledgeIsEmpty) {
    KnowledgeWorker worker(settings());
    EXPECT_EQ(worker.held(), nullptr);
    EXPECT_EQ(worker.steps(), 0u);
    EXPECT_EQ(worker.liveProfile(), nullptr);
    EXPECT_EQ(worker.knowledgeFor(k_team_one, k_t0), emptyKnowledge(k_team_one, k_t0));
    worker.collect();
    EXPECT_EQ(worker.held(), nullptr);
}

TEST(KnowledgeWorkerTest, WantsAStepAtFirstAndNotAgainWithinThePeriod) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    EXPECT_TRUE(worker.wants(k_t0, k_team_one));
    worker.submit(worldAt(k_t0), map, k_team_one);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_FALSE(worker.wants(k_t0, k_team_one));
    EXPECT_FALSE(
        worker.wants(k_t0 + (visibility::k_knowledge_period - std::int64_t{1} * ns), k_team_one));
    EXPECT_TRUE(worker.wants(k_t0 + visibility::k_knowledge_period, k_team_one));
    EXPECT_TRUE(worker.wants(k_t0, k_team_two));
}

TEST(KnowledgeWorkerTest, WantsStaysFalseFromSubmitUntilTheStepIsCollected) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    TickPoint const due = k_t0 + visibility::k_knowledge_period;
    worker.submit(worldAt(k_t0), map, k_team_one);
    EXPECT_FALSE(worker.wants(k_t0, k_team_one));
    EXPECT_FALSE(worker.wants(due, k_team_one));
    worker.waitIdle();
    EXPECT_FALSE(worker.wants(k_t0, k_team_one)) << "finished but not collected";
    EXPECT_FALSE(worker.wants(due, k_team_two)) << "finished but not collected";
    worker.collect();
    EXPECT_FALSE(worker.wants(k_t0, k_team_one)) << "collected, not due";
    EXPECT_TRUE(worker.wants(due, k_team_one)) << "collected and due";
}

TEST(KnowledgeWorkerTest, AResetReenablesWants) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    worker.submit(worldAt(k_t0), map, k_team_one);
    worker.waitIdle();
    ASSERT_FALSE(worker.wants(k_t0, k_team_one));
    worker.reset();
    EXPECT_TRUE(worker.wants(k_t0, k_team_one));
}

TEST(KnowledgeWorkerTest, CollectedKnowledgeEqualsATrackerFedTheSameWorlds) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    visibility::KnowledgeTracker direct;
    int submitted = 0;
    for (int frame = 0; frame < 40; ++frame) {
        SCOPED_TRACE(frame);
        TickPoint const tick = k_t0 + visibility::k_knowledge_period * frame / 3;
        worker.collect();
        if (!worker.wants(tick, k_team_one)) {
            continue;
        }
        WorldState const world = worldAt(tick);
        worker.submit(world, map, k_team_one);
        TeamKnowledge const expected = direct.update(world, *map, k_team_one);
        ++submitted;
        worker.waitIdle();
        worker.collect();
        ASSERT_NE(worker.held(), nullptr);
        EXPECT_EQ(*worker.held(), expected);
        EXPECT_EQ(worker.knowledgeFor(k_team_one, tick), expected);
        EXPECT_EQ(worker.steps(), direct.steps());
    }
    EXPECT_GT(submitted, 1);
    // The near enemy was seen, so the comparison covered knowledge that changes between steps.
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_FALSE(worker.held()->agents.empty());
}

TEST(KnowledgeWorkerTest, AResetDropsTheOlderEpochAndTheNextStepStartsOver) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    for (int s = 0; s < 4; ++s) {
        worker.submit(worldAt(k_t0 + visibility::k_knowledge_period * s), map, k_team_one);
        worker.waitIdle();
    }
    worker.collect();
    std::uint64_t const steps_before = worker.steps();
    ASSERT_GT(steps_before, 0u);

    // A step submitted before the reset finishes after it: never picked up.
    worker.submit(worldAt(k_t0 + visibility::k_knowledge_period * 5), map, k_team_one);
    worker.reset();
    EXPECT_EQ(worker.held(), nullptr);
    worker.waitIdle();
    worker.collect();
    EXPECT_EQ(worker.held(), nullptr);
    EXPECT_GE(worker.steps(), steps_before);  // reset keeps the count

    WorldState const later = worldAt(k_t0 + visibility::k_knowledge_period * 9);
    worker.submit(later, map, k_team_one);
    worker.waitIdle();
    worker.collect();
    visibility::KnowledgeTracker fresh;
    TeamKnowledge const expected = fresh.update(later, *map, k_team_one);
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_EQ(*worker.held(), expected);
}

TEST(KnowledgeWorkerTest, ASideChangeShowsEmptyKnowledgeUntilItsOwnStepIsCollected) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    worker.submit(worldAt(k_t0), map, k_team_one);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_EQ(worker.knowledgeFor(k_team_two, k_t0), emptyKnowledge(k_team_two, k_t0));

    EXPECT_TRUE(worker.wants(k_t0, k_team_two));
    WorldState const world = worldAt(k_t0);
    worker.submit(world, map, k_team_two);
    worker.waitIdle();
    worker.collect();
    visibility::KnowledgeTracker direct;
    (void)direct.update(world, *map, k_team_one);
    TeamKnowledge const expected = direct.update(world, *map, k_team_two);
    EXPECT_EQ(worker.knowledgeFor(k_team_two, k_t0), expected);
    EXPECT_EQ(worker.knowledgeFor(k_team_one, k_t0), emptyKnowledge(k_team_one, k_t0));
}

TEST(KnowledgeWorkerTest, KnowledgeNewerThanTheShownTickIsNotShown) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    TickPoint const later = k_t0 + visibility::k_knowledge_period * 2;
    worker.submit(worldAt(later), map, k_team_one);
    worker.waitIdle();
    worker.collect();
    ASSERT_NE(worker.held(), nullptr);
    EXPECT_EQ(worker.knowledgeFor(k_team_one, k_t0), emptyKnowledge(k_team_one, k_t0));
    EXPECT_EQ(worker.knowledgeFor(k_team_one, later), *worker.held());
}

TEST(KnowledgeWorkerTest, EachStepIsOneProfiledFrameWithOneKnowledgeStepScope) {
    std::shared_ptr<GameMap const> const map = flatMap();
    KnowledgeWorker worker(settings());
    for (int s = 0; s < 3; ++s) {
        worker.submit(worldAt(k_t0 + visibility::k_knowledge_period * s), map, k_team_one);
        worker.waitIdle();
        worker.collect();
        EXPECT_NE(worker.liveProfile(), nullptr);
    }
    profile::ThreadCapture const capture = worker.capture();
    EXPECT_EQ(capture.thread_name, settings().thread_name);
    EXPECT_EQ(capture.frames.size(), worker.steps());
    EXPECT_EQ(worker.steps(), 3u);
    for (profile::FrameRecord const& frame : capture.frames) {
        int depth_zero = 0;
        for (profile::ScopeEvent const& scope : frame.scopes) {
            if (scope.depth == 0) {
                ++depth_zero;
                EXPECT_EQ(scope.name, "knowledge.step");
            }
        }
        EXPECT_EQ(depth_zero, 1);
    }
}

}  // namespace unbound::app
