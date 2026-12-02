/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <string_view>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The route search: a legal spawn grid, a seed family of simple routes over it, and a
// deterministic coarse-to-fine pattern search from the best seeds, rollouts run on worker threads.

namespace unbound::route_search {

/// \brief The legal spawn grid for `team`: for each spawn zone with team_id == team or 0, in map
///   order, the points at x-fractions {1/8, 3/8, 5/8, 7/8} and y-fractions {1/4, 3/4} of the zone's
///   bounding box (polygon: vertex min/max; circle: centre +- radius; other shapes contribute
///   nothing), y-fraction outer, x-fraction inner, rounded to whole mm and kept only where
///   spawnPickAllowed(map, team, {}, x, y, {}, 0.0) accepts the rounded point. Pure. Empty when no
///   zone serves the team.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGrid(GameMap const& map,
                                                               std::uint8_t team);

/// \brief The seed routes, in this order (outermost first): spawn (legalSpawnGrid order), lateral
///   {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45}, behind {0, 100000} mm, jet {80/30, 60/20}, disc
///   {false, true}, arrive {0, 1500} mm.
/// \pre routeStands(map, team) has a value.
/// \detail With u the plan unit vector own->enemy stand, p = (-u.y, u.x) and d the plan distance:
///   approach = [midpoint + p * lateral * d] plus [enemy + u * behind] when behind > 0 (rounded to
///   mm); ret empty; every policy {jet on, jet off, disc}; both arrive_dz = arrive; suit `suit`,
///   k_route_weapons, team `team`, map_name `map_name`, default HumanLimits. Every seed is
///   routeShapeValid. Size = legalSpawnGrid(map, team).size() * 112.
[[nodiscard]] std::vector<route::Route> seedRoutes(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit);

/// \brief Search settings; jobs >= 1, starts >= 1, max_rollouts_per_start >= 0 (0: seeds only).
struct SearchOptions {
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t jobs = 1;
    std::int32_t starts = 3;
    std::int32_t max_rollouts_per_start = 1000;
    RolloutOptions rollout;
};

/// \brief The search's answer: the best route and its score, the best seed's score, how many
///   rollouts ran, and how many seeds reached each tier (index = tier).
struct SearchResult {
    route::Route route;
    route::RouteScore score;
    route::RouteScore best_seed_score;
    std::int64_t rollouts = 0;
    std::array<std::int32_t, 6> seed_tiers{};
    friend bool operator==(SearchResult const&, SearchResult const&) = default;
};

/// \brief Seeds, then a coarse-to-fine pattern search from the best `starts` seeds.
/// \pre routeStands(map, options.team) has a value and legalSpawnGrid(map, options.team) is not
///   empty.
/// \detail Every seedRoutes(map, map_name, options.team, options.suit) seed is rolled out
///   (rollRoute with options.rollout, keep_trace off). The `starts` best seeds by betterScore
///   (ties to the lower seed index; fewer when there are fewer seeds) each start a pattern search
///   over the coordinates, in order: spawn x, spawn y; each approach waypoint x, y; each return
///   waypoint x, y; enemy_arrive_dz_mm, home_arrive_dz_mm; per leg jet_on_pct, jet_off_pct, disc.
///   At level L (0..4) a numeric coordinate steps by 32000 >> L mm (positions), max(1, 10 >> L)
///   (percentages) or 1000 >> L mm (arrive heights); the neighbours are +step then -step of each
///   numeric coordinate in that order, with each leg's disc flipped after its percentages. A
///   neighbour is skipped unevaluated when its moved spawn fails spawnPickAllowed, its moved
///   waypoint leaves effectivePlayBounds(map), its leg's percentages break 0 <= off < on <= 100,
///   or its moved arrive height leaves [-5000, 10000]. One pass rolls out every valid neighbour
///   and takes the best by betterScore (ties to the lower neighbour index); when it beats the
///   incumbent the search moves there and repeats the level, otherwise it goes to the next level.
///   A start stops after level 4, or before a pass that would take its evaluated neighbours past
///   max_rollouts_per_start. The result is the best seed, replaced by each start's final route in
///   start order when betterScore ranks that above it. The result is independent of options.jobs
///   (rollouts run on options.jobs threads, every choice is made afterwards by index).
///   !betterScore(result.best_seed_score, result.score) always holds. rollouts = seeds + every
///   evaluated neighbour.
/// \todo ISSUE 26-12-01-14 Route search: seed waypoints are not checked against the play bounds
[[nodiscard]] SearchResult searchRoute(GameMap const& map, std::string_view map_name,
                                       SearchOptions const& options);

}  // namespace unbound::route_search
