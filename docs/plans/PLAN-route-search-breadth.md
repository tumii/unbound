# PLAN-route-search-breadth: seeds from the site survey, diverse starts, safe long runs

Status: ready
Pair: normal
Backlog source: developer requests in planning sessions:
- 2026-12-02: "parameterize the route search for an exhaustive overnight run"; "improve the algorithm before I let it run for hours".
- 2026-12-03: "investigate the enemy flag base first ... this shall shape the leg waypoint generation. for the starts, there shall also be initial "thought" put into where to start ... a 40s setup may be worth it for a 5s "no touch ground" return".

No backlog file.
Series: RR-7, part 3 of the route-breadth series (`docs/plans/PLAN-RUNWAY-flag-run-routes.md`). Parts 1 (`route-spawn-start`) and 2 (`route-site-survey`) are merged. `PLAN-route-viewer` runs before or beside this plan (disjoint files). Part 4, `PLAN-route-search-depth` (structural neighbours, restart rounds), comes after.
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s; no or only highly visible back-to-front routes); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes). No deviation file touches them.
Owner of the plan: planner + developer.

## Goal

The search seeds routes as straight lines with lateral offsets. The site survey now knows the gates through which a runner can fly into and out of the enemy stand, and the launches where a spawn meets a long downslope. This plan builds a third seed family from those pieces: launch → optional side waypoint → approach gate → stand → optional exit gate → home. Each search then refines one start per distinct route shape instead of three near-identical ones, and long runs report progress and keep their best route on disk. On dangerous_crossing_t2 the measured family turns today's tier-4 baseline into a clean capture.

## Scope

- In:
  1. **Site seed family** `SeedFamily::k_site`, stage A: plain spawns and survey launches × approach gates × {direct, ±0.3 side waypoint} × jet × mode × arrive, with no return waypoint.
  2. **Stage B**: the best 8 stage-A routes (diverse order) × each exit gate as one return waypoint. The start pool is A ∪ B.
  3. **Diverse start order** for `k_site`: starts are taken round-robin over seed classes, best class first.
  4. **Play-bounds filter** on every family's seeds. This closes ISSUE 26-12-01-14.
  5. **CLI**: `--seeds site|all`; the default becomes all three families.
  6. **Progress and checkpoints**: one stderr line per finished start, and `--out` rewritten atomically whenever the global best improves.
  7. **One spawn-grid routine**: `legalSpawnGrid(k_high)` is built on `legalSpawnGridDense`, and `spawnLaunches`' `\pre` is fixed. This closes ISSUE 26-12-03-01.
- Out:
  - Changing `betterScore` or the tiers (binding; the developer confirmed return-first on 2026-12-03).
  - Diverse starts for `k_plain`/`k_modes`. They keep today's top-k, so adding the site family can only add to today's results.
  - Structural neighbours and restart rounds (`--rounds`, `--rng-seed`): part 4.
  - Rollout checkpoints (RR-5), time budgets, new propulsion (RR-3), and the elevated-stand final approach (RR-4).
  - Changing the survey's gate or launch rules.

## Current state

- `tools/route_search/route_search.hpp/.cpp` (`:route_search_lib`):
  - `SeedFamily { k_plain, k_modes }`. `seedRoutes(map, map_name, team, suit, grid, family)` gives the lateral × behind × jet × pattern × arrive seeds, 112 or 224 per spawn point, with no bounds check (ISSUE 26-12-01-14).
  - `searchRoute` rolls out all seeds (`evaluateAll` on `jobs` threads; choices by index), sorts them by `betterScore` (ties to the lower index) and pattern-searches from the first `starts`. Each start stops after level 4 or at `max_rollouts_per_start` (which never binds today: about 260 rollouts per start).
  - `searchRouteVariants(map, name, options, families, grids)` runs one search per (family, grid), families outer, and keeps the best (ties to the earlier).
  - `legalSpawnGrid(map, team, grid)`: `k_even` 4×2, or `k_high` = the top 20 % per zone of the 8×8 legal points, with its own zone/box/grid code.
- `tools/route_search/route_site.hpp/.cpp` (`:route_site`; only the binary depends on it today):
  - `accessGates(map, team)`: gates of the enemy stand, each a 120 m point on an open sector, with `drop_mm`. Exits use the same gates.
  - `spawnLaunches(map, team, suit)`: at most 6 downhill then 6 jump launches. `first` is the bottom (downhill) or the landing point (jump); `second` is the bottom after a jump.
  - `legalSpawnGridDense(map, team)`: a copy of `legalSpawnGrid`'s zone/box/grid code (ISSUE 26-12-03-01). `spawnLaunches` declares `\pre routeStands(...)` but never reads the stands.
  - Gates, launches and the survey need `buildRegionIndex` first (the binary calls it on `--survey`; ISSUE 26-11-25-15).
- `route_io.hpp`: `RouteArgs::seed_families` defaults to `{k_plain, k_modes}`. `--seeds plain|modes|both`.
- `route_search_main.cpp`: writes `--out` once at the end (`writeFile`, `std::ofstream`). It prints one stderr summary (`seeds <family> grid <grid> won; seed tiers ...`) whose family ternary knows only plain/modes (line 169).
- Every route starts airborne at the spawn (`route::startRouteRun`), and a pending leg-0 jump holds the jet (`followRoute` (5b)).
- Air-start baseline (orchestrator, main `6671119`, default search, team 1, light, 16 jobs; `generated/route-baseline-air/`): katabatic_ta t5 24.21 s; raindance_t1 t5 19.48 s; dangerous_crossing_t2 t4 28.80 s; arx_novena_ta t5 24.76 s.
- Issues touched: closes 26-12-01-14 and 26-12-03-01. Leaves 26-12-01-13, 26-12-02-03 and 26-12-02-04 alone.

## Probe result

Probe route-breadth-1, `generated/probe/route-breadth-1/`, BASE `6671119`. Sanity passed: the baseline katabatic_ta route replays to tier 5, return 24210 ms, armor 500 -> 416. The scratch family was stage A crossed with {no exit, each exit gate} in one stage: 9600 seeds per grid on the open maps and 2880 on DC.

| Map | Baseline | Site family alone (both grids, 3 starts) | Winner's shape |
|---|---|---|---|
| katabatic_ta | t5 24.21 s | t5 24.95 s | high-grid spawn, one gate, no side waypoint |
| raindance_t1 | t5 19.48 s | t5 28.02 s | top downhill launch, side waypoint, gate, **exit gate** |
| dangerous_crossing_t2 | **t4** 28.80 s | **t5 25.31 s**, armor 500 -> 306 | even spawn, side waypoint, **tunnel gate** (abs 152°) |
| arx_novena_ta | t5 24.76 s | t5 35.65 s | downhill launch, side waypoint, gate, **exit gate** |

Seeds-only time per grid: 75 s (kata), 174 s (raindance), 35 s (DC), 212 s (arx). The full site searches took 102-595 s.

Decisions under the probe's fixed rules:
- E1, the site family joins the default: it reaches tier 5 on DC. On the other maps the variants search keeps the better family, so the default result is never worse than plain/modes alone.
- E2, exits stay: two of four winners use an exit gate.
- E3, two stages: seeds-only exceeded 60 s, so exits are crossed only with the best 8 bases. Stage A then has 1/5 of the open-map seeds (1920 instead of 9600; see the counts below).

## Design

All changes are in `tools/route_search/`. New edge: `:route_search_lib -> :route_site`, inside the package; the BUILD dep is added. No `scripts/dependency_rules.txt` change (same module). No sim, wire, map, route-format or game change.

### Site seeds, stage A

`siteSeeds(map, map_name, team, suit, grid)`, the `k_site` branch of `seedRoutes`, in this order (outermost first):
- **start**: first every `legalSpawnGrid(map, team, grid)` point (kind plain, no waypoints, no fixed policies); then every `spawnLaunches(map, team, suit)` entry in its order:
  - downhill: waypoints [first]; leg 0 mode k_low, jump k_none;
  - jump: waypoints [first, second when set]; leg 0 mode k_high, jump k_disc_45_behind; leg 1 (when second is set) mode k_low, jump k_none;
- **gate**: every `accessGates(map, team)` entry in its order;
- **side** in {0, +0.3, -0.3}. With E the start's last waypoint (the spawn when it has none) and G the gate, the side waypoint is E + 0.5 (G - E) + side · perp(G - E), with perp(dx, dy) = (-dy, dx), rounded to mm. Side 0 adds no waypoint;
- **jet** in {80/30, 60/20};
- **rest mode** in {k_default, k_high}: the mode of every leg after the start's fixed legs (jump k_none);
- **arrive** in {0, 1500} mm (both arrive heights).

approach = start waypoints + [side waypoint] + [gate]; ret empty; every leg's percentages from the jet entry; suit, k_route_weapons, team and map_name as in `seedRoutes`. A seed is dropped when any waypoint lies outside `effectivePlayBounds(map)` or `routeShapeValid` fails. The waypoint count is at most 2 + 1 + 1 = 4 = `k_max_waypoints`. On an open map with 8 plain points and 12 launches: 20 × 4 × 3 × 2 × 2 × 2 = 1920 seeds, about 15 s with 16 jobs (probe rate: 9600 seeds in 75 s on kata).

Seed class (for diverse starts): (start index, gate index, side index), in the order above.

### Stage B and the start pool (k_site only)

- Stage A is rolled out (`evaluateAll`), then ordered by `diverseStartOrder` over its classes.
- The first `k_return_bases` = 8 of that order are the bases.
- Each base is crossed with each exit gate, in exit order: `accessGates` sorted by `drop_mm` descending, ties keeping gate order. The exit gate becomes ret = [exit gate]; its leg (leg A+1) gets a copy of the base's last policy, inserted before the own-stand leg, so `policies.size()` grows by one. A route whose base already has `k_max_waypoints` return waypoints cannot occur (stage A has none).
- Its class is (base's class, exit index + 1); stage A classes use exit 0.
- That is up to 8 × 4 = 32 more rollouts per search.
- Pool = stage A then stage B, with scores. Start order = `diverseStartOrder(pool classes, pool scores)`. `--starts N` takes the first N. `seed_tiers` and `best_seed_score` cover the whole pool.

### Diverse start order

`diverseStartOrder(classes, scores)`: group indices by class. Order the groups by their best member (betterScore, ties to the lower index), and within a group by betterScore (ties to the lower index). The result is rank 0 of every group in group order, then rank 1 of every group, and so on. So with N >= the number of classes, every class's best route is refined before any class's second.

### Bounds filter on every family

`seedRoutes` drops `k_plain`/`k_modes` seeds with a waypoint outside `effectivePlayBounds(map)`. The documented size becomes "points × 112 (224) minus the dropped seeds". On `flatFlagCourse` nothing is dropped, so the existing size tests hold.

### Defaults and CLI

- `--seeds plain|modes|both|site|all`: `both` = {k_plain, k_modes} as today; `site` = {k_site}; `all` = {k_plain, k_modes, k_site}, also the new default.
- The summary prints `site` for k_site.
- Default wall time per map rises by the two site searches (k_site runs once per grid; its launches repeat in both, which is accepted to keep `searchRouteVariants` unchanged).

### Progress and checkpoints

- `SearchOptions::on_improve` (`std::function<void(SearchResult const&)>`, default empty): called on the calling thread, in search order, each time the search's best changes. That includes the first time (the best seed), so the calls rank strictly improving after the first.
- `searchRouteVariants` forwards a search's call only when it ranks above the variants' best so far (the first search's first call always passes). It passes the result with that search's family and grid, and rollouts and seed_tiers summed so far.
- `SearchOptions::on_start_done` (`std::function<void(StartProgress const&)>`, default empty): called after every finished start.
- `route_search_main.cpp`:
  - prints per start: `route_search: start <k>/<n> seeds <plain|modes|site> grid <even|high> tier <t> return_ms <r>; best tier <t*> return_ms <r*>` (r = -1 without capture);
  - with `--out`, writes `routeToJson(best, stands, score)` to `<out>.tmp` and renames it onto `<out>` on every forwarded improvement;
  - the final write stays.
- No new flags.

### One spawn-grid routine (ISSUE 26-12-03-01)

- `route_site.hpp` gains `legalZoneGrid(map, team, fractions_x, fractions_y)`: the one zone, box and grid routine, returning the legal points per zone.
- `legalSpawnGridDenseZones` is `legalZoneGrid` with the 8×8 fractions, and `legalSpawnGridDense` is its concatenation.
- In `route_search.cpp`, `legalSpawnGrid` keeps its signature and results and deletes its own zone code: `k_even` is `legalZoneGrid` with the 4×2 fractions, concatenated; `k_high` is the top 20 % per zone of `legalSpawnGridDenseZones`.
- `spawnLaunches`' `\pre` drops `routeStands` (it reads no stands) and says instead that `buildRegionIndex` has run when the map has regions (its surface samples need it).

### Public API sketch

```cpp
// route_site.hpp (additions/changes)
/// \brief The legal points of a fractions grid per zone of `team`: zones with team_id == team or
///   0, in map order, one inner vector per such zone with a polygon or circle footprint; per zone
///   its bounding box (polygon: vertex min/max; circle: centre +- radius), the points (x0 + (x1 -
///   x0) * fx, y0 + (y1 - y0) * fy) for fy in fractions_y (outer) and fx in fractions_x (inner),
///   rounded to whole mm, kept where spawnPickAllowed(map, team, {}, x, y, {}, 0.0) accepts them.
///   Pure.
[[nodiscard]] std::vector<std::vector<route::RouteWaypoint>> legalZoneGrid(
    GameMap const& map, std::uint8_t team, std::span<double const> fractions_x,
    std::span<double const> fractions_y);

/// \brief legalZoneGrid with the fractions (2i+1)/16, i = 0..7, on both axes. Pure.
[[nodiscard]] std::vector<std::vector<route::RouteWaypoint>> legalSpawnGridDenseZones(
    GameMap const& map, std::uint8_t team);

/// \brief legalSpawnGridDenseZones concatenated in zone order. Pure. (Doxygen as today, without
///   the ISSUE todo.)
[[nodiscard]] std::vector<route::RouteWaypoint> legalSpawnGridDense(GameMap const& map,
                                                                    std::uint8_t team);

/// \brief (spawnLaunches: \pre replaced by "buildRegionIndex has run on `map` when it has
///   regions"; the rest unchanged.)

// route_search.hpp
/// \brief Which seed family a search starts from (see seedRoutes).
enum class SeedFamily : std::uint8_t { k_plain, k_modes, k_site };

/// \brief (legalSpawnGrid: k_high = per zone of legalSpawnGridDenseZones, the (n * 20 + 99) / 100
///   points with the highest spawnSurfaceHeight, highest first, ties in grid order; k_even =
///   legalZoneGrid with x {1/8, 3/8, 5/8, 7/8}, y {1/4, 3/4}, concatenated. Results unchanged
///   from today.)

/// \brief Stage-B bases per k_site search.
inline constexpr std::size_t k_return_bases = 8;

/// \brief A seed and the class diverse starts group it by.
/// \detail `cls`: k_site stage A (start index, gate index, side index, 0); stage B the base's
///   first three and exit index + 1 (exit order: accessGates by drop_mm descending, ties in gate
///   order). Compared lexicographically.
struct SeedClass {
    std::int32_t start = 0;
    std::int32_t gate = 0;
    std::int32_t side = 0;
    std::int32_t exit = 0;
    friend auto operator<=>(SeedClass const&, SeedClass const&) = default;
};

/// \brief The seed routes (see the per-family order below).
/// \pre routeStands(map, team) has a value; for k_site, buildRegionIndex has run on `map`.
/// \detail k_plain/k_modes: as today, then every seed with a waypoint outside
///   effectivePlayBounds(map) is dropped (order of the rest kept); size = points * 112 (224)
///   minus the dropped seeds. k_site: stage A in the order of the plan's "Site seeds, stage A"
///   (start: grid points, then spawnLaunches(map, team, suit); gate; side {0, +0.3, -0.3}; jet
///   {80/30, 60/20}; rest mode {k_default, k_high}; arrive {0, 1500}), seeds with a waypoint
///   outside the bounds or not routeShapeValid dropped. Every seed of every family is
///   routeShapeValid, spawns at a spawnPickAllowed point and has every waypoint inside
///   effectivePlayBounds(map).
[[nodiscard]] std::vector<route::Route> seedRoutes(...);  // signature unchanged

/// \brief seedRoutes(k_site) with each seed's class, in the same order (stage A).
/// \pre as seedRoutes with k_site.
[[nodiscard]] std::vector<std::pair<route::Route, SeedClass>> siteSeeds(
    GameMap const& map, std::string_view map_name, std::uint8_t team, suit::SuitType suit,
    SpawnGrid grid);

/// \brief Stage B: each of `bases` (in order) crossed with each exit gate of accessGates(map,
///   team) sorted by drop_mm descending (ties in gate order): ret = [exit gate], leg A+1's
///   policy a copy of the base's last policy inserted before the own-stand leg; class = base's
///   with exit = exit index + 1. Base outer, exit inner. Every result is routeShapeValid.
/// \pre every base has an empty ret and is routeShapeValid; routeStands(map, team) has a value;
///   buildRegionIndex has run.
[[nodiscard]] std::vector<std::pair<route::Route, SeedClass>> returnSeeds(
    GameMap const& map, std::uint8_t team,
    std::span<std::pair<route::Route, SeedClass> const> bases);

/// \brief Indices 0..classes.size()-1 in diverse start order.
/// \pre classes.size() == scores.size().
/// \detail Group by class; groups ordered by their best member by betterScore (ties to the
///   lower index); within a group by betterScore (ties to the lower index); output rank 0 of
///   each group in group order, then rank 1 of each group still holding one, and so on. A
///   permutation; empty input gives empty output. Pure.
[[nodiscard]] std::vector<std::size_t> diverseStartOrder(std::span<SeedClass const> classes,
                                                         std::span<route::RouteScore const> scores);

/// \brief One finished start of a search, for progress output.
struct StartProgress {
    SeedFamily family = SeedFamily::k_plain;
    SpawnGrid grid = SpawnGrid::k_even;
    std::int32_t index = 0;   ///< 1-based start number
    std::int32_t starts = 0;  ///< starts this search runs
    route::RouteScore score;  ///< the start's final score
    route::RouteScore best;   ///< the search's best after it
};

/// \brief Search settings (fields as today, plus:)
/// \detail `on_improve`: called on the calling thread each time the search's best changes,
///   first with the best seed, then after each start whose final route ranks above it; never
///   called from a worker thread; empty = no call. `on_start_done`: called after each start.
///   Neither changes the result.
struct SearchOptions {
    // ...existing fields...
    std::function<void(SearchResult const&)> on_improve;
    std::function<void(StartProgress const&)> on_start_done;
};

/// \brief (searchRoute: for k_plain/k_modes unchanged apart from the bounds filter. For k_site:
///   stage A = siteSeeds, rolled out; bases = the first k_return_bases of diverseStartOrder over
///   stage A; stage B = returnSeeds(bases), rolled out; pool = A then B; starts = the first
///   `starts` of diverseStartOrder over the pool; the pattern search per start as today. rollouts
///   = pool size + evaluated neighbours; seed_tiers and best_seed_score over the pool. The result
///   is independent of options.jobs and !betterScore(best_seed_score, score) holds, for every
///   family. on_improve's calls carry strictly improving scores after the first, and the last
///   call's route and score equal the result's.)
/// \pre (k_site also: buildRegionIndex has run on `map`.)

/// \brief (searchRouteVariants: forwards options.on_improve only for a search result that ranks
///   above every earlier forwarded one (the first always), with that search's family and grid;
///   on_start_done forwarded for every start. The last forwarded result's route and score equal
///   the returned result's.)
```

`route_io.hpp`: `--seeds plain|modes|both|site|all`; the default `seed_families` becomes `{k_plain, k_modes, k_site}`. Grammar Doxygen updated; errors unchanged. `route_search_main.cpp`:
- calls `buildRegionIndex(&map)` before every search, not only on `--survey`;
- prints the progress line;
- does the atomic checkpoint writes;
- prints `site` in the summary.

### Blast radius

- `//tools/route_search:route_search_lib`: 9 rdeps. `:route_site`: gains `:route_search_lib` as a dependent. `:route_io`: 5. Nothing outside `tools/route_search/`.
- Files: `route_search.hpp/.cpp`, `route_site.hpp/.cpp`, `route_io.hpp/.cpp`, `route_search_main.cpp`, `BUILD.bazel`, plus the existing tests whose defaults change (`route_io_test.cc` pins the default families). That is 9 files and one module, about 110-140 coder turns.

### Derived data

- `docs/status/maps.md`'s per-map numbers go stale under the new default. The orchestrator re-measures them (the default search per map, written to `generated/route-baseline-site/`).
- No game data, no route-format change (stage-B routes are ordinary routes with one return waypoint).

## Acceptance criteria

- Every `seedRoutes` seed of each family on katabatic_ta, dangerous_crossing_t2 and `flatFlagCourse()` is `routeShapeValid`, starts on a `spawnPickAllowed` point, and has every waypoint inside `effectivePlayBounds`.
- On `flatFlagCourse()`, `seedRoutes` sizes for k_plain/k_modes are unchanged (points × 112 / 224).
- On a course whose play bounds cut off the ±0.45 laterals, exactly the seeds with those waypoints are dropped.
- `k_site` on a map whose enemy stand has no gate gives no seeds. On `flatFlagCourse()` (4 gates, no launches), it gives exactly grid points × 4 × 3 × 8 seeds.
- `returnSeeds` adds exactly one return waypoint (an exit gate point) and one policy (equal to the base's last) per seed, base outer, exit inner, exits by drop descending.
- `diverseStartOrder` puts every class's best before any class's second.
- `searchRoute` for k_site is independent of jobs (1 vs 4) and never worse than its best pool entry. Its `rollouts` = pool size + evaluated neighbours.
- With `on_improve` set, the calls carry strictly improving scores after the first, the last equals the result, and setting the callbacks does not change the result. The same holds through `searchRouteVariants`.
- `route_search --out F` leaves no `F.tmp` after a finished run, and F parses (`parseRouteJson`) to the final route.
- `parseRouteArgs`: `--seeds site` → {k_site}, `--seeds all` → all three, and the default is all three.
- ISSUE 26-12-01-14 and 26-12-03-01 files and their code links are deleted.
- `legalSpawnGrid` results are unchanged for both grids on katabatic_ta (the existing smoke tests on the high grid pass).

## Test contract

- `legalZoneGrid`:
  - flat course: points inside each team's circle zone, grid order, rounding;
  - a zone of another team is ignored;
  - a team-0 zone serves both;
  - empty fractions give empty inner vectors.
- `legalSpawnGridDenseZones`/`legalSpawnGridDense`:
  - the concatenation relation;
  - every `legalSpawnGrid(k_high)` point is a dense point, in each zone's highest-first order (closes the untested promise).
- `spawnLaunches` (the issue's missing tests), on a sloped test course:
  - every launch spawn is a dense point and `spawnPickAllowed`;
  - `first` and `second` lie inside the play bounds.
- `seedRoutes` per family:
  - validity, legality and bounds of every seed;
  - the k_plain/k_modes size relation and the bounds-cut course;
  - k_site's documented nesting order on the flat course (gate, then side, then jet, rest mode, arrive);
  - the side waypoint formula for both signs;
  - fixed leg-0/leg-1 policies for a launch start (a sloped test course with one downhill and one jump launch).
- `returnSeeds`:
  - count = bases × exits;
  - ret size 1, equal to an exit gate;
  - policy count + 1 and the inserted policy equal to the base's last;
  - the class exit index;
  - the exit order by drop.
- `diverseStartOrder`:
  - three classes of sizes 3, 1 and 2 give the round-robin order;
  - ties in score keep the lower index;
  - one class gives a pure sort;
  - empty gives empty.
- `searchRoute` k_site on the flat course with a small budget: jobs 1 == jobs 4; `!betterScore(best_seed_score, score)`; the `rollouts` relation; callbacks don't change the result; on_improve monotonic and last == result; on_start_done called `min(starts, pool)` times.
- `searchRouteVariants`: forwarding monotonic across families and grids; last forwarded == result.
- `parseRouteArgs`: the new values and the default.
- Smoke (`route_search_smoke_test`, katabatic_ta, `jobs = 4`):
  - a k_site seeds-only search (`max_rollouts_per_start = 0`, even grid) reaches tier >= 3, and every pool seed is valid, legal and bounded;
  - a dangerous_crossing_t2 k_site seeds-only search has at least one stage-A seed whose last approach waypoint is an `accessGates` point (data dep `//maps:dangerous_crossing_t2_ubdmap`, already used by the survey smoke).
- Do not test: seed counts or tiers on real maps beyond the above, which class or family wins, return times, wall time, or the constants (8, 0.3, the jet pairs).

## Playtest steps

- P-MOV-39:
  1. After the merge, the orchestrator runs the default search on the four maps with `--out routes/<map>.json` (the route viewer's dir).
  2. Open `./play --configure` → record → routes, and roll each route out. Record videos with `tools/route_replay`.
  3. Correct: the DC route enters the base through a tunnel mouth. At least one map's winner starts with a launch (a downhill run or a disc jump onto a slope) and builds speed before heading for the flag.
  4. Wrong: routes leave the play area, a "launch" start runs uphill, or the stderr progress stops for minutes without a start line.
  5. Over-corrected: every winner takes a long launch detour although a direct line is faster on that map.

## Sequencing

1. `legalZoneGrid`, `legalSpawnGridDenseZones`, `legalSpawnGridDense` on top of them, `legalSpawnGrid` on top of them (results unchanged), the `spawnLaunches` `\pre`. Add the `:route_search_lib -> :route_site` BUILD dep. Close ISSUE 26-12-03-01.
2. The bounds filter in `seedRoutes` for k_plain/k_modes. Close ISSUE 26-12-01-14.
3. `SeedFamily::k_site`, `SeedClass`, `siteSeeds`, `returnSeeds`, `diverseStartOrder`; `searchRoute`'s k_site path; the summary's `site` name.
4. `on_improve`, `on_start_done`, `StartProgress`; forwarding in `searchRouteVariants`.
5. `route_io`: `--seeds site|all` and the new default. `route_search_main.cpp`: `buildRegionIndex` before searches, progress lines, atomic checkpoints. Adapt `route_io_test.cc`'s default-families case.

Each step builds on its own. This plan cannot run in parallel with another plan touching `tools/route_search/`. It can run beside `PLAN-route-viewer`.

## Open questions

None.
