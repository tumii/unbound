# PLAN-route-spawn-grid: a high-start spawn grid, and the search run once per grid

Status: ready
Pair: low
Backlog source: none. Developer decisions in a planning session, 2026-12-02:
- "the starting points shall get a first heuristics that takes only the highest 20% of elevation from the spawn points (starting higher means more kinetic energy and is most likely to yield better results)";
- after probes 1 and 2: `--spawn-grid even|high|both`, default `both`.

Series: `docs/plans/PLAN-RUNWAY-flag-run-routes.md` (RR-4a).
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes). The return time the search minimises is measured against these rows. No deviation file touches them.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The route search starts from today's 4×2 spawn grid only. A second grid, made of the highest fifth of an 8×8 grid per zone, finds faster routes on katabatic_ta and arx_novena_ta, but it loses raindance_t1's capture, because the winning start there is low.
The search is deterministic and independent of `--jobs`, so running it once per grid and keeping the better result gives the best of both on every map measured.
The flag `--spawn-grid even|high|both`, default `both`, makes that the CLI's default.

## Scope

- In:
  - `SpawnGrid` (`k_even`, `k_high`).
  - `legalSpawnGrid`, `seedRoutes` and `SearchOptions` take a grid.
  - `searchRouteGrids` runs `searchRoute` once per grid and keeps the best result.
  - The CLI flag `--spawn-grid even|high|both` (default `both`), plus one stderr line per grid.
- Out:
  - A union grid. Probe 2 measured it worse than either grid alone; see below.
  - More pattern-search starts.
  - Changes to the follower, rollout or ranking.
  - Teams other than the one searched.
  - ISSUE 26-12-01-14 (seed waypoints unbounded) stays open.
  - ISSUE 26-07-31-03 (`spawnSurfaceHeight` on upper ledges) is not fixed here. The ranking uses the function as it is.

## Current state

Read at `868a7e4`.
- `tools/route_search/route_search.hpp/.cpp`:
  - `legalSpawnGrid(map, team)` (`route_search.cpp:139-177`) does the following. For each zone with `team_id == team || 0`, in map order, it takes the bounding box (polygon: vertex min/max; circle: centre ± radius; other shapes are skipped). It then visits x-fractions {1/8, 3/8, 5/8, 7/8} (inner) and y-fractions {1/4, 3/4} (outer), rounds each point with `llround`, and keeps it when `spawnLegal`, i.e. `spawnPickAllowed(map, team, {}, x, y, {}, 0.0)`.
  - `seedRoutes(map, map_name, team, suit)`: 112 seeds per grid point, in grid order.
  - `SearchOptions{team, suit, jobs, starts, max_rollouts_per_start, rollout}`, `SearchResult{route, score, best_seed_score, rollouts, seed_tiers}`, `searchRoute(map, map_name, options)`. The `\detail` says the result is independent of `jobs`.
- `route_io.hpp`: `RouteArgs` and `parseRouteArgs`. The error strings come from the `invalidValue` helper: "invalid value for <f>: '<v>'".
- `route_search_main.cpp:140-165`: `legalSpawnGrid(map, team).empty()` gives exit 1 "no legal spawn point for team <t>". Then it runs `searchRoute`, prints the stderr line "route_search: seed tiers ...; best seed tier ...; jobs ...; <s> s", and prints the stdout line via `printLine` (fields map, team, suit, tier, end, grab_ms, capture_ms, return_ms, armor, max_speed_mm_s, rollouts).
- `spawnSurfaceHeight(map, MilliMeterF64 x, MilliMeterF64 y)` is in `src/unbound/world/spawn_surface.hpp`, target `//src/unbound/world:spawn_surface`. `src/unbound/route/route_follow.cpp:46` calls it as `toMillimetersF64(spawnSurfaceHeight(map, x * mm, y * mm))` (`//unbound/common:units`).
- Tests that call `legalSpawnGrid` or `seedRoutes` with two or four arguments: `route_run_test.cc:110-170` and `route_search_smoke_test.cc:31`. The default argument below keeps them compiling and passing unchanged.
- `docs/status/maps.md` holds the katabatic_ta line (return 25.6 s, 1625 rollouts). The orchestrator updates it.

## Probe evidence

- Round 1: `generated/probe/route-spawn-height-1/`, BASE `868a7e4`. Sanity: the old grid reproduced the baseline line exactly.
- Round 2: `generated/probe/route-spawn-height-2/`, BASE `868a7e4` plus round 1. Sanity: the baseline was reproduced again.
- Every run: full default search, team 1, light, 16 jobs.

| Map | `k_even` (today) | `k_high` | union (rejected) |
|---|---|---|---|
| katabatic_ta | tier 5, return 25 600 ms, armor 500->277, 1625 rollouts | tier 5, return 23 620 ms, armor 500->393, 2201 rollouts | tier 5, 26 680 ms |
| raindance_t1 | tier 5, return 21 720 ms, 1563 rollouts | tier 3, 2126 rollouts | tier 3 |
| dangerous_crossing_t2 | tier 3, 1378 rollouts | tier 3, 2065 rollouts | tier 3 |
| arx_novena_ta | tier 5, return 33 600 ms, 1994 rollouts | tier 5, return 30 050 ms, 2320 rollouts | tier 5, 33 600 ms |

- Every map has one team-1 zone. Its 8×8 grid has 64 legal points, of which `k_high` keeps 13.
- On katabatic_ta the kept points lie at surface heights 49.0-73.4 m, against 9.8-51.4 m for `k_even`'s points.
- Search wall time per grid: 24-51 s.
- `both` therefore gives, per map: katabatic_ta 23 620 ms (high), raindance_t1 21 720 ms (even), dangerous_crossing_t2 tier 3, arx_novena_ta 30 050 ms (high). Each per-grid search is deterministic and independent of `jobs`, so these are the measured values themselves.

## Design

### The high grid

`k_high`, per zone, keeping today's zone filter and bounding box:
1. Take the points at fractions (2i+1)/16 for i = 0..7 on both axes. y is the outer loop and x the inner. Each point is `llround`ed and kept only when `spawnLegal`.
2. Rank the legal points by `spawnSurfaceHeight` at the rounded point, highest first. A stable sort keeps grid order on equal heights.
3. Keep the first ceil(n × 20 / 100) = (n × 20 + 99) / 100, where n is the zone's legal count. So any n >= 1 keeps at least one point, and n = 64 keeps 13.

Zones are appended in map order, and points within a zone in ranked order.
The fraction 20 % is the developer's number. The 8×8 density is the planner's choice, confirmed by the developer ("denser grid, then top 20 %"). Both live as constants in `route_search.cpp`'s anonymous namespace, so they are not public: `k_high_grid_cells = 8`, `k_high_keep_pct = 20`.

### Running per grid

`searchRouteGrids(map, map_name, options, grids)` runs `searchRoute` with `options.grid` = each entry in order.
- The result starts as the first grid's. A later grid's result replaces it only when `betterScore(later.score, current.score)`, so ties go to the earlier grid.
- `rollouts` and `seed_tiers` are summed over all grids.
- `best_seed_score` is the best by `betterScore` over the grids' `best_seed_score`s, with ties to the earlier one.
- `grid` is the winning entry.

`!betterScore(best_seed_score, score)` still holds: each grid's final result is at least as good as its own best seed, and the kept final is at least as good as every grid's final.

### CLI

- `RouteArgs::spawn_grids` (a `std::vector<SpawnGrid>`): `both` gives `{k_even, k_high}`, `even` gives `{k_even}`, `high` gives `{k_high}`; the default is `{k_even, k_high}`. Any other value is "invalid value for --spawn-grid: '<v>'". With `--route` the flag is parsed and ignored.
- `route_io.hpp` includes `route_search.hpp` for `SpawnGrid`, so `:route_io` gets a dep on `:route_search_lib`. There is no cycle: `route_search_lib` does not depend on `route_io`.
- The main calls `searchRouteGrids(map, args.map, options, args.spawn_grids)`.
- The no-legal-spawn check becomes: exit 1 with "no legal spawn point for team <t>" when `legalSpawnGrid(map, team, g)` is empty for every requested grid. `searchRouteGrids` skips a grid whose `legalSpawnGrid` is empty (documented below).
- The stdout line keeps its format. Its `rollouts` field is the sum.
- The stderr "seed tiers" line is printed once per grid, as "route_search: grid <even|high>: seed tiers t0=.. t5=..; best seed tier ..; final tier .. return_ticks ..". Then the existing timing line follows. These lines are not a tested contract.

### Dependencies

`:route_search_lib` gains `//src/unbound/world:spawn_surface` and `//unbound/common:units`. Both are inside the existing `tools/route_search -> world` and `* -> common` rules, so no rule changes.

### Public API sketch

`tools/route_search/route_search.hpp`:

```cpp
/// \brief Which spawn points a search starts from.
/// \detail k_even: today's 4×2 grid per zone. k_high: the highest 20 % of an 8×8 grid per zone
///   (see legalSpawnGrid).
enum class SpawnGrid : std::uint8_t { k_even, k_high };

/// \brief The legal spawn points of `grid` for `team`.
/// \detail Zones with team_id == team or 0, in map order; per zone its bounding box (polygon:
///   vertex min/max; circle: centre ± radius; other shapes contribute nothing). Points are rounded
///   to whole mm and kept only where spawnPickAllowed(map, team, {}, x, y, {}, 0.0) accepts the
///   rounded point.
///   k_even: x-fractions {1/8, 3/8, 5/8, 7/8} (inner) and y-fractions {1/4, 3/4} (outer) of the
///   box, in that order.
///   k_high: the fractions (2i+1)/16, i = 0..7, on both axes (y outer, x inner); of a zone's n
///   legal points, the (n × 20 + 99) / 100 with the highest spawnSurfaceHeight at the rounded
///   point, highest first, equal heights in grid order. So every zone with a legal point keeps at
///   least one, and every k_high point is one of the zone's legal 8×8 points.
///   Empty when no zone serves the team. Pure.
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGrid(GameMap const& map,
                                                               std::uint8_t team,
                                                               SpawnGrid grid = SpawnGrid::k_even);

/// \brief The seed routes over legalSpawnGrid(map, team, grid), in its order (the rest as today).
/// \detail ... (today's text) ... Size = legalSpawnGrid(map, team, grid).size() * 112.
[[nodiscard]] std::vector<route::Route> seedRoutes(GameMap const& map, std::string_view map_name,
                                                   std::uint8_t team, suit::SuitType suit,
                                                   SpawnGrid grid = SpawnGrid::k_even);

/// \brief Search settings; ... `grid`: the spawn grid the seeds start from.
struct SearchOptions {
    // ... existing fields ...
    SpawnGrid grid = SpawnGrid::k_even;
};

/// \brief ... (existing fields) ... `grid`: the spawn grid the result came from.
struct SearchResult {
    // ... existing fields ...
    SpawnGrid grid = SpawnGrid::k_even;
};

// searchRoute: its \detail reads seedRoutes(map, map_name, options.team, options.suit,
// options.grid), its \pre legalSpawnGrid(map, options.team, options.grid) not empty, and it sets
// result.grid = options.grid. Otherwise unchanged.

/// \brief searchRoute once per entry of `grids`, keeping the best.
/// \pre routeStands(map, options.team) has a value; `grids` is not empty; at least one entry g has
///   legalSpawnGrid(map, options.team, g) not empty.
/// \detail Entries whose legalSpawnGrid is empty are skipped. For the others, in order,
///   searchRoute(map, map_name, options with grid = g). The result is the first such search's,
///   replaced by a later one's when betterScore(later.score, current.score) (ties keep the
///   earlier); `grid` is the kept search's grid. `rollouts` and `seed_tiers` are the sums over the
///   searches run; `best_seed_score` is the best of their best_seed_scores by betterScore (ties to
///   the earlier). So !betterScore(result.best_seed_score, result.score) holds, and with one
///   entry the result equals searchRoute's. Independent of options.jobs.
[[nodiscard]] SearchResult searchRouteGrids(GameMap const& map, std::string_view map_name,
                                            SearchOptions const& options,
                                            std::span<SpawnGrid const> grids);
```

`tools/route_search/route_io.hpp`:

```cpp
// RouteArgs gains:
//   std::vector<SpawnGrid> spawn_grids = {SpawnGrid::k_even, SpawnGrid::k_high};
// parseRouteArgs' grammar gains [--spawn-grid even|high|both]: even -> {k_even}, high ->
// {k_high}, both -> {k_even, k_high}; any other value "invalid value for --spawn-grid: '<v>'"
// (the per-flag check, in argv order with the other flags). Ignored with --route.
```

### Blast radius

| Changed target | rdeps |
|---|---|
| `//tools/route_search:route_search_lib` | 5 |
| `//tools/route_search:route_io` | 5 (overlapping) |

- Files: `route_search.hpp`, `route_search.cpp`, `route_io.hpp`, `route_io.cpp`, `route_search_main.cpp`, `BUILD.bazel`. That is 6 files in one module.
- Rough coder turns: 35. No shared header changes.

### Derived data

- `docs/status/maps.md`'s katabatic_ta line, owned by the orchestrator. With the new default it becomes return 23.6 s, armor 500->393, peak 53.6 m/s, 3826 rollouts.
- The route JSONs in `generated/` are untouched. The file format does not change.
- Tests that pick "the best seed of searchRoute(flatFlagCourse(), ...)" use `SearchOptions{}` with its default `k_even`, so their routes do not change.

## Acceptance criteria

1. The API above is in `route_search.hpp` and `route_io.hpp` with its Doxygen. The existing two- and four-argument calls compile unchanged.
2. The last commit's message holds the stdout lines of `bazel run //tools/route_search:route_search -- --map katabatic_ta --jobs 16` and of the same command with `--spawn-grid even`.
   - The `even` line equals `route map=katabatic_ta team=1 suit=light tier=5 end=captured grab_ms=43960 capture_ms=69560 return_ms=25600 armor=500->277 max_speed_mm_s=60090 rollouts=1625` (today's line).
   - The default line equals `route map=katabatic_ta team=1 suit=light tier=5 end=captured grab_ms=55700 capture_ms=79320 return_ms=23620 armor=500->393 max_speed_mm_s=53624 rollouts=3826` (probe round 1's high-grid line, with rollouts 1625 + 2201).
3. The existing tests in `tools/route_search` pass without edits, and so does `bazel test //tools/route_search:route_search_smoke_test --cache_test_results=no`.
4. The gate scripts (`unused_deps.py --check`, `dependency-graph.sh --check`, `check_docs_refs.py --check`) and `tools/run_tests.sh` pass.

## Test contract

New tests go in `tools/route_search/route_run_test.cc` (flat course) and the smoke test (katabatic_ta).

- `legalSpawnGrid(map, team, k_high)`:
  - On `flatFlagCourse()`, for each team:
    - Every point passes `spawnPickAllowed`.
    - The size equals (n × 20 + 99) / 100, where n is the number of the zone's 8×8 points (fractions (2i+1)/16 of the circle's box, rounded) that pass `spawnPickAllowed`. The test computes n itself from the documented fractions.
    - Every point is one of those legal points.
    - The flat course has equal heights everywhere, so the points are the first legal ones in grid order (y outer, x inner).
  - No zone for the team gives an empty result.
  - The default argument equals `k_even`: `legalSpawnGrid(map, t) == legalSpawnGrid(map, t, SpawnGrid::k_even)`.
- `legalSpawnGrid` on katabatic_ta (smoke file):
  - For `k_high`, `spawnSurfaceHeight` is non-increasing along the result.
  - No legal 8×8 point left out of the result lies higher than the result's lowest point.
  - Every point passes `spawnPickAllowed`.
- `seedRoutes(..., grid)`: the size is `legalSpawnGrid(map, team, grid).size() * 112` for both grids, and seed i's spawn is grid point i / 112.
- `searchRouteGrids` on `flatFlagCourse()` with `max_rollouts_per_start` 0 (each grid's seeds take about 3 s on 8 jobs):
  - With one entry, the result equals `searchRoute` with that grid.
  - With `{k_even, k_high}`:
    - `rollouts` and every `seed_tiers` entry are the sums of the two single-grid searches.
    - `score` is the better of the two by `betterScore`, with ties to `k_even`, and `grid` names that search.
    - `!betterScore(best_seed_score, score)`.
  - The order matters only on ties: neither `betterScore(a, b)` nor `betterScore(b, a)` holds between the scores of `{k_high, k_even}` and `{k_even, k_high}`.
  - The result is the same for jobs 1 and 4.
- `parseRouteArgs`:
  - `--spawn-grid even`, `high` and `both` give `{k_even}`, `{k_high}` and `{k_even, k_high}`; absence gives `{k_even, k_high}`; a repeat lets the last win.
  - "x" and "Both" give "invalid value for --spawn-grid: 'x'" (and the same for 'Both').
  - A trailing `--spawn-grid` gives "missing value for --spawn-grid".
- Smoke: acceptance 2 is the end-to-end run, recorded in the commit message.
- Do not test: the 20 % and 8×8 constants by value, wall times, the stderr lines, katabatic_ta's 13 kept points.

## Playtest steps

None of its own. P-MOV-34 and P-MOV-35 judge the faster routes. After this lands, the developer runs the CLI on the four maps and makes replays of the results (the map runs; runway).

## Sequencing

1. `route_search.hpp/.cpp`: `SpawnGrid`, the grid parameter on `legalSpawnGrid` and `seedRoutes`, `SearchOptions::grid`, `SearchResult::grid`, `searchRoute` passing the grid. BUILD deps. The default stays `k_even`, so the tree stays green and unchanged.
2. `searchRouteGrids`.
3. `route_io.hpp/.cpp`: `RouteArgs::spawn_grids` and the flag. BUILD dep `:route_io -> :route_search_lib`.
4. `route_search_main.cpp`: call `searchRouteGrids`, the per-grid stderr lines, the empty-grid check. Run acceptance 2 and commit with both lines.

Runs in parallel with any plan outside `tools/route_search/`.

## Out of scope / follow-ups

- RR-4 for dangerous_crossing_t2: tier 3 under every grid. Both grids grab and fail to get home.
- More pattern-search starts as a cheaper alternative to a second grid. This is unmeasured and would need its own probe.
- Probe lesson for the runway: seed rank predicts the final result poorly. A grid change matters through which seeds the search refines, so compare grids by final results, never by seed tiers.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (the developer's 20 %, the planner's 8×8, probe values).
- [x] Every "Current state" claim is cited from code read at `868a7e4`.
- [x] Search premise carries probe results with passed sanity lines (rounds 1 and 2). Derived data listed.
- [x] No new playtest or issue IDs; existing issue IDs exist.
- [x] No new dependency edge between packages; no include cycle (route_io -> route_search_lib only).
- [x] Blast radius filled in; 6 files, one module.
- [x] Simulation invariants untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
