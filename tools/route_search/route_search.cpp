/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "tools/route_search/route_search.hpp"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <map>
#include <numeric>
#include <span>
#include <string>
#include <string_view>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "tools/route_search/route_site.hpp"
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
/// \brief The percentage of a zone's legal k_high points kept, rounded up.
constexpr std::int32_t k_high_keep_pct = 20;

/// \brief Whether (x, y) is a legal spawn for `team` (spawnPickAllowed with no zone owners,
///   reservations or separation).
bool spawnLegal(GameMap const& map, std::uint8_t team, std::int64_t x, std::int64_t y) {
    return spawnPickAllowed(map, team, std::span<std::uint8_t const>{}, static_cast<double>(x),
                            static_cast<double>(y), std::span<SpawnPoint const>{}, 0.0);
}

/// \brief Whether every waypoint of `route` lies inside `bounds`.
bool waypointsInside(PlayBoundsMm const& bounds, Route const& route) {
    auto const inside = [&](RouteWaypoint const& w) {
        return boundsContain(bounds, static_cast<double>(w.x_mm), static_cast<double>(w.y_mm));
    };
    return std::ranges::all_of(route.approach, inside) && std::ranges::all_of(route.ret, inside);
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

/// \brief The pattern search of searchRoute from `start` (score `start_score`).
/// \detail Levels 0..k_max_level over neighbours(), each pass taking the best neighbour by
///   betterScore (ties to the lower index) when it beats the incumbent, else the next level;
///   stops after the last level or before a pass that would take the evaluated neighbours past
///   options.max_rollouts_per_start. Adds every evaluated neighbour to `*rollouts`; returns the
///   final route and its score.
std::pair<Route, RouteScore> patternSearch(GameMap const& map, Route const& start,
                                           RouteScore const& start_score,
                                           SearchOptions const& options, std::int64_t* rollouts) {
    Route incumbent = start;
    RouteScore incumbent_score = start_score;
    std::int64_t used = 0;
    std::int32_t level = 0;
    while (level <= k_max_level) {
        std::vector<Route> const candidates = neighbours(map, incumbent, level);
        if (candidates.empty()) {
            ++level;
            continue;
        }
        if (used + static_cast<std::int64_t>(candidates.size()) > options.max_rollouts_per_start)
            break;
        std::vector<RouteScore> const scores =
            evaluateAll(map, candidates, options.rollout, options.jobs);
        used += static_cast<std::int64_t>(candidates.size());
        *rollouts += static_cast<std::int64_t>(candidates.size());
        std::size_t const best = bestIndex(scores);
        if (betterScore(scores[best], incumbent_score)) {
            incumbent = candidates[best];
            incumbent_score = scores[best];
        } else {
            ++level;
        }
    }
    return {std::move(incumbent), incumbent_score};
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

/// \brief A seed route of `team`, `suit` and `map_name` spawning at `spawn`, approach and policies
///   unset, arrive heights `arrive`.
Route seedBase(std::string_view map_name, std::uint8_t team, suit::SuitType suit,
               RouteWaypoint const& spawn, std::int32_t arrive) {
    Route r;
    r.map_name = std::string{map_name};
    r.team = team;
    r.suit = suit;
    r.weapons = k_route_weapons;
    r.spawn_x_mm = spawn.x_mm;
    r.spawn_y_mm = spawn.y_mm;
    r.enemy_arrive_dz_mm = arrive;
    r.home_arrive_dz_mm = arrive;
    return r;
}

/// \brief One k_site start: its spawn, start waypoints and fixed leading leg policies (the
///   percentages are set per seed).
struct SiteStart {
    RouteWaypoint spawn;
    std::vector<RouteWaypoint> waypoints;
    std::vector<LegPolicy> fixed;
};

}  // namespace

std::vector<RouteWaypoint> legalSpawnGrid(GameMap const& map, std::uint8_t team, SpawnGrid grid) {
    std::vector<RouteWaypoint> out;
    if (grid == SpawnGrid::k_even) {
        constexpr std::array<double, 4> k_fx = {0.125, 0.375, 0.625, 0.875};
        constexpr std::array<double, 2> k_fy = {0.25, 0.75};
        for (std::vector<RouteWaypoint> const& zone : legalZoneGrid(map, team, k_fx, k_fy))
            out.insert(out.end(), zone.begin(), zone.end());
        return out;
    }
    for (std::vector<RouteWaypoint> const& zone_points : legalSpawnGridDenseZones(map, team)) {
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
    }
    return out;
}

std::vector<Route> seedRoutes(GameMap const& map, std::string_view map_name, std::uint8_t team,
                              suit::SuitType suit, SpawnGrid grid, SeedFamily family) {
    if (family == SeedFamily::k_site) {
        std::vector<Route> out;
        for (auto& [route, cls] : siteSeeds(map, map_name, team, suit, grid))
            out.push_back(std::move(route));
        return out;
    }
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
    PlayBoundsMm const bounds = effectivePlayBounds(map);

    std::vector<Route> seeds;
    for (RouteWaypoint const& spawn : legalSpawnGrid(map, team, grid)) {
        for (double lateral : k_lateral) {
            for (std::int64_t behind : k_behind) {
                for (auto const& jet : k_jets) {
                    for (std::size_t pattern = 0; pattern < k_patterns; ++pattern) {
                        for (std::int32_t arrive : k_arrive) {
                            Route r = seedBase(map_name, team, suit, spawn, arrive);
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
                            if (waypointsInside(bounds, r)) seeds.push_back(std::move(r));
                        }
                    }
                }
            }
        }
    }
    return seeds;
}

std::vector<std::pair<Route, SeedClass>> siteSeeds(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit,
                                                   SpawnGrid grid) {
    constexpr std::array<double, 3> k_sides = {0.0, 0.3, -0.3};
    constexpr std::array<std::array<std::int32_t, 2>, 2> k_jets = {{{80, 30}, {60, 20}}};
    constexpr std::array<LegMode, 2> k_rest_modes = {LegMode::k_default, LegMode::k_high};
    constexpr std::array<std::int32_t, 2> k_arrive = {0, 1500};

    std::vector<std::pair<Route, SeedClass>> out;
    std::vector<AccessGate> const gates = accessGates(map, team);
    if (gates.empty()) return out;
    std::vector<SiteStart> starts;
    for (RouteWaypoint const& p : legalSpawnGrid(map, team, grid)) starts.push_back({p, {}, {}});
    for (Launch const& l : spawnLaunches(map, team, suit)) {
        SiteStart st{l.spawn, {l.first}, {}};
        if (l.kind == LaunchKind::k_downhill) {
            st.fixed.push_back(LegPolicy{.mode = LegMode::k_low, .jump = LegJump::k_none});
        } else {
            st.fixed.push_back(
                LegPolicy{.mode = LegMode::k_high, .jump = LegJump::k_disc_45_behind});
            if (l.second) {
                st.waypoints.push_back(*l.second);
                st.fixed.push_back(LegPolicy{.mode = LegMode::k_low, .jump = LegJump::k_none});
            }
        }
        starts.push_back(std::move(st));
    }
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    for (std::size_t si = 0; si < starts.size(); ++si) {
        SiteStart const& st = starts[si];
        RouteWaypoint const e = st.waypoints.empty() ? st.spawn : st.waypoints.back();
        for (std::size_t gi = 0; gi < gates.size(); ++gi) {
            RouteWaypoint const g = gates[gi].gate;
            double const dx = static_cast<double>(g.x_mm - e.x_mm);
            double const dy = static_cast<double>(g.y_mm - e.y_mm);
            for (std::size_t side = 0; side < k_sides.size(); ++side) {
                std::vector<RouteWaypoint> approach = st.waypoints;
                if (k_sides[side] != 0.0) {
                    approach.push_back(RouteWaypoint{
                        std::llround(static_cast<double>(e.x_mm) + 0.5 * dx - k_sides[side] * dy),
                        std::llround(static_cast<double>(e.y_mm) + 0.5 * dy + k_sides[side] * dx)});
                }
                approach.push_back(g);
                SeedClass const cls{static_cast<std::int32_t>(si), static_cast<std::int32_t>(gi),
                                    static_cast<std::int32_t>(side), 0};
                for (auto const& jet : k_jets) {
                    for (LegMode const rest : k_rest_modes) {
                        for (std::int32_t const arrive : k_arrive) {
                            Route r = seedBase(map_name, team, suit, st.spawn, arrive);
                            r.approach = approach;
                            r.policies.assign(r.approach.size() + 2,
                                              LegPolicy{jet[0], jet[1], rest, LegJump::k_none});
                            for (std::size_t i = 0; i < st.fixed.size(); ++i) {
                                r.policies[i].mode = st.fixed[i].mode;
                                r.policies[i].jump = st.fixed[i].jump;
                            }
                            if (!waypointsInside(bounds, r) || !routeShapeValid(r)) continue;
                            out.emplace_back(std::move(r), cls);
                        }
                    }
                }
            }
        }
    }
    return out;
}

std::vector<std::pair<Route, SeedClass>> returnSeeds(
    GameMap const& map, std::uint8_t team, std::span<std::pair<Route, SeedClass> const> bases) {
    std::vector<AccessGate> exits = accessGates(map, team);
    std::ranges::stable_sort(
        exits, [](AccessGate const& a, AccessGate const& b) { return a.drop_mm > b.drop_mm; });
    std::vector<std::pair<Route, SeedClass>> out;
    out.reserve(bases.size() * exits.size());
    for (auto const& [base, cls] : bases) {
        for (std::size_t x = 0; x < exits.size(); ++x) {
            Route r = base;
            r.ret = {exits[x].gate};
            LegPolicy const last = r.policies.back();
            r.policies.insert(r.policies.end() - 1, last);
            SeedClass c = cls;
            c.exit = static_cast<std::int32_t>(x) + 1;
            out.emplace_back(std::move(r), c);
        }
    }
    return out;
}

std::vector<Route> returnLegSeeds(GameMap const& map, Route const& route) {
    constexpr std::array<double, 4> k_lateral = {-0.30, -0.15, 0.15, 0.30};
    std::vector<AccessGate> exits = accessGates(map, route.team);
    std::ranges::stable_sort(
        exits, [](AccessGate const& a, AccessGate const& b) { return a.drop_mm > b.drop_mm; });
    std::vector<RouteWaypoint> candidates;
    for (AccessGate const& g : exits) candidates.push_back(g.gate);
    RouteStands const stands = *routeStands(map, route.team);
    double const ox = static_cast<double>(stands.own.x_mm);
    double const oy = static_cast<double>(stands.own.y_mm);
    double const ex = static_cast<double>(stands.enemy.x_mm);
    double const ey = static_cast<double>(stands.enemy.y_mm);
    double const d = std::hypot(ox - ex, oy - ey);
    double const ux = (ox - ex) / d;
    double const uy = (oy - ey) / d;
    double const mx = (ox + ex) / 2.0;
    double const my = (oy + ey) / 2.0;
    for (double const f : k_lateral) {
        candidates.push_back(
            RouteWaypoint{std::llround(mx - uy * f * d), std::llround(my + ux * f * d)});
    }
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::size_t const a = route.approach.size();
    std::vector<Route> out;
    for (RouteWaypoint const& c : candidates) {
        if (!boundsContain(bounds, static_cast<double>(c.x_mm), static_cast<double>(c.y_mm)))
            continue;
        Route r = route;
        r.ret = {c};
        LegPolicy const last = route.policies.back();
        r.policies.assign(route.policies.begin(),
                          route.policies.begin() + static_cast<std::ptrdiff_t>(a + 1));
        r.policies.push_back(last);
        r.policies.push_back(last);
        out.push_back(std::move(r));
    }
    return out;
}

std::vector<Route> approachEndSeeds(GameMap const& map, Route const& route) {
    constexpr std::array<double, 2> k_behind = {150000.0, 200000.0};
    std::vector<RouteWaypoint> candidates;
    for (AccessGate const& g : accessGates(map, route.team)) candidates.push_back(g.gate);
    RouteStands const stands = *routeStands(map, route.team);
    double const ox = static_cast<double>(stands.own.x_mm);
    double const oy = static_cast<double>(stands.own.y_mm);
    double const ex = static_cast<double>(stands.enemy.x_mm);
    double const ey = static_cast<double>(stands.enemy.y_mm);
    double const d = std::hypot(ex - ox, ey - oy);
    double const vx = (ex - ox) / d;
    double const vy = (ey - oy) / d;
    for (double const b : k_behind)
        candidates.push_back(RouteWaypoint{std::llround(ex + vx * b), std::llround(ey + vy * b)});
    PlayBoundsMm const bounds = effectivePlayBounds(map);
    std::size_t const a = route.approach.size();
    std::vector<Route> out;
    for (RouteWaypoint const& c : candidates) {
        if (!boundsContain(bounds, static_cast<double>(c.x_mm), static_cast<double>(c.y_mm)))
            continue;
        if (a >= 1) {
            Route r = route;
            r.approach[a - 1] = c;
            out.push_back(std::move(r));
        }
        if (a < k_max_waypoints) {
            Route r = route;
            r.approach.push_back(c);
            LegPolicy const enemy_leg = route.policies[a];
            r.policies.insert(r.policies.begin() + static_cast<std::ptrdiff_t>(a), enemy_leg);
            out.push_back(std::move(r));
        }
    }
    return out;
}

std::vector<std::size_t> diverseStartOrder(std::span<SeedClass const> classes,
                                           std::span<RouteScore const> scores) {
    std::vector<std::size_t> sorted(classes.size());
    std::iota(sorted.begin(), sorted.end(), std::size_t{0});
    std::ranges::stable_sort(
        sorted, [&](std::size_t a, std::size_t b) { return betterScore(scores[a], scores[b]); });
    std::map<SeedClass, std::size_t> group_of;
    std::vector<std::vector<std::size_t>> groups;
    for (std::size_t const i : sorted) {
        auto const [it, inserted] = group_of.try_emplace(classes[i], groups.size());
        if (inserted) groups.emplace_back();
        groups[it->second].push_back(i);
    }
    std::vector<std::size_t> out;
    out.reserve(classes.size());
    for (std::size_t rank = 0; out.size() < classes.size(); ++rank) {
        for (std::vector<std::size_t> const& g : groups) {
            if (rank < g.size()) out.push_back(g[rank]);
        }
    }
    return out;
}

SearchResult searchRoute(GameMap const& map, std::string_view map_name,
                         SearchOptions const& options) {
    SearchResult result;
    result.grid = options.grid;
    result.family = options.family;
    std::vector<Route> seeds;
    std::vector<RouteScore> seed_scores;
    std::vector<std::size_t> order;
    if (options.family == SeedFamily::k_site) {
        std::vector<std::pair<Route, SeedClass>> const stage_a =
            siteSeeds(map, map_name, options.team, options.suit, options.grid);
        std::vector<SeedClass> classes;
        for (auto const& [route, cls] : stage_a) {
            seeds.push_back(route);
            classes.push_back(cls);
        }
        seed_scores = evaluateAll(map, seeds, options.rollout, options.jobs);
        std::vector<std::size_t> const order_a = diverseStartOrder(classes, seed_scores);
        std::vector<std::pair<Route, SeedClass>> bases;
        for (std::size_t k = 0; k < std::min(k_return_bases, order_a.size()); ++k)
            bases.push_back(stage_a[order_a[k]]);
        std::vector<Route> stage_b;
        for (auto& [route, cls] : returnSeeds(map, options.team, bases)) {
            stage_b.push_back(std::move(route));
            classes.push_back(cls);
        }
        std::vector<RouteScore> const scores_b =
            evaluateAll(map, stage_b, options.rollout, options.jobs);
        seeds.insert(seeds.end(), std::make_move_iterator(stage_b.begin()),
                     std::make_move_iterator(stage_b.end()));
        seed_scores.insert(seed_scores.end(), scores_b.begin(), scores_b.end());
        order = diverseStartOrder(classes, seed_scores);
    } else {
        seeds = seedRoutes(map, map_name, options.team, options.suit, options.grid, options.family);
        seed_scores = evaluateAll(map, seeds, options.rollout, options.jobs);
        order.resize(seeds.size());
        std::iota(order.begin(), order.end(), std::size_t{0});
        std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
            return betterScore(seed_scores[a], seed_scores[b]);
        });
    }
    result.rollouts = static_cast<std::int64_t>(seeds.size());
    if (seeds.empty()) return result;
    for (RouteScore const& s : seed_scores) ++result.seed_tiers[static_cast<std::size_t>(s.tier)];

    std::size_t const best_seed = bestIndex(seed_scores);
    result.route = seeds[best_seed];
    result.score = seed_scores[best_seed];
    result.best_seed_score = result.score;
    if (options.on_improve) options.on_improve(result);

    std::size_t const starts =
        std::min(order.size(), static_cast<std::size_t>(std::max(options.starts, 0)));
    for (std::size_t k = 0; k < starts; ++k) {
        auto [incumbent, incumbent_score] =
            patternSearch(map, seeds[order[k]], seed_scores[order[k]], options, &result.rollouts);
        if (betterScore(incumbent_score, result.score)) {
            result.route = std::move(incumbent);
            result.score = incumbent_score;
            if (options.on_improve) options.on_improve(result);
        }
        if (options.on_start_done) {
            options.on_start_done(
                StartProgress{options.family, options.grid, static_cast<std::int32_t>(k) + 1,
                              static_cast<std::int32_t>(starts), incumbent_score, result.score});
        }
    }
    return result;
}

DepthResult deepenRoute(GameMap const& map, Route const& base, SearchOptions const& options) {
    DepthResult result;
    result.route = base;
    result.base_score = rollRoute(map, base, options.rollout).score;
    result.score = result.base_score;
    std::vector<Route> seeds = returnLegSeeds(map, base);
    std::vector<Route> approach_end = approachEndSeeds(map, base);
    seeds.insert(seeds.end(), std::make_move_iterator(approach_end.begin()),
                 std::make_move_iterator(approach_end.end()));
    std::vector<RouteScore> const seed_scores =
        evaluateAll(map, seeds, options.rollout, options.jobs);
    result.rollouts = 1 + static_cast<std::int64_t>(seeds.size());
    std::vector<std::size_t> order(seeds.size());
    std::iota(order.begin(), order.end(), std::size_t{0});
    std::ranges::stable_sort(order, [&](std::size_t a, std::size_t b) {
        return betterScore(seed_scores[a], seed_scores[b]);
    });
    std::size_t const starts =
        std::min(order.size() + 1, static_cast<std::size_t>(std::max(options.starts, 0)));
    for (std::size_t k = 0; k < starts; ++k) {
        Route const& start = k == 0 ? base : seeds[order[k - 1]];
        RouteScore const& start_score = k == 0 ? result.base_score : seed_scores[order[k - 1]];
        auto [route, score] = patternSearch(map, start, start_score, options, &result.rollouts);
        if (betterScore(score, result.score)) {
            result.route = std::move(route);
            result.score = score;
        }
        if (options.on_start_done) {
            options.on_start_done(StartProgress{.family = options.family,
                                                .grid = options.grid,
                                                .index = static_cast<std::int32_t>(k) + 1,
                                                .starts = static_cast<std::int32_t>(starts),
                                                .score = score,
                                                .best = result.score,
                                                .base = 0});
        }
    }
    return result;
}

SearchResult searchRouteVariants(GameMap const& map, std::string_view map_name,
                                 SearchOptions const& options, std::span<SeedFamily const> families,
                                 std::span<SpawnGrid const> grids) {
    SearchResult result;
    bool first = true;
    bool forwarded = false;
    RouteScore forwarded_best;
    std::vector<SearchResult> runs;
    for (SeedFamily const f : families) {
        for (SpawnGrid const g : grids) {
            if (legalSpawnGrid(map, options.team, g).empty()) continue;
            SearchOptions per_pair = options;
            per_pair.family = f;
            per_pair.grid = g;
            if (options.on_improve) {
                per_pair.on_improve = [&](SearchResult const& r) {
                    if (forwarded && !betterScore(r.score, forwarded_best)) return;
                    forwarded = true;
                    forwarded_best = r.score;
                    SearchResult combined = r;
                    if (!first) {
                        combined.rollouts += result.rollouts;
                        for (std::size_t t = 0; t < combined.seed_tiers.size(); ++t)
                            combined.seed_tiers[t] += result.seed_tiers[t];
                        if (!betterScore(r.best_seed_score, result.best_seed_score))
                            combined.best_seed_score = result.best_seed_score;
                    }
                    options.on_improve(combined);
                };
            }
            SearchResult const run = searchRoute(map, map_name, per_pair);
            if (run.rollouts == 0) continue;
            runs.push_back(run);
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
    if (options.depth_bases <= 0) return result;
    std::ranges::stable_sort(runs, [](SearchResult const& a, SearchResult const& b) {
        return betterScore(a.score, b.score);
    });
    std::vector<SearchResult> bases;
    for (SearchResult& run : runs) {
        if (bases.size() >= static_cast<std::size_t>(options.depth_bases)) break;
        bool const seen =
            std::ranges::any_of(bases, [&](SearchResult const& b) { return b.route == run.route; });
        if (!seen) bases.push_back(std::move(run));
    }
    for (std::size_t i = 0; i < bases.size(); ++i) {
        std::int32_t const b = static_cast<std::int32_t>(i) + 1;
        SearchOptions per_base = options;
        per_base.family = bases[i].family;
        per_base.grid = bases[i].grid;
        per_base.on_improve = nullptr;
        if (options.on_start_done) {
            per_base.on_start_done = [&](StartProgress const& p) {
                StartProgress q = p;
                q.base = b;
                q.bases = static_cast<std::int32_t>(bases.size());
                options.on_start_done(q);
            };
        }
        DepthResult const deep = deepenRoute(map, bases[i].route, per_base);
        result.rollouts += deep.rollouts;
        if (betterScore(deep.score, result.score)) {
            result.route = deep.route;
            result.score = deep.score;
            result.family = bases[i].family;
            result.grid = bases[i].grid;
            result.depth_base = b;
            if (options.on_improve) options.on_improve(result);
        }
    }
    return result;
}

}  // namespace unbound::route_search
