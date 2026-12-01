/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/agent_path_cache.hpp"

#include <gtest/gtest.h>

#include <cstdint>

#include "src/unbound/preview/trajectory.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// AgentPathCache: the freshness window in ticks, divergence, per-agent entries, prune and reset.
namespace unbound::app {
namespace {

using namespace mp_units::si::unit_symbols;  // NOLINT(build/namespaces)

PlayerState agentAt(std::uint64_t id, double x_mm) {
    PlayerState agent;
    agent.spawn.agent_id = id;
    agent.spawn.suit_type = suit::SuitType::k_light;
    auto const x = static_cast<std::int64_t>(x_mm);
    agent.live.body.position = Vec3Point<ExactLength>{x * mm, 0 * mm, 0 * mm};
    agent.live.body.prev_position = agent.live.body.position;
    return agent;
}

// Feet plus half the suit height, as the pathFor precondition defines the capsule centre.
Vec3<Length> centreOf(PlayerState const& agent) {
    auto const& p = agent.live.body.position;
    Length const half = suit::describe(agent.spawn.suit_type).height / 2;
    return Vec3<Length>{Length{p.x}, Length{p.y}, Length{p.z} + half};
}

// A standing path: both centres at the agent's capsule centre.
struct CountingPredict {
    PlayerState const* agent;
    int* calls;
    TrajectoryPreview operator()() const {
        ++*calls;
        Vec3<Length> const c = centreOf(*agent);
        return TrajectoryPreview{{c, c}, Length{0.3 * m}};
    }
};

TickPoint tickAt(std::int64_t n) { return tickFromNanos(n * k_physics_tick_ns); }

double divergenceMm() { return k_agent_path_divergence_mm; }

TEST(AgentPathCacheTest, OnePredictionInsideTheRefreshWindowAndASecondAtItsEnd) {
    AgentPathCache cache;
    PlayerState const agent = agentAt(1, 0);
    int calls = 0;
    for (std::int64_t a = 0; a < k_agent_path_refresh_ticks; ++a) {
        (void)cache.pathFor(agent, tickAt(100 + a), CountingPredict{&agent, &calls});
    }
    EXPECT_EQ(calls, 1);
    EXPECT_EQ(cache.predictions(), 1u);
    (void)cache.pathFor(agent, tickAt(100 + k_agent_path_refresh_ticks),
                        CountingPredict{&agent, &calls});
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(cache.predictions(), 2u);
}

TEST(AgentPathCacheTest, ReturnsTheStoredPathWhileFresh) {
    AgentPathCache cache;
    PlayerState const agent = agentAt(1, 0);
    int calls = 0;
    // Each prediction gets a distinct radius, so the returned path tells which call made it.
    auto tagged = [&agent, &calls]() {
        TrajectoryPreview path = CountingPredict{&agent, &calls}();
        path.radius = Length{static_cast<double>(calls) * m};
        return path;
    };
    Length const first = cache.pathFor(agent, tickAt(10), tagged).radius;
    Length const again = cache.pathFor(agent, tickAt(11), tagged).radius;
    EXPECT_QUANTITY_EQ(first, again);
}

TEST(AgentPathCacheTest, ATickBeforeTheStoredOneRepredicts) {
    AgentPathCache cache;
    PlayerState const agent = agentAt(1, 0);
    int calls = 0;
    (void)cache.pathFor(agent, tickAt(100), CountingPredict{&agent, &calls});
    (void)cache.pathFor(agent, tickAt(99), CountingPredict{&agent, &calls});
    EXPECT_EQ(calls, 2);
}

TEST(AgentPathCacheTest, AnAgentFarFromTheExpectedPointRepredicts) {
    AgentPathCache cache;
    PlayerState const start = agentAt(1, 0);
    int calls = 0;
    (void)cache.pathFor(start, tickAt(100), CountingPredict{&start, &calls});
    PlayerState const moved = agentAt(1, 2.0 * divergenceMm());
    (void)cache.pathFor(moved, tickAt(101), CountingPredict{&moved, &calls});
    EXPECT_EQ(calls, 2);
}

TEST(AgentPathCacheTest, AnAgentNearTheExpectedPointKeepsThePath) {
    AgentPathCache cache;
    PlayerState const start = agentAt(1, 0);
    int calls = 0;
    (void)cache.pathFor(start, tickAt(100), CountingPredict{&start, &calls});
    PlayerState const moved = agentAt(1, 0.5 * divergenceMm());
    (void)cache.pathFor(moved, tickAt(101), CountingPredict{&moved, &calls});
    EXPECT_EQ(calls, 1);
}

TEST(AgentPathCacheTest, TheExpectedPointMovesAlongTheStoredPath) {
    // A path heading +x by 4 divergences per window: an agent at the interpolated age-3 point
    // keeps the path, one still standing at the start (2.4 divergences away) does not.
    AgentPathCache cache;
    PlayerState const start = agentAt(1, 0);
    double const step_mm = 4.0 * divergenceMm();
    auto moving = [&start, step_mm, n = 0]() mutable {
        ++n;
        Vec3<Length> const c0 = centreOf(start);
        Vec3<Length> c1 = c0;
        c1.x = c1.x + Length{step_mm * mm};
        return TrajectoryPreview{{c0, c1}, Length{0.3 * m}};
    };
    (void)cache.pathFor(start, tickAt(100), moving);
    auto const before = cache.predictions();
    double const age3_mm = step_mm * 3.0 / static_cast<double>(k_agent_path_refresh_ticks);
    PlayerState const on_path = agentAt(1, age3_mm);
    (void)cache.pathFor(on_path, tickAt(103), moving);
    EXPECT_EQ(cache.predictions(), before);
    (void)cache.pathFor(start, tickAt(103), moving);
    EXPECT_EQ(cache.predictions(), before + 1);
}

TEST(AgentPathCacheTest, TwoAgentsAreCachedIndependently) {
    AgentPathCache cache;
    PlayerState const a = agentAt(1, 0);
    PlayerState const b = agentAt(2, 50'000);
    int calls_a = 0;
    int calls_b = 0;
    (void)cache.pathFor(a, tickAt(100), CountingPredict{&a, &calls_a});
    (void)cache.pathFor(b, tickAt(100), CountingPredict{&b, &calls_b});
    (void)cache.pathFor(a, tickAt(101), CountingPredict{&a, &calls_a});
    (void)cache.pathFor(b, tickAt(101), CountingPredict{&b, &calls_b});
    EXPECT_EQ(calls_a, 1);
    EXPECT_EQ(calls_b, 1);
    EXPECT_EQ(cache.predictions(), 2u);
}

TEST(AgentPathCacheTest, PruneDropsAnAgentNotRequestedSinceTheLastPrune) {
    AgentPathCache cache;
    PlayerState const kept = agentAt(1, 0);
    PlayerState const dropped = agentAt(2, 50'000);
    int calls_kept = 0;
    int calls_dropped = 0;
    (void)cache.pathFor(kept, tickAt(100), CountingPredict{&kept, &calls_kept});
    (void)cache.pathFor(dropped, tickAt(100), CountingPredict{&dropped, &calls_dropped});
    cache.prune();
    (void)cache.pathFor(kept, tickAt(101), CountingPredict{&kept, &calls_kept});
    cache.prune();
    (void)cache.pathFor(kept, tickAt(102), CountingPredict{&kept, &calls_kept});
    (void)cache.pathFor(dropped, tickAt(102), CountingPredict{&dropped, &calls_dropped});
    EXPECT_EQ(calls_kept, 1);
    EXPECT_EQ(calls_dropped, 2);
}

TEST(AgentPathCacheTest, ResetForcesRepredictionAndKeepsTheCount) {
    AgentPathCache cache;
    PlayerState const agent = agentAt(1, 0);
    int calls = 0;
    (void)cache.pathFor(agent, tickAt(100), CountingPredict{&agent, &calls});
    cache.reset();
    EXPECT_EQ(cache.predictions(), 1u);
    (void)cache.pathFor(agent, tickAt(101), CountingPredict{&agent, &calls});
    EXPECT_EQ(calls, 2);
    EXPECT_EQ(cache.predictions(), 2u);
}

}  // namespace
}  // namespace unbound::app
