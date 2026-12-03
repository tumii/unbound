# PLAN-route-search-depth: a depth stage that restarts the best variant results with return and approach-end seeds

Status: ready
Pair: normal
Backlog source: none. Source is `docs/plans/PLAN-RUNWAY-flag-run-routes.md`, RR-7 "What it is" ("add and remove waypoints in the pattern search, return-leg seeds, a wider lateral or behind family, and spawn-yaw tricks") and State item 4 ("`PLAN-route-search-depth` (not yet written): structural neighbours and restart rounds").
Series: RR-7, part 4 of the route-breadth series. Parts 1-3 (`route-spawn-start`, `route-site-survey`, `route-search-breadth`) and `route-viewer` are merged.
Concept sources: guidance/unbound - gametypes.csv "routes" ("usual exit routes (approx 20[s]) should allow for chasing, setup times for fast routes can take over 45[s]"); guidance/unbound - movement.csv "achivable speeds?" ("on good routes in ctf >300[kp/h] are achievable"). No deviation or under-playtest file touches them.
Owner of the plan: planner + developer.

## Goal

Each variant search stops its pattern search after level 4, and its winner is never searched again from level 0. No search ever adds or removes a waypoint. None of the four site-baseline winners has a return waypoint (`routes/*.json`), although the objective ranks the return first.

This plan adds a depth stage after the variant searches. It takes the best distinct variant results and restarts each one once. The restart pattern-searches from the route itself at level 0, and from its best seeds of two kinds:
- a new return: one waypoint at an exit gate, or at a lateral point of the return line;
- a new approach end: an access gate, or a point far behind the enemy stand.

The probes measured this from the site-baseline winners:
- katabatic_ta: return 24.21 s -> 23.44 s, by a return through the front gate.
- raindance_t1: 19.48 s -> 18.52 s, by an approach through the 270° gate.

The variant phase stays bit-identical to today, and the depth stage replaces the result only when it ranks better. So the default result is never worse than the site baseline.

## Scope

- In:
  1. `returnLegSeeds`: the route with its return replaced by one waypoint. The candidates are each exit gate (by drop) and four lateral points of the return line.
  2. `approachEndSeeds`: the route with its last approach waypoint replaced by, or followed by, an access gate or a behind point at 150 m or 200 m. This is RR-7's "wider behind" family, paid for at depth cost instead of seed cost.
  3. `deepenRoute`: one deterministic restart of a route. The starts are the route and its best seeds; each start runs the pattern search from level 0.
  4. The depth stage in `searchRouteVariants` (`SearchOptions::depth_bases`): it deepens the best distinct variant results and keeps the better result. It is off by default in the library.
  5. CLI `--depth-bases N`: 0 turns the stage off; the default is 4, so the stage is on. The progress lines and the summary name the depth base.
  6. ISSUE 26-12-03-03: the final `--out` write goes through the atomic path, close errors count, and a failed rename removes the `.tmp`.
  7. ISSUE 26-12-03-04: the dangerous_crossing smoke case loses its unneeded search.
- Out (follow-ups or non-goals):
  - Structural neighbours (insert or remove a waypoint inside the pattern search). In route-depth-1 they improved no map over a plain restart (A2 against A1). In the measured combination they made katabatic_ta worse: 2415 ticks in A5 against 2344 in B3, which uses the same seeds without them. Every pass takes its best neighbour greedily, so extra neighbours move the search onto a different path and away from the better basin.
  - More than one restart round: round 2 improved no map in any route-depth-1 arm.
  - Restarts driven by a random generator (`--rng-seed`).
  - A wider lateral seed family. Seeds are the dominant cost (9248-11440 seeds per map against 4440-7300 neighbour rollouts), and one more lateral pair adds 2/7 = 29 % to plain and modes.
  - Spawn-yaw tricks: dropped by the developer, 2026-12-03. The follower's first call already faces leg 0's target (`followRoute` step 2), so no spawn-yaw value changes a rollout.
  - Wall-clock budgets: every budget here counts rollouts.
  - RR-5 rollout checkpoints, RR-3 propulsion, RR-4 stand approach, `betterScore` and the tiers (binding).
  - ISSUE 26-12-01-13, 26-12-02-03 and 26-12-02-04.

## Current state

- `tools/route_search/route_search.hpp/.cpp` (`:route_search_lib`):
  - `searchRoute(map, map_name, options)` builds a seed pool per family and grid, then pattern-searches from the first `options.starts` of the start order.
  - The level loop is inline in `searchRoute` (route_search.cpp lines 448-486). Its neighbours come from the anonymous `neighbours(map, route, level)` (lines 91-158), in this order: spawn x/y ±(32000 >> L); each approach then return waypoint x/y ±step; the arrive heights ±(1000 >> L); per leg the percentages ±max(1, 10 >> L), then the jump toggle, then mode +1, then mode +2.
  - A start stops after level 4, or before a pass that would exceed `max_rollouts_per_start`. No neighbour changes `approach.size()` or `ret.size()`.
  - `searchRouteVariants(map, map_name, options, families, grids)` runs one `searchRoute` per (family, grid) pair, families outer, and keeps the best (ties to the earlier). It forwards `on_improve` only on strict improvement and forwards `on_start_done`. Every result except the kept one is dropped.
  - `returnSeeds` (stage B of `k_site`) crosses the best stage-A bases with each exit gate. The exit order is `accessGates` stably sorted by `drop_mm` descending. Each seed gets one return waypoint, and a copy of the last policy is inserted before the last policy.
  - `evaluateAll` rolls out on `jobs` threads, and every choice is made afterwards by index. `bestIndex` breaks ties to the lower index.
  - `StartProgress{family, grid, index, starts, score, best}` is aggregate-initialised in one place (route_search.cpp line 483).
- `tools/route_search/route_site.hpp`: `accessGates(map, team)` gives gate points 120 m (`k_gate_mm`) from the enemy stand on open sectors, with `drop_mm`. It needs `buildRegionIndex`.
- `tools/route_search/route_io.hpp`: `RouteArgs` and `parseRouteArgs` (the grammar is in its Doxygen). The numeric flags share one `parseInt` branch (route_io.cpp lines 120-140).
- `tools/route_search/route_search_main.cpp`:
  - `writeFile` returns the stream state before the close.
  - `writeFileAtomic` writes `<out>.tmp` and renames it.
  - The final write after the search calls `writeFile` directly (ISSUE 26-12-03-03; the code link is above `writeFile`).
  - The progress line comes from `on_start_done`.
- `route_search_smoke_test.cc`: `DangerousCrossingSiteSeedsApproachThroughAGate` runs a full `searchRoute` that it does not need (ISSUE 26-12-03-04; the code link is above the test).
- Site baseline (runway State; `generated/route-baseline-site/`, JSON also in `routes/`; main `7582842`; default search, team 1, light, 16 jobs):

  | Map | Result | Winner | Shape (A approach, R return) | Wall | Rollouts (seeds + neighbours) |
  |---|---|---|---|---|---|
  | katabatic_ta | t5, return 24.21 s | modes/even | A 2 (lateral, behind 100 m), R 0 | 149 s | 18180 (11440 + 6740) |
  | raindance_t1 | t5, 19.48 s | modes/even | A 1, R 0 | 373 s | 18740 (11440 + 7300) |
  | dangerous_crossing_t2 | t5, 25.31 s | site/even | A 2 (side, tunnel gate), R 0 | 231 s | 13688 (9248 + 4440) |
  | arx_novena_ta | t5, 24.76 s | modes/even | A 1, R 0 | 382 s | 17019 (11440 + 5579) |

  On katabatic_ta the variant bests other than the winner lie within 0.3-1.3 s of it (stderr: 24.68, 24.54, 24.95 s). That is why the stage deepens more than the winner.

## Probe

Both rounds ran from each map's site-baseline route, team 1, light, 16 jobs, with a per-start budget of 1000. A start from the base begins at level 0. Seeds per base: return 8 and approach-end 12 on the open maps, 6 and 8 on dangerous_crossing_t2. Values are return ticks (10 ms each); every result is tier 5.

**Round 1, route-depth-1** (`generated/probe/route-depth-1/`, BASE `eaf6fe6`, no fixes). Sanity passed: every baseline route replayed to its stored score (2421, 1948, 2531, 2476).

| Arm (rounds/starts; struct, ret, app) | katabatic_ta | raindance_t1 | dangerous_crossing_t2 | arx_novena_ta |
|---|---|---|---|---|
| base | 2421 | 1948 | 2531 | 2476 |
| A1 relevel (1/1; -, -, -) | **2415**, 2.8 s | 1948 | 2531 | 2476 |
| A2 struct (1/1; s, -, -) | 2415 | 1948 | 2531 | 2476 |
| A3 rounds (3/3; s, -, -) | 2415 | 1948 | 2531 | 2476 |
| A4 ret (3/3; s, r, -) | 2415 | 1948 | 2531 | 2476 |
| A5 ret+app (3/3; s, r, a) | 2415, 19.8 s | **1852**, 33.9 s | 2531, 14.8 s | 2476, 18.0 s |

Round 2 of every three-round arm improved no map.

Decisions from round 1:
- D1: structural neighbours out.
- D2: one round.
- D3: return seeds out.
- D4: approach-end seeds in.
- D6: depth stage on by default.

**Round 2, route-depth-2** (`generated/probe/route-depth-2/`, BASE `eaf6fe6`, cumulative patch, no fixes). Sanity passed: the baselines replayed again, and A5 reproduced round 1 exactly (return ticks and rollouts 2415/2446, 1852/1740, 2531/888, 2476/728). Every B arm ran one round with 3 starts.

| Arm (struct, ret, app) | katabatic_ta | raindance_t1 | dangerous_crossing_t2 | arx_novena_ta | T (max wall) |
|---|---|---|---|---|---|
| B1 app (-, -, a) | 2415, 1310 rollouts, 11.5 s | 1852, 1105, 23.6 s | 2531, 795, 14.1 s | 2476, 1101, 31.4 s | 31.4 s |
| B2 app+struct (s, -, a) | 2415, 13.1 s | 1852, 29.0 s | 2531, 17.0 s | 2476, 18.2 s | 29.0 s |
| **B3 app+ret (-, r, a)** | **2344**, 1252 rollouts, 10.1 s, armor 500 -> 429 | **1852**, 884, 16.8 s, armor 500 -> 360 | 2531, 998, 17.5 s | 2476, 1109, 26.9 s | **26.9 s** |

The winning shapes:
- katabatic_ta (B3): ret = [(117934, 109846)], the front gate, which is the exit with the largest drop (14943 mm). The pattern search set the return leg to `low` (legs h h h l h); grab tick 7140, capture tick 9484.
- raindance_t1: the 270° access gate (-219463, 264064) appended to the approach, and `home_arrive_dz_mm` lowered from 1937 to 937.

Rule R2 by its letter picks B1. **The developer overrode R2 on these numbers (2026-12-03) and adopted B3.** B3 ties or beats B1 on every map, is strictly better on katabatic_ta, and has the lower T. D5 with T = 26.9 s gives the default depth bases floor(120 / 26.9) = 4.

## Design

All changes are in `tools/route_search/`. There is no new BUILD edge: `:route_search_lib` already depends on `:route_site` and `//src/unbound/route`. No sim, wire, map, route-format or game change.

### Return-leg seeds

Candidates, in order:
1. The `accessGates(map, team)` gate points, stably sorted by `drop_mm` descending (returnSeeds' exit order).
2. The lateral points M + p·f·d for f in {-0.30, -0.15, +0.15, +0.30}. With E and O the enemy and own stands in plan: d = |O - E|, u = (O - E)/d, p = (-u.y, u.x), and M is the midpoint of E and O.

Each candidate c inside `effectivePlayBounds` gives one seed: ret = [c], and the policies are the first A + 1 followed by two copies of the last. So the return leg flies like the home leg, as in stage B. Size <= gates + 4: 8 on the open maps, 6 on dangerous_crossing_t2.

### Approach-end seeds

Candidates, in order:
1. The `accessGates(map, team)` gate points in their order.
2. enemy + v·b for b in {150000, 200000} mm, with v the plan unit vector own -> enemy (beyond the enemy; the plain and modes "behind" seeds use 100000).

Each candidate c inside the bounds gives up to two seeds:
- when A >= 1: approach[A-1] replaced by c;
- when A < 4 (`k_max_waypoints`): c appended, with a copy of `policies[A]` (the enemy leg's) inserted at index A.

Size <= 2·(gates + 2): 12 on the open maps, 8 on dangerous_crossing_t2.

### deepenRoute (one restart)

1. Score the base with `rollRoute`.
2. Seeds = `returnLegSeeds(base)`, then `approachEndSeeds(base)`, rolled out. This order is the probe's and decides ties.
3. Starts: the base first, then the seeds in betterScore order (ties to the lower index), `options.starts` starts in all.
4. Each start runs the pattern search: levels 0..4, with today's steps, neighbour order, skips and per-start budget `max_rollouts_per_start`.
5. Best = the base, replaced by each start's final route that ranks above it.

searchRoute's inline level loop moves into one internal function shared by `searchRoute` (whose results stay bit-identical) and `deepenRoute`. Choices are made by index after `evaluateAll`, so the result is independent of `jobs`. This is exactly arm B3 of route-depth-2 with the default `starts` of 3.

### Depth stage in searchRouteVariants

`SearchOptions::depth_bases` defaults to 0 in the library, which gives today's result unchanged. When it is above 0, after the variant loop:
1. Take the kept variant results (rollouts > 0) in pair order, stably sorted by betterScore.
2. Drop a result whose route equals an earlier one (site/even and site/high can share a launch route).
3. The first `depth_bases` of the rest are the bases.
4. Each base b (1-based, in that order) runs `deepenRoute`, with the options' family and grid set to the base's.
5. The result's rollouts grow by each deepen's rollouts.
6. When a deepen ranks above the result, the result takes its route and score, the base's family and grid, and `depth_base = b`, and `on_improve` is called with it.

`on_start_done` is forwarded with `base = b`. `seed_tiers` and `best_seed_score` stay unchanged.

### Time budget per step

Every budget counts rollouts, so results stay deterministic.

| Step | Rollout cap | Wall (16 jobs) |
|---|---|---|
| Variant phase (unchanged) | as today | 149-382 s (baseline) |
| One depth base | 1 + seeds + starts × max_rollouts_per_start = 1 + 20 + 3 × 1000 = 3021 (open map); 1 + 14 + 3000 = 3015 (dangerous_crossing_t2) | B3: 10.1 s (kata, 1252 rollouts), 16.8 s (raindance, 884), 17.5 s (DC, 998), 26.9 s (arx, 1109) |
| Depth stage (default 4 bases) | 4 × one base | up to about 4 × 26.9 = 108 s per map, assuming the other variant results cost about what the winner does |
| Unit tests (flat course: 4 gates, starts 2, max_rollouts_per_start <= 30) | <= 1 + (8 + 12) + 2 × 30 = 81 per deepen | seconds |
| Smoke depth case (katabatic_ta, starts 2, budget 60, 4 jobs) | <= 1 + 20 + 2 × 60 = 141 | under 30 s |

### CLI

- `--depth-bases N` (N >= 0; default 4; 0 = no depth stage). It is parsed and ignored with `--route` and `--survey`. Main sets `options.depth_bases = args.depth_bases`.
- Progress line per depth start: `route_search: depth base <b>/<n> start <k>/<s> seeds <family> grid <grid> tier <t> return_ms <ms>; best tier <t*> return_ms <ms*>`.
- The summary line gains `depth base <b>` after `won` (0: the variant search's own result).

### ISSUE 26-12-03-03

- `writeFile` closes the stream explicitly and returns false when the close fails.
- `writeFileAtomic` removes `<path>.tmp` (`std::filesystem::remove`, error code ignored) when the write or the rename fails.
- The final `--out` write calls `writeFileAtomic`.
- Delete the code link above `writeFile` and the issue file.

### Public API sketch

```cpp
// route_search.hpp

/// \brief One finished start of a search, for progress output.
struct StartProgress {
    SeedFamily family = SeedFamily::k_plain;
    SpawnGrid grid = SpawnGrid::k_even;
    std::int32_t index = 0;   ///< 1-based start number
    std::int32_t starts = 0;  ///< starts this search (or this deepen) runs
    route::RouteScore score;  ///< the start's final score
    route::RouteScore best;   ///< the search's (or the deepen's) best after it
    std::int32_t base = 0;    ///< 0: a variant search's start; b >= 1: a start of depth base b
};

/// SearchOptions gains `std::int32_t depth_bases = 0;` \detail adds: depth_bases >= 0, the number
///   of distinct variant results searchRouteVariants deepens (0: no depth stage); searchRoute and
///   deepenRoute do not read it.

/// SearchResult gains `std::int32_t depth_base = 0;` ///< 0: the route is a variant search's own
///   result; b >= 1: deepenRoute of depth base b found it.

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
///   on_improve is never called.
[[nodiscard]] DepthResult deepenRoute(GameMap const& map, route::Route const& base,
                                      SearchOptions const& options);

/// searchRouteVariants \detail adds: when options.depth_bases > 0, after the variant searches: the
///   results of the searches that contributed (rollouts > 0), in pair order, stably sorted by
///   betterScore, dropping a result whose route equals an earlier kept one; the first
///   options.depth_bases of them are the bases. For base b = 1, 2, ... in that order:
///   deepenRoute(map, base route, options with family and grid = the base's); rollouts += its
///   rollouts; when betterScore(deep.score, result.score) the result takes deep's route and score,
///   the base's family and grid, and depth_base = b, and options.on_improve (when set) is called
///   with the result. on_start_done is forwarded with base = b. seed_tiers and best_seed_score are
///   not changed by the depth stage. With depth_bases == 0 the result and the callbacks are
///   exactly as without the depth stage (depth_base 0). The forwarded on_improve scores still
///   strictly improve and the last forwarded route and score equal the result's. Still
///   independent of options.jobs; !betterScore(result.best_seed_score, result.score).
```

`route_io.hpp`:
- `RouteArgs` gains `std::int32_t depth_bases = 4;`.
- The grammar adds `[--depth-bases N>=0]`. A bad number or an out-of-range value gives "invalid value for --depth-bases: '<v>'".
- The flag is parsed and ignored with `--route` and with `--survey`.

### Blast radius

- `//tools/route_search:route_search_lib` (route_search.hpp): 11 rdeps, all in `tools/route_search/` plus `//tools/route_replay:route_replay_test` and `//:smoke`.
- `//tools/route_search:route_io` (route_io.hpp): 5 rdeps.
- No shared header outside the package. `StartProgress` and `SearchResult` gain trailing fields; the only aggregate construction is in route_search.cpp.
- Files: route_search.hpp, route_search.cpp, route_io.hpp, route_io.cpp, route_search_main.cpp, route_search_smoke_test.cc (the ISSUE 26-12-03-04 trim), and two issue files deleted. That is 6 edited files in one module, about 80-110 coder turns.

### Derived data

- `routes/*.json` and the per-map numbers in `docs/status/maps.md` and the runway go stale under the new default. The orchestrator re-measures them: the default search per map, into `generated/route-baseline-depth/` and `routes/`.
- Route format: unchanged. A depth route is an ordinary route with up to 4 approach waypoints and one return waypoint. The follower, `routeToJson`, the viewer and `route_replay` already handle that.
- No sim, kernel hash, snapshot, map or layout data.

## Acceptance criteria

- `returnLegSeeds` on `flatFlagCourse()` gives exactly gates + 4 = 8 seeds. Each has ret size 1 and policies equal to the first A + 1 followed by two copies of the last. The first `gates` returns are the exit gates in drop order.
- `approachEndSeeds` on `flatFlagCourse()` gives 2 seeds per candidate for 1 <= A <= 3, and 1 for A = 0 (append) and for A = 4 (replace). Every seed is `routeShapeValid` and keeps the spawn and the return.
- `deepenRoute`:
  - never ranks below its base;
  - satisfies the rollouts relation;
  - has `base_score` equal to `rollRoute(base).score`;
  - gives the same result for 1 and 4 jobs.
- `searchRouteVariants`:
  - with `depth_bases = 0` it equals today's (the existing `SearchRouteVariants*` tests pass unchanged);
  - with `depth_bases = 1` it never ranks below the same call with 0, and its rollouts are that call's plus the deepen's.
- `on_improve` through the depth stage stays strictly improving and ends at the result. `on_start_done` reports depth starts with base >= 1.
- `parseRouteArgs`: `--depth-bases 0` is accepted, `--depth-bases -1` gives the documented error, and the default is 4.
- `route_search --out F` leaves no `F.tmp` after a finished run, and F carries the tier the stdout line reports (`sh_test`, ISSUE 26-12-03-03).
- The DC smoke case calls no `searchRoute` (ISSUE 26-12-03-04).
- The issue files 26-12-03-03 and 26-12-03-04 and their code links are gone.

## Test contract

- `returnLegSeeds` (flat course, 4 gates; laterals at ±240 m and ±120 m off the stand line, inside the 2 km square):
  - count = candidates inside;
  - the first 4 rets equal the `accessGates` points in drop-descending order (stable on equal drops);
  - the lateral points lie on the line through the stands' midpoint, perpendicular to O - E, at ±0.15 d and ±0.30 d (±1 mm), in the order -0.30, -0.15, +0.15, +0.30;
  - the policy rule, for A = 0 (policies.size() == 3) and A = 2;
  - a route that already has return waypoints gets them replaced;
  - approach and spawn are unchanged;
  - a candidate outside the bounds gives no seed (use a course whose bounds cut one lateral point).
- `approachEndSeeds` (flat course):
  - the count per A (0, 1, 3, 4);
  - per candidate, replace comes before append;
  - the first candidates are the gate points in `accessGates` order;
  - the behind points lie on the own->enemy line beyond the enemy, at 150 m and 200 m (±1 mm);
  - the appended leg's policy equals the input's `policies[A]`, and the later policies keep their order;
  - spawn and return are unchanged;
  - a candidate outside the bounds gives no seed (a course whose bounds cut the 200 m point).
- `deepenRoute` (flat course, a seed from `seedRoutes`, `max_rollouts_per_start` 30, starts 1 and 2):
  - jobs 1 == jobs 4;
  - `!betterScore(base_score, score)`;
  - `base_score == rollRoute(base).score`;
  - `score == base_score` when `route == base`;
  - rollouts >= 1 + seeds and <= 1 + seeds + starts × budget;
  - `on_start_done` is called once per start with base 0, index 1..k and starts = k;
  - the result route is valid, legal and bounded.
  - Precondition violations are undefined; do not test them.
- `searchRouteVariants` with depth (flat course, one family, one grid, small budget):
  - bases 0 equals the existing result;
  - bases 1 is never worse;
  - the rollouts sum relation;
  - `depth_base == 1` exactly when the route differs from the bases-0 route;
  - jobs independence;
  - the forwarded `on_improve` strictly improves and its last call equals the result;
  - depth `on_start_done` calls carry base 1.
- `parseRouteArgs`: the flag, its bound, its default, last-wins, and ignored with `--route` and `--survey`.
- ISSUE 26-12-03-03: an `sh_test` tagged `smoke` runs `route_search --map katabatic_ta --seeds plain --spawn-grid even --max-rollouts-per-start 0 --depth-bases 0 --out $TEST_TMPDIR/r.json` (data: the binary and `//maps:katabatic_ta_ubdmap`). It asserts exit 0, no `r.json.tmp`, and a non-empty `r.json` whose `"tier"` matches the stdout line's `tier=`.
- Smoke (`route_search_smoke_test`, katabatic_ta, 4 jobs): deepen the best seed of a seeds-only plain/even search with starts 2 and `max_rollouts_per_start` 60. The result is valid, legal and bounded, does not rank below the base, and its rollouts are <= 1 + seeds + 2 × 60.
- Audit the coder's trim of `DangerousCrossingSiteSeedsApproachThroughAGate`: no search; every site seed valid, legal and bounded; at least one through a gate.
- Do not test: which base wins, return times or tiers on real maps, wall time, the constants (0.15, 0.30, 150 m, 200 m, the default 4) beyond their documented positions, or the progress line's exact text.

## Playtest steps

- P-MOV-40 Route search depth: judge the deepened winners.
  1. After the merge, the orchestrator runs the default search on the four maps (team 1, light, `--out routes/<map>.json`) and keeps stdout and stderr in `generated/route-baseline-depth/`.
  2. Open `./play --configure` > record > routes and roll each route out. Record videos with `tools/route_replay`.
  - Correct:
    - Every map's return time is at most its site-baseline time: katabatic_ta 24.21 s, raindance_t1 19.48 s, dangerous_crossing_t2 25.31 s, arx_novena_ta 24.76 s. The probe expects about 23.4 s on katabatic_ta and 18.5 s on raindance_t1.
    - Where depth won (`depth base` >= 1 in the summary), the route visibly takes a line the straight legs did not. On katabatic_ta the carrier leaves the enemy stand through its front gate, down the slope. On raindance_t1 the runner enters the stand from the 270° side.
  - Wrong:
    - a time worse than the baseline;
    - a return waypoint that sends the carrier away from home without a visible gain in speed;
    - stderr silent for more than a minute during the depth stage.
  - Over-corrected: every winner detours behind the enemy stand, or through a side gate, although a direct line was faster on that map.

## Sequencing

1. `returnLegSeeds` and `approachEndSeeds` (declarations and definitions). This step builds on its own.
2. Move searchRoute's level loop into one internal function, with searchRoute's results unchanged. Add `StartProgress::base`, `DepthResult` and `deepenRoute`.
3. The depth stage in `searchRouteVariants`, with `SearchOptions::depth_bases` and `SearchResult::depth_base`.
4. In `route_io`: `RouteArgs::depth_bases`, the flag and the grammar Doxygen. In `route_search_main.cpp`: `options.depth_bases`, the depth progress line, and `depth base` in the summary.
5. ISSUE 26-12-03-03 in `route_search_main.cpp`: the close check, the `.tmp` cleanup and the atomic final write. Delete the issue file and its code link.
6. ISSUE 26-12-03-04: in `DangerousCrossingSiteSeedsApproachThroughAGate`, delete the `SearchOptions` block, the `searchRoute` call, its two expectations and the ISSUE comment. Then assert `siteSeeds` non-empty and call `expectValidLegalBounded(map, 1, r)` per seed, beside the gate count. Delete the issue file. This is a mechanical trim of an existing case; the tester audits it.

Each step builds and keeps the existing tests green. The plan cannot run beside another plan that touches `tools/route_search/`; it can run beside anything else.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers. Caps: 3021, 3015, 81, 141. Seed counts 8 + 12 and 6 + 8 match the probes' `seeds` rows. Default bases floor(120 / 26.9) = 4.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Search premises carry probe results (route-depth-1 and route-depth-2, BASE `eaf6fe6`, sanity passed in both); derived data listed.
- [x] Playtest and issue IDs are free or exist (P-MOV-40 free; 26-12-03-03 and 26-12-03-04 exist); no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants hold (no sim change; no RNG; every choice by index).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
