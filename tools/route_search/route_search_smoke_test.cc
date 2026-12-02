/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The route search end to end on katabatic_ta: seeds only, then the file round trip and the
// replay rollout the CLI performs, and the follower's turn limit over the found route's trace.

#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "tools/route_search/route_io.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

GameMap const& katabatic() {
    static GameMap const* const k_map = new GameMap(loadMap("maps/katabatic_ta.ubdmap"));
    return *k_map;
}

TEST(RouteSearchSmoke, KatabaticSpawnGridIsLegalAndNonEmpty) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(katabatic(), 1);
    EXPECT_FALSE(grid.empty());
    for (RouteWaypoint const& p : grid) {
        EXPECT_TRUE(spawnPickAllowed(katabatic(), 1, {}, static_cast<double>(p.x_mm),
                                     static_cast<double>(p.y_mm), {}, 0.0));
    }
}

TEST(RouteSearchSmoke, SeedsOnlyFindsATierFiveRouteThatSurvivesTheFileRoundTrip) {
    SearchOptions opts;
    opts.team = 1;
    opts.suit = suit::SuitType::k_light;
    opts.jobs = 4;
    opts.max_rollouts_per_start = 0;
    SearchResult const result = searchRoute(katabatic(), "katabatic_ta", opts);

    std::size_t const seeds = seedRoutes(katabatic(), "katabatic_ta", 1, opts.suit).size();
    EXPECT_EQ(result.score.tier, 5);
    EXPECT_EQ(result.rollouts, static_cast<std::int64_t>(seeds));
    EXPECT_EQ(std::accumulate(result.seed_tiers.begin(), result.seed_tiers.end(), std::int64_t{0}),
              static_cast<std::int64_t>(seeds));
    EXPECT_EQ(result.best_seed_score, result.score);
    EXPECT_TRUE(routeShapeValid(result.route));
    EXPECT_TRUE(spawnPickAllowed(katabatic(), 1, {}, static_cast<double>(result.route.spawn_x_mm),
                                 static_cast<double>(result.route.spawn_y_mm), {}, 0.0));
    PlayBoundsMm const bounds = effectivePlayBounds(katabatic());
    for (RouteWaypoint const& w : result.route.approach) {
        EXPECT_TRUE(
            boundsContain(bounds, static_cast<double>(w.x_mm), static_cast<double>(w.y_mm)));
    }

    // The CLI's path: write the route file, read it back, roll the parsed route out again.
    RouteStands const stands = *routeStands(katabatic(), 1);
    RouteParse const parsed = parseRouteJson(routeToJson(result.route, stands, result.score));
    ASSERT_TRUE(parsed.route.has_value()) << parsed.error;
    EXPECT_EQ(*parsed.route, result.route);
    ASSERT_TRUE(parsed.score.has_value());
    EXPECT_EQ(*parsed.score, result.score);

    RolloutOptions traced = opts.rollout;
    traced.keep_trace = true;
    RolloutResult const replay = rollRoute(katabatic(), *parsed.route, traced);
    EXPECT_EQ(replay.score, result.score);
    EXPECT_EQ(replay.score.tier, 5);

    // The follower never turns faster than the route's limit between consecutive traced rows
    // (the last row carries no input).
    ASSERT_EQ(replay.trace.size(), static_cast<std::size_t>(replay.score.ticks) + 1);
    for (std::size_t k = 1; k + 1 < replay.trace.size(); ++k) {
        int const d = static_cast<std::int16_t>(
            static_cast<std::uint16_t>(replay.trace[k].view_yaw - replay.trace[k - 1].view_yaw));
        EXPECT_LE(std::abs(d), result.route.limits.max_yaw_step) << "row " << k;
    }

    // Armor budget: a full budget keeps a capture in tier 5; none drops it to 4 when armor was
    // lost.
    RolloutOptions full;
    full.armor_budget_pct = 100;
    EXPECT_EQ(rollRoute(katabatic(), result.route, full).score.tier, 5);
    RolloutOptions none;
    none.armor_budget_pct = 0;
    EXPECT_EQ(rollRoute(katabatic(), result.route, none).score.tier,
              result.score.end_armor < result.score.start_armor ? 4 : 5);
}

TEST(RouteSearchSmoke, CappedSearchIsIndependentOfJobsAndNeverWorseThanItsBestSeed) {
    SearchOptions opts;
    opts.team = 1;
    opts.suit = suit::SuitType::k_light;
    opts.max_rollouts_per_start = 200;
    opts.jobs = 4;
    SearchResult const four = searchRoute(katabatic(), "katabatic_ta", opts);
    opts.jobs = 1;
    SearchResult const one = searchRoute(katabatic(), "katabatic_ta", opts);

    EXPECT_EQ(one, four);
    EXPECT_FALSE(betterScore(four.best_seed_score, four.score));
    std::size_t const seeds = seedRoutes(katabatic(), "katabatic_ta", 1, opts.suit).size();
    EXPECT_GE(four.rollouts, static_cast<std::int64_t>(seeds));
    EXPECT_LE(four.rollouts,
              static_cast<std::int64_t>(seeds) + opts.starts * opts.max_rollouts_per_start);
}

}  // namespace
}  // namespace unbound::route_search
