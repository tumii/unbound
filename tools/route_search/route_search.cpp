/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_search.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"

namespace unbound::route_search {
using namespace unbound::route;
namespace {

/// \brief How many LegMode values the mode neighbours cycle through.
constexpr int k_mode_count = 3;

/// \brief The highest pattern-search level.
constexpr std::int32_t k_max_level = 4;
/// \brief The arrive-height range a neighbour must stay inside, mm.
constexpr std::int32_t k_min_arrive_dz_mm = -5000;
constexpr std::int32_t k_max_arrive_dz_mm = 10000;
/// \brief Cells per axis of the grid k_high ranks.
constexpr std::int32_t k_high_grid_cells = 8;
/// \brief The percentage of a zone's legal k_high points kept, rounded up.
constexpr std::int32_t k_high_keep_pct = 20;

/// \brief Whether (x, y) is a legal spawn for `team` (spawnPickAllowed with no zone owners,
///   reservations or separation).
bool spawnLegal(GameMap const& map, std::uint8_t team, std::int64_t x, std::int64_t y) {
    return spawnPickAllowed(map, team, std::span<std::uint8_t const>{}, static_cast<double>(x),
                            static_cast<double>(y), std::span<SpawnPoint const>{}, 0.0);
}

/// \brief The scores of `routes`, rolled out on `jobs` threads, in route order.
std::vector<RouteScore> evaluateAll(GameMap const& map, std::vector<Route> const& routes,
                                    RolloutOptions const& options, std::int32_t jobs) {
    std::vector<RouteScore> scores(routes.size());
    RolloutOptions untraced = options;
    untraced.keep_trace = false;
    std::atomic<std::size_t> next{0};
    auto work = [&] {
        for (std::size_t i = next.fetch_add(1); i < routes.size(); i = next.fetch_add(1)) {
            scores[i] = rollRoute(map, routes[i], untraced).score;
        }
    };
    std::size_t const workers =
        std::min<std::size_t>(static_cast<std::size_t>(std::max(jobs, 1)), routes.size());
    {
        std::vector<std::jthread> threads;
        threads.reserve(workers);
        for (std::size_t w = 0; w < workers; ++w) threads.emplace_back(work);
    }
    return scores;
}

/// \brief The index of the best score in `scores` by betterScore, ties to the lower index.
/// \pre `scores` is not empty.
std::size_t bestIndex(std::vector<RouteScore> const& scores) {
    std::size_t best = 0;
    for (std::size_t i = 1; i < scores.size(); ++i) {
        if (betterScore(scores[i], scores[best])) best = i;
    }
    return best;
}

/// \brief The valid neighbours of `route` at `level`, in the documented coordinate order.
std::vector<Route> neighbours(GameMap const& map, Route const& route, std::int32_t level) {
    std::int64_t const pos_step = std::int64_t{32000} >> level;
    std::int32_t const pct_step = std::max(1, 10 >> level);
    std::int32_t const arrive_step = 1000 >> level;
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::vector<Route> out;
    std::array<std::int64_t, 2> const signs = {1, -1};

    for (std::int64_t sign : signs) {
        Route n = route;
        n.spawn_x_mm += sign * pos_step;
        if (spawnLegal(map, n.team, n.spawn_x_mm, n.spawn_y_mm)) out.push_back(std::move(n));
    }
    for (std::int64_t sign : signs) {
        Route n = route;
        n.spawn_y_mm += sign * pos_step;
        if (spawnLegal(map, n.team, n.spawn_x_mm, n.spawn_y_mm)) out.push_back(std::move(n));
    }
    auto waypoint_moves = [&](bool in_return, std::size_t count) {
        for (std::size_t i = 0; i < count; ++i) {
            for (int axis = 0; axis < 2; ++axis) {
                for (std::int64_t sign : signs) {
                    Route n = route;
                    RouteWaypoint& w = in_return ? n.ret[i] : n.approach[i];
                    (axis == 0 ? w.x_mm : w.y_mm) += sign * pos_step;
                    if (boundsContain(bounds, static_cast<double>(w.x_mm),
                                      static_cast<double>(w.y_mm))) {
                        out.push_back(std::move(n));
                    }
                }
            }
        }
    };
    waypoint_moves(false, route.approach.size());
    waypoint_moves(true, route.ret.size());
    for (int which = 0; which < 2; ++which) {
        for (std::int64_t sign : signs) {
            Route n = route;
            std::int32_t& dz = which == 0 ? n.enemy_arrive_dz_mm : n.home_arrive_dz_mm;
            dz += static_cast<std::int32_t>(sign) * arrive_step;
            if (dz >= k_min_arrive_dz_mm && dz <= k_max_arrive_dz_mm) out.push_back(std::move(n));
        }
    }
    for (std::size_t leg = 0; leg < route.policies.size(); ++leg) {
        for (int which = 0; which < 2; ++which) {
            for (std::int64_t sign : signs) {
                Route n = route;
                LegPolicy& p = n.policies[leg];
                (which == 0 ? p.jet_on_pct : p.jet_off_pct) +=
                    static_cast<std::int32_t>(sign) * pct_step;
                if (p.jet_off_pct >= 0 && p.jet_off_pct < p.jet_on_pct && p.jet_on_pct <= 100) {
                    out.push_back(std::move(n));
                }
            }
        }
        Route n = route;
        n.policies[leg].jump =
            n.policies[leg].jump == LegJump::k_none ? LegJump::k_disc_45_behind : LegJump::k_none;
        out.push_back(std::move(n));
        for (int step = 1; step <= 2; ++step) {
            Route m = route;
            m.policies[leg].mode = static_cast<LegMode>(
                (static_cast<int>(m.policies[leg].mode) + step) % k_mode_count);
            out.push_back(std::move(m));
        }
    }
    return out;
}

/// \brief Sets the modes and jumps of seed pattern `pattern` of `family` on `*policies` (see
///   seedRoutes); the percentages stay.
/// \pre pattern < 2 for k_plain, < 4 for k_modes; policies not empty.
void applyPattern(SeedFamily family, std::size_t pattern, std::vector<LegPolicy>* policies) {
    std::size_t const last = policies->size() - 1;
    for (std::size_t i = 0; i < policies->size(); ++i) {
        LegPolicy& p = (*policies)[i];
        bool const ends = i == 0 || i == last;
        if (family == SeedFamily::k_plain) {
            p.mode = LegMode::k_default;
            p.jump = pattern == 1 ? LegJump::k_disc_45_behind : LegJump::k_none;
            continue;
        }
        p.mode = (pattern == 1 || (pattern == 2 && ends)) ? LegMode::k_high : LegMode::k_low;
        p.jump = pattern == 3 && ends ? LegJump::k_disc_45_behind : LegJump::k_none;
    }
}

}  // namespace

std::vector<RouteWaypoint> legalSpawnGrid(GameMap const& map, std::uint8_t team, SpawnGrid grid) {
    std::vector<double> fx = {0.125, 0.375, 0.625, 0.875};
    std::vector<double> fy = {0.25, 0.75};
    if (grid == SpawnGrid::k_high) {
        fx.clear();
        for (std::int32_t i = 0; i < k_high_grid_cells; ++i)
            fx.push_back(static_cast<double>(2 * i + 1) / (2.0 * k_high_grid_cells));
        fy = fx;
    }
    std::vector<RouteWaypoint> out;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (zone.team_id != team && zone.team_id != 0) continue;
        PlanShape const& s = zone.footprint;
        double x0 = 0.0;
        double x1 = 0.0;
        double y0 = 0.0;
        double y1 = 0.0;
        if (s.shape == RegionShape::k_polygon && s.point_count > 0) {
            x0 = y0 = std::numeric_limits<double>::max();
            x1 = y1 = std::numeric_limits<double>::lowest();
            for (std::uint32_t i = 0; i < s.point_count; ++i) {
                RegionPoint const& p = map.region_points[s.first_point + i];
                x0 = std::min(x0, p.x_mm);
                x1 = std::max(x1, p.x_mm);
                y0 = std::min(y0, p.y_mm);
                y1 = std::max(y1, p.y_mm);
            }
        } else if (s.shape == RegionShape::k_circle) {
            x0 = s.center_x_mm - s.radius_mm;
            x1 = s.center_x_mm + s.radius_mm;
            y0 = s.center_y_mm - s.radius_mm;
            y1 = s.center_y_mm + s.radius_mm;
        } else {
            continue;
        }
        std::vector<RouteWaypoint> zone_points;
        for (double ty : fy) {
            for (double tx : fx) {
                RouteWaypoint const p{std::llround(x0 + (x1 - x0) * tx),
                                      std::llround(y0 + (y1 - y0) * ty)};
                if (spawnLegal(map, team, p.x_mm, p.y_mm)) zone_points.push_back(p);
            }
        }
        if (grid == SpawnGrid::k_high) {
            std::vector<double> heights;
            heights.reserve(zone_points.size());
            for (RouteWaypoint const& p : zone_points) {
                heights.push_back(toMillimetersF64(spawnSurfaceHeight(
                    map, static_cast<double>(p.x_mm) * mm, static_cast<double>(p.y_mm) * mm)));
            }
            std::vector<std::size_t> rank(zone_points.size());
            std::iota(rank.begin(), rank.end(), std::size_t{0});
            std::stable_sort(rank.begin(), rank.end(),
                             [&](std::size_t a, std::size_t b) { return heights[a] > heights[b]; });
            std::size_t const keep = (zone_points.size() * k_high_keep_pct + 99) / 100;
            for (std::size_t k = 0; k < keep; ++k) out.push_back(zone_points[rank[k]]);
        } else {
            out.insert(out.end(), zone_points.begin(), zone_points.end());
        }
    }
    return out;
}

std::vector<Route> seedRoutes(GameMap const& map, std::string_view map_name, std::uint8_t team,
                              suit::SuitType suit, SpawnGrid grid, SeedFamily family) {
    constexpr std::array<double, 7> k_lateral = {-0.45, -0.30, -0.15, 0.0, 0.15, 0.30, 0.45};
    constexpr std::array<std::int64_t, 2> k_behind = {0, 100000};
    constexpr std::array<std::array<std::int32_t, 2>, 2> k_jets = {{{80, 30}, {60, 20}}};
    std::size_t const k_patterns = family == SeedFamily::k_plain ? 2 : 4;
    constexpr std::array<std::int32_t, 2> k_arrive = {0, 1500};

    RouteStands const stands = *routeStands(map, team);
    double const ox = static_cast<double>(stands.own.x_mm);
    double const oy = static_cast<double>(stands.own.y_mm);
    double const ex = static_cast<double>(stands.enemy.x_mm);
    double const ey = static_cast<double>(stands.enemy.y_mm);
    double const d = std::hypot(ex - ox, ey - oy);
    double const ux = (ex - ox) / d;
    double const uy = (ey - oy) / d;
    double const px = -uy;
    double const py = ux;
    double const mx = (ox + ex) / 2.0;
    double const my = (oy + ey) / 2.0;

    std::vector<Route> seeds;
    for (RouteWaypoint const& spawn : legalSpawnGrid(map, team, grid)) {
        for (double lateral : k_lateral) {
            for (std::int64_t behind : k_behind) {
                for (auto const& jet : k_jets) {
                    for (std::size_t pattern = 0; pattern < k_patterns; ++pattern) {
                        for (std::int32_t arrive : k_arrive) {
                            Route r;
                            r.map_name = std::string{map_name};
                            r.team = team;
                            r.suit = suit;
                            r.weapons = k_route_weapons;
                            r.spawn_x_mm = spawn.x_mm;
                            r.spawn_y_mm = spawn.y_mm;
                            r.approach.push_back(
                                RouteWaypoint{std::llround(mx + px * lateral * d),
                                              std::llround(my + py * lateral * d)});
                            if (behind > 0) {
                                double const b = static_cast<double>(behind);
                                r.approach.push_back(RouteWaypoint{std::llround(ex + ux * b),
                                                                   std::llround(ey + uy * b)});
                            }
                            r.policies.assign(r.approach.size() + 2, LegPolicy{jet[0], jet[1]});
                            applyPattern(family, pattern, &r.policies);
                            r.enemy_arrive_dz_mm = arrive;
                            r.home_arrive_dz_mm = arrive;
                            seeds.push_back(std::move(r));
                        }
                    }
                }
            }
        }
    }
    return seeds;
}

SearchResult searchRoute(GameMap const& map, std::string_view map_name,
                         SearchOptions const& options) {
    SearchResult result;
    result.grid = options.grid;
    result.family = options.family;
    std::vector<Route> const seeds =
        seedRoutes(map, map_name, options.team, options.suit, options.grid, options.family);
    std::vector<RouteScore> const seed_scores =
        evaluateAll(map, seeds, options.rollout, options.jobs);
    result.rollouts = static_cast<std::int64_t>(seeds.size());
    for (RouteScore const& s : seed_scores) ++result.seed_tiers[static_cast<std::size_t>(s.tier)];

    std::vector<std::size_t> order(seeds.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return betterScore(seed_scores[a], seed_scores[b]);
    });

    std::size_t const best_seed = order.front();
    result.route = seeds[best_seed];
    result.score = seed_scores[best_seed];
    result.best_seed_score = result.score;

    std::size_t const starts =
        std::min(order.size(), static_cast<std::size_t>(std::max(options.starts, 0)));
    for (std::size_t k = 0; k < starts; ++k) {
        Route incumbent = seeds[order[k]];
        RouteScore incumbent_score = seed_scores[order[k]];
        std::int64_t used = 0;
        std::int32_t level = 0;
        while (level <= k_max_level) {
            std::vector<Route> const candidates = neighbours(map, incumbent, level);
            if (candidates.empty()) {
                ++level;
                continue;
            }
            if (used + static_cast<std::int64_t>(candidates.size()) >
                options.max_rollouts_per_start)
                break;
            std::vector<RouteScore> const scores =
                evaluateAll(map, candidates, options.rollout, options.jobs);
            used += static_cast<std::int64_t>(candidates.size());
            result.rollouts += static_cast<std::int64_t>(candidates.size());
            std::size_t const best = bestIndex(scores);
            if (betterScore(scores[best], incumbent_score)) {
                incumbent = candidates[best];
                incumbent_score = scores[best];
            } else {
                ++level;
            }
        }
        if (betterScore(incumbent_score, result.score)) {
            result.route = std::move(incumbent);
            result.score = incumbent_score;
        }
    }
    return result;
}

SearchResult searchRouteVariants(GameMap const& map, std::string_view map_name,
                                 SearchOptions const& options, std::span<SeedFamily const> families,
                                 std::span<SpawnGrid const> grids) {
    SearchResult result;
    bool first = true;
    for (SeedFamily const f : families) {
        for (SpawnGrid const g : grids) {
            if (legalSpawnGrid(map, options.team, g).empty()) continue;
            SearchOptions per_pair = options;
            per_pair.family = f;
            per_pair.grid = g;
            SearchResult const run = searchRoute(map, map_name, per_pair);
            if (first) {
                result = run;
                first = false;
                continue;
            }
            result.rollouts += run.rollouts;
            for (std::size_t t = 0; t < result.seed_tiers.size(); ++t)
                result.seed_tiers[t] += run.seed_tiers[t];
            if (betterScore(run.best_seed_score, result.best_seed_score))
                result.best_seed_score = run.best_seed_score;
            if (betterScore(run.score, result.score)) {
                result.route = run.route;
                result.score = run.score;
                result.grid = run.grid;
                result.family = run.family;
            }
        }
    }
    return result;
}

}  // namespace unbound::route_search
