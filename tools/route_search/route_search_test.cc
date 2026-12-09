/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The seed families and the search on flatFlagCourse and a sloped variant of it: every family's
// legality and bounds, the k_site nesting and its launch starts, the return seeds, the diverse
// start order, and the k_site search with its progress callbacks.

#include "tools/route_search/route_search.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <numeric>
#include <set>
#include <span>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/route/route.hpp"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "tools/route_search/route_run.hpp"
#include "tools/route_search/route_site.hpp"
#include "unbound/common/suit/suit_type.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

constexpr suit::SuitType k_light = suit::SuitType::k_light;
constexpr std::array<SeedFamily, 3> k_families = {SeedFamily::k_plain, SeedFamily::k_modes,
                                                  SeedFamily::k_site};
constexpr std::array<SpawnGrid, 2> k_grids = {SpawnGrid::k_even, SpawnGrid::k_high};

GameMap const& course() {
    static GameMap const* const k_map = new GameMap(flatFlagCourse());
    return *k_map;
}

// The course with layer 0 falling at a 15 % grade toward +y wherever y > 0.
GameMap slopeCourse() {
    GameMap map = flatFlagCourse();
    MapLayer& l = map.layers[0];
    double const cell_mm = map.cell_size_m * 1000.0;
    for (std::uint32_t iy = 0; iy < l.grid_height; ++iy) {
        double const y_mm = iy * cell_mm - map.depth_m * 500.0;
        float const h_m = y_mm > 0.0 ? static_cast<float>(-0.15 * y_mm / 1000.0) : 0.0f;
        for (std::uint32_t ix = 0; ix < l.grid_width; ++ix) {
            std::size_t const c = static_cast<std::size_t>(iy) * l.grid_width + ix;
            l.heights_m[c] = h_m;
            if (y_mm > 0.0) {
                double const n = std::sqrt(1.0 + 0.15 * 0.15);
                l.normals_xyz_m[3 * c + 1] = static_cast<float>(0.15 / n);
                l.normals_xyz_m[3 * c + 2] = static_cast<float>(1.0 / n);
            }
        }
    }
    return map;
}

GameMap const& slope() {
    static GameMap const* const k_map = new GameMap(slopeCourse());
    return *k_map;
}

// The flat course with play bounds that leave every gate of team 1's enemy stand outside (the
// front gate lies 120 m short of the stand, at x = 280 m) and keep team 1's spawn zone.
GameMap const& noGates() {
    static GameMap const* const k_map = [] {
        auto* m = new GameMap(flatFlagCourse());
        m->play_bounds = PlayBoundsMm{-1000000.0, 270000.0, -100000.0, 100000.0};
        return m;
    }();
    return *k_map;
}

bool inside(GameMap const& map, RouteWaypoint const& p) {
    return boundsContain(effectivePlayBounds(map), static_cast<double>(p.x_mm),
                         static_cast<double>(p.y_mm));
}

bool allInside(GameMap const& map, Route const& r) {
    return std::ranges::all_of(r.approach,
                               [&](RouteWaypoint const& w) { return inside(map, w); }) &&
           std::ranges::all_of(r.ret, [&](RouteWaypoint const& w) { return inside(map, w); });
}

void expectValidLegalBounded(GameMap const& map, std::uint8_t team,
                             std::vector<Route> const& seeds) {
    for (std::size_t i = 0; i < seeds.size(); ++i) {
        Route const& r = seeds[i];
        EXPECT_TRUE(routeShapeValid(r)) << "seed " << i;
        EXPECT_TRUE(spawnPickAllowed(map, team, {}, static_cast<double>(r.spawn_x_mm),
                                     static_cast<double>(r.spawn_y_mm), {}, 0.0))
            << "seed " << i;
        EXPECT_TRUE(allInside(map, r)) << "seed " << i;
    }
}

// seedRoutes per family

TEST(SeedRoutesFamilies, EverySeedIsValidLegalAndInsideTheBounds) {
    for (GameMap const* map : {&course(), &slope()}) {
        for (SeedFamily f : k_families) {
            for (SpawnGrid g : k_grids) {
                std::vector<Route> const seeds = seedRoutes(*map, "flat", 1, k_light, g, f);
                EXPECT_FALSE(seeds.empty());
                expectValidLegalBounded(*map, 1, seeds);
            }
        }
    }
}

TEST(SeedRoutesFamilies, PlainAndModesSizesArePointsTimes112And224OnTheFlatCourse) {
    for (SpawnGrid g : k_grids) {
        std::size_t const points = legalSpawnGrid(course(), 1, g).size();
        EXPECT_EQ(seedRoutes(course(), "flat", 1, k_light, g, SeedFamily::k_plain).size(),
                  points * 112);
        EXPECT_EQ(seedRoutes(course(), "flat", 1, k_light, g, SeedFamily::k_modes).size(),
                  points * 224);
    }
}

// Lateral +-0.45 of the 800 m stand distance puts the midpoint waypoint 360 m off the axis,
// +-0.30 puts it at 240 m: bounds at +-300 m in y cut exactly the outer laterals.
TEST(SeedRoutesFamilies, BoundsThatCutTheOuterLateralsDropExactlyThoseSeeds) {
    GameMap cut = flatFlagCourse();
    cut.play_bounds = PlayBoundsMm{-1000000.0, 1000000.0, -300000.0, 300000.0};
    for (SeedFamily f : {SeedFamily::k_plain, SeedFamily::k_modes}) {
        std::vector<Route> const full =
            seedRoutes(course(), "flat", 1, k_light, SpawnGrid::k_even, f);
        std::vector<Route> expected;
        for (Route const& r : full) {
            if (allInside(cut, r)) expected.push_back(r);
        }
        std::vector<Route> const got = seedRoutes(cut, "flat", 1, k_light, SpawnGrid::k_even, f);
        EXPECT_EQ(got, expected);
        // Two of the seven laterals go.
        EXPECT_EQ(got.size() * 7, full.size() * 5);
    }
}

// k_site

std::size_t gateCount(GameMap const& map) { return accessGates(map, 1).size(); }

TEST(SiteSeeds, SeedRoutesAreTheSiteSeedsRoutesInOrder) {
    for (GameMap const* map : {&course(), &slope()}) {
        for (SpawnGrid g : k_grids) {
            std::vector<std::pair<Route, SeedClass>> const site =
                siteSeeds(*map, "flat", 1, k_light, g);
            std::vector<Route> routes;
            for (auto const& [r, c] : site) routes.push_back(r);
            EXPECT_EQ(seedRoutes(*map, "flat", 1, k_light, g, SeedFamily::k_site), routes);
        }
    }
}

TEST(SiteSeeds, FlatCourseGivesGridTimesGatesTimes24) {
    ASSERT_TRUE(spawnLaunches(course(), 1, k_light).empty());
    ASSERT_EQ(gateCount(course()), 4u);
    for (SpawnGrid g : k_grids) {
        EXPECT_EQ(siteSeeds(course(), "flat", 1, k_light, g).size(),
                  legalSpawnGrid(course(), 1, g).size() * 4 * 3 * 8);
    }
}

// Outermost first: start, gate, side, jet, rest mode, arrive.
TEST(SiteSeeds, FlatCourseFollowsTheDocumentedNesting) {
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(course(), 1);
    std::vector<AccessGate> const gates = accessGates(course(), 1);
    std::vector<std::pair<Route, SeedClass>> const site =
        siteSeeds(course(), "flat", 1, k_light, SpawnGrid::k_even);
    std::size_t const per_start = gates.size() * 24;
    ASSERT_EQ(site.size(), grid.size() * per_start);
    std::array<LegPolicy, 2> jet_of{};
    std::array<bool, 2> jet_seen{};
    for (std::size_t k = 0; k < site.size(); ++k) {
        auto const& [r, c] = site[k];
        std::size_t const a = k % 2;
        std::size_t const rest = (k / 2) % 2;
        std::size_t const jet = (k / 4) % 2;
        std::size_t const side = (k / 8) % 3;
        std::size_t const gate = (k / 24) % gates.size();
        std::size_t const start = k / per_start;
        SCOPED_TRACE(k);
        EXPECT_EQ(c, (SeedClass{static_cast<std::int32_t>(start), static_cast<std::int32_t>(gate),
                                static_cast<std::int32_t>(side), 0}));
        EXPECT_EQ((RouteWaypoint{r.spawn_x_mm, r.spawn_y_mm}), grid[start]);
        ASSERT_EQ(r.approach.size(), side == 0 ? 1u : 2u);
        EXPECT_EQ(r.approach.back(), gates[gate].gate);
        EXPECT_TRUE(r.ret.empty());
        EXPECT_EQ(r.enemy_arrive_dz_mm, r.home_arrive_dz_mm);
        if (a == 0) EXPECT_EQ(r.enemy_arrive_dz_mm, 0);
        if (a == 1) EXPECT_GT(r.enemy_arrive_dz_mm, 0);
        EXPECT_EQ(r.team, 1);
        EXPECT_EQ(r.suit, k_light);
        EXPECT_EQ(r.weapons, k_route_weapons);
        EXPECT_EQ(r.map_name, "flat");
        ASSERT_EQ(r.policies.size(), r.approach.size() + 2);
        for (LegPolicy const& p : r.policies) {
            EXPECT_EQ(p.mode, rest == 0 ? LegMode::k_default : LegMode::k_high);
            EXPECT_EQ(p.jump, LegJump::k_none);
            LegPolicy jet_only = p;
            jet_only.mode = LegMode::k_default;
            if (!jet_seen[jet]) {
                jet_of[jet] = jet_only;
                jet_seen[jet] = true;
            }
            EXPECT_EQ(jet_only, jet_of[jet]) << "one jet entry per seed and per jet index";
        }
    }
    EXPECT_NE(jet_of[0], jet_of[1]);
}

std::int64_t cross(std::int64_t ax, std::int64_t ay, std::int64_t bx, std::int64_t by) {
    return ax * by - ay * bx;
}

// side 0 adds no waypoint; +side and -side sit on the perpendicular bisector of spawn -> gate,
// mirrored about the midpoint, +side to the left (perp(dx, dy) = (-dy, dx)).
TEST(SiteSeeds, SideWaypointIsOnThePerpendicularBisectorWithBothSigns) {
    std::vector<std::pair<Route, SeedClass>> const site =
        siteSeeds(course(), "flat", 1, k_light, SpawnGrid::k_even);
    std::size_t checked = 0;
    for (std::size_t k = 0; k + 16 < site.size(); k += 24) {
        Route const& zero = site[k].first;
        Route const& plus = site[k + 8].first;
        Route const& minus = site[k + 16].first;
        ASSERT_EQ(site[k + 8].second.side, 1);
        ASSERT_EQ(site[k + 16].second.side, 2);
        ASSERT_EQ(zero.approach.size(), 1u);
        ASSERT_EQ(plus.approach.size(), 2u);
        ASSERT_EQ(minus.approach.size(), 2u);
        RouteWaypoint const g = zero.approach[0];
        std::int64_t const dx = g.x_mm - zero.spawn_x_mm;
        std::int64_t const dy = g.y_mm - zero.spawn_y_mm;
        double const mx = static_cast<double>(zero.spawn_x_mm) + 0.5 * static_cast<double>(dx);
        double const my = static_cast<double>(zero.spawn_y_mm) + 0.5 * static_cast<double>(dy);
        double const len = std::hypot(static_cast<double>(dx), static_cast<double>(dy));
        for (auto const& [w, sign] :
             {std::pair{plus.approach[0], 1}, std::pair{minus.approach[0], -1}}) {
            double const ox = static_cast<double>(w.x_mm) - mx;
            double const oy = static_cast<double>(w.y_mm) - my;
            // Perpendicular within the mm rounding.
            EXPECT_LE(std::abs(ox * static_cast<double>(dx) + oy * static_cast<double>(dy)) / len,
                      2.0);
            EXPECT_GT(sign * cross(dx, dy, w.x_mm - zero.spawn_x_mm, w.y_mm - zero.spawn_y_mm), 0);
            EXPECT_GT(std::hypot(ox, oy), 1000.0);
        }
        EXPECT_NEAR(static_cast<double>(plus.approach[0].x_mm + minus.approach[0].x_mm), 2.0 * mx,
                    2.0);
        EXPECT_NEAR(static_cast<double>(plus.approach[0].y_mm + minus.approach[0].y_mm), 2.0 * my,
                    2.0);
        ++checked;
    }
    EXPECT_GT(checked, 0u);
}

TEST(SiteSeeds, LaunchStartsSpawnAtTheLaunchWithItsFixedLegs) {
    GameMap const& map = slope();
    std::vector<RouteWaypoint> const grid = legalSpawnGrid(map, 1);
    std::vector<Launch> const launches = spawnLaunches(map, 1, k_light);
    std::vector<AccessGate> const gates = accessGates(map, 1);
    ASSERT_FALSE(gates.empty());
    std::set<LaunchKind> kinds_seen;
    std::set<std::int32_t> starts_seen;
    for (auto const& [r, c] : siteSeeds(map, "flat", 1, k_light, SpawnGrid::k_even)) {
        ASSERT_GE(c.start, 0);
        std::size_t const start = static_cast<std::size_t>(c.start);
        ASSERT_LT(start, grid.size() + launches.size());
        ASSERT_LT(static_cast<std::size_t>(c.gate), gates.size());
        EXPECT_EQ(r.approach.back(), gates[static_cast<std::size_t>(c.gate)].gate);
        if (start < grid.size()) {
            EXPECT_EQ((RouteWaypoint{r.spawn_x_mm, r.spawn_y_mm}), grid[start]);
            continue;
        }
        Launch const& l = launches[start - grid.size()];
        starts_seen.insert(c.start);
        kinds_seen.insert(l.kind);
        EXPECT_EQ((RouteWaypoint{r.spawn_x_mm, r.spawn_y_mm}), l.spawn);
        ASSERT_GE(r.approach.size(), 2u);
        EXPECT_EQ(r.approach[0], l.first);
        std::size_t fixed = 1;
        if (l.kind == LaunchKind::k_downhill) {
            EXPECT_EQ(r.policies[0].mode, LegMode::k_low);
            EXPECT_EQ(r.policies[0].jump, LegJump::k_none);
        } else {
            EXPECT_EQ(r.policies[0].mode, LegMode::k_high);
            EXPECT_EQ(r.policies[0].jump, LegJump::k_disc_45_behind);
            if (l.second) {
                ASSERT_GE(r.approach.size(), 3u);
                EXPECT_EQ(r.approach[1], *l.second);
                EXPECT_EQ(r.policies[1].mode, LegMode::k_low);
                EXPECT_EQ(r.policies[1].jump, LegJump::k_none);
                fixed = 2;
            }
        }
        // The rest mode covers every later leg, one mode per seed, no jump.
        for (std::size_t i = fixed; i < r.policies.size(); ++i) {
            EXPECT_TRUE(r.policies[i].mode == LegMode::k_default ||
                        r.policies[i].mode == LegMode::k_high);
            EXPECT_EQ(r.policies[i].mode, r.policies[fixed].mode);
            EXPECT_EQ(r.policies[i].jump, LegJump::k_none);
        }
    }
    EXPECT_TRUE(kinds_seen.contains(LaunchKind::k_downhill));
    EXPECT_TRUE(kinds_seen.contains(LaunchKind::k_jump));
    EXPECT_FALSE(starts_seen.empty());
}

TEST(SiteSeeds, NoGateGivesNoSeeds) {
    ASSERT_TRUE(accessGates(noGates(), 1).empty());
    ASSERT_FALSE(legalSpawnGrid(noGates(), 1).empty());
    for (SpawnGrid g : k_grids) {
        EXPECT_TRUE(siteSeeds(noGates(), "flat", 1, k_light, g).empty());
        EXPECT_TRUE(seedRoutes(noGates(), "flat", 1, k_light, g, SeedFamily::k_site).empty());
    }
}

// returnSeeds

std::vector<std::pair<Route, SeedClass>> someBases(GameMap const& map) {
    std::vector<std::pair<Route, SeedClass>> const site =
        siteSeeds(map, "flat", 1, k_light, SpawnGrid::k_even);
    std::vector<std::pair<Route, SeedClass>> bases;
    for (std::size_t i = 0; i < site.size() && bases.size() < 5; i += 37) bases.push_back(site[i]);
    return bases;
}

TEST(ReturnSeeds, EachBaseCrossesEachExitByDropWithOneReturnLeg) {
    for (GameMap const* map : {&course(), &slope()}) {
        std::vector<AccessGate> exits = accessGates(*map, 1);
        std::ranges::stable_sort(
            exits, [](AccessGate const& a, AccessGate const& b) { return a.drop_mm > b.drop_mm; });
        std::vector<std::pair<Route, SeedClass>> const bases = someBases(*map);
        ASSERT_FALSE(bases.empty());
        std::vector<std::pair<Route, SeedClass>> const out = returnSeeds(*map, 1, bases);
        ASSERT_EQ(out.size(), bases.size() * exits.size());
        for (std::size_t b = 0; b < bases.size(); ++b) {
            for (std::size_t e = 0; e < exits.size(); ++e) {
                auto const& [r, c] = out[b * exits.size() + e];
                Route const& base = bases[b].first;
                SCOPED_TRACE(b * exits.size() + e);
                EXPECT_TRUE(routeShapeValid(r));
                ASSERT_EQ(r.ret.size(), 1u);
                EXPECT_EQ(r.ret[0], exits[e].gate);
                ASSERT_EQ(r.policies.size(), base.policies.size() + 1);
                std::vector<LegPolicy> expected = base.policies;
                expected.insert(expected.end() - 1, base.policies.back());
                EXPECT_EQ(r.policies, expected);
                Route same = r;
                same.ret.clear();
                same.policies = base.policies;
                EXPECT_EQ(same, base) << "everything else is the base's";
                SeedClass cls = bases[b].second;
                cls.exit = static_cast<std::int32_t>(e) + 1;
                EXPECT_EQ(c, cls);
            }
        }
    }
}

TEST(ReturnSeeds, SlopeCourseExitsDifferInDrop) {
    // Guards the order test above: on the slope the exits are not all level.
    std::vector<AccessGate> const exits = accessGates(slope(), 1);
    std::set<std::int64_t> drops;
    for (AccessGate const& g : exits) drops.insert(g.drop_mm);
    EXPECT_GT(drops.size(), 1u);
}

TEST(ReturnSeeds, NoBasesGiveNoSeeds) {
    EXPECT_TRUE(returnSeeds(course(), 1, std::span<std::pair<Route, SeedClass> const>{}).empty());
}

// diverseStartOrder

RouteScore tier(std::int32_t t) {
    RouteScore s;
    s.tier = t;
    return s;
}

TEST(DiverseStartOrder, ClassesOfThreeOneAndTwoGoRoundRobinByBest) {
    SeedClass const a{0, 0, 0, 0};
    SeedClass const b{0, 1, 0, 0};
    SeedClass const c{1, 0, 0, 0};
    std::vector<SeedClass> const classes = {a, a, a, b, c, c};
    std::vector<RouteScore> const scores = {tier(1), tier(3), tier(2), tier(4), tier(0), tier(2)};
    // Groups by best: b (4), a (3 at 1), c (2 at 5); then a's and c's seconds, then a's third.
    EXPECT_EQ(diverseStartOrder(classes, scores), (std::vector<std::size_t>{3, 1, 5, 2, 4, 0}));
}

TEST(DiverseStartOrder, TiesKeepTheLowerIndex) {
    SeedClass const a{0, 0, 0, 0};
    SeedClass const b{0, 0, 1, 0};
    std::vector<SeedClass> const classes = {b, a, b, a};
    std::vector<RouteScore> const scores(4, tier(2));
    EXPECT_EQ(diverseStartOrder(classes, scores), (std::vector<std::size_t>{0, 1, 2, 3}));
}

TEST(DiverseStartOrder, OneClassIsThePlainSort) {
    std::vector<SeedClass> const classes(5, SeedClass{2, 1, 0, 3});
    std::vector<RouteScore> const scores = {tier(1), tier(5), tier(1), tier(3), tier(5)};
    EXPECT_EQ(diverseStartOrder(classes, scores), (std::vector<std::size_t>{1, 4, 3, 0, 2}));
}

TEST(DiverseStartOrder, EmptyGivesEmpty) { EXPECT_TRUE(diverseStartOrder({}, {}).empty()); }

// searchRoute k_site

SearchOptions siteOptions(std::int32_t jobs) {
    SearchOptions o;
    o.jobs = jobs;
    o.starts = 2;
    o.max_rollouts_per_start = 30;
    o.family = SeedFamily::k_site;
    return o;
}

struct Recorded {
    SearchResult result;
    std::vector<SearchResult> improves;
    std::vector<StartProgress> starts;
};

Recorded recordedSearch(GameMap const& map, SearchOptions o) {
    Recorded rec;
    o.on_improve = [&rec](SearchResult const& r) { rec.improves.push_back(r); };
    o.on_start_done = [&rec](StartProgress const& p) { rec.starts.push_back(p); };
    rec.result = searchRoute(map, "flat", o);
    return rec;
}

SearchResult const& siteFour() {
    static SearchResult const* const k_r =
        new SearchResult(searchRoute(course(), "flat", siteOptions(4)));
    return *k_r;
}

Recorded const& siteOneRecorded() {
    static Recorded const* const k_r = new Recorded(recordedSearch(course(), siteOptions(1)));
    return *k_r;
}

std::size_t sitePoolSize(GameMap const& map, SpawnGrid g) {
    std::size_t const a = siteSeeds(map, "flat", 1, k_light, g).size();
    return a + std::min(a, k_return_bases) * accessGates(map, 1).size();
}

TEST(SearchRouteSite, IndependentOfJobsAndOfTheCallbacks) {
    EXPECT_EQ(siteOneRecorded().result, siteFour());
    EXPECT_EQ(recordedSearch(course(), siteOptions(4)).result, siteFour());
}

TEST(SearchRouteSite, NeverWorseThanItsBestPoolEntryAndNamesItsFamily) {
    SearchResult const& r = siteFour();
    EXPECT_FALSE(betterScore(r.best_seed_score, r.score));
    EXPECT_EQ(r.family, SeedFamily::k_site);
    EXPECT_EQ(r.grid, SpawnGrid::k_even);
    EXPECT_TRUE(routeShapeValid(r.route));
    EXPECT_TRUE(allInside(course(), r.route));
}

TEST(SearchRouteSite, RolloutsArePoolPlusEvaluatedNeighbours) {
    SearchResult const& r = siteFour();
    SearchOptions const o = siteOptions(4);
    auto const pool = static_cast<std::int64_t>(sitePoolSize(course(), SpawnGrid::k_even));
    EXPECT_EQ(std::accumulate(r.seed_tiers.begin(), r.seed_tiers.end(), std::int64_t{0}), pool);
    EXPECT_GE(r.rollouts, pool);
    EXPECT_LE(r.rollouts, pool + std::int64_t{o.starts} * o.max_rollouts_per_start);
}

TEST(SearchRouteSite, OnImproveStrictlyImprovesAndEndsAtTheResult) {
    Recorded const& rec = siteOneRecorded();
    ASSERT_FALSE(rec.improves.empty());
    EXPECT_EQ(rec.improves.front().score, rec.result.best_seed_score);
    for (std::size_t i = 1; i < rec.improves.size(); ++i) {
        EXPECT_TRUE(betterScore(rec.improves[i].score, rec.improves[i - 1].score)) << "call " << i;
        EXPECT_GE(rec.improves[i].rollouts, rec.improves[i - 1].rollouts);
    }
    for (SearchResult const& r : rec.improves) {
        EXPECT_EQ(r.family, SeedFamily::k_site);
        EXPECT_EQ(r.grid, SpawnGrid::k_even);
        EXPECT_EQ(r.seed_tiers, rec.result.seed_tiers);
        EXPECT_EQ(r.best_seed_score, rec.result.best_seed_score);
    }
    EXPECT_EQ(rec.improves.back().route, rec.result.route);
    EXPECT_EQ(rec.improves.back().score, rec.result.score);
}

TEST(SearchRouteSite, OnStartDoneOncePerStartNumberedFromOne) {
    Recorded const& rec = siteOneRecorded();
    std::size_t const n =
        std::min<std::size_t>(siteOptions(1).starts, sitePoolSize(course(), SpawnGrid::k_even));
    ASSERT_EQ(rec.starts.size(), n);
    for (std::size_t i = 0; i < n; ++i) {
        EXPECT_EQ(rec.starts[i].index, static_cast<std::int32_t>(i) + 1);
        EXPECT_EQ(rec.starts[i].starts, static_cast<std::int32_t>(n));
        EXPECT_EQ(rec.starts[i].family, SeedFamily::k_site);
        EXPECT_EQ(rec.starts[i].grid, SpawnGrid::k_even);
        EXPECT_FALSE(betterScore(rec.starts[i].score, rec.starts[i].best));
    }
    EXPECT_EQ(rec.starts.back().best, rec.result.score);
}

TEST(SearchRouteSite, EmptyPoolGivesADefaultResultWithNoCalls) {
    SearchOptions o = siteOptions(2);
    Recorded const rec = recordedSearch(noGates(), o);
    EXPECT_EQ(rec.result.rollouts, 0);
    EXPECT_EQ(rec.result.route, Route{});
    EXPECT_EQ(rec.result.score, RouteScore{});
    EXPECT_EQ(rec.result.best_seed_score, RouteScore{});
    EXPECT_TRUE(rec.improves.empty());
    EXPECT_TRUE(rec.starts.empty());
}

// searchRouteVariants

SearchOptions seedsOnly(std::int32_t jobs) {
    SearchOptions o;
    o.jobs = jobs;
    o.max_rollouts_per_start = 0;
    return o;
}

// The flat course with team 1's zone an L-shaped polygon in the same 100 m box: a 12.5 m strip
// along the box's low-y edge and a 9.375 m strip along its low-x edge. The 4x2 even points (x at
// 1/8.., y at 1/4 and 3/4 of the box) all lie outside it; the 8x8 points of the first row and
// column (1/16 of the box) lie inside.
GameMap const& lZoneCourse() {
    static GameMap const* const k_map = [] {
        auto* m = new GameMap(flatFlagCourse());
        double const x0 = -550000.0;
        double const y0 = -50000.0;
        double const side = 100000.0;
        m->region_points = {{x0, y0},
                            {x0 + side, y0},
                            {x0 + side, y0 + side / 8.0},
                            {x0 + side * 3.0 / 32.0, y0 + side / 8.0},
                            {x0 + side * 3.0 / 32.0, y0 + side},
                            {x0, y0 + side}};
        SpawnZone& zone = m->spawn_zones[0];
        zone.footprint = PlanShape{};
        zone.footprint.shape = RegionShape::k_polygon;
        zone.footprint.first_point = 0;
        zone.footprint.point_count = static_cast<std::uint32_t>(m->region_points.size());
        return m;
    }();
    return *k_map;
}

TEST(SearchRouteVariants, AGridWithNoLegalPointIsSkipped) {
    ASSERT_EQ(lZoneCourse().spawn_zones[0].team_id, 1);
    ASSERT_TRUE(legalSpawnGrid(lZoneCourse(), 1, SpawnGrid::k_even).empty())
        << "test setup: no even point is legal";
    ASSERT_FALSE(legalSpawnGrid(lZoneCourse(), 1, SpawnGrid::k_high).empty())
        << "test setup: some high point is legal";
    std::array<SeedFamily, 1> const families = {SeedFamily::k_plain};
    std::array<SpawnGrid, 1> const high_only = {SpawnGrid::k_high};
    auto const run = [&](std::span<SpawnGrid const> grids, std::vector<SpawnGrid>* start_grids) {
        SearchOptions o = seedsOnly(4);
        o.on_start_done = [start_grids](StartProgress const& p) { start_grids->push_back(p.grid); };
        return searchRouteVariants(lZoneCourse(), "flat", o, families, grids);
    };
    std::vector<SpawnGrid> both_starts;
    std::vector<SpawnGrid> high_starts;
    SearchResult const both = run(k_grids, &both_starts);
    SearchResult const high = run(high_only, &high_starts);
    ASSERT_GT(high.rollouts, 0);
    EXPECT_EQ(both, high);
    EXPECT_EQ(both.grid, SpawnGrid::k_high);
    EXPECT_EQ(both_starts, high_starts) << "the even grid runs no start";
    EXPECT_TRUE(
        std::ranges::all_of(both_starts, [](SpawnGrid g) { return g == SpawnGrid::k_high; }));
}

TEST(SearchRouteVariantsSite, EmptyPoolSearchContributesNothing) {
    std::array<SeedFamily, 2> const families = {SeedFamily::k_site, SeedFamily::k_plain};
    std::array<SpawnGrid, 1> const grids = {SpawnGrid::k_even};
    SearchOptions plain = seedsOnly(4);
    plain.family = SeedFamily::k_plain;
    SearchResult const alone = searchRoute(noGates(), "flat", plain);
    ASSERT_GT(alone.rollouts, 0);
    EXPECT_EQ(searchRouteVariants(noGates(), "flat", seedsOnly(4), families, grids), alone);
}

TEST(SearchRouteVariantsSite, ForwardedImprovesStrictlyImproveAcrossFamiliesAndGrids) {
    std::array<SeedFamily, 2> const families = {SeedFamily::k_plain, SeedFamily::k_site};
    SearchOptions o = seedsOnly(4);
    std::vector<SearchResult> improves;
    std::size_t starts = 0;
    o.on_improve = [&improves](SearchResult const& r) { improves.push_back(r); };
    o.on_start_done = [&starts](StartProgress const&) { ++starts; };
    SearchResult const with = searchRouteVariants(course(), "flat", o, families, k_grids);
    ASSERT_FALSE(improves.empty());
    for (std::size_t i = 1; i < improves.size(); ++i) {
        EXPECT_TRUE(betterScore(improves[i].score, improves[i - 1].score)) << "call " << i;
        EXPECT_GE(improves[i].rollouts, improves[i - 1].rollouts);
    }
    EXPECT_EQ(improves.back().route, with.route);
    EXPECT_EQ(improves.back().score, with.score);
    EXPECT_EQ(improves.back().family, with.family);
    EXPECT_EQ(improves.back().grid, with.grid);
    // Every (family, grid) search runs its starts, all forwarded.
    EXPECT_EQ(starts, families.size() * k_grids.size() * static_cast<std::size_t>(o.starts));
    // The callbacks do not change the result.
    EXPECT_EQ(searchRouteVariants(course(), "flat", seedsOnly(4), families, k_grids), with);
}

// returnLegSeeds and approachEndSeeds

// flatFlagCourse's documented stands for team 1, in mm.
constexpr double k_own_x = -400000.0;
constexpr double k_enemy_x = 400000.0;

Route const& plainSeed() {
    static Route const* const k_r = new Route(
        seedRoutes(course(), "flat", 1, k_light, SpawnGrid::k_even, SeedFamily::k_plain).front());
    return *k_r;
}

// The plain seed with `a` approach and `r` return waypoints and pairwise distinct valid policies.
Route shaped(std::size_t a, std::size_t r) {
    Route route = plainSeed();
    route.approach.clear();
    route.ret.clear();
    route.policies.clear();
    for (std::size_t i = 0; i < a; ++i) {
        route.approach.push_back(
            RouteWaypoint{-300000 + static_cast<std::int64_t>(i) * 100000, 30000});
    }
    for (std::size_t i = 0; i < r; ++i) {
        route.ret.push_back(RouteWaypoint{200000 - static_cast<std::int64_t>(i) * 100000, -30000});
    }
    for (std::size_t i = 0; i < a + r + 2; ++i) {
        route.policies.push_back(LegPolicy{50 + static_cast<std::int32_t>(i), 10});
    }
    EXPECT_TRUE(routeShapeValid(route));
    return route;
}

// The flat course with `bounds` as its play bounds; kept alive for the test binary's run.
GameMap const& boundedCourse(PlayBoundsMm bounds) {
    auto* m = new GameMap(flatFlagCourse());
    m->play_bounds = bounds;
    return *m;
}

void expectNear(RouteWaypoint const& w, double x_mm, double y_mm) {
    EXPECT_LE(std::abs(static_cast<double>(w.x_mm) - x_mm), 1.0) << w.x_mm << " vs " << x_mm;
    EXPECT_LE(std::abs(static_cast<double>(w.y_mm) - y_mm), 1.0) << w.y_mm << " vs " << y_mm;
}

std::vector<RouteWaypoint> exitsByDrop(GameMap const& map) {
    std::vector<AccessGate> gates = accessGates(map, 1);
    std::ranges::stable_sort(
        gates, [](AccessGate const& a, AccessGate const& b) { return a.drop_mm > b.drop_mm; });
    std::vector<RouteWaypoint> out;
    for (AccessGate const& g : gates) out.push_back(g.gate);
    return out;
}

TEST(ReturnLegSeeds, ExitGatesByDropThenTheFourLateralsInOrder) {
    for (GameMap const* map : {&course(), &slope()}) {
        std::vector<RouteWaypoint> const exits = exitsByDrop(*map);
        ASSERT_FALSE(exits.empty());
        std::vector<Route> const seeds = returnLegSeeds(*map, shaped(1, 0));
        ASSERT_EQ(seeds.size(), exits.size() + 4);
        for (std::size_t i = 0; i < seeds.size(); ++i) {
            SCOPED_TRACE(i);
            EXPECT_TRUE(routeShapeValid(seeds[i]));
            ASSERT_EQ(seeds[i].ret.size(), 1u);
            if (i < exits.size()) EXPECT_EQ(seeds[i].ret[0], exits[i]);
        }
        // The stand line runs along x through the midpoint: the perpendicular p of
        // u = (O - E) / d is (0, -1), so M + p * f * d has y = -f * d.
        double const d = k_enemy_x - k_own_x;
        double const mid_x = (k_enemy_x + k_own_x) / 2.0;
        std::array<double, 4> const fs = {-0.30, -0.15, 0.15, 0.30};
        for (std::size_t k = 0; k < fs.size(); ++k) {
            expectNear(seeds[exits.size() + k].ret[0], mid_x, -fs[k] * d);
        }
    }
}

TEST(ReturnLegSeeds, PoliciesKeepTheApproachAndDoubleTheLast) {
    for (std::size_t a : {std::size_t{0}, std::size_t{2}}) {
        Route const base = shaped(a, 0);
        std::vector<Route> const seeds = returnLegSeeds(course(), base);
        ASSERT_FALSE(seeds.empty());
        for (Route const& s : seeds) {
            ASSERT_EQ(s.policies.size(), a + 3);
            std::vector<LegPolicy> expected(
                base.policies.begin(), base.policies.begin() + static_cast<std::ptrdiff_t>(a + 1));
            expected.push_back(base.policies.back());
            expected.push_back(base.policies.back());
            EXPECT_EQ(s.policies, expected) << "A = " << a;
        }
    }
}

TEST(ReturnLegSeeds, ReplacesAnExistingReturnAndKeepsEverythingElse) {
    Route const base = shaped(2, 3);
    std::vector<Route> const seeds = returnLegSeeds(course(), base);
    ASSERT_FALSE(seeds.empty());
    for (Route const& s : seeds) {
        ASSERT_EQ(s.ret.size(), 1u);
        ASSERT_EQ(s.policies.size(), base.approach.size() + 3);
        EXPECT_EQ(s.policies.back(), base.policies.back());
        Route same = s;
        same.ret = base.ret;
        same.policies = base.policies;
        EXPECT_EQ(same, base) << "spawn, approach and the rest are the base's";
    }
}

TEST(ReturnLegSeeds, ACandidateOutsideTheBoundsGivesNoSeed) {
    // y >= -200 m cuts the +0.30 lateral (y = -240 m) and keeps the others, the stands and spawns.
    GameMap const& cut = boundedCourse(PlayBoundsMm{-1000000.0, 1000000.0, -200000.0, 1000000.0});
    std::vector<RouteWaypoint> const exits = exitsByDrop(cut);
    std::vector<Route> const seeds = returnLegSeeds(cut, shaped(1, 0));
    ASSERT_EQ(seeds.size(), exits.size() + 3);
    double const d = k_enemy_x - k_own_x;
    std::array<double, 3> const fs = {-0.30, -0.15, 0.15};
    for (std::size_t k = 0; k < fs.size(); ++k) {
        expectNear(seeds[exits.size() + k].ret[0], 0.0, -fs[k] * d);
    }
    for (Route const& s : seeds) EXPECT_TRUE(inside(cut, s.ret[0]));
}

// The candidate each approachEndSeeds seed puts at the approach end.
std::vector<RouteWaypoint> approachEnds(std::vector<Route> const& seeds) {
    std::vector<RouteWaypoint> out;
    for (Route const& s : seeds) out.push_back(s.approach.back());
    return out;
}

TEST(ApproachEndSeeds, CountPerApproachLength) {
    std::size_t const candidates = approachEndSeeds(course(), shaped(0, 0)).size();
    ASSERT_GT(candidates, 0u);
    EXPECT_EQ(approachEndSeeds(course(), shaped(1, 0)).size(), 2 * candidates);
    EXPECT_EQ(approachEndSeeds(course(), shaped(3, 0)).size(), 2 * candidates);
    EXPECT_EQ(approachEndSeeds(course(), shaped(k_max_waypoints, 0)).size(), candidates);
}

TEST(ApproachEndSeeds, GatesInOrderThenTheTwoPointsBehindTheEnemy) {
    std::vector<AccessGate> const gates = accessGates(course(), 1);
    std::vector<RouteWaypoint> const ends = approachEnds(approachEndSeeds(course(), shaped(0, 0)));
    ASSERT_EQ(ends.size(), gates.size() + 2);
    for (std::size_t i = 0; i < gates.size(); ++i) EXPECT_EQ(ends[i], gates[i].gate) << i;
    // v = (1, 0) from the own to the enemy stand.
    expectNear(ends[gates.size()], k_enemy_x + 150000.0, 0.0);
    expectNear(ends[gates.size() + 1], k_enemy_x + 200000.0, 0.0);
}

TEST(ApproachEndSeeds, ReplaceComesBeforeAppendWithTheDocumentedPolicies) {
    Route const base = shaped(2, 1);
    std::vector<Route> const seeds = approachEndSeeds(course(), base);
    std::vector<RouteWaypoint> const cands = approachEnds(approachEndSeeds(course(), shaped(0, 0)));
    ASSERT_EQ(seeds.size(), 2 * cands.size());
    for (std::size_t c = 0; c < cands.size(); ++c) {
        SCOPED_TRACE(c);
        Route expected_rep = base;
        expected_rep.approach[1] = cands[c];
        EXPECT_EQ(seeds[2 * c], expected_rep);
        Route expected_app = base;
        expected_app.approach.push_back(cands[c]);
        expected_app.policies.insert(expected_app.policies.begin() + 2, base.policies[2]);
        EXPECT_EQ(seeds[2 * c + 1], expected_app);
        EXPECT_TRUE(routeShapeValid(seeds[2 * c]));
        EXPECT_TRUE(routeShapeValid(seeds[2 * c + 1]));
    }
}

TEST(ApproachEndSeeds, EmptyApproachOnlyAppendsAndAFullOneOnlyReplaces) {
    Route const empty = shaped(0, 2);
    for (Route const& s : approachEndSeeds(course(), empty)) {
        ASSERT_EQ(s.approach.size(), 1u);
        Route same = s;
        same.approach.clear();
        same.policies.erase(same.policies.begin());
        EXPECT_EQ(same, empty) << "spawn, return and the rest are the base's";
        EXPECT_EQ(s.policies.front(), empty.policies[0]);
    }
    Route const full = shaped(k_max_waypoints, 1);
    for (Route const& s : approachEndSeeds(course(), full)) {
        ASSERT_EQ(s.approach.size(), k_max_waypoints);
        Route same = s;
        same.approach.back() = full.approach.back();
        EXPECT_EQ(same, full);
    }
}

TEST(ApproachEndSeeds, ACandidateOutsideTheBoundsGivesNoSeed) {
    // x <= 580 m cuts the 200 m point behind the enemy (x = 600 m) and keeps the 150 m one.
    GameMap const& cut = boundedCourse(PlayBoundsMm{-1000000.0, 580000.0, -1000000.0, 1000000.0});
    std::vector<AccessGate> const gates = accessGates(cut, 1);
    std::vector<RouteWaypoint> const ends = approachEnds(approachEndSeeds(cut, shaped(0, 0)));
    ASSERT_EQ(ends.size(), gates.size() + 1);
    expectNear(ends.back(), k_enemy_x + 150000.0, 0.0);
    for (RouteWaypoint const& w : ends) EXPECT_TRUE(inside(cut, w));
}

// deepenRoute

SearchOptions deepOptions(std::int32_t jobs) {
    SearchOptions o;
    o.jobs = jobs;
    o.starts = 2;
    o.max_rollouts_per_start = 30;
    o.family = SeedFamily::k_plain;
    o.grid = SpawnGrid::k_even;
    return o;
}

struct DeepRecorded {
    DepthResult result;
    std::vector<StartProgress> starts;
    std::size_t improves = 0;
};

DeepRecorded const& deepOne() {
    static DeepRecorded const* const k_r = [] {
        auto* rec = new DeepRecorded();
        SearchOptions o = deepOptions(1);
        o.on_start_done = [rec](StartProgress const& p) { rec->starts.push_back(p); };
        o.on_improve = [rec](SearchResult const&) { ++rec->improves; };
        rec->result = deepenRoute(course(), plainSeed(), o);
        return rec;
    }();
    return *k_r;
}

std::int64_t deepSeedCount(Route const& base) {
    return static_cast<std::int64_t>(returnLegSeeds(course(), base).size() +
                                     approachEndSeeds(course(), base).size());
}

TEST(DeepenRoute, IndependentOfJobsAndOfTheCallbacks) {
    EXPECT_EQ(deepenRoute(course(), plainSeed(), deepOptions(4)), deepOne().result);
}

TEST(DeepenRoute, NeverWorseThanTheBaseWhoseScoreIsItsRollout) {
    DepthResult const& r = deepOne().result;
    EXPECT_EQ(r.base_score, rollRoute(course(), plainSeed(), deepOptions(1).rollout).score);
    EXPECT_FALSE(betterScore(r.base_score, r.score));
    if (r.route == plainSeed()) EXPECT_EQ(r.score, r.base_score);
    expectValidLegalBounded(course(), 1, {r.route});
}

TEST(DeepenRoute, RolloutsAreBaseSeedsAndEvaluatedNeighbours) {
    DepthResult const& r = deepOne().result;
    SearchOptions const o = deepOptions(1);
    std::int64_t const seeds = deepSeedCount(plainSeed());
    EXPECT_GE(r.rollouts, 1 + seeds);
    EXPECT_LE(r.rollouts, 1 + seeds + std::int64_t{o.starts} * o.max_rollouts_per_start);
}

TEST(DeepenRoute, OnStartDoneOncePerStartWithBaseZeroAndNoImprove) {
    DeepRecorded const& rec = deepOne();
    EXPECT_EQ(rec.improves, 0u);
    auto const k = static_cast<std::size_t>(
        std::min<std::int64_t>(deepOptions(1).starts, 1 + deepSeedCount(plainSeed())));
    ASSERT_EQ(rec.starts.size(), k);
    for (std::size_t i = 0; i < k; ++i) {
        EXPECT_EQ(rec.starts[i].base, 0);
        EXPECT_EQ(rec.starts[i].index, static_cast<std::int32_t>(i) + 1);
        EXPECT_EQ(rec.starts[i].starts, static_cast<std::int32_t>(k));
        EXPECT_EQ(rec.starts[i].family, SeedFamily::k_plain);
        EXPECT_EQ(rec.starts[i].grid, SpawnGrid::k_even);
    }
}

TEST(DeepenRoute, ZeroBudgetFromTheBaseAloneReturnsTheBase) {
    SearchOptions o = deepOptions(2);
    o.starts = 1;
    o.max_rollouts_per_start = 0;
    DepthResult const r = deepenRoute(course(), plainSeed(), o);
    EXPECT_EQ(r.route, plainSeed());
    EXPECT_EQ(r.score, r.base_score);
    EXPECT_EQ(r.rollouts, 1 + deepSeedCount(plainSeed()));
}

// searchRouteVariants with a depth stage

constexpr std::array<SeedFamily, 1> k_plain_only = {SeedFamily::k_plain};
constexpr std::array<SpawnGrid, 1> k_even_only = {SpawnGrid::k_even};

SearchOptions variantOptions(std::int32_t jobs, std::int32_t bases) {
    SearchOptions o = deepOptions(jobs);
    o.depth_bases = bases;
    return o;
}

SearchResult const& variantsNoDepth() {
    static SearchResult const* const k_r = new SearchResult(
        searchRouteVariants(course(), "flat", variantOptions(4, 0), k_plain_only, k_even_only));
    return *k_r;
}

struct VariantsRecorded {
    SearchResult result;
    std::vector<SearchResult> improves;
    std::vector<StartProgress> starts;
};

VariantsRecorded const& variantsDepthOne() {
    static VariantsRecorded const* const k_r = [] {
        auto* rec = new VariantsRecorded();
        SearchOptions o = variantOptions(4, 1);
        o.on_improve = [rec](SearchResult const& r) { rec->improves.push_back(r); };
        o.on_start_done = [rec](StartProgress const& p) { rec->starts.push_back(p); };
        rec->result = searchRouteVariants(course(), "flat", o, k_plain_only, k_even_only);
        return rec;
    }();
    return *k_r;
}

DepthResult const& deepOfNoDepth() {
    static DepthResult const* const k_r =
        new DepthResult(deepenRoute(course(), variantsNoDepth().route, deepOptions(4)));
    return *k_r;
}

TEST(SearchRouteVariantsDepth, ZeroBasesIsTheVariantSearchAlone) {
    EXPECT_EQ(variantsNoDepth(), searchRoute(course(), "flat", deepOptions(4)));
    EXPECT_EQ(variantsNoDepth().depth_base, 0);
}

TEST(SearchRouteVariantsDepth, OneBaseIsNeverWorseAndAddsTheDeepensRollouts) {
    SearchResult const& r0 = variantsNoDepth();
    SearchResult const& r1 = variantsDepthOne().result;
    EXPECT_FALSE(betterScore(r0.score, r1.score));
    EXPECT_EQ(r1.rollouts, r0.rollouts + deepOfNoDepth().rollouts);
    EXPECT_EQ(r1.seed_tiers, r0.seed_tiers);
    EXPECT_EQ(r1.best_seed_score, r0.best_seed_score);
    EXPECT_FALSE(betterScore(r1.best_seed_score, r1.score));
    EXPECT_EQ(r1.family, SeedFamily::k_plain);
    EXPECT_EQ(r1.grid, SpawnGrid::k_even);
}

TEST(SearchRouteVariantsDepth, DepthBaseIsOneExactlyWhenTheRouteChanged) {
    SearchResult const& r0 = variantsNoDepth();
    SearchResult const& r1 = variantsDepthOne().result;
    EXPECT_EQ(r1.depth_base == 1, r1.route != r0.route);
    EXPECT_TRUE(r1.depth_base == 0 || r1.depth_base == 1);
    if (r1.depth_base == 1) {
        EXPECT_EQ(r1.route, deepOfNoDepth().route);
        EXPECT_EQ(r1.score, deepOfNoDepth().score);
    } else {
        EXPECT_EQ(r1.score, r0.score);
    }
}

TEST(SearchRouteVariantsDepth, IndependentOfJobsAndOfTheCallbacks) {
    EXPECT_EQ(
        searchRouteVariants(course(), "flat", variantOptions(1, 1), k_plain_only, k_even_only),
        variantsDepthOne().result);
}

TEST(SearchRouteVariantsDepth, ForwardedImprovesStrictlyImproveAndEndAtTheResult) {
    VariantsRecorded const& rec = variantsDepthOne();
    ASSERT_FALSE(rec.improves.empty());
    for (std::size_t i = 1; i < rec.improves.size(); ++i) {
        EXPECT_TRUE(betterScore(rec.improves[i].score, rec.improves[i - 1].score)) << "call " << i;
    }
    EXPECT_EQ(rec.improves.back().route, rec.result.route);
    EXPECT_EQ(rec.improves.back().score, rec.result.score);
    EXPECT_EQ(rec.improves.back().depth_base, rec.result.depth_base);
}

TEST(SearchRouteVariantsDepth, DepthStartsCarryBaseOne) {
    VariantsRecorded const& rec = variantsDepthOne();
    auto const depth_starts = static_cast<std::size_t>(
        std::min<std::int64_t>(deepOptions(4).starts, 1 + deepSeedCount(variantsNoDepth().route)));
    auto const variant_starts = static_cast<std::size_t>(deepOptions(4).starts);
    ASSERT_EQ(rec.starts.size(), variant_starts + depth_starts);
    for (std::size_t i = 0; i < rec.starts.size(); ++i) {
        EXPECT_EQ(rec.starts[i].base, i < variant_starts ? 0 : 1) << "call " << i;
        EXPECT_EQ(rec.starts[i].bases, i < variant_starts ? 0 : 1) << "call " << i;
    }
}

// The same family twice gives two equal variant results: the second is dropped as a base, so
// depth_bases = 2 deepens one base only.
TEST(SearchRouteVariantsDepth, ABaseEqualToAnEarlierOneIsDropped) {
    constexpr std::array<SeedFamily, 2> k_plain_twice = {SeedFamily::k_plain, SeedFamily::k_plain};
    std::vector<StartProgress> starts;
    SearchOptions o = variantOptions(4, 2);
    o.on_start_done = [&starts](StartProgress const& p) { starts.push_back(p); };
    SearchResult const r = searchRouteVariants(course(), "flat", o, k_plain_twice, k_even_only);
    SearchResult const& r0 = variantsNoDepth();
    SearchResult const& r1 = variantsDepthOne().result;
    EXPECT_EQ(r.route, r1.route);
    EXPECT_EQ(r.score, r1.score);
    EXPECT_EQ(r.depth_base, r1.depth_base);
    EXPECT_EQ(r.rollouts, 2 * r0.rollouts + deepOfNoDepth().rollouts);
    auto const depth_starts = static_cast<std::size_t>(
        std::min<std::int64_t>(deepOptions(4).starts, 1 + deepSeedCount(r0.route)));
    auto const variant_starts = 2 * static_cast<std::size_t>(deepOptions(4).starts);
    ASSERT_EQ(starts.size(), variant_starts + depth_starts);
    for (std::size_t i = variant_starts; i < starts.size(); ++i) {
        EXPECT_EQ(starts[i].base, 1) << "call " << i;
        EXPECT_EQ(starts[i].bases, 1) << "call " << i;
    }
}

// Two families: the bases are the two variant results in betterScore order (ties to the earlier
// pair), each deepened in turn with its own family and grid; the result is the best of the
// variant result and the deepens, a later one replacing it only when it ranks above it.
TEST(SearchRouteVariantsDepth, TwoFamiliesDeepenTwoBasesInScoreOrder) {
    constexpr std::array<SeedFamily, 2> k_both = {SeedFamily::k_plain, SeedFamily::k_modes};
    SearchOptions modes_options = deepOptions(4);
    modes_options.family = SeedFamily::k_modes;
    SearchResult const& plain = variantsNoDepth();
    SearchResult const modes = searchRoute(course(), "flat", modes_options);
    ASSERT_GT(modes.rollouts, 0);
    ASSERT_NE(plain.route, modes.route);
    bool const modes_first = betterScore(modes.score, plain.score);
    std::array<SearchResult const*, 2> const bases = {modes_first ? &modes : &plain,
                                                      modes_first ? &plain : &modes};

    std::vector<StartProgress> starts;
    SearchOptions o = variantOptions(4, 2);
    o.on_start_done = [&starts](StartProgress const& p) { starts.push_back(p); };
    SearchResult const r = searchRouteVariants(course(), "flat", o, k_both, k_even_only);

    SearchResult expected = modes_first ? modes : plain;
    expected.rollouts = plain.rollouts + modes.rollouts;
    std::size_t expected_depth_starts = 0;
    for (std::size_t i = 0; i < bases.size(); ++i) {
        SearchOptions per_base = deepOptions(4);
        per_base.family = bases[i]->family;
        DepthResult const deep = deepenRoute(course(), bases[i]->route, per_base);
        expected.rollouts += deep.rollouts;
        expected_depth_starts += static_cast<std::size_t>(
            std::min<std::int64_t>(per_base.starts, 1 + deepSeedCount(bases[i]->route)));
        if (betterScore(deep.score, expected.score)) {
            expected.route = deep.route;
            expected.score = deep.score;
            expected.family = bases[i]->family;
            expected.grid = bases[i]->grid;
            expected.depth_base = static_cast<std::int32_t>(i) + 1;
        }
    }
    EXPECT_EQ(r.route, expected.route);
    EXPECT_EQ(r.score, expected.score);
    EXPECT_EQ(r.family, expected.family);
    EXPECT_EQ(r.grid, expected.grid);
    EXPECT_EQ(r.depth_base, expected.depth_base);
    EXPECT_EQ(r.rollouts, expected.rollouts);

    auto const variant_starts = 2 * static_cast<std::size_t>(deepOptions(4).starts);
    ASSERT_EQ(starts.size(), variant_starts + expected_depth_starts);
    std::int32_t last_base = 0;
    for (std::size_t i = variant_starts; i < starts.size(); ++i) {
        EXPECT_GE(starts[i].base, last_base) << "call " << i;
        last_base = starts[i].base;
        EXPECT_EQ(starts[i].bases, 2) << "call " << i;
        EXPECT_EQ(starts[i].family, bases[static_cast<std::size_t>(starts[i].base) - 1]->family)
            << "call " << i;
    }
    EXPECT_EQ(last_base, 2);
    // On this course the second base's deepen wins, so the family and grid come from base 2.
    EXPECT_EQ(r.depth_base, 2) << "the fixture no longer has a winning second base";
    EXPECT_EQ(r.family, bases[1]->family);
}

}  // namespace
}  // namespace unbound::route_search
