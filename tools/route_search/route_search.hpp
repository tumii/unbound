/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "src/unbound/route/route.hpp"
#include "src/unbound/world/map_data.hpp"
#include "tools/route_search/route_run.hpp"
#include "unbound/common/suit/suit_type.hpp"

// The route search: a legal spawn grid, a seed family of simple routes over it, and a
// deterministic coarse-to-fine pattern search from the best seeds, rollouts run on worker threads.

namespace unbound::route_search {

/// \brief Which spawn points a search starts from.
/// \detail k_even: the 4x2 grid per zone. k_high: the highest 20 % of an 8x8 grid per zone (see
///   legalSpawnGrid).
enum class SpawnGrid : std::uint8_t { k_even, k_high };

/// \brief The legal spawn points of `grid` for `team`.
/// \detail k_even is legalZoneGrid with the fractions below, concatenated; k_high ranks each zone
///   of legalSpawnGridDenseZones. Zones with team_id == team or 0, in map order; per zone its
///   bounding box (polygon: vertex min/max; circle: centre +- radius; other shapes contribute
///   nothing). Points are rounded to whole mm (std::llround, half away from zero) and kept only
///   where spawnPickAllowed(map, team, {}, x, y, {}, 0.0) accepts the rounded point. k_even:
///   x-fractions {1/8, 3/8, 5/8, 7/8} (inner) and y-fractions {1/4, 3/4} (outer) of the box, in
///   that order. k_high: the fractions (2i+1)/16, i = 0..7, on both axes (y outer, x inner); of a
///   zone's n legal points, the (n * 20 + 99) / 100 with the highest spawnSurfaceHeight at the
///   rounded point, highest first, equal heights in grid order. So every zone with a legal point
///   keeps at least one, and every k_high point is one of the zone's legal 8x8 points. Empty when
///   no zone serves the team. Pure.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGrid(GameMap const& map,
                                                               std::uint8_t team,
                                                               SpawnGrid grid = SpawnGrid::k_even);

/// \brief Which seed family a search starts from (see seedRoutes).
enum class SeedFamily : std::uint8_t { k_plain, k_modes, k_site };

/// \brief Stage-B bases per k_site search (see searchRoute).
inline constexpr std::size_t k_return_bases = 8;

/// \brief The class a k_site seed is grouped by for diverse starts.
/// \detail Stage A (siteSeeds): (start index, gate index, side index, 0), with start index
///   counting the grid points and then the launches, gate index the accessGates order and side
///   index 0, 1, 2 for the side offsets 0, +0.3, -0.3. Stage B (returnSeeds): the base's first
///   three and exit = exit index + 1. Compared lexicographically.
struct SeedClass {
    std::int32_t start = 0;
    std::int32_t gate = 0;
    std::int32_t side = 0;
    std::int32_t exit = 0;
    friend auto operator<=>(SeedClass const&, SeedClass const&) = default;
};

/// \brief The seed routes. k_plain/k_modes, in this order (outermost first): spawn
///   (legalSpawnGrid(map, team, grid) order), lateral {-0.45, -0.30, -0.15, 0, 0.15, 0.30, 0.45},
///   behind {0, 100000} mm, jet {80/30, 60/20}, then the family's policy pattern, then arrive
///   {0, 1500} mm.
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
///   k_site: the routes of siteSeeds(map, map_name, team, suit, grid), in its order; also every
///   seed routeShapeValid, spawning at a spawnPickAllowed point, every waypoint inside
///   effectivePlayBounds(map). Empty when accessGates(map, team) is empty.
/// \pre for k_site also: buildRegionIndex has run on `map`.
[[nodiscard]] std::vector<route::Route> seedRoutes(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit,
                                                   SpawnGrid grid = SpawnGrid::k_even,
                                                   SeedFamily family = SeedFamily::k_plain);

/// \brief Stage A of the k_site seeds, each with its class.
/// \pre routeStands(map, team) has a value; buildRegionIndex has run on `map`.
/// \detail Order, outermost first:
///   start: every legalSpawnGrid(map, team, grid) point (no start waypoints, no fixed legs), then
///   every spawnLaunches(map, team, suit) entry in its order, spawning at its `spawn`: k_downhill
///   start waypoints [first], leg 0 k_low / k_none; k_jump start waypoints [first, second when
///   set], leg 0 k_high / k_disc_45_behind and, when second is set, leg 1 k_low / k_none.
///   gate: every accessGates(map, team) entry in its order.
///   side in {0, +0.3, -0.3}: with E the start's last waypoint (the spawn when it has none) and G
///   the gate point, the side waypoint E + 0.5 (G - E) + side * perp(G - E), perp(dx, dy) = (-dy,
///   dx), rounded to mm; side 0 adds none.
///   jet {80/30, 60/20}; rest mode {k_default, k_high}: the mode of every leg after the start's
///   fixed legs, jump k_none; arrive {0, 1500} mm (both arrive heights).
///   approach = start waypoints, then the side waypoint (when any), then G; ret empty; every
///   leg's percentages from the jet entry; suit `suit`, k_route_weapons, team `team`, map_name
///   `map_name`. A seed with a waypoint outside effectivePlayBounds(map) or failing
///   routeShapeValid is dropped. Class: (start index, gate index, side index, 0). Empty when
///   accessGates(map, team) is empty.
[[nodiscard]] std::vector<std::pair<route::Route, SeedClass>> siteSeeds(GameMap const& map,
                                                                        std::string_view map_name,
                                                                        std::uint8_t team,
                                                                        suit::SuitType suit,
                                                                        SpawnGrid grid);

/// \brief Stage B: each of `bases` crossed with each exit gate.
/// \pre every base has an empty ret and is routeShapeValid, with team `team`; routeStands(map,
///   team) has a value; buildRegionIndex has run on `map`.
/// \detail Exits: accessGates(map, team) stably sorted by drop_mm descending. Base outer, exit
///   inner: the base with ret = [exit gate point] and a copy of the base's last policy inserted
///   before its last policy (so the exit leg flies like the home leg; policies grow by one);
///   class = the base's with exit = exit index + 1. Size = bases.size() * exits. Every result is
///   routeShapeValid.
[[nodiscard]] std::vector<std::pair<route::Route, SeedClass>> returnSeeds(
    GameMap const& map, std::uint8_t team,
    std::span<std::pair<route::Route, SeedClass> const> bases);

/// \brief Indices 0..classes.size()-1 in diverse start order.
/// \pre classes.size() == scores.size().
/// \detail Indices are grouped by class. Groups are ordered by their best member by betterScore
///   (ties to the lower index); within a group members are ordered by betterScore (ties to the
///   lower index). The output is rank 0 of each group in group order, then rank 1 of each group
///   still holding one, and so on: every class's best comes before any class's second. A
///   permutation; one class gives the plain sort; empty input gives empty output. Pure.
[[nodiscard]] std::vector<std::size_t> diverseStartOrder(std::span<SeedClass const> classes,
                                                         std::span<route::RouteScore const> scores);

/// \brief Restart seeds with a new return: `route` with its return replaced by one waypoint.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value; buildRegionIndex has
///   run on `map`.
/// \detail Candidates in order: the accessGates(map, route.team) gate points stably sorted by
///   drop_mm descending (returnSeeds' exit order); then, with E the enemy and O the own stand in
///   plan, d = |O - E|, u = (O - E) / d, p = (-u.y, u.x) and M the midpoint of E and O, the points
///   M + p * f * d for f in {-0.30, -0.15, +0.15, +0.30} in that order, rounded to mm
///   (std::llround). A candidate outside effectivePlayBounds(map) gives no seed. Per candidate c:
///   the route with ret = [c] and policies = its first A + 1 entries (A = approach.size()) followed
///   by two copies of its last entry; spawn, approach, arrive heights, suit, weapons, team,
///   map_name and limits unchanged. Every result is routeShapeValid with ret.size() == 1 and
///   policies.size() == A + 3. Size = candidates inside the bounds. Pure.
[[nodiscard]] std::vector<route::Route> returnLegSeeds(GameMap const& map,
                                                       route::Route const& route);

/// \brief Restart seeds with a new approach end: `route` with its last approach waypoint replaced
///   by, or followed by, an access gate or a point behind the enemy stand.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value; buildRegionIndex has
///   run on `map`.
/// \detail Candidates in order: the accessGates(map, route.team) gate points in their order; then
///   enemy + v * b for b in {150000, 200000} mm, v the plan unit vector from the own to the enemy
///   stand, rounded to mm (std::llround). A candidate outside effectivePlayBounds(map) gives no
///   seed. Per candidate c, in this order: when A >= 1 (A = approach.size()), the route with
///   approach[A-1] = c (policies unchanged); when A < k_max_waypoints, the route with c appended
///   to approach and a copy of policies[A] inserted at index A. Spawn, return, arrive heights,
///   suit, weapons, team, map_name and limits unchanged. Every result is routeShapeValid. Size =
///   (candidates inside) * (1 when A == 0 or A == k_max_waypoints, else 2). Pure.
[[nodiscard]] std::vector<route::Route> approachEndSeeds(GameMap const& map,
                                                         route::Route const& route);

struct SearchResult;

/// \brief One finished start of a search, for progress output.
struct StartProgress {
    SeedFamily family = SeedFamily::k_plain;
    SpawnGrid grid = SpawnGrid::k_even;
    std::int32_t index = 0;   ///< 1-based start number
    std::int32_t starts = 0;  ///< starts this search (or this deepen) runs
    route::RouteScore score;  ///< the start's final score
    route::RouteScore best;   ///< the search's (or the deepen's) best after it
    std::int32_t base = 0;    ///< 0: a variant search's start; b >= 1: a start of depth base b
    std::int32_t bases = 0;   ///< with base >= 1: the depth bases the stage deepens; else 0
};

/// \brief Search settings; jobs >= 1, starts >= 1, max_rollouts_per_start >= 0 (0: seeds only);
///   `grid`: the spawn grid and `family` the seed family the seeds start from.
/// \detail `on_improve`: called on the calling thread each time the search's best changes, first
///   with the best seed, then after each start whose final route ranks above it by betterScore;
///   the passed result carries the rollouts so far, the pool's seed_tiers and best_seed_score,
///   and the search's grid and family. Never called from a worker thread; empty means no call.
///   `on_start_done`: called on the calling thread after each finished start. Neither changes
///   the result. `depth_bases` >= 0: the number of distinct variant results searchRouteVariants
///   deepens (0: no depth stage); searchRoute and deepenRoute do not read it.
struct SearchOptions {
    std::uint8_t team = 1;
    suit::SuitType suit = suit::SuitType::k_light;
    std::int32_t jobs = 1;
    std::int32_t starts = 3;
    std::int32_t max_rollouts_per_start = 1000;
    RolloutOptions rollout;
    SpawnGrid grid = SpawnGrid::k_even;
    SeedFamily family = SeedFamily::k_plain;
    std::function<void(SearchResult const&)> on_improve;
    std::function<void(StartProgress const&)> on_start_done;
    std::int32_t depth_bases = 0;
};

/// \brief The search's answer: the best route and its score, the best seed's score, how many
///   rollouts ran, how many seeds reached each tier (index = tier), the spawn grid and seed
///   family the result came from, and the depth base that found it.
struct SearchResult {
    route::Route route;
    route::RouteScore score;
    route::RouteScore best_seed_score;
    std::int64_t rollouts = 0;
    std::array<std::int32_t, 6> seed_tiers{};
    SpawnGrid grid = SpawnGrid::k_even;
    SeedFamily family = SeedFamily::k_plain;
    /// 0: the route is a variant search's own result; b >= 1: deepenRoute of depth base b found it.
    std::int32_t depth_base = 0;
    friend bool operator==(SearchResult const&, SearchResult const&) = default;
};

/// \brief Seeds, then a coarse-to-fine pattern search from the best `starts` seeds.
/// \pre routeStands(map, options.team) has a value and legalSpawnGrid(map, options.team,
///   options.grid) is not empty; for k_site also buildRegionIndex has run on `map`.
/// \detail The pool: for k_plain/k_modes every seedRoutes(map, map_name, options.team,
///   options.suit, options.grid, options.family) seed, rolled out (rollRoute with options.rollout,
///   keep_trace off), start order by betterScore (ties to the lower seed index). For k_site: stage
///   A = siteSeeds(...), rolled out; the bases are the first k_return_bases of diverseStartOrder
///   over stage A; stage B = returnSeeds(bases), rolled out; pool = stage A then stage B; start
///   order = diverseStartOrder over the pool. The first `starts` of the start order (fewer when the
///   pool is smaller) each start a pattern search over the coordinates, in order: spawn x, spawn y;
///   each approach waypoint x, y; each return waypoint x, y; enemy_arrive_dz_mm, home_arrive_dz_mm;
///   per leg jet_on_pct, jet_off_pct, jump, mode. At level L (0..4) a numeric coordinate steps by
///   32000 >> L mm (positions), max(1, 10 >> L) (percentages) or 1000 >> L mm (arrive heights); the
///   neighbours are +step then -step of each numeric coordinate in that order; after each leg's
///   percentages come that leg's jump toggled (k_none <-> k_disc_45_behind), then its mode advanced
///   by 1, then by 2, cyclically in the order k_default, k_low, k_high. A neighbour is skipped
///   unevaluated when its moved spawn fails spawnPickAllowed, its moved waypoint leaves
///   effectivePlayBounds(map), its leg's percentages break 0 <= off < on <= 100, or its moved
///   arrive height leaves [-5000, 10000]. One pass rolls out every valid neighbour and takes the
///   best by betterScore (ties to the lower neighbour index); when it beats the incumbent the
///   search moves there and repeats the level, otherwise it goes to the next level. A start stops
///   after level 4, or before a pass that would take its evaluated neighbours past
///   max_rollouts_per_start. The result is the best pool seed (ties to the lower index), replaced
///   by each start's final route in start order when betterScore ranks that above it. The result is
///   independent of options.jobs (rollouts run on options.jobs threads, every choice is made
///   afterwards by index). !betterScore(result.best_seed_score, result.score) always holds.
///   rollouts = pool size + every evaluated neighbour; seed_tiers and best_seed_score cover the
///   pool. result.grid = options.grid, result.family = options.family. An empty pool (k_site
///   without gates) gives a default route and scores with rollouts 0.
///   on_improve's calls carry strictly improving scores after the first, and the last call's
///   route and score equal the result's; an empty pool makes no call. on_start_done is called
///   once per start (min(starts, pool size) times) with index 1..starts.
[[nodiscard]] SearchResult searchRoute(GameMap const& map, std::string_view map_name,
                                       SearchOptions const& options);

/// \brief What deepenRoute found: the best route and its score, the base's score and the rollouts
///   it ran.
struct DepthResult {
    route::Route route;
    route::RouteScore score;
    route::RouteScore base_score;
    std::int64_t rollouts = 0;
    friend bool operator==(DepthResult const&, DepthResult const&) = default;
};

/// \brief One restart of `base`: the pattern search again from level 0, from the base and from
///   its best return-leg and approach-end seeds.
/// \pre routeShapeValid(base); spawnPickAllowed(map, base.team, {}, spawn, {}, 0.0) holds;
///   routeStands(map, base.team) has a value; buildRegionIndex has run on `map`;
///   options.starts >= 1; options.max_rollouts_per_start >= 0; options.jobs >= 1.
/// \detail base_score = rollRoute(map, base, options.rollout).score. seeds = returnLegSeeds(map,
///   base) followed by approachEndSeeds(map, base), each rolled out once. Starts: base first,
///   then the seeds in betterScore order (ties to the lower seed index), options.starts starts in
///   all (fewer when there are fewer seeds). Each start runs searchRoute's pattern search (levels
///   0..4, its steps, neighbour order, skips and per-start budget options.max_rollouts_per_start).
///   Result: the base, replaced by each start's final route (in start order) that betterScore
///   ranks above the result so far. rollouts = 1 + seeds.size() + every evaluated neighbour.
///   !betterScore(base_score, score); score == base_score when route == base. Independent of
///   options.jobs. on_start_done is called on the calling thread after every start with family =
///   options.family, grid = options.grid, base = 0, index 1..k and starts = k (the start count);
///   on_improve is never called. options.depth_bases is not read.
[[nodiscard]] DepthResult deepenRoute(GameMap const& map, route::Route const& base,
                                      SearchOptions const& options);

/// \brief searchRoute once per (family, grid) pair, keeping the best.
/// \pre routeStands(map, options.team) has a value; `families` and `grids` are not empty; at
///   least one grid g has legalSpawnGrid(map, options.team, g) not empty; with k_site in
///   `families`, buildRegionIndex has run on `map`. When every search is skipped the result is a
///   default SearchResult (rollouts 0).
/// \detail Pairs in order: families outer, grids inner. Pairs whose grid has an empty
///   legalSpawnGrid are skipped. For the others, searchRoute(map, map_name, options with family =
///   f and grid = g); a search returning rollouts 0 (an empty pool) contributes nothing. The result
///   is the first such search's, replaced by a later one's when betterScore(later.score,
///   current.score) (ties keep the earlier); `family` and `grid` are the kept search's. `rollouts`
///   and `seed_tiers` are the sums over the searches run; `best_seed_score` is the best of their
///   best_seed_scores by betterScore (ties to the earlier). So !betterScore(result.best_seed_score,
///   result.score) holds; with one family and one grid the result equals searchRoute's. Independent
///   of options.jobs.
///   options.on_improve receives a search's call only when its score ranks above every earlier
///   forwarded one by betterScore (the first always passes), with that search's route, score,
///   family and grid, and rollouts, seed_tiers and best_seed_score combined over the searches so
///   far as above. So the forwarded scores strictly improve and the last forwarded route and
///   score equal the returned result's. options.on_start_done is forwarded for every start.
///   Depth stage, when options.depth_bases > 0, after the variant searches: the results of the
///   searches that contributed (rollouts > 0), in pair order, stably sorted by betterScore,
///   dropping a result whose route equals an earlier kept one; the first options.depth_bases of
///   them are the bases. For base b = 1, 2, ... in that order: deepenRoute(map, base route, options
///   with family and grid = the base's); rollouts += its rollouts; when betterScore(deep.score,
///   result.score) the result takes deep's route and score, the base's family and grid, and
///   depth_base = b, and options.on_improve (when set) is called with the result. on_start_done is
///   forwarded with base = b and bases = the number of bases. seed_tiers and best_seed_score are
///   not changed by the depth stage. With depth_bases == 0 the result and the callbacks are exactly
///   as without the depth stage (depth_base 0). The forwarded on_improve scores still strictly
///   improve and the last forwarded route and score equal the result's. Still independent of
///   options.jobs; !betterScore(result.best_seed_score, result.score).
[[nodiscard]] SearchResult searchRouteVariants(GameMap const& map, std::string_view map_name,
                                               SearchOptions const& options,
                                               std::span<SeedFamily const> families,
                                               std::span<SpawnGrid const> grids);

}  // namespace unbound::route_search
