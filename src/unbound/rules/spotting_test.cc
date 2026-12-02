/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spotting.hpp"

#include <gtest/gtest.h>

#include <cstdint>
#include <set>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/match.hpp"
#include "unbound/state/world.hpp"

// foldSpots over hand-built steps, from spotting.hpp. Agents 1 and 3 are team 1; 2, 4, 5 and 6
// team 2. A step is 10 ms; the clock starts at 1 s.
namespace unbound {
namespace {

constexpr std::int64_t k_step_ns = 10'000'000;
constexpr std::int64_t k_start_ns = 1'000'000'000;

struct Mark {
    std::uint64_t spotter = 0;
    std::uint64_t target = 0;
};

DeployableState turret(std::uint64_t id, std::uint64_t owner, std::uint64_t marked) {
    DeployableState d;
    d.spawn.id = id;
    d.spawn.owner = owner;
    d.spawn.kind = DeployableKind::k_marker_turret;
    d.live.marked_agent = marked;
    return d;
}

struct Fold {
    SpotMemory memory;
    MatchState match;
    std::int64_t now_ns = k_start_ns;

    Fold() { match.teams = {{1, 1}, {2, 2}, {3, 1}, {4, 2}, {5, 2}, {6, 2}}; }

    // One step at `at_ns` with the given laser marks and deployables.
    std::vector<Spot> stepAt(std::int64_t at_ns, std::vector<Mark> const& lasers,
                             std::vector<DeployableState> const& turrets = {}) {
        now_ns = at_ns;
        WorldState after;
        after.tick = tickFromNanos(at_ns);
        // Descending ids, so the result's order cannot come from the vector order.
        for (std::uint64_t id = 6; id >= 1; --id) {
            PlayerState p;
            p.spawn.agent_id = id;
            for (Mark const& m : lasers) {
                if (m.spotter == id) p.live.look.laser_mark = m.target;
            }
            after.agents.push_back(p);
        }
        after.deployables = turrets;
        return foldSpots(memory, after, match);
    }
    std::vector<Spot> step(std::vector<Mark> const& lasers,
                           std::vector<DeployableState> const& turrets = {}) {
        return stepAt(now_ns + k_step_ns, lasers, turrets);
    }
};

using Spots = std::vector<Spot>;

TEST(SpottingTest, ALaserStartingOnAnEnemySpotsOnce) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 2}}), (Spots{{1, 2}}));
}

TEST(SpottingTest, AHeldLaserMarkDoesNotSpotAgain) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    for (int i = 0; i < 1000; ++i) {
        EXPECT_TRUE(f.step({{1, 2}}).empty()) << "step " << i;
    }
}

TEST(SpottingTest, ReMarkedAfterTheTargetCooldownSpotsAgain) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    EXPECT_TRUE(f.step({}).empty());
    EXPECT_EQ(f.stepAt(k_start_ns + 6'000'000'000, {{1, 2}}), (Spots{{1, 2}}));
}

TEST(SpottingTest, ReMarkedJustBeforeFiveSecondsDoesNotSpot) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    EXPECT_TRUE(f.step({}).empty());
    EXPECT_TRUE(f.stepAt(k_start_ns + 499 * k_step_ns, {{1, 2}}).empty());
}

TEST(SpottingTest, ReMarkedAtExactlyFiveSecondsSpots) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    EXPECT_TRUE(f.step({}).empty());
    EXPECT_EQ(f.stepAt(k_start_ns + 500 * k_step_ns, {{1, 2}}), (Spots{{1, 2}}));
}

TEST(SpottingTest, ASkippedMarkIsNotRetriedWhileHeld) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    EXPECT_TRUE(f.step({}).empty());
    EXPECT_TRUE(f.stepAt(k_start_ns + 499 * k_step_ns, {{1, 2}}).empty());
    for (int i = 0; i < 200; ++i) {
        EXPECT_TRUE(f.step({{1, 2}}).empty()) << "step " << i;
    }
}

TEST(SpottingTest, TwoTeammatesMarkingTheSameEnemyGiveOneSpot) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 2}}), (Spots{{1, 2}}));
    EXPECT_TRUE(f.step({{1, 2}, {3, 2}}).empty()) << "the team already heard of 2";
}

TEST(SpottingTest, TheOtherTeamHasItsOwnTargetCooldown) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 2}}), (Spots{{1, 2}}));
    EXPECT_EQ(f.step({{1, 2}, {4, 3}}), (Spots{{4, 3}}));
}

TEST(SpottingTest, OneSpotterMarkingTwoEnemiesInOneStepSpotsTheLowerIdOnly) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 4}}, {turret(100, 1, 2)}), (Spots{{1, 2}}));
    EXPECT_TRUE(f.step({{1, 4}}, {turret(100, 1, 2)}).empty())
        << "the skipped mark is not retried while held";
}

TEST(SpottingTest, ThreeEnemiesTheThirdMarkedTwoSecondsLaterSpots) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 4}}, {turret(100, 1, 2)}), (Spots{{1, 2}}));
    EXPECT_EQ(
        f.stepAt(k_start_ns + 2'000'000'000, {{1, 4}}, {turret(100, 1, 2), turret(101, 1, 5)}),
        (Spots{{1, 5}}));
}

TEST(SpottingTest, TheSameSpotterStaysSilentWithinTwoSeconds) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}), (Spots{{1, 2}}));
    EXPECT_TRUE(f.stepAt(k_start_ns + 199 * k_step_ns, {{1, 4}}).empty());
}

TEST(SpottingTest, AnOwnedMarkerTurretSpotsForItsOwner) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {}, {turret(100, 3, 6)}), (Spots{{3, 6}}));
}

TEST(SpottingTest, AWorldOwnedMarkerTurretSpotsNothing) {
    Fold f;
    EXPECT_TRUE(f.stepAt(k_start_ns, {}, {turret(100, 0, 2)}).empty());
}

TEST(SpottingTest, LaserAndTurretOfOneSpotterOnOneTargetGiveOneSpot) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 2}}, {turret(100, 1, 2)}), (Spots{{1, 2}}));
}

TEST(SpottingTest, AMarkedTeammateSpotsNothing) {
    Fold f;
    EXPECT_TRUE(f.stepAt(k_start_ns, {{1, 3}}, {turret(100, 2, 4)}).empty());
}

TEST(SpottingTest, InATeamlessMatchEveryOtherAgentIsAnEnemy) {
    Fold f;
    f.match.teams.clear();
    EXPECT_EQ(f.stepAt(k_start_ns, {{1, 3}}), (Spots{{1, 3}}));
}

TEST(SpottingTest, TheSpotsOfOneStepComeInAscendingSpotterOrder) {
    Fold f;
    EXPECT_EQ(f.stepAt(k_start_ns, {{4, 1}, {1, 2}}, {turret(100, 3, 5)}),
              (Spots{{1, 2}, {3, 5}, {4, 1}}));
}

TEST(SpottingTest, MemoryMarksHoldExactlyThisStepsMarks) {
    Fold f;
    (void)f.stepAt(k_start_ns, {{1, 2}, {4, 3}}, {turret(100, 1, 5)});
    ASSERT_EQ(f.memory.marks.count(1), 1u);
    EXPECT_EQ(f.memory.marks.at(1), (std::set<std::uint64_t>{2, 5}));
    EXPECT_EQ(f.memory.marks.at(4), (std::set<std::uint64_t>{3}));
    (void)f.step({{4, 3}});
    EXPECT_EQ(f.memory.marks.count(1), 0u) << "a spotter without marks is erased";
    EXPECT_EQ(f.memory.marks.at(4), (std::set<std::uint64_t>{3}));
}

TEST(SpottingTest, StampsAtLeastFiveSecondsOldAreErased) {
    Fold f;
    ASSERT_EQ(f.stepAt(k_start_ns, {{1, 2}}).size(), 1u);
    EXPECT_FALSE(f.memory.announced.empty());
    EXPECT_FALSE(f.memory.said.empty());
    (void)f.stepAt(k_start_ns + 499 * k_step_ns, {});
    EXPECT_FALSE(f.memory.announced.empty()) << "younger than 5 s";
    (void)f.stepAt(k_start_ns + 500 * k_step_ns, {});
    EXPECT_TRUE(f.memory.announced.empty());
    EXPECT_TRUE(f.memory.said.empty());
}

}  // namespace
}  // namespace unbound
