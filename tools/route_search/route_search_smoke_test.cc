/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The route search end to end on katabatic_ta: seeds only, then the file round trip and the
// replay rollout the CLI performs, and the follower's turn limit over the found route's trace.

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/route/route_file.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "tools/route_search/route_io.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_search.hpp"
#include "tools/route_search/route_site.hpp"
#include "unbound/common/units.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

GameMap const& katabatic() {
    static GameMap const* const k_map = new GameMap(loadMap("maps/katabatic_ta.map.ubd"));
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

MilliMeterF64 heightAt(RouteWaypoint const& p) {
    return spawnSurfaceHeight(katabatic(), milliMetersF64(static_cast<double>(p.x_mm)),
                              milliMetersF64(static_cast<double>(p.y_mm)));
}

// legalSpawnGrid's documented 8x8 candidates, one list per serving zone in map order: fractions
// (2i+1)/16 of the zone's bounding box (y outer, x inner), rounded to whole mm, kept where
// spawnPickAllowed accepts them.
std::vector<std::vector<RouteWaypoint>> legalFineGrid(GameMap const& map, std::uint8_t team) {
    std::vector<std::vector<RouteWaypoint>> zones;
    for (SpawnZone const& z : map.spawn_zones) {
        if (z.team_id != team && z.team_id != 0) continue;
        double x0 = 0.0;
        double x1 = 0.0;
        double y0 = 0.0;
        double y1 = 0.0;
        if (z.footprint.shape == RegionShape::k_circle) {
            x0 = z.footprint.center_x_mm - z.footprint.radius_mm;
            x1 = z.footprint.center_x_mm + z.footprint.radius_mm;
            y0 = z.footprint.center_y_mm - z.footprint.radius_mm;
            y1 = z.footprint.center_y_mm + z.footprint.radius_mm;
        } else if (z.footprint.shape == RegionShape::k_polygon && z.footprint.point_count > 0) {
            RegionPoint const& p0 = map.region_points[z.footprint.first_point];
            x0 = x1 = p0.x_mm;
            y0 = y1 = p0.y_mm;
            for (std::uint32_t k = 0; k < z.footprint.point_count; ++k) {
                RegionPoint const& p = map.region_points[z.footprint.first_point + k];
                x0 = std::min(x0, p.x_mm);
                x1 = std::max(x1, p.x_mm);
                y0 = std::min(y0, p.y_mm);
                y1 = std::max(y1, p.y_mm);
            }
        } else {
            continue;
        }
        std::vector<RouteWaypoint> legal;
        for (int j = 0; j < 8; ++j) {
            for (int i = 0; i < 8; ++i) {
                RouteWaypoint const w{std::llround(x0 + (x1 - x0) * (2 * i + 1) / 16.0),
                                      std::llround(y0 + (y1 - y0) * (2 * j + 1) / 16.0)};
                if (spawnPickAllowed(map, team, {}, static_cast<double>(w.x_mm),
                                     static_cast<double>(w.y_mm), {}, 0.0)) {
                    legal.push_back(w);
                }
            }
        }
        zones.push_back(std::move(legal));
    }
    return zones;
}

// Each zone's k_high block of legalSpawnGrid with its legal 8x8 points; the blocks follow zone
// order and hold (n * 20 + 99) / 100 points each.
struct ZoneBlock {
    std::vector<RouteWaypoint> kept;
    std::vector<RouteWaypoint> legal;
};

std::vector<ZoneBlock> highBlocks(GameMap const& map, std::uint8_t team) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(map, team, SpawnGrid::k_high);
    std::vector<ZoneBlock> blocks;
    std::size_t at = 0;
    for (std::vector<RouteWaypoint>& legal : legalFineGrid(map, team)) {
        std::size_t const n = std::min((legal.size() * 20 + 99) / 100, grid.size() - at);
        ZoneBlock b;
        b.kept.assign(grid.begin() + static_cast<std::ptrdiff_t>(at),
                      grid.begin() + static_cast<std::ptrdiff_t>(at + n));
        b.legal = std::move(legal);
        at += n;
        blocks.push_back(std::move(b));
    }
    EXPECT_EQ(at, grid.size());
    return blocks;
}

TEST(RouteSearchSmoke, KatabaticHighGridIsLegalAndHighestFirstPerZone) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(katabatic(), 1, SpawnGrid::k_high);
    ASSERT_FALSE(grid.empty());
    for (RouteWaypoint const& p : grid) {
        EXPECT_TRUE(spawnPickAllowed(katabatic(), 1, {}, static_cast<double>(p.x_mm),
                                     static_cast<double>(p.y_mm), {}, 0.0));
    }
    for (ZoneBlock const& b : highBlocks(katabatic(), 1)) {
        for (std::size_t k = 1; k < b.kept.size(); ++k) {
            EXPECT_LE(heightAt(b.kept[k]), heightAt(b.kept[k - 1])) << "point " << k;
        }
    }
}

TEST(RouteSearchSmoke, KatabaticHighGridLeavesOutNothingHigherThanItsLowestPoint) {
    for (ZoneBlock const& b : highBlocks(katabatic(), 1)) {
        if (b.kept.empty()) continue;
        MilliMeterF64 lowest = heightAt(b.kept.front());
        for (RouteWaypoint const& p : b.kept) lowest = std::min(lowest, heightAt(p));
        for (RouteWaypoint const& p : b.legal) {
            if (std::find(b.kept.begin(), b.kept.end(), p) != b.kept.end()) continue;
            EXPECT_LE(heightAt(p), lowest) << "(" << p.x_mm << ", " << p.y_mm << ")";
        }
    }
}

TEST(RouteSearchSmoke, SeedsOnlyFindsATierFiveRouteThatSurvivesTheFileRoundTrip) {
    SearchOptions opts;
    opts.team = 1;
    opts.suit = suit::SuitType::k_light;
    opts.jobs = 4;
    opts.max_rollouts_per_start = 0;
    std::array<SeedFamily, 2> const families = {SeedFamily::k_plain, SeedFamily::k_modes};
    std::array<SpawnGrid, 1> const grids = {SpawnGrid::k_even};
    SearchResult const result =
        searchRouteVariants(katabatic(), "katabatic_ta", opts, families, grids);

    std::size_t seeds = 0;
    for (SeedFamily const f : families) {
        seeds += seedRoutes(katabatic(), "katabatic_ta", 1, opts.suit, SpawnGrid::k_even, f).size();
    }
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

    // Outside a flick the follower never turns faster than the route's limit between consecutive
    // traced rows (the last row carries no input).
    ASSERT_EQ(replay.trace.size(), static_cast<std::size_t>(replay.score.ticks) + 1);
    std::size_t flick_end = 0;
    for (std::size_t k = 1; k + 1 < replay.trace.size(); ++k) {
        if (replay.trace[k].jump_pressed) flick_end = k + static_cast<std::size_t>(k_flick_ticks);
        if (k < flick_end) continue;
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

GameMap const& dangerousCrossingT2() {
    static GameMap const* const k_map = [] {
        auto* m = new GameMap(loadMap("maps/dangerous_crossing_t2.map.ubd"));
        buildRegionIndex(m);
        return m;
    }();
    return *k_map;
}

// The DC t2 stands sit in a roof tunnel whose axis runs along abs 150 / 330 deg: each team's enemy
// stand has exactly two gates, one down each end of the tunnel.
TEST(RouteSearchSmoke, DangerousCrossingT2StandsHaveTwoTunnelGates) {
    GameMap const& map = dangerousCrossingT2();
    for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
        std::optional<RouteStands> const stands = routeStands(map, team);
        ASSERT_TRUE(stands.has_value());
        std::vector<AccessGate> const gates = accessGates(map, team);
        ASSERT_EQ(gates.size(), 2u) << "team " << int{team};
        bool near_150 = false;
        bool near_330 = false;
        for (AccessGate const& g : gates) {
            EXPECT_LE(g.width, k_sector_max_bearings);
            double const deg = std::atan2(static_cast<double>(g.gate.y_mm - stands->enemy.y_mm),
                                          static_cast<double>(g.gate.x_mm - stands->enemy.x_mm)) *
                               180.0 / std::numbers::pi;
            auto const off = [deg](double axis) {
                double const d = std::fmod(std::fabs(deg - axis), 360.0);
                return std::min(d, 360.0 - d);
            };
            near_150 = near_150 || off(150.0) <= 12.0;
            near_330 = near_330 || off(330.0) <= 12.0;
        }
        EXPECT_TRUE(near_150 && near_330) << "team " << int{team};
    }
}

GameMap const& katabaticIndexed() {
    static GameMap const* const k_map = [] {
        auto* m = new GameMap(loadMap("maps/katabatic_ta.map.ubd"));
        buildRegionIndex(m);
        return m;
    }();
    return *k_map;
}

void expectValidLegalBounded(GameMap const& map, std::uint8_t team, Route const& r) {
    EXPECT_TRUE(routeShapeValid(r));
    EXPECT_TRUE(spawnPickAllowed(map, team, {}, static_cast<double>(r.spawn_x_mm),
                                 static_cast<double>(r.spawn_y_mm), {}, 0.0));
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    for (std::vector<RouteWaypoint> const* leg : {&r.approach, &r.ret}) {
        for (RouteWaypoint const& w : *leg) {
            EXPECT_TRUE(
                boundsContain(bounds, static_cast<double>(w.x_mm), static_cast<double>(w.y_mm)))
                << w.x_mm << ", " << w.y_mm;
        }
    }
}

// Every seed of every family and grid on both real maps and the flat course is valid, spawns on
// an allowed point and keeps every waypoint inside the play bounds.
TEST(RouteSearchSmoke, EverySeedOfEveryFamilyIsValidLegalAndBounded) {
    GameMap const flat = flatFlagCourse();
    for (GameMap const* map : {&katabaticIndexed(), &dangerousCrossingT2(), &flat}) {
        for (std::uint8_t team : {std::uint8_t{1}, std::uint8_t{2}}) {
            for (SeedFamily f : {SeedFamily::k_plain, SeedFamily::k_modes, SeedFamily::k_site}) {
                for (SpawnGrid g : {SpawnGrid::k_even, SpawnGrid::k_high}) {
                    if (legalSpawnGrid(*map, team, g).empty()) continue;
                    for (Route const& r :
                         seedRoutes(*map, "m", team, suit::SuitType::k_light, g, f)) {
                        expectValidLegalBounded(*map, team, r);
                    }
                }
            }
        }
    }
}

TEST(RouteSearchSmoke, KatabaticSiteSeedsOnlyReachesAGrabAndItsPoolIsLegal) {
    GameMap const& map = katabaticIndexed();
    SearchOptions opts;
    opts.team = 1;
    opts.suit = suit::SuitType::k_light;
    opts.jobs = 4;
    opts.max_rollouts_per_start = 0;
    opts.grid = SpawnGrid::k_even;
    opts.family = SeedFamily::k_site;
    SearchResult const result = searchRoute(map, "katabatic_ta", opts);
    EXPECT_GE(result.score.tier, 3);
    EXPECT_EQ(result.family, SeedFamily::k_site);

    std::vector<std::pair<Route, SeedClass>> const stage_a =
        siteSeeds(map, "katabatic_ta", 1, opts.suit, SpawnGrid::k_even);
    ASSERT_FALSE(stage_a.empty());
    for (auto const& [r, c] : stage_a) expectValidLegalBounded(map, 1, r);
    // Stage B bases are a subset of stage A; every stage A seed crossed with the exits covers them.
    std::vector<std::pair<Route, SeedClass>> const stage_b = returnSeeds(map, 1, stage_a);
    for (auto const& [r, c] : stage_b) expectValidLegalBounded(map, 1, r);
    std::size_t const pool =
        stage_a.size() + std::min(stage_a.size(), k_return_bases) * accessGates(map, 1).size();
    EXPECT_EQ(result.rollouts, static_cast<std::int64_t>(pool));
    expectValidLegalBounded(map, 1, result.route);
}

TEST(RouteSearchSmoke, DangerousCrossingSiteSeedsApproachThroughAGate) {
    GameMap const& map = dangerousCrossingT2();
    std::vector<AccessGate> const gates = accessGates(map, 1);
    std::vector<std::pair<Route, SeedClass>> const seeds =
        siteSeeds(map, "dangerous_crossing_t2", 1, suit::SuitType::k_light, SpawnGrid::k_even);
    ASSERT_FALSE(seeds.empty());
    std::size_t through_gate = 0;
    for (auto const& [r, c] : seeds) {
        expectValidLegalBounded(map, 1, r);
        ASSERT_FALSE(r.approach.empty());
        bool const at_gate = std::ranges::any_of(
            gates, [&](AccessGate const& g) { return g.gate == r.approach.back(); });
        if (at_gate) ++through_gate;
    }
    EXPECT_GE(through_gate, 1u);
}

// The depth stage's unit on a real map: deepen the best seed of a seeds-only search.
TEST(RouteSearchSmoke, KatabaticDeepenOfTheBestSeedIsLegalAndNotWorse) {
    GameMap const& map = katabaticIndexed();
    SearchOptions opts;
    opts.team = 1;
    opts.suit = suit::SuitType::k_light;
    opts.jobs = 4;
    opts.max_rollouts_per_start = 0;
    opts.grid = SpawnGrid::k_even;
    opts.family = SeedFamily::k_plain;
    SearchResult const seeds_only = searchRoute(map, "katabatic_ta", opts);
    ASSERT_GT(seeds_only.rollouts, 0);

    opts.starts = 2;
    opts.max_rollouts_per_start = 60;
    DepthResult const deep = deepenRoute(map, seeds_only.route, opts);
    expectValidLegalBounded(map, 1, deep.route);
    EXPECT_EQ(deep.base_score, seeds_only.score);
    EXPECT_FALSE(betterScore(deep.base_score, deep.score));
    auto const seeds = static_cast<std::int64_t>(returnLegSeeds(map, seeds_only.route).size() +
                                                 approachEndSeeds(map, seeds_only.route).size());
    EXPECT_GE(deep.rollouts, 1 + seeds);
    EXPECT_LE(deep.rollouts, 1 + seeds + std::int64_t{2} * 60);
}

}  // namespace
}  // namespace unbound::route_search
