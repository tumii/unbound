# PLAN-route-viewer: a routes tab on the configure page, with route rollouts

Status: ready
Pair: normal
Backlog source: developer request in a planning session, 2026-12-03: "route visualizer tab in the configure page under the replay tab (next to replays and recordings: routes) that can load the route jsons and the map overview, allows to select (filter) the routes which are drawn on the minimap. Stretch goal (if cheap): click a button to do a rollout to see the actual path the bot took, including height information (absolute height and height over ground as 2d plot over time), minimap and 2d in sync with time-slider (like normal replay preview)". The stretch is in scope (developer, same session: "Yes, step 2 of this plan").
Series: the route-breadth series in `docs/plans/PLAN-RUNWAY-flag-run-routes.md`. It runs before `PLAN-route-search-breadth` (developer: "Visualizer first") so the developer can judge that plan's routes in it. Files are disjoint from the search, so the two may run in parallel.
Concept sources: none directly (a developer tool). It serves the gametypes.csv "routes" row by making routes inspectable.
Owner of the plan: planner + developer.

## Goal

Route files from `route_search --out` can be judged today only as a stdout line or a recorded video. This plan adds a **routes** tab under the configure page's record section. It lists the route JSONs in `routes/` and draws the selected ones over the map overview. One button rolls out a route through the same stepper the search scores with, and shows the path the runner flew: on the minimap, and as a plot of absolute height and height over ground over time, with both views on one time slider. Map design and the search can then be steered from pictures instead of numbers.

## Scope

- In:
  1. `GET /routes`: the listing of `routes/` (`resolveRuntimePath("routes")`, or the dir passed to `servePanel`), one entry per `*.json` file, parsed with `route::parseRouteJson`.
  2. `POST /route_map` body `<stem>`: the map's overview terrain (the `/replay_terrain` JSON) plus both stands.
  3. The routes page: refresh, filters (map, team, suit, minimum tier), a per-route checkbox, and a minimap that draws every checked route of the selected map as its waypoint polyline.
  4. `POST /route_rollout` body `<file>`: the route run through `route::startRouteRun`/`stepRouteRun` on its map, sampled every 100 ms with position and height over ground. On the page: the rollout path on the minimap, the height plot, and a slider with play/pause that moves a marker on both.
- Out:
  - Editing routes, starting searches from the page, or writing files.
  - Speed, energy or other plots. The request names heights only.
  - The replay tab and its issue ISSUE 26-09-30-40 (untouched).
  - Showing a rollout in 3D, or as a replay (that is `tools/route_replay`).
  - Multiple simultaneous rollouts. One rollout is shown at a time, the last one requested.

## Current state

- Panel: `src/unbound/serve/config_server.hpp/.cpp` (`ConfigServer::servePanel(config_dir, launch, replays_dir = {}, maps_dir = {}, render_model = {})`). The endpoint list is the header comment in `config_server.hpp` (lines 296-345 for the replay routes).
  - Map path rule: `replayMapPath` (`config_server.cpp:889`) rejects an empty stem or one with '/', '\\' or "..". Its base is `maps_dir`, or `resolveRuntimePath("maps/<stem>.ubdmap")` when that is empty.
  - Terrain JSON: `overviewTerrainJson` (`config_server.cpp:701`) gives `{"ok":true,"map_w_mm","map_d_mm","cols","rows","shade_hex"}` from `buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`.
  - Failures are `{"ok":false,"error":"..."}` (`overviewFailureJson`, `mapNotFoundJson`).
  - The page is `config_page/config_page.html`, embedded by `:config_page`.
- Page:
  - The record section's subtabs are `<div class="subtabs" data-section="record">` (`config_page.html:176`) and `sectionPages.record = ['replays', 'recording']` (`config_page.html:~2660`).
  - The replay preview (`page-replays`, lines 444-454) is a 360×360 canvas, a play button and a range slider stepped by `replayStepMs`.
  - `drawWatchFrame(overview, canvas, terrain)` (line 2401) draws the terrain shading north-up with `toScreen = (x, y) => [ox + x*scale, oy - y*scale]`, then agents and flags (`drawPennant`).
- Routes:
  - `src/unbound/route/route_file.hpp`, `parseRouteJson(text)` → `RouteParse{route, score, error}`. The JSON keys are listed there: `map`, `team`, `suit`, `spawn_mm`, `approach_mm`, `return_mm`, `policies`, optional `score`.
  - `route_follow.hpp`: `routeStands`, `startRouteRun`, `routeRunner`, `stepRouteRun`. Every route starts airborne at the spawn; `RouteStepResult.events.flags` carries `k_grabbed`/`k_captured`.
  - `tools/route_replay/route_replay.cpp:100-125` is the loop this plan mirrors (grab/capture tick = `run_ticks - 1` after the step whose events carry it).
  - `route::k_max_rollout_ticks = 12000`.
- `clearanceAlong` (`src/unbound/world/jet_clearance.hpp`) marches samples against terrain columns and every structure. It is pure and thread-safe.
- Dependency rules: `scripts/dependency_rules.txt` has `serve -> world`, but no `serve -> route` (route's users are `tools/route_search` and `tools/route_replay`; `docs/MAP.md`: "nothing in the game links it"). The developer approved route JSON (`:file`, nlohmann json) in the binary (runway decisions, 2026-12-02); `serve` is linked by `app`.
- Tests: `src/unbound/serve/config_server_test.cc`, `ReplayRoutesTest` with `withReplayPanel(dirs, ...)` (a real loopback server over temp dirs; skips without loopback TCP).

## Design

### Modules and files

- New leaf library `//src/unbound/serve:route_view` (`route_view.hpp`, `route_view.cpp`): the listing, the stands and the rollout as pure functions returning JSON text. Deps: `//src/unbound/route`, `//src/unbound/route:file`, `//src/unbound/route:follow`, `//src/unbound/rules:spawn_select`, `//src/unbound/world:jet_clearance`, `//src/unbound/world:map_data`, `//unbound/common:units`, plus what the includes need.
- `:serve` gains `:route_view`. `config_server.cpp` dispatches the three routes, resolves the routes dir and the map path, and loads maps. `config_server.hpp`: `servePanel` gains a trailing `std::string const& routes_dir = {}` (after `render_model`, so `app/main.cpp`'s call is unchanged), and the endpoint comment gains the three routes.
- New dependency edge `serve -> route`, added to `scripts/dependency_rules.txt` with the comment "the configure page lists route files and rolls them out with the route follower". `serve -> rules` (for `spawnPickAllowed`) is absent today (the serve lines are `scripts/dependency_rules.txt:532-543, 727`), so it is added too, with the comment "the route rollout checks spawn legality as the route CLI does".
- `config_page.html`: a `routes` subtab and page, the JS below, and the terrain part of `drawWatchFrame` extracted into `drawOverviewTerrain(canvas, terrain)`, which returns `toScreen`. `drawWatchFrame` calls it, with unchanged output.
- No sim, wire, map or config-key change. No new `KEYS.md` entry.

### Numbers (engineering choices)

- Sample interval 10 ticks (100 ms); the slider and play step is 100 ms.
- Tail after a capture is 200 ticks (2 s, as `route_replay`'s default tail). The run cap is `route::k_max_rollout_ticks`.
- Ground ray: step 250 mm, range 500000 mm.
- Canvases: minimap 480×480 px, plot 480×160 px.
- Route colours: an 8-colour palette, cycled by the route's index in the filtered list.

### Page behaviour

- `routes` is the third record subtab (`replays`, `recording`, `routes`); `sectionPages.record` gains `'routes'`.
- Opening the page or clicking refresh fetches `/routes`.
  - The map filter lists the distinct `map` values of the ok entries (first = alphabetically first).
  - Team (any, 1, 2), suit (any, light, medium, heavy) and minimum tier (any, 3, 4, 5) filter the table. Entries without a score pass only "any".
  - Broken entries show as a red line with their error, as in the replays table.
- Changing the map filter fetches `/route_map` for it and clears the rollout.
- Table columns: checkbox, colour swatch, file, team, suit, tier, return (s), grab (s), legs, and a `rollout` button. "all" and "none" buttons set the checkboxes of the filtered rows. New rows start checked.
- Minimap: `drawOverviewTerrain`, then both stands as pennants in team colours (the `drawPennant` look). Then, per checked route in its colour:
  - the polyline spawn → approach waypoints → enemy stand, solid;
  - the polyline enemy stand → return waypoints → own stand, dashed;
  - a 3 px dot per waypoint and a ring at the spawn.
  The enemy stand is the stand of team `3 - team`.
- Rollout: the button posts `/route_rollout`. The result shows:
  - on the minimap, the path through the samples (1.5 px, in the route's colour; white where `carrying`), with a filled marker at the slider's sample;
  - on the plot, absolute z (one line) and height over ground (second line, `agl_mm = -1` samples skipped), on a shared time axis 0..last `t_ms` and a shared height axis min..max of both, with a vertical cursor at the slider time and short ticks at `grab_ms` and `capture_ms`;
  - an info line: `end`, grab, capture, return (s).
  The slider's max is the last sample's `t_ms` and its step 100. Play/pause steps it by 100 every 100 ms, as the replay preview does. Moving it redraws the minimap and the plot from the cached samples, with no request.

### Public API sketch

```cpp
// src/unbound/serve/route_view.hpp
namespace unbound::serve {

/// \brief Run ticks between two rollout samples.
inline constexpr std::int32_t k_route_sample_ticks = 10;
/// \brief Run ticks a rollout keeps stepping after the capture.
inline constexpr std::int32_t k_route_tail_ticks = 200;
/// \brief Step and range of the downward ray that measures height over ground, mm.
inline constexpr double k_ground_ray_step_mm = 250.0;
inline constexpr double k_ground_ray_range_mm = 500000.0;

/// \brief Whether `name` may be served as a route file name: at least one character followed by
///   ".json", and no '/', '\\' or ".." anywhere in it. Pure.
[[nodiscard]] bool isRouteFileName(std::string_view name);

/// \brief GET /routes for `dir`.
/// \detail JSON {"ok":true,"dir":"<dir>","routes":[...]}. One entry per regular file in `dir`
///   whose name passes isRouteFileName (other files are ignored; no subdirectories). A file that
///   reads and parses (route::parseRouteJson) gives {"file","ok":true,"map","team","suit",
///   "spawn_mm":[x,y],"approach_mm":[[x,y],...],"return_mm":[[x,y],...],"legs":<policies.size()>,
///   "score":null | {"tier","grab_ms","capture_ms","return_ms","end"}}, where grab_ms =
///   grab_tick * 10 and capture_ms = capture_tick * 10 (-1 when the tick is -1), return_ms =
///   (capture_tick - grab_tick) * 10 when both are >= 0, else -1, and end is the route file's end
///   string. A file that cannot be read or does not parse gives {"file","ok":false,"error":
///   "<parseRouteJson error or 'cannot read'>"}. Order: ok entries by map ascending, then tier
///   descending (no score last), then return_ms ascending (-1 last), then file ascending; then
///   bad entries by file ascending. A missing or empty `dir` lists nothing ("routes":[]). Reads
///   the files on every call.
[[nodiscard]] std::string routeListingJson(std::filesystem::path const& dir);

/// \brief The stands of `map` as a JSON array fragment for POST /route_map:
///   [{"team":1,"x_mm","y_mm","z_mm"},{"team":2,...}] from route::routeStands(map, 1) (own =
///   team 1, enemy = team 2), or [] when routeStands gives nullopt. Pure.
[[nodiscard]] std::string routeStandsJson(GameMap const& map);

/// \brief How a view rollout ended: captured (and its tail stepped), body lost, or the run cap.
enum class RouteViewEnd : std::uint8_t { k_captured, k_lost_body, k_timeout };

/// \brief One rollout sample: the runner before run tick t_ms / 10.
/// \detail x/y/z: the runner's body position (the point the route follower treats as the feet),
///   mm. agl_mm: height over ground, the distance of clearanceAlong(map, position, (0, 0, -1),
///   k_ground_ray_range_mm, k_ground_ray_step_mm, 0) when it hits (0 when the position itself is
///   solid), else -1; rounded to mm. leg, carrying: the follower's after the previous tick (leg 0,
///   false at t_ms 0).
struct RouteViewSample {
    std::int64_t t_ms = 0;
    std::int64_t x_mm = 0;
    std::int64_t y_mm = 0;
    std::int64_t z_mm = 0;
    std::int64_t agl_mm = 0;
    std::int32_t leg = 0;
    bool carrying = false;
    friend bool operator==(RouteViewSample const&, RouteViewSample const&) = default;
};

/// \brief A view rollout: how it ended, the grab and capture run ticks (-1 when none), and the
///   samples.
struct RouteViewRun {
    RouteViewEnd end = RouteViewEnd::k_timeout;
    std::int32_t grab_tick = -1;
    std::int32_t capture_tick = -1;
    std::vector<RouteViewSample> samples;
    friend bool operator==(RouteViewRun const&, RouteViewRun const&) = default;
};

/// \brief Rolls `route` out on `map` with route::startRouteRun / route::stepRouteRun.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value; buildRegionIndex has
///   run on `map`.
/// \detail Before each step, in this order: when the runner is gone, end k_lost_body; when
///   run_ticks == k_max_rollout_ticks, k_timeout; when a capture happened and run_ticks -
///   capture_tick - 1 == k_route_tail_ticks, k_captured. Otherwise a sample is taken when
///   run_ticks % k_route_sample_ticks == 0, then one stepRouteRun. The first k_grabbed and
///   k_captured flag events of agent k_ego_agent_id set grab_tick and capture_tick to run_ticks
///   - 1 after their step. At the end, the final state is sampled too when the runner is present
///   and run_ticks % k_route_sample_ticks != 0. So samples are in strictly increasing t_ms,
///   start at t_ms 0 with the spawned body, and are k_route_sample_ticks * 10 ms apart except
///   the last. No stall end. grab_tick and capture_tick equal route_replay's for the same route.
///   Deterministic: equal inputs give equal results. Spawn legality is the caller's.
[[nodiscard]] RouteViewRun runRouteForView(GameMap const& map, route::Route const& route);

/// \brief POST /route_rollout's success JSON for route file `file`:
///   {"ok":true,"file":"<file>","end":"captured"|"lost_body"|"timeout","grab_ms","capture_ms",
///   "samples":[[t_ms,x_mm,y_mm,z_mm,agl_mm,leg,carrying(0|1)],...]}, ms = tick * 10 or -1. Pure.
[[nodiscard]] std::string routeRolloutJson(std::string_view file, RouteViewRun const& run);

}  // namespace unbound::serve
```

`config_server.hpp`, the endpoint comment gains:

```
//   GET  /routes                 routeListingJson(routes dir) (route_view.hpp). The routes dir
//                                is servePanel's routes_dir, or resolveRuntimePath("routes")
//                                when that is empty.
//   POST /route_map              body "<stem>" -> the /replay_terrain JSON of map <stem> with one
//                                more key "stands":routeStandsJson(map). <stem> trimmed; a stem
//                                that replayMapPath rejects or that names no file gives
//                                {"ok":false,"error":"map '<stem>' not found"}; a map that fails
//                                to load gives {"ok":false,"error":"<reason>"}.
//   POST /route_rollout          body "<file>" (trimmed) -> routeRolloutJson(file,
//                                runRouteForView(map, route)) for the route file <file> in the
//                                routes dir and the map of its "map" key (loaded, region index
//                                built). Errors as {"ok":false,"error":...}: "bad route name"
//                                (name fails isRouteFileName or names no regular file), the
//                                parseRouteJson error, "map '<stem>' not found", "<load
//                                reason>", "route spawn is not a legal spawn point"
//                                (spawnPickAllowed with no owners, reservations or separation),
//                                "map has no two stands for team <t>".
```

`ConfigServer::servePanel(..., render_model = {}, std::string const& routes_dir = {})`: `routes_dir` is the directory `/routes` lists and `/route_rollout` reads, or `resolveRuntimePath("routes")` when empty.

### Blast radius

- `//src/unbound/serve:serve`: 11 rdeps (`config_server.hpp` gains one defaulted parameter). New `:route_view`: 0 rdeps.
- `//src/unbound/route:*` is unchanged; serve only links it.
- Files:
  - `src/unbound/serve/route_view.hpp`, `route_view.cpp` (new);
  - `config_server.hpp`, `config_server.cpp`, `config_page/config_page.html`, `src/unbound/serve/BUILD.bazel`;
  - `scripts/dependency_rules.txt`.
- That is 7 files and one module plus a rule line, about 90-120 coder turns (the page JS is the bulk).

### Derived data

None in the game. `docs/MAP.md` (serve's edges and the route module's "nothing in the game links it") is the orchestrator's to update when this lands.

## Acceptance criteria

- `bazel build //...` and `scripts/dependency-graph.sh --check` pass with the new `serve -> route` line, and `python3 scripts/unused_deps.py --check` passes.
- `GET /routes` on a dir holding a route file from `routeToJson`, a non-JSON file `x.txt` and a broken `bad.json` lists exactly two entries: the route with its documented keys and score, then `bad.json` with `"ok":false`.
- `POST /route_map` with a map stem that exists returns `"ok":true`, the terrain keys of `/replay_terrain` and two stands. The bad stems `""`, `"../x"` and `"a/b"`, and a missing map, return the not-found error.
- `POST /route_rollout` for a capturing route on a two-stand test map returns `"end":"captured"`, a non-empty sample list starting at t_ms 0 with strictly increasing t_ms 100 ms apart (except the last), and grab_ms < capture_ms. The last sample is no earlier than capture_ms.
- `runRouteForView`'s grab and capture ticks equal those of a hand-written `startRouteRun`/`stepRouteRun` loop over the same route (the rule in its Doxygen).
- The served page has a `routes` button in the record subtabs (after `recording`) and a `page-routes` page with the minimap and plot canvases and the slider.
- The replay preview draws as before (`drawWatchFrame` output unchanged; checked by P-CFG-49 step 6).

## Test contract

- `isRouteFileName`:
  - accepts "a.json" and "katabatic_ta.json";
  - rejects "", ".json", "a.jso", "a/b.json", "a\\b.json", "..x.json" and "a.json.txt".
- `routeListingJson`:
  - a missing dir and an empty dir give `"routes":[]`;
  - mixed files: only `*.json` files are listed, bad ones after ok ones;
  - the documented order over two maps and three tiers, including a route without score and one with return -1;
  - the score fields' tick-to-ms relation (grab_ms = grab_tick * 10);
  - `legs` equals the policies count.
  Build files with `route::routeToJson`.
- `routeStandsJson`:
  - a two-stand map gives team 1 and 2 with the `routeStands` positions;
  - a map without stands gives `[]`.
- `runRouteForView`, on a two-stand flat test map. The test builds it from `flatGroundMap` (`//src/unbound/world:flat_map`) plus two stands and two spawn zones, the way `flatFlagCourse` in `tools/route_search/route_run.cpp` does; serve tests do not depend on `tools/`:
  - a capturing route ends k_captured. Samples start at 0, are 100 ms apart except the last, the last sample's t_ms is >= capture_tick * 10, and the run stepped exactly k_route_tail_ticks after the capture;
  - grab and capture ticks equal a hand loop's;
  - agl_mm: 0 or small for a grounded sample, larger than the position's height above the flat terrain minus one ray step while airborne, and -1 never on the flat map;
  - a route that never grabs ends k_timeout with the last sample at or before 120000 ms;
  - determinism: two calls are equal.
- `routeRolloutJson`: the key set, the sample array order and width (7), carrying as 0/1, and -1 ms for a missing grab.
- HTTP (as `ReplayRoutesTest`, with a routes dir; `servePanel`'s new `routes_dir` argument):
  - `/routes` listing;
  - `/route_map` ok, plus the bad stems and a missing map;
  - `/route_rollout` ok, plus "bad route name" for a bad name and for a missing file, the parse error for a broken file, map not found, and an illegal spawn (a route whose spawn lies outside every zone).
- Page (string checks on the served HTML, as the existing page tests do):
  - the `routes` subtab button follows `recording`;
  - `page-routes` exists;
  - `sectionPages` lists `routes` under record.
- Smoke: none beyond the HTTP tests (no real map is needed; if one is used, katabatic_ta's data dep).
- Do not test: colours, pixel positions, canvas sizes, the plot's axis scaling, exact sample counts on real maps, or the ray's exact distances beyond the relations above.

## Playtest steps

- P-CFG-49:
  1. Copy `generated/route-baseline-air/*.json` into `routes/`.
  2. Run `./play --configure`, then record → routes.
  3. Pick each map in turn: the routes of that map appear and are drawn over the overview from spawn through the enemy stand (solid) back to the own stand (dashed).
  4. Untick routes and change the team, suit and tier filters: the drawing follows.
  5. Press rollout on the katabatic_ta route, then play. The marker runs along a path near the waypoint polyline. The plot shows absolute height and height over ground, and the cursor moves with the marker. Over the arx deck, height over ground stays small while absolute height is about 49 m.
  6. Open record → replays and preview a replay: it looks as before.
  - Correct: drawings in the right place (north up, matching the replay preview's orientation), and a smooth, synchronized marker and cursor.
  - Wrong: mirrored or offset routes, the plot cursor out of step with the marker, or a broken replay preview.
  - Over-corrected: every route redrawn with a rollout path without pressing rollout (the rollout must stay on demand).

## Sequencing

1. `route_view.hpp/.cpp` with `isRouteFileName`, `routeListingJson`, `routeStandsJson`; the BUILD target; the `serve -> route` rule line. Then in `config_server.hpp/.cpp`: `routes_dir`, `GET /routes` and `POST /route_map`.
2. The page: the `routes` subtab and page, `drawOverviewTerrain` extracted from `drawWatchFrame`, the listing table, the filters and the route drawing.
3. `RouteViewSample`, `RouteViewRun`, `runRouteForView`, `routeRolloutJson`; `POST /route_rollout`.
4. The page: the rollout button, the path, the plot, the slider and play/pause.

Steps 1-2 deliver the listing and drawing; steps 3-4 the stretch. Each step builds on its own. This plan runs in parallel with any `tools/route_search` plan (disjoint files), but not with another plan editing `config_server.*` or `config_page.html`.

## Open questions

None.
