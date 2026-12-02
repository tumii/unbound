# PLAN-route-library: the route format and follower as a game-side library

Status: ready
Pair: normal
Backlog source: none. Developer decision in a planning session, 2026-12-02, quoted under Goal. Series: `docs/plans/PLAN-RUNWAY-flag-run-routes.md` (RR-1 part 1 of 2; part 2 is `PLAN-route-replay.md`).
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s); guidance/unbound - movement.csv "achivable speeds?" (>300 km/h on good CTF routes). No deviation file touches either row. This plan changes no behaviour these rows judge.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The developer asked for route videos, with this constraint: "there should be some waypoint format that can later be read by the bots, too; so the route search does not need to know about replay format, but the game knows the route format and a small tool makes a replay out of it".
This plan moves the route data, the route JSON file and the closed-loop follower out of the testonly tool `tools/route_search` into a new non-testonly package `src/unbound/route/`, so that a replay tool (next plan) and later the bots (RR-2) use the same code as the search.
It also adds a one-tick run stepper that `rollRoute` is rebuilt on. Anything that replays a route through that stepper then shows exactly the run the search scored.

## Scope

- In:
  - New package `src/unbound/route/` (namespace `unbound::route`) with three targets: `:route` (data), `:follow` (stands, follower, run stepper) and `:file` (route JSON).
  - The route data, `routeShapeValid`, the follower and the route JSON move there by `git mv` plus a split. Their contracts stay the same except for the namespace.
  - The new run stepper: `RouteRun`, `startRouteRun`, `routeRunner`, `routeSettling`, `RouteStepResult`, `stepRouteRun`. Also `legTarget` and `isFinalLeg`, which become public.
  - `rollRoute` is rebuilt on the stepper and keeps its contract, so its scores are bit-identical.
  - `tools/route_search` uses the library. It keeps rollout scoring, ranking, search, trace TSV, CLI arguments and `flatFlagCourse`.
  - Dependency rules and `third_party/json` visibility follow the move.
- Out:
  - The replay tool: `PLAN-route-replay.md`.
  - Any bot or game code linking the library: RR-2.
  - Moving the existing tests of moved functions into `src/unbound/route/`: they stay in `tools/route_search` (follow-up below).
  - Any change to follower, rollout, search or file behaviour.
  - Renaming moved names (`k_max_rollout_ticks` keeps its name).
  - The spawn-height heuristic: a later plan.
  - ISSUE 26-12-01-13 and ISSUE 26-12-01-14 stay open; their `\todo` links move with their declarations (`rollRoute` stays in the tool; `searchRoute` stays).

## Current state

All read for this plan at `b76425c`.
- `tools/route_search/BUILD.bazel`: every target is `testonly`.
  - `:route`: `route.hpp`/`route.cpp`; deps `//unbound/common:suit`, `:weapon`, `//unbound/game:loadout`.
  - `:route_run`: `route_run.hpp`/`.cpp`; deps physics `:sim`, `:types`, `rules:spawn_state`, `world:flat_map`, `:map_data`, `:spawn_surface`, common `:angle`, `:units`, game `:flag`, `:loadout`, `:shield`, state `:agent`, `:controls`, `:events`, `:flag`, `:rules`, `:world`.
  - `:route_search_lib`: `route_search.hpp`/`.cpp`.
  - `:route_io`: `route_io.hpp`/`.cpp`; dep `//third_party/json`.
  - binary `:route_search` (`route_search_main.cpp`, data `//maps:all_ubdmaps`).
  - tests: `route_test`, `route_run_test`, `route_io_test`, `route_search_smoke_test` (manual, smoke).
  - All code is in namespace `unbound::route_search`; the tests are too (`route_test.cc:15`).
- `route.hpp` holds:
  - the constants `k_max_rollout_ticks` (12000), `k_settle_ticks` (100), the follower constants (`k_leg_radius_mm` ... `k_disc_jump_delay_ticks`), `k_stall_window_ticks`, `k_stall_min_motion_mm`, `k_max_waypoints`, `k_default_armor_budget_pct`, `k_route_weapons`;
  - the structs `RouteWaypoint`, `LegPolicy`, `HumanLimits`, `Route`;
  - `routeShapeValid`, `RouteEnd`, `RouteScore`.
- `route_run.hpp` holds:
  - `StandPoint`, `RouteStands`, `routeStands`;
  - `FollowerState`, `startFollower`, `followRoute`, `noteFlagEvents`;
  - `RolloutOptions`, `RouteTraceRow`, `RolloutResult`, `rollRoute` (with `\todo ISSUE 26-12-01-13`), `betterScore`, `flatFlagCourse`.
  - In `route_run.cpp`'s anonymous namespace, shared by the follower and `rollRoute`: `feetOf`, `surfaceZ`, `planVelocity`, `isFinalLeg`, `legTarget`, `yawToward`, `standGap`, `egoOf`, `sampleRow`, `tierOf`.
- `rollRoute` (`route_run.cpp:252-381`) does the following:
  1. It spawns one body with `makeSpawnState(map, spawn_x, spawn_y, Loadout{suit, weapons}, 0 * ns)`, agent id `k_ego_agent_id`, team `route.team`, and keeps `max_energy` = that body's energy.
  2. The world gets `rules.constraint = freeHeading()`, `flags = initialFlags(map)`.
  3. Settle: it steps idle ticks with `view_yaw = yawToward(spawned feet, legTarget(route, stands, 0))`. It steps at least one and at most `k_settle_ticks`, stopping after the first tick that leaves the body grounded or gone.
  4. Each run tick, in order: score the sample, check the stall, `followRoute`, the trace row (follower leg and carrying after `followRoute`), `stepWorld(world, input, map, nullptr, &events)`, flag events into the score, `noteFlagEvents`.
- `route_io.hpp` holds `routeToJson`, `RouteParse`, `parseRouteJson` (uses `RouteStands` for `spawn_yaw_deg`), `routeTraceTsv`, `RouteArgs`, `parseRouteArgs` (`RouteArgs::armor_budget_pct` defaults to `k_default_armor_budget_pct`). `route_io.cpp` includes `json.hpp` and nothing else first-party but suits and weapons.
- `third_party/json/BUILD.bazel`: visibility `//src/unbound/world:__pkg__`, `//tools/route_search:__pkg__`. Its comment says "TOOL-SCOPED ... keeps it out of the game and server dependency graph".
- `scripts/dependency_rules.txt:1054-1060`: `tools/route_search -> physics, rules, world, state, game, json`.
- `docs/status/maps.md:20` describes the route search. `docs/MAP.md:277` lists `tools/route_search/`. Both are the orchestrator's to update.

## Design

### Package and targets

`src/unbound/route/`, namespace `unbound::route`, all targets `visibility = ["//visibility:public"]`, not testonly. The package comment in `BUILD.bazel` says: flag-run routes, the data, the closed-loop follower and its one-tick run over the pure `stepWorld`, and the route JSON. Nothing in the game links it yet.

| Target | Files | Content | Deps |
|---|---|---|---|
| `:route` | `route.hpp`, `route.cpp` (`git mv` from the tool) | the constants except the three tool-only ones below; `RouteWaypoint`, `LegPolicy`, `HumanLimits`, `Route`, `routeShapeValid`, `RouteEnd`, `RouteScore`; `StandPoint`, `RouteStands` (moved in from `route_run.hpp`, so `:file` needs no follower) | as the tool's `:route` today |
| `:follow` | `route_follow.hpp`, `route_follow.cpp` | `routeStands`, `FollowerState`, `startFollower`, `followRoute`, `noteFlagEvents`, `legTarget`, `isFinalLeg`, the run stepper | `:route` plus the subset of today's `:route_run` deps the moved code includes |
| `:file` | `route_file.hpp`, `route_file.cpp` | `routeToJson`, `RouteParse`, `parseRouteJson` | `:route`, `//third_party/json`, `//unbound/common:suit`, `:weapon` |

The three tool-only constants (`k_stall_window_ticks`, `k_stall_min_motion_mm`, `k_default_armor_budget_pct`) move to `tools/route_search/route_run.hpp` with their Doxygen.
`k_final_zone_mm`'s `\brief` loses "and skips the stall check", because the library has no stall check. `rollRoute`'s `\detail` already states where it skips it.
`flatFlagCourse` stays in the tool's `route_run.hpp`.

What stays in `tools/route_search` (namespace `unbound::route_search`, headers qualify library names as `route::Route` etc.; `.cpp` and test files may write `using namespace unbound::route;`):
- `route_run.hpp`/`.cpp`: the three constants above, `RolloutOptions`, `RouteTraceRow`, `RolloutResult`, `rollRoute`, `betterScore`, `flatFlagCourse`. The helpers `standGap`, `sampleRow`, `tierOf`, `feetOf`, `planVelocity` stay in its anonymous namespace. `route_follow.cpp` keeps its own copies of the helpers the follower needs (`feetOf`, `surfaceZ`, `planVelocity`, `yawToward`, `egoOf` as `routeRunner`'s body), so neither file reaches into the other's anonymous namespace.
- `route_io.hpp`/`.cpp`: `routeTraceTsv`, `RouteArgs`, `parseRouteArgs`. No json.
- `route_search.hpp`/`.cpp`, `route_search_main.cpp`: includes and qualifiers only.
- Tool target `:route` and its files are deleted. `:route_run` keeps its name; it loses the follower and gains a dep on `//src/unbound/route:follow`.

### Run stepper

The stepper is the one place a route's ticks are produced. `rollRoute` drives it and adds scoring, the stall check and the trace. The replay tool (next plan) drives it and records worlds.
It reproduces today's `rollRoute` loop step for step, so the existing `route_run_test` and `route_search_smoke_test` hold unchanged.

`rollRoute` after the change, in order:
1. `run = startRouteRun(map, route)`. On a lost settle, the score's `min_gap_enemy_mm` is the spawned body's gap, so keep a copy of `*routeRunner(run)` here.
2. `while (routeSettling(run)) stepRouteRun(map, route, &run);`.
3. Runner gone: tier 0, `k_lost_body`, as today.
4. Per run tick:
   1. Copy the runner as `a`. The reference dies with the step.
   2. Score the sample, then check the stall. Both happen before stepping, as today.
   3. `step = stepRouteRun(...)`.
   4. The trace row comes from `a`, `step.leg`, `step.carrying` and `step.input`.
   5. The flag events in `step.events.flags` go into the score.
   6. Break on a lost body or a capture, as today.

### Dependency rules and json

- `scripts/dependency_rules.txt`: add a `# route:` block with one comment line (the package purpose as above). Expected edges: `route -> physics`, `route -> rules`, `route -> world`, `route -> state`, `route -> game`, `route -> json`. Also add `tools/route_search -> route`, and remove `tools/route_search -> json`. The final set is exactly what `scripts/dependency-graph.sh --check` requires: no unused rule for the tool, no missing one.
- `third_party/json/BUILD.bazel`: the visibility becomes `//src/unbound/world:__pkg__`, `//src/unbound/route:__pkg__`. The comment then says: map_compile parses map manifests; the route library reads and writes route files (`:file` only; no game or server target links it yet).

### Numbers

None new. Every constant keeps its value and source.

### Public API sketch

Moved declarations keep their current Doxygen word for word (`tools/route_search/route.hpp`, `route_run.hpp`, `route_io.hpp` at `b76425c`), with `route_search::` names now `route::`.
New or changed, in `src/unbound/route/route_follow.hpp`:

```cpp
/// \brief Whether `leg` is a final leg of `route`: leg A (the enemy stand) or leg A+R+1 (the own
///   stand), A = approach.size(), R = ret.size(). Pure.
/// \pre routeShapeValid(route).
[[nodiscard]] bool isFinalLeg(Route const& route, std::size_t leg);

/// \brief The target of `leg`: approach[leg] for leg < A, stands.enemy for leg A, ret[leg-A-1] for
///   A < leg <= A+R, stands.own for leg A+R+1; waypoints at z 0, world mm. Pure.
/// \pre routeShapeValid(route); leg <= A + R + 1.
[[nodiscard]] StandPoint legTarget(Route const& route, RouteStands const& stands, std::size_t leg);

/// \brief A route run in progress: its world, follower, stands, the energy that scales the jet
///   hysteresis, and how many settle and run ticks it has stepped.
/// \detail `settle_yaw`: the view yaw of every settle tick. Fields change only through
///   stepRouteRun.
struct RouteRun {
    WorldState world;
    FollowerState follower;
    RouteStands stands;
    std::int32_t max_energy = 0;
    std::uint16_t settle_yaw = 0;
    std::int32_t settle_ticks = 0;
    std::int32_t run_ticks = 0;
};

/// \brief The run of `route` on `map` before its first tick.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value.
/// \detail `world`: rules.constraint = freeHeading(), flags = initialFlags(map), and one agent:
///   makeSpawnState(map, spawn_x_mm, spawn_y_mm, Loadout{route.suit, route.weapons}, 0 ns) with
///   agent_id k_ego_agent_id and team_id route.team; every other field default. `follower` =
///   startFollower(route); `stands` = *routeStands(map, route.team); `max_energy` = that agent's
///   energy; `settle_yaw` = the yaw quantum of the plan direction from that agent's feet to
///   legTarget(route, stands, 0) (the rule of followRoute's first call); settle_ticks = run_ticks
///   = 0. Spawn legality is not checked here (callers check spawnPickAllowed). Pure.
[[nodiscard]] RouteRun startRouteRun(GameMap const& map, Route const& route);

/// \brief The runner (the agent with agent_id k_ego_agent_id) in `run.world`, or nullptr when its
///   body is gone. Pure.
[[nodiscard]] PlayerState const* routeRunner(RouteRun const& run);

/// \brief Whether the next stepRouteRun is a settle tick.
/// \detail True when run_ticks == 0 and either settle_ticks == 0, or settle_ticks < k_settle_ticks
///   and the runner is present and not grounded. So a run settles for at least one and at most
///   k_settle_ticks ticks, and the first tick that leaves the runner grounded or gone ends the
///   settle. False once a run tick was stepped. Pure.
[[nodiscard]] bool routeSettling(RouteRun const& run);

/// \brief What one stepRouteRun applied and emitted.
/// \detail `input`: the runner's input of the tick. `events`: the tick's stepWorld events.
///   `settle`: whether it was a settle tick. `leg`, `carrying`: the follower's leg and carrying
///   after followRoute and before noteFlagEvents (a settle tick: the follower's, unchanged).
struct RouteStepResult {
    PlayerInputState input;
    WorldStepEvents events;
    bool settle = false;
    std::size_t leg = 0;
    bool carrying = false;
};

/// \brief Steps `run` by one tick.
/// \pre routeShapeValid(route); `run` came from startRouteRun(map, route) and changed only through
///   stepRouteRun with the same map and route; routeRunner(*run) != nullptr.
/// \detail A settle tick (routeSettling(*run)): input = a default PlayerInputState with
///   controls.view_yaw = settle_yaw; world = stepWorld(world, {input}, map) with its events;
///   settle_ticks + 1. A run tick: input = followRoute(route, stands, map, *routeRunner(*run),
///   max_energy, &follower); leg and carrying read; world = stepWorld(world, {input}, map,
///   nullptr, &events); noteFlagEvents(route, events.flags, k_ego_agent_id, &follower);
///   run_ticks + 1. The world has the runner as its only agent, so the WorldInput has one entry.
///   Deterministic: equal runs, routes and maps give equal results and equal next runs.
[[nodiscard]] RouteStepResult stepRouteRun(GameMap const& map, Route const& route, RouteRun* run);
```

`tools/route_search/route_run.hpp`, `rollRoute`'s `\detail` changes only in its first sentences:

```cpp
/// \detail The run is startRouteRun(map, route), settled with stepRouteRun while routeSettling;
///   a lost body there gives tier 0, k_lost_body, ticks 0, armor 0 -> 0, min_gap_enemy_mm the
///   spawned body's gap. Then up to k_max_rollout_ticks run ticks of stepRouteRun. Before each run
///   tick the sample is scored; the stall check then runs. ... (the rest as today, from "Ends:")
```

### Blast radius

| Changed target | rdeps today |
|---|---|
| `//tools/route_search:route` (deleted) | 10 |
| `//tools/route_search:route_run` | 9 |
| `//tools/route_search:route_io` | 5 |
| `//tools/route_search:route_search_lib` | 5 |
| `//third_party/json:json` (visibility only, no source change) | 255 (re-analysis only; header unchanged, so no recompiles) |
| new `//src/unbound/route:*` | 0 outside the tool |

- Size:
  - Files: 6 new in `src/unbound/route/` (BUILD plus 5 sources; `route.hpp`/`.cpp` are moved).
  - Tool edits: `route_run.hpp`, `route_run.cpp`, `route_io.hpp`, `route_io.cpp`, `route_search.hpp`, `route_search.cpp`, `route_search_main.cpp`, `BUILD.bazel`, plus the four test files (include and `using` lines only).
  - Also `scripts/dependency_rules.txt` and `third_party/json/BUILD.bazel`.
  - Total about 20 files in two modules. Rough coder turns: 90.
- This is over the dozen-file guide. Half of the edits are include-only, and the move must happen in one tree state. Splitting it would edit the same tool files and tests twice, so it stays one plan with buildable steps.
- No shared header changes. Nothing outside `tools/route_search` depends on the moved code.

### Derived data

None. No sim, wire, snapshot, map or kernel change. The route JSON format is unchanged, so existing route files stay valid.

## Acceptance criteria

1. `src/unbound/route/BUILD.bazel` has exactly the targets `:route`, `:follow`, `:file`, none testonly, and the deps listed under Design. `:follow` and `:route` have no `//third_party/json` dep.
2. `tools/route_search/route.hpp` and `route.cpp` no longer exist. `git log --follow src/unbound/route/route.hpp` shows the move.
3. No file under `tools/route_search` includes `json.hpp`. `tools/route_search/BUILD.bazel` has no `//third_party/json` dep. `scripts/dependency_rules.txt` has no `tools/route_search -> json` line.
4. `third_party/json/BUILD.bazel` visibility is exactly `//src/unbound/world:__pkg__` and `//src/unbound/route:__pkg__`.
5. `route_run_test`, `route_test` and `route_io_test` pass. Their diffs touch only `#include` lines, `using` lines and nothing else. `tools/route_search/BUILD.bazel`'s test deps change only by label.
6. `bazel test //tools/route_search:route_search_smoke_test --cache_test_results=no` passes.
7. The last sequencing commit's message holds the stdout line of `bazel run //tools/route_search:route_search -- --map katabatic_ta --jobs 8` from before step 1 and after the last step, and the two are equal.
8. `rollRoute` in `route_run.cpp` contains no `stepWorld`, `makeSpawnState` or `followRoute` call; it steps only through `stepRouteRun`.
9. `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.
10. `tools/run_tests.sh` passes.

## Test contract

The tester's new tests go in `tools/route_search/route_run_test.cc` (or a new `tools/route_search/route_follow_test.cc` with its own `cc_test`). They use `flatFlagCourse()` from the tool, which `src/` cannot reach. Tests of moved functions are not rewritten.

- `isFinalLeg`, for a route with A approach and R return waypoints (cover A, R in {0, 1, 2}): true exactly for legs A and A+R+1.
- `legTarget`: each leg class gives its point. Waypoint legs have z == 0. Leg A is `stands.enemy` and leg A+R+1 is `stands.own`, exactly. Leg > A+R+1 violates the precondition and is not tested.
- `startRouteRun` on `flatFlagCourse()` with a shape-valid route of either team:
  - one agent, id `k_ego_agent_id`, team = route.team, loadout suit and weapons = route's;
  - `world.flags == initialFlags(map)`;
  - `!world.rules.constraint.clamped()`;
  - `follower == startFollower(route)`;
  - `stands == *routeStands(map, team)`;
  - `max_energy` equals the agent's energy;
  - both tick counters 0.
- `routeSettling`:
  - true right after `startRouteRun`;
  - after settling, `1 <= settle_ticks <= k_settle_ticks`, and the runner is grounded or gone, or `settle_ticks == k_settle_ticks`;
  - false after one run tick, whatever the runner's state.
- `stepRouteRun`:
  - Settle ticks: `settle` is true, `input.controls.view_yaw == run.settle_yaw`, fire, jump and jet are false, and `settle_ticks` rises by one.
  - Run ticks: `settle` is false and `run_ticks` rises by one.
  - Equivalence (the key relation): drive a run by hand (settle, then run ticks until capture, lost body or `rollRoute(..., keep_trace).score.ticks`). Use the best seed of `searchRoute(flatFlagCourse(), "flat", {team 1, light, max_rollouts_per_start 0})`; dep `:route_search_lib`, about 3 s with 8 jobs, computed once. Probe route-library-1 (`generated/probe/route-library-1/`, BASE `5f2b019`, sanity passed) measured that seed at tier 5, with a grab and a capture. For every run tick k below `score.ticks`, the step's `input` view_yaw, jet, ski, fire, jump, move_left and move_right, plus `leg` and `carrying`, equal trace row k's. The runner's feet position after run tick k equals row k+1's position. The tick whose `events.flags` holds the runner's `k_grabbed` is the score's `grab_tick`.
  - Determinism: two runs from equal starts give equal `RouteStepResult`s and equal `RouteRun::world` after each of 200 steps.
  - A gone runner violates the precondition (undefined) and is not tested.
- Smoke: `route_search_smoke_test`, unchanged, drives the whole path (search, file round trip, replayed rollout) on katabatic_ta.
- Do not test: constant values, `settle_yaw`'s exact quantum, tick counts of a specific route, JSON key order.

## Playtest steps

None. No behaviour changes. The next plan, `PLAN-route-replay.md`, carries the human check.

## Sequencing

Every step builds and passes `bazel test //tools/route_search/... //src/unbound/route/...` on its own.
1. Before any edit, run `bazel run //tools/route_search:route_search -- --map katabatic_ta --jobs 8` and keep its stdout line for the last commit message.
2. Create `src/unbound/route/`:
   1. `git mv tools/route_search/route.hpp src/unbound/route/route.hpp` and the same for `route.cpp`.
   2. Change the namespace to `unbound::route`.
   3. Move in `StandPoint` and `RouteStands`, and move the three tool-only constants out into `tools/route_search/route_run.hpp`.
   4. Add `BUILD.bazel` with `:route`.
   5. In the tool, include `src/unbound/route/route.hpp`; tool headers write `route::` names, `.cpp` and tests add `using namespace unbound::route;`.
   6. Delete tool target `:route`; replace its label in the tool BUILD with `//src/unbound/route:route`.
   7. Add the `route` and `tools/route_search -> route` rules (`route -> game` is enough at this step; add the others as their steps need them).
3. Add `:follow`:
   1. Move `routeStands`, `FollowerState`, `startFollower`, `followRoute`, `noteFlagEvents` and the helpers they need into `route_follow.hpp`/`.cpp`.
   2. Make `legTarget` and `isFinalLeg` public there.
   3. The tool's `route_run.cpp` calls them.
   4. Rules `route -> physics, rules, world, state` as required.
4. Add the run stepper (`RouteRun` ... `stepRouteRun`) to `:follow`, then rebuild `rollRoute` on it per Design.
5. Add `:file`:
   1. Move `routeToJson`, `RouteParse`, `parseRouteJson` and their helpers from `route_io.*` into `route_file.hpp`/`.cpp`.
   2. Switch the json dep and visibility, and the rules (`route -> json` in, `tools/route_search -> json` out).
   3. Update the `third_party/json` comment.
6. Run the gate scripts, check the four tests and the smoke test, and run step 1's command again. Commit with both stdout lines in the message.

Not parallel with any plan that edits `tools/route_search/` or `third_party/json/BUILD.bazel`. `PLAN-route-replay.md` starts after this merges.

## Out of scope / follow-ups

- RR-1 part 2: `PLAN-route-replay.md` (the `.ubreplay` tool), next.
- Move the follower and file tests from `tools/route_search/` to `src/unbound/route/` once a src-side test map exists (RR-2 can bring one). For now `flatFlagCourse` lives in the tool.
- RR-2 decides which game target links `:follow` and `:file`. Linking `:file` brings nlohmann json into that binary (developer approved, 2026-12-02).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source; no new numbers.
- [x] Every "Current state" claim is cited from code read at `b76425c`.
- [x] No geometric or search premise: no probe needed. Derived data: none.
- [x] No playtest or issue IDs created; the moved `\todo` links name existing issues 26-12-01-13 and 26-12-01-14.
- [x] New edges listed; `route` sits beside `rules`/`physics` consumers, no cycle (nothing in `route`'s deps depends on tools or route).
- [x] Blast radius filled in; the over-size is explained (one move, include-only half).
- [x] Simulation invariants hold: nothing in `stepWorld` changes; the stepper only calls it.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
