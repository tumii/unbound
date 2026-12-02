/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The route library's leg rules and run stepper on flatFlagCourse: isFinalLeg, legTarget,
// startRouteRun, routeSettling, stepRouteRun, and the stepper's equivalence with rollRoute's trace.

#include "src/unbound/route/route_follow.hpp"

#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/route/route.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/events.hpp"
#include "unbound/state/flag.hpp"
#include "unbound/state/world.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

GameMap const& course() {
    static GameMap const* const k_map = new GameMap(flatFlagCourse());
    return *k_map;
}

/// A shape-valid route of `team` on the course with `a` approach and `r` return waypoints, each
/// at a distinct plan point; spawns behind its own stand.
Route makeRoute(std::uint8_t team, std::size_t a, std::size_t r) {
    Route route;
    route.map_name = "flat";
    route.team = team;
    std::int64_t const side = team == 1 ? -1 : 1;
    route.spawn_x_mm = side * 500000;
    for (std::size_t i = 0; i < a; ++i) {
        route.approach.push_back(
            {static_cast<std::int64_t>(i + 1) * 1000, static_cast<std::int64_t>(i + 1) * 7000});
    }
    for (std::size_t j = 0; j < r; ++j) {
        route.ret.push_back(
            {static_cast<std::int64_t>(j + 1) * -3000, static_cast<std::int64_t>(j + 1) * -11000});
    }
    route.policies.resize(a + r + 2);
    return route;
}

void expectSameFlags(std::vector<FlagState> const& want, std::vector<FlagState> const& got) {
    ASSERT_EQ(want.size(), got.size());
    for (std::size_t i = 0; i < want.size(); ++i) {
        EXPECT_EQ(want[i].spawn.team_id, got[i].spawn.team_id);
        EXPECT_QUANTITY_EQ(want[i].spawn.stand.x, got[i].spawn.stand.x);
        EXPECT_QUANTITY_EQ(want[i].spawn.stand.y, got[i].spawn.stand.y);
        EXPECT_QUANTITY_EQ(want[i].spawn.stand.z, got[i].spawn.stand.z);
        EXPECT_EQ(want[i].live.phase, got[i].live.phase);
        EXPECT_QUANTITY_EQ(want[i].live.position.x, got[i].live.position.x);
        EXPECT_QUANTITY_EQ(want[i].live.position.y, got[i].live.position.y);
        EXPECT_QUANTITY_EQ(want[i].live.position.z, got[i].live.position.z);
        EXPECT_EQ(want[i].live.holder, got[i].live.holder);
    }
}

void expectSameControls(PlayerInputState const& a, PlayerInputState const& b) {
    EXPECT_EQ(a.controls.view_yaw, b.controls.view_yaw);
    EXPECT_EQ(a.controls.view_pitch, b.controls.view_pitch);
    EXPECT_EQ(a.controls.jet_held, b.controls.jet_held);
    EXPECT_EQ(a.controls.thrust_z, b.controls.thrust_z);
    EXPECT_EQ(a.controls.ski_held, b.controls.ski_held);
    EXPECT_EQ(a.controls.fire_held, b.controls.fire_held);
    EXPECT_EQ(a.controls.move_forward, b.controls.move_forward);
    EXPECT_EQ(a.controls.move_left, b.controls.move_left);
    EXPECT_EQ(a.controls.move_right, b.controls.move_right);
    EXPECT_EQ(a.controls.aim_target.has_value(), b.controls.aim_target.has_value());
    EXPECT_EQ(a.intents.jump_pressed, b.intents.jump_pressed);
    EXPECT_EQ(a.intents.fire_pressed, b.intents.fire_pressed);
}

/// The world fields a route run observes: agents' identity, body, vitals; flags; tick.
void expectSameWorld(WorldState const& a, WorldState const& b) {
    EXPECT_QUANTITY_EQ(a.tick.quantity_from_zero(), b.tick.quantity_from_zero());
    ASSERT_EQ(a.agents.size(), b.agents.size());
    for (std::size_t i = 0; i < a.agents.size(); ++i) {
        PlayerState const& p = a.agents[i];
        PlayerState const& q = b.agents[i];
        EXPECT_EQ(p.spawn.agent_id, q.spawn.agent_id);
        EXPECT_QUANTITY_EQ(p.live.body.position.x, q.live.body.position.x);
        EXPECT_QUANTITY_EQ(p.live.body.position.y, q.live.body.position.y);
        EXPECT_QUANTITY_EQ(p.live.body.position.z, q.live.body.position.z);
        EXPECT_QUANTITY_EQ(p.live.body.velocity.x, q.live.body.velocity.x);
        EXPECT_QUANTITY_EQ(p.live.body.velocity.y, q.live.body.velocity.y);
        EXPECT_QUANTITY_EQ(p.live.body.velocity.z, q.live.body.velocity.z);
        EXPECT_EQ(p.live.body.grounded, q.live.body.grounded);
        EXPECT_EQ(p.live.vitals.energy, q.live.vitals.energy);
        EXPECT_EQ(p.live.vitals.shield, q.live.vitals.shield);
        EXPECT_EQ(p.live.vitals.armor, q.live.vitals.armor);
        EXPECT_EQ(p.live.projectiles_spawned, q.live.projectiles_spawned);
    }
    EXPECT_EQ(a.projectiles.size(), b.projectiles.size());
    expectSameFlags(a.flags, b.flags);
}

/// The best seed of a seeds-only team-1 light search on the course, computed once.
Route const& bestSeed() {
    static Route const* const k_route = [] {
        SearchOptions opts;
        opts.team = 1;
        opts.suit = suit::SuitType::k_light;
        opts.jobs = 8;
        opts.max_rollouts_per_start = 0;
        return new Route(searchRoute(course(), "flat", opts).route);
    }();
    return *k_route;
}

void settle(Route const& route, RouteRun* run) {
    while (routeSettling(*run)) {
        (void)stepRouteRun(course(), route, run);
    }
}

// isFinalLeg

TEST(IsFinalLeg, TrueExactlyForTheEnemyAndOwnStandLegs) {
    for (std::size_t a = 0; a <= 2; ++a) {
        for (std::size_t r = 0; r <= 2; ++r) {
            Route const route = makeRoute(1, a, r);
            ASSERT_TRUE(routeShapeValid(route));
            for (std::size_t leg = 0; leg <= a + r + 1; ++leg) {
                EXPECT_EQ(isFinalLeg(route, leg), leg == a || leg == a + r + 1)
                    << "A=" << a << " R=" << r << " leg=" << leg;
            }
        }
    }
}

// legTarget

TEST(LegTarget, EachLegClassGivesItsPoint) {
    RouteStands const stands = *routeStands(course(), 1);
    for (std::size_t a = 0; a <= 2; ++a) {
        for (std::size_t r = 0; r <= 2; ++r) {
            Route const route = makeRoute(1, a, r);
            for (std::size_t i = 0; i < a; ++i) {
                StandPoint const p = legTarget(route, stands, i);
                EXPECT_EQ(p, (StandPoint{route.approach[i].x_mm, route.approach[i].y_mm, 0}));
            }
            EXPECT_EQ(legTarget(route, stands, a), stands.enemy);
            for (std::size_t j = 0; j < r; ++j) {
                StandPoint const p = legTarget(route, stands, a + 1 + j);
                EXPECT_EQ(p, (StandPoint{route.ret[j].x_mm, route.ret[j].y_mm, 0}));
            }
            EXPECT_EQ(legTarget(route, stands, a + r + 1), stands.own);
        }
    }
}

TEST(LegTarget, FollowsTheStandsGiven) {
    Route const route = makeRoute(2, 1, 1);
    RouteStands const stands = *routeStands(course(), 2);
    EXPECT_EQ(legTarget(route, stands, 1), stands.enemy);
    EXPECT_EQ(legTarget(route, stands, 3), stands.own);
}

// startRouteRun

class StartRouteRunTeams : public ::testing::TestWithParam<std::uint8_t> {};

TEST_P(StartRouteRunTeams, BuildsTheDocumentedStart) {
    std::uint8_t const team = GetParam();
    Route route = makeRoute(team, 1, 1);
    route.suit = suit::SuitType::k_light;
    ASSERT_TRUE(routeShapeValid(route));

    RouteRun const run = startRouteRun(course(), route);

    ASSERT_EQ(run.world.agents.size(), 1U);
    PlayerState const& agent = run.world.agents[0];
    EXPECT_EQ(agent.spawn.agent_id, k_ego_agent_id);
    EXPECT_EQ(agent.spawn.team_id, team);
    EXPECT_EQ(agent.spawn.suit_type, route.suit);
    EXPECT_EQ(agent.spawn.loadout.weapons, route.weapons);
    expectSameFlags(initialFlags(course()), run.world.flags);
    EXPECT_FALSE(run.world.rules.constraint.clamped());
    EXPECT_EQ(run.follower, startFollower(route));
    EXPECT_EQ(run.stands, *routeStands(course(), team));
    EXPECT_EQ(run.max_energy, agent.live.vitals.energy);
    EXPECT_EQ(run.settle_ticks, 0);
    EXPECT_EQ(run.run_ticks, 0);
}

INSTANTIATE_TEST_SUITE_P(BothTeams, StartRouteRunTeams, ::testing::Values(1, 2));

TEST(RouteRunner, IsTheEgoAgentAfterStart) {
    RouteRun const run = startRouteRun(course(), makeRoute(1, 0, 0));
    PlayerState const* runner = routeRunner(run);
    ASSERT_NE(runner, nullptr);
    EXPECT_EQ(runner->spawn.agent_id, k_ego_agent_id);
}

TEST(RouteRunner, NullWhenTheBodyIsGone) {
    RouteRun run = startRouteRun(course(), makeRoute(1, 0, 0));
    run.world.agents.clear();
    EXPECT_EQ(routeRunner(run), nullptr);
}

// routeSettling

TEST(RouteSettling, TrueRightAfterStart) {
    EXPECT_TRUE(routeSettling(startRouteRun(course(), makeRoute(1, 1, 0))));
    EXPECT_TRUE(routeSettling(startRouteRun(course(), makeRoute(2, 0, 2))));
}

TEST(RouteSettling, EndsWithinBoundsGroundedGoneOrAtTheCap) {
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        Route const route = makeRoute(team, 1, 1);
        RouteRun run = startRouteRun(course(), route);
        settle(route, &run);
        EXPECT_GE(run.settle_ticks, 1);
        EXPECT_LE(run.settle_ticks, k_settle_ticks);
        EXPECT_EQ(run.run_ticks, 0);
        PlayerState const* runner = routeRunner(run);
        EXPECT_TRUE(runner == nullptr || runner->live.body.grounded ||
                    run.settle_ticks == k_settle_ticks);
    }
}

TEST(RouteSettling, FalseAfterOneRunTick) {
    Route const route = makeRoute(1, 1, 0);
    RouteRun run = startRouteRun(course(), route);
    settle(route, &run);
    ASSERT_NE(routeRunner(run), nullptr);
    (void)stepRouteRun(course(), route, &run);
    EXPECT_FALSE(routeSettling(run));
    // Whatever the runner's state: an airborne, ungrounded runner after a run tick still is not
    // settling.
    run.world.agents[0].live.body.grounded = false;
    EXPECT_FALSE(routeSettling(run));
}

// stepRouteRun

TEST(StepRouteRun, SettleTickIsIdleAtTheSettleYaw) {
    Route const route = makeRoute(1, 1, 1);
    RouteRun run = startRouteRun(course(), route);
    std::int32_t steps = 0;
    while (routeSettling(run)) {
        std::int32_t const before = run.settle_ticks;
        std::uint16_t const yaw = run.settle_yaw;
        FollowerState const follower = run.follower;
        RouteStepResult const step = stepRouteRun(course(), route, &run);
        EXPECT_TRUE(step.settle);
        EXPECT_EQ(step.input.controls.view_yaw, yaw);
        EXPECT_FALSE(step.input.controls.fire_held);
        EXPECT_FALSE(step.input.intents.fire_pressed);
        EXPECT_FALSE(step.input.intents.jump_pressed);
        EXPECT_FALSE(step.input.controls.jet_held);
        EXPECT_EQ(step.leg, follower.leg);
        EXPECT_EQ(step.carrying, follower.carrying);
        EXPECT_EQ(run.settle_ticks, before + 1);
        EXPECT_EQ(run.run_ticks, 0);
        ++steps;
    }
    EXPECT_GE(steps, 1);
}

TEST(StepRouteRun, RunTickCountsARunTick) {
    Route const route = makeRoute(1, 1, 1);
    RouteRun run = startRouteRun(course(), route);
    settle(route, &run);
    std::int32_t const settled = run.settle_ticks;
    for (std::int32_t k = 0; k < 5 && routeRunner(run) != nullptr; ++k) {
        RouteStepResult const step = stepRouteRun(course(), route, &run);
        EXPECT_FALSE(step.settle);
        EXPECT_EQ(run.run_ticks, k + 1);
        EXPECT_EQ(run.settle_ticks, settled);
    }
}

TEST(StepRouteRun, RunTicksReproduceRollRoutesTrace) {
    Route const& route = bestSeed();
    RolloutOptions opts;
    opts.keep_trace = true;
    RolloutResult const rolled = rollRoute(course(), route, opts);
    ASSERT_EQ(rolled.score.end, RouteEnd::k_captured);
    ASSERT_GE(rolled.score.grab_tick, 0);
    ASSERT_EQ(rolled.trace.size(), static_cast<std::size_t>(rolled.score.ticks) + 1);

    RouteRun run = startRouteRun(course(), route);
    settle(route, &run);
    ASSERT_NE(routeRunner(run), nullptr);

    std::int32_t grab_tick = -1;
    bool captured = false;
    std::int32_t k = 0;
    for (; k < rolled.score.ticks && routeRunner(run) != nullptr && !captured; ++k) {
        RouteStepResult const step = stepRouteRun(course(), route, &run);
        RouteTraceRow const& row = rolled.trace[static_cast<std::size_t>(k)];
        ASSERT_FALSE(step.settle);
        EXPECT_EQ(step.input.controls.view_yaw, row.view_yaw) << "tick " << k;
        EXPECT_EQ(step.input.controls.jet_held, row.jet_held) << "tick " << k;
        EXPECT_EQ(step.input.controls.ski_held, row.ski_held) << "tick " << k;
        EXPECT_EQ(step.input.intents.fire_pressed, row.fire_pressed) << "tick " << k;
        EXPECT_EQ(step.input.intents.jump_pressed, row.jump_pressed) << "tick " << k;
        EXPECT_EQ(step.input.controls.move_left, row.move_left) << "tick " << k;
        EXPECT_EQ(step.input.controls.move_right, row.move_right) << "tick " << k;
        EXPECT_EQ(static_cast<std::int32_t>(step.leg), row.leg) << "tick " << k;
        EXPECT_EQ(step.carrying, row.carrying) << "tick " << k;

        PlayerState const* runner = routeRunner(run);
        ASSERT_NE(runner, nullptr) << "tick " << k;
        RouteTraceRow const& next = rolled.trace[static_cast<std::size_t>(k) + 1];
        EXPECT_QUANTITY_EQ(exactLengthFromMm(next.x_mm), runner->live.body.position.x);
        EXPECT_QUANTITY_EQ(exactLengthFromMm(next.y_mm), runner->live.body.position.y);
        EXPECT_QUANTITY_EQ(exactLengthFromMm(next.z_mm), runner->live.body.position.z);

        for (FlagEvent const& e : step.events.flags) {
            if (e.agent != k_ego_agent_id) continue;
            if (e.kind == FlagEventKind::k_grabbed && grab_tick < 0) grab_tick = k;
            if (e.kind == FlagEventKind::k_captured) captured = true;
        }
    }
    EXPECT_EQ(k, rolled.score.ticks);
    EXPECT_TRUE(captured);
    EXPECT_EQ(grab_tick, rolled.score.grab_tick);
}

TEST(StepRouteRun, EqualRunsStepEqually) {
    Route const& route = bestSeed();
    RouteRun a = startRouteRun(course(), route);
    RouteRun b = startRouteRun(course(), route);
    for (int i = 0; i < 200; ++i) {
        ASSERT_NE(routeRunner(a), nullptr) << "step " << i;
        RouteStepResult const sa = stepRouteRun(course(), route, &a);
        RouteStepResult const sb = stepRouteRun(course(), route, &b);
        EXPECT_EQ(sa.settle, sb.settle);
        EXPECT_EQ(sa.leg, sb.leg);
        EXPECT_EQ(sa.carrying, sb.carrying);
        expectSameControls(sa.input, sb.input);
        EXPECT_EQ(sa.events.flags.size(), sb.events.flags.size());
        EXPECT_EQ(sa.events.fires.size(), sb.events.fires.size());
        EXPECT_EQ(sa.events.damage.size(), sb.events.damage.size());
        EXPECT_EQ(a.follower, b.follower);
        EXPECT_EQ(a.settle_ticks, b.settle_ticks);
        EXPECT_EQ(a.run_ticks, b.run_ticks);
        expectSameWorld(a.world, b.world);
        if (::testing::Test::HasFailure()) {
            FAIL() << "diverged at step " << i;
        }
    }
}

}  // namespace
}  // namespace unbound::route_search
