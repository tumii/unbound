# PLAN-route-spawn-start: every route starts at the spawn, in the air

Status: ready
Pair: low
Backlog source: developer decision in a planning session, 2026-12-03: "all routes should start from a spawn (i.e., according to game logic: in air), so any ground start that does a disc jump first will also start in the air and can then, e.g., already steer some meter in the right direction, giving some initial heading/speed. so this is a non decision, there will always be some ticks spend "falling" out of the spawn hold." No backlog file.
Series: part 1 of the route-breadth series in `docs/plans/PLAN-RUNWAY-flag-run-routes.md` (RR-7). The next parts are `PLAN-route-site-survey` and `PLAN-route-search-breadth`, then `PLAN-route-search-depth`.
Concept sources: guidance/unbound - gametypes.csv "routes" (exit routes approx 20 s); guidance/unbound - movement.csv "achivable speeds?". No deviation file touches them.
Owner of the plan: planner + developer.

## Goal

Today a route run first waits, with no input, until the spawned body has fallen to the ground (the settle). Then the follower starts. In the game, a body spawns 10 m above the surface and hangs there until SPAWN NOW releases it at rest, and from then on the player steers. So the route search throws away the spawn height and the first second of steering, which are the start of every momentum route. With this plan the follower steers from the first tick after the spawn. Every route, and every replay of one, then starts the way a player starts.

## Scope

- In:
  1. The settle is gone. `startRouteRun` gives the spawned body (feet `k_spawn_height_above_ground_mm` above the surface, at rest, no spawn hold), and every `stepRouteRun` is a follower tick.
  2. A pending jump on leg 0 holds the jet off. The runner falls without jetting, lands, and then starts the flick (the "jump start"). This keeps today's meaning of a leg-0 jump: it is the first thing the runner does on the ground.
  3. `rollRoute` scores from the spawn: tick 0 is the first tick after the spawn, `start_armor` is the spawned armor, and trace row 0 is the spawned state.
  4. `route_replay` records from the spawn, and its stdout line loses `settle_ticks=`.
- Out:
  - Seeds, the search and the ranking (`betterScore` stays; developer, 2026-12-03: return first, "a 40 s setup may be worth it for a 5 s return").
  - A spawn hold in the run. The game's hold keeps the body still until release, and a held body has no input that matters (`heldInput`, `physics/physics_world.hpp`), so a run starting at the release equals a held start.
  - ISSUE 26-12-02-01 (stepRouteRun "equal" undefined) and ISSUE 26-12-02-02 (trace row point). The docs rewritten here keep those `\todo` lines.

## Current state

- `src/unbound/route/route.hpp:24`: `k_settle_ticks = 100`. `LegPolicy`'s Doxygen says the hysteresis scales with "the settled body's energy". `RouteScore::start_armor` is "after the settle".
- `src/unbound/route/route_follow.hpp`, `RouteRun` has `settle_yaw` and `settle_ticks`. `routeSettling` returns true when `run_ticks == 0` and either `settle_ticks == 0`, or `settle_ticks < k_settle_ticks` with the runner present and airborne. `RouteStepResult::settle` marks a settle tick. In `stepRouteRun` (`route_follow.cpp:278`), a settle tick steps a default input at `settle_yaw` and does not call the follower.
- `startRouteRun` (`route_follow.cpp:245`) uses `makeSpawnState(map, x, y, loadout, 0 ns)`, so the feet are 10 m above `spawnSurfaceHeight` (`rules/spawn_state.hpp:17`, `k_spawn_height_above_ground_mm = 10000.0`). `max_energy` is the spawned body's energy, so it is the same before and after the settle.
- `followRoute` (`route_follow.cpp`, steps (1)-(8) in the header): the hysteresis turns on when energy is above `jet_on_pct`. A spawned body has full energy, so a leg-0 jet starts on the first follower tick. Jumps start only grounded (step 7), so a pending jump waits through the fall.
- `rollRoute` (`tools/route_search/route_run.cpp:98`) runs `while (routeSettling(run)) stepRouteRun(...)` first. A body lost there gives tier 0, `k_lost_body`, ticks 0.
- `tools/route_replay/route_replay.hpp`: `RouteReplayResult::settle_ticks`. Recording time 0 is the world after the first settle tick, and the stdout line carries `settle_ticks=<n>`.
- In the game, `GameServer::releaseSpawnHold` (`server/game_server.hpp:326`) makes a held body live on the second following step, at rest.
- Tests that pin the settle: `tools/route_search/route_follow_test.cc` (suites `RouteSettling` and `StepRouteRun`, the `settle()` helper), `tools/route_replay/route_replay_test.cc` (recording times, the stdout line), and `tools/route_search/route_search_smoke_test.cc`'s seeds-only tier-5 assertion on katabatic_ta (see the probe below).

## Design

Module `src/unbound/route` (`:route`, `:follow`), plus the users `tools/route_search` (`:route_run`) and `tools/route_replay`. No new dependency edge. No sim, wire or map change.

- `route.hpp`: delete `k_settle_ticks`. In the Doxygen, "settled body's energy" becomes "the spawned body's energy (RouteRun::max_energy)", and `start_armor` becomes "the spawned body's armor".
- `route_follow.hpp/.cpp`:
  - delete `routeSettling`, `RouteRun::settle_yaw`, `RouteRun::settle_ticks` and `RouteStepResult::settle`;
  - `stepRouteRun` always runs today's run tick;
  - `followRoute` gets one new step between (5) and (6): "(5b) Leg-0 hold: while state->leg == 0 and state->jump_pending, jet = false." The hysteresis state (step 3) still updates, so the jet resumes by the hysteresis once the jump has started.
- `route_run.hpp/.cpp`: `rollRoute` drops the settle loop and the settle's lost-body case. The first sample is the spawned body. `RouteTraceRow` row 0 is "the spawned state (tick 0, before the first run tick)", and the sentence "a body lost in the settle, which has no rows" goes.
- `route_replay.hpp/.cpp`: drop `settle_ticks`. Recording time 0 is the world after the first `stepRouteRun`; the worlds run to `(run_ticks - 1) * k_physics_tick_ns`. `grab_tick`/`capture_tick` are run ticks "(0 = the first tick after the spawn)". The stdout line becomes `route_replay map=<stem> team=<t> suit=<s> end=<...> run_ticks=<n> grab_ms=<g> capture_ms=<c> return_ms=<r> out=<out>`.

### Public API sketch

```cpp
// route.hpp
/// \brief One leg's jet hysteresis, mode and jump.
/// \detail Hysteresis: the jet turns on when energy rises above `jet_on_pct` % of the spawned
///   body's energy (RouteRun::max_energy) and off when it falls below `jet_off_pct` % (k_high:
///   off only at energy 0); the state carries across legs. ...unchanged...
struct LegPolicy;

// route_follow.hpp
/// \brief This tick's input for `agent` following `route`; advances `*state`.
/// \detail ...steps (1)-(5) unchanged...
///   (5b) Leg-0 hold. While state->leg == 0 and state->jump_pending, jet = false (the hysteresis
///   state of step 3 is kept). So a route whose leg 0 has a jump falls from the spawn without
///   jetting and jets only once the jump has started; a leg-0 jump never pends after the first
///   grounded call that meets step 7's gates.
///   (6) jet_held = jet; thrust_z = 0 when not jetting. ...(7), (8) unchanged...
PlayerInputState followRoute(...);

/// \brief A route run in progress: its world, follower, stands, the energy that scales the jet
///   hysteresis, and how many ticks it has stepped.
/// \detail Fields change only through stepRouteRun.
struct RouteRun {
    WorldState world;
    FollowerState follower;
    RouteStands stands;
    std::int32_t max_energy = 0;
    std::int32_t run_ticks = 0;
};

/// \brief The run of `route` on `map` before its first tick: the spawned body, airborne.
/// \pre routeShapeValid(route); routeStands(map, route.team) has a value.
/// \detail `world`: rules.constraint = freeHeading(), flags = initialFlags(map), and one agent:
///   makeSpawnState(map, spawn_x_mm, spawn_y_mm, Loadout{route.suit, route.weapons}, 0 ns) with
///   agent_id k_ego_agent_id and team_id route.team (feet k_spawn_height_above_ground_mm above
///   spawnSurfaceHeight, at rest); every other field default. `follower` = startFollower(route);
///   `stands` = *routeStands(map, route.team); `max_energy` = that agent's energy; run_ticks 0.
///   Spawn legality is not checked here. Pure.
RouteRun startRouteRun(GameMap const& map, Route const& route);

/// \brief What one stepRouteRun applied and emitted.
/// \detail `input`: the runner's input of the tick. `events`: the tick's stepWorld events. `leg`,
///   `carrying`: the follower's leg and carrying after followRoute and before noteFlagEvents.
struct RouteStepResult {
    PlayerInputState input;
    WorldStepEvents events;
    std::size_t leg = 0;
    bool carrying = false;
};

/// \brief Steps `run` by one tick.
/// \pre routeShapeValid(route); `run` came from startRouteRun(map, route) and changed only through
///   stepRouteRun with the same map and route; routeRunner(*run) != nullptr.
/// \detail input = followRoute(route, stands, map, *routeRunner(*run), max_energy, &follower);
///   leg and carrying read; world = stepWorld(world, {input}, map, nullptr, &events);
///   noteFlagEvents(route, events.flags, k_ego_agent_id, &follower); run_ticks + 1. Every call,
///   the first included, is such a tick. ...determinism sentence and ISSUE 26-12-02-01 todo kept...
RouteStepResult stepRouteRun(GameMap const& map, Route const& route, RouteRun* run);

// route_run.hpp
/// \brief Runs `route` on `map` with pure stepWorld and scores it.
/// \pre ...unchanged...
/// \detail The run is startRouteRun(map, route), then up to k_max_rollout_ticks ticks of
///   stepRouteRun; tick 0 is the first tick after the spawn. start_armor is the spawned body's
///   armor. Before each tick the sample is scored; ...rest unchanged, minus the settle sentences...
RolloutResult rollRoute(GameMap const& map, route::Route const& route,
                        RolloutOptions const& options);
```

`route_replay.hpp`: `RouteReplayResult` without `settle_ticks`; `recordRouteReplay` and `routeReplayLine` as in Design, with every settle clause removed.

### Blast radius

- `//src/unbound/route:route`: 16 rdeps. `//src/unbound/route:follow`: 14. `//tools/route_search:route_run`: 11. Nothing in the game links any of them (`docs/MAP.md` route: "nothing in the game links it").
- Files: `src/unbound/route/route.hpp`, `route_follow.hpp`, `route_follow.cpp`, `tools/route_search/route_run.hpp`, `route_run.cpp`, `tools/route_replay/route_replay.hpp`, `route_replay.cpp`, plus the tests named under Current state. That is 3 packages and 7 source files, about 40 coder turns, mostly deletions.

### Derived data

- The per-map route numbers in `docs/status/maps.md` and the route JSONs under `generated/` were scored with the settle. They go stale; the orchestrator re-measures them after the merge (the default search per map, the stdout line of each).
- The route file format is unchanged (no field was about the settle).
- No sim, kernel, snapshot or map data.

## Acceptance criteria

- `grep -rn "settle" src/unbound/route tools/route_search tools/route_replay --include=*.hpp --include=*.cpp` finds nothing.
- On `flatFlagCourse()`, `startRouteRun`'s runner has feet `k_spawn_height_above_ground_mm` above the terrain at the spawn, zero velocity, and is not grounded.
- `stepRouteRun`'s first call returns `followRoute`'s input, so on a route whose leg 0 has no jump, the first input's `move_forward` and `ski_held` are true.
- On a route whose leg 0 has `k_disc_45_behind`, every input before the jump has `jet_held == false`, and the jump happens on the first grounded tick that meets the gates of step (7).
- `rollRoute`'s trace row 0 is the spawned body (the feet z of `startRouteRun`'s runner), and `start_armor` equals the suit's spawn armor.
- `recordRouteReplay`'s `grab_tick`/`capture_tick` equal `rollRoute`'s for the same route, and the stdout line has no `settle_ticks=` field.
- `route_search_smoke_test` passes with its assertions unchanged, including the seeds-only tier 5 on katabatic_ta (probe route-survey-2: it passed under the new start).

## Test contract

- `startRouteRun`: the runner's position (spawn x, y; feet over the surface by the documented height), velocity zero, `run_ticks` 0, `max_energy` equal to the runner's energy. Test it on the flat course for both teams.
- `stepRouteRun`: the first call's input equals `followRoute` called on a copy of the run's state. `run_ticks` counts every call. Determinism: two runs give the same inputs and legs.
- `followRoute` (5b): leg-0 jump pending, so the jet stays off for every hysteresis setting, including on=1/off=0. Once the flick has started, the jet follows the hysteresis again. Classes where the hold does not apply: a jump on a later leg (no hold; today's behaviour), and leg 0 without a jump (the jet starts on the first call at full energy).
- `rollRoute`: tick 0 is the spawned state, and `start_armor` is the spawn armor. A route on the flat course still captures, with a relation, not a tick count.
- `route_replay`: the recording-time relation (time k is the world after the (k+1)-th step), the line format without `settle_ticks`, and the grab/capture ticks equal to `rollRoute`'s.
- Do not test the fall duration, exact tick numbers or tier values on real maps, except where the smoke test's documented assertion says so.

## Playtest steps

- P-MOV-37:
  1. After the merge, the orchestrator records one route per map with `route_replay` from a fresh default search.
  2. Watch the start with `./play --replay`.
  3. Correct: the runner moves from the first frame after the spawn, either jetting along the first leg or, with a jump start, dropping, landing and flicking.
  4. Wrong: it hangs or drops straight down for a second before moving (a settle survived), or it jets during the drop of a jump start.
  5. Over-corrected: a jump start's flick fires in the air.

## Sequencing

1. `route.hpp`, `route_follow.hpp/.cpp`: delete the settle, add (5b), rewrite the Doxygen. Adapt `route_follow_test.cc` (delete the `RouteSettling` suite and the settle steps) so the package builds.
2. `route_run.hpp/.cpp`: `rollRoute` from the spawn. The smoke test keeps its assertions.
3. `route_replay.hpp/.cpp`: drop `settle_ticks`; adapt `route_replay_test.cc`'s settle arithmetic and line literals.

Each step builds on its own: step 1 leaves `routeSettling`'s callers (route_run.cpp:104, route_replay.cpp) failing to compile, so steps 1-3 are **one commit** when built separately. The coder lands them as one commit, or keeps a `routeSettling` that returns false until step 3 and deletes it there. This plan cannot run in parallel with another plan that touches `src/unbound/route` or `tools/route_search/route_run.*`.

## Probe result

Probe route-survey-2, `generated/probe/route-survey-2/`, BASE `b885057`. The sanity checks passed: the BASE default searches reproduced katabatic_ta 23.58 s (armor 500 -> 489) and dangerous_crossing_t2 24.6 s (500 -> 373), and the smoke test passed. The scratch rule was exactly this plan's: no settle, plus (5b).

| | katabatic_ta | dangerous_crossing_t2 |
|---|---|---|
| BASE default search | tier 5, return 23.58 s, grab 44.5 s, armor 489 | tier 5, return 24.60 s, armor 373 |
| BASE route replayed under the new start | tier 2 (body lost after the grab) | tier 1 |
| New start, default search | tier 5, return 24.21 s, grab 71.5 s, armor 416 (87 s) | tier 4, return 28.80 s, armor 139, peak 90.8 m/s (162 s) |
| Smoke test | passes | |

So today's routes depended on the settle, and the first searches under the new start are slightly worse. That is expected, because the seeds were built for a grounded start. Winning the time back is the job of `PLAN-route-search-breadth` (launch seeds). After the merge, the orchestrator records the new-start numbers as the maps baseline.

The air start also fixes the jump start. On the flat course, a light flick + k_high from the air start climbs 12.3 m and reaches 208 m. After the settle it only skimmed 1.1 m high, because the flick fired while the settled body was still sinking (vz -6.8 m/s at the jump tick).

## Open questions

None.
