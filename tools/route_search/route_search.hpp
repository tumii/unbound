/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The route search: a legal spawn grid, a seed family of simple routes over it, and a
// deterministic coarse-to-fine pattern search from the best seeds, rollouts run on worker threads.

namespace unbound::route_search {

/// \brief Which spawn points a search starts from.
/// \todo ISSUE 26-12-02-03 Route search: spawn-grid stderr and Doxygen nits
/// \detail k_even: the 4x2 grid per zone. k_high: the highest 20 % of an 8x8 grid per zone (see
///   legalSpawnGrid).
enum class SpawnGrid : std::uint8_t { k_even, k_high };

/// \brief The legal spawn points of `grid` for `team`.
/// \detail k_even is legalZoneGrid with the fractions below, concatenated; k_high ranks each zone
///   of legalSpawnGridDenseZones. Zones with team_id == team or 0, in map order; per zone its
///   bounding box (polygon: vertex min/max; circle: centre +- radius; other shapes contribute
///   nothing). Points are rounded to whole mm and kept only where spawnPickAllowed(map, team, {},
///   x, y, {}, 0.0) accepts the rounded point. k_even: x-fractions {1/8, 3/8, 5/8, 7/8} (inner) and
///   y-fractions {1/4, 3/4} (outer) of the box, in that order. k_high: the fractions (2i+1)/16, i =
///   0..7, on both axes (y outer, x inner); of a zone's n legal points, the (n * 20 + 99) / 100
///   with the highest spawnSurfaceHeight at the rounded point, highest first, equal heights in grid
///   order. So every zone with a legal point keeps at least one, and every k_high point is one of
///   the zone's legal 8x8 points. Empty when no zone serves the team. Pure.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGrid(GameMap const& map,
                                                               std::uint8_t team,
                                                               SpawnGrid grid = SpawnGrid::k_even);

/// \brief Which seed family a search starts from (see seedRoutes).
enum class SeedFamily : std::uint8_t { k_plain, k_modes };

/// \brief The seed routes, in this order (outermost first): spawn (legalSpawnGrid(map, team, grid)
///   order), lateral {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45}, behind {0, 100000} mm, jet
///   {80/30, 60/20}, then the family's policy pattern, then arrive {0, 1500} mm.
///   k_plain patterns: {every leg k_default/k_none, every leg k_default/k_disc_45_behind}.
///   k_modes patterns: {every leg k_low; every leg k_high; legs 0 and last k_high, the others
///   k_low; every leg k_low with k_disc_45_behind on legs 0 and last}, jump k_none where not
///   named. "last" is leg approach.size() + 1 (seeds have no return waypoints).
/// \pre routeStands(map, team) has a value.
/// \detail With u the plan unit vector own->enemy stand, p = (-u.y, u.x) and d the plan distance:
///   approach = [midpoint + p * lateral * d] plus [enemy + u * behind] when behind > 0 (rounded to
///   mm); ret empty; jet percentages from the jet entry; both arrive_dz = arrive; suit `suit`,
///   k_route_weapons, team `team`, map_name `map_name`, default HumanLimits. Then every seed with
///   a waypoint outside effectivePlayBounds(map) is dropped (the order of the rest kept). Every
///   seed is routeShapeValid, spawns at a spawnPickAllowed point and has every waypoint inside
///   effectivePlayBounds(map). Size = legalSpawnGrid(map, team, grid).size() * 112 for k_plain
///   and * 224 for k_modes, minus the dropped seeds.
[[nodiscard]] std::vector<route::Route> seedRoutes(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit,
                                                   SpawnGrid grid = SpawnGrid::k_even,
                                                   SeedFamily family = SeedFamily::k_plain);

/// \brief Search settings; jobs >= 1, starts >= 1, max_rollouts_per_start >= 0 (0: seeds only);
///   `grid`: the spawn grid and `family` the seed family the seeds start from.
struct SearchOptions {
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t jobs = 1;
    std::int32_t starts = 3;
    std::int32_t max_rollouts_per_start = 1000;
    RolloutOptions rollout;
    SpawnGrid grid = SpawnGrid::k_even;
    SeedFamily family = SeedFamily::k_plain;
};

/// \brief The search's answer: the best route and its score, the best seed's score, how many
///   rollouts ran, how many seeds reached each tier (index = tier), and the spawn grid and seed
///   family the result came from.
struct SearchResult {
    route::Route route;
    route::RouteScore score;
    route::RouteScore best_seed_score;
    std::int64_t rollouts = 0;
    std::array<std::int32_t, 6> seed_tiers{};
    SpawnGrid grid = SpawnGrid::k_even;
    SeedFamily family = SeedFamily::k_plain;
    friend bool operator==(SearchResult const&, SearchResult const&) = default;
};

/// \brief Seeds, then a coarse-to-fine pattern search from the best `starts` seeds.
/// \pre routeStands(map, options.team) has a value and legalSpawnGrid(map, options.team,
///   options.grid) is not empty.
/// \detail Every seedRoutes(map, map_name, options.team, options.suit, options.grid,
///   options.family) seed is rolled out (rollRoute with options.rollout, keep_trace off). The
///   `starts` best seeds by betterScore (ties to the lower seed index; fewer when there are fewer
///   seeds) each start a pattern search over the coordinates, in order: spawn x, spawn y; each
///   approach waypoint x, y; each return waypoint x, y; enemy_arrive_dz_mm, home_arrive_dz_mm; per
///   leg jet_on_pct, jet_off_pct, jump, mode. At level L (0..4) a numeric coordinate steps by 32000
///   >> L mm (positions), max(1, 10 >> L) (percentages) or 1000 >> L mm (arrive heights); the
///   neighbours are +step then -step of each numeric coordinate in that order; after each leg's
///   percentages come that leg's jump toggled (k_none <-> k_disc_45_behind), then its mode advanced
///   by 1, then by 2, cyclically in the order k_default, k_low, k_high. A neighbour is skipped
///   unevaluated when its moved spawn fails spawnPickAllowed, its moved waypoint leaves
///   effectivePlayBounds(map), its leg's percentages break 0 <= off < on <= 100, or its moved
///   arrive height leaves [-5000, 10000]. One pass rolls out every valid neighbour and takes the
///   best by betterScore (ties to the lower neighbour index); when it beats the incumbent the
///   search moves there and repeats the level, otherwise it goes to the next level. A start stops
///   after level 4, or before a pass that would take its evaluated neighbours past
///   max_rollouts_per_start. The result is the best seed, replaced by each start's final route in
///   start order when betterScore ranks that above it. The result is independent of options.jobs
///   (rollouts run on options.jobs threads, every choice is made afterwards by index).
///   !betterScore(result.best_seed_score, result.score) always holds. rollouts = seeds + every
///   evaluated neighbour. result.grid = options.grid, result.family = options.family.
[[nodiscard]] SearchResult searchRoute(GameMap const& map, std::string_view map_name,
                                       SearchOptions const& options);

/// \brief searchRoute once per (family, grid) pair, keeping the best.
/// \pre routeStands(map, options.team) has a value; `families` and `grids` are not empty; at
///   least one grid g has legalSpawnGrid(map, options.team, g) not empty.
/// \detail Pairs in order: families outer, grids inner. Pairs whose grid has an empty
///   legalSpawnGrid are skipped. For the others, searchRoute(map, map_name, options with family =
///   f and grid = g). The result is the first such search's, replaced by a later one's when
///   betterScore(later.score, current.score) (ties keep the earlier); `family` and `grid` are the
///   kept search's. `rollouts` and `seed_tiers` are the sums over the searches run;
///   `best_seed_score` is the best of their best_seed_scores by betterScore (ties to the
///   earlier). So !betterScore(result.best_seed_score, result.score) holds; with one family and
///   one grid the result equals searchRoute's. Independent of options.jobs.
/// \todo ISSUE 26-12-02-04 Route modes: flick restart and empty-grid skip unpinned
[[nodiscard]] SearchResult searchRouteVariants(GameMap const& map, std::string_view map_name,
                                               SearchOptions const& options,
                                               std::span<SeedFamily const> families,
                                               std::span<SpawnGrid const> grids);

}  // namespace unbound::route_search
