# PLAN-disc-jump-execution: disc-jump searches fly the jump as players do

Status: ready
Pair: low
Backlog source: none (developer decision in the planning session: the tutorial disc-jump test "was flawed before … the correct execution of a disc jump (run, jump+jet forward, shoot below and under you)"). Part 3 of 3; `PLAN-blast-t2-only.md` must have merged.
Concept sources: none (tooling and tests; no rule change).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The disc jump that course_dims measures and the tutorial tests fly is today a standing shot fired at tick 0 at the ground beside the feet.
That is not how players disc-jump.
Players run, jump, jet forward-up and fire at the ground under them while airborne, as the advent 06 opener does: jump at 0 ms, fire straight down at 400 ms.
This part makes every disc-jump search use that execution, so the measures and the leg-B tests describe the jump the tutorial teaches.

## Scope

- In:
  - `tools/course_dims`: `runManeuver`'s disc aim is taken on the fire tick, under the feet of that tick. `measureSuit`'s disc-jump search fires in the air after the jump.
  - `src/unbound/tutorial/map_test.cc` `someDiscJumpLandsOnB`, and `src/unbound/tutorial/director_test.cc` `ARealDiscJumpFromAToBCompletesLegB`: the same execution.
- Out:
  - Map geometry: pillar B's 41/88 m are design sizes since part 2.
  - The route follower's `disc_45_behind` flick.
  - Advent scripts.
  - `dimsJson`'s format: unchanged keys and order.

## Current state

- `tools/course_dims/maneuvers.hpp:42-58` `FlightPlan`: "`disc`: on `fire_tick` only, fire_pressed and fire_held are set and aim_target is the point `aim_behind_mm` behind sample 0's feet along the heading, at sample 0's feet z".
- `maneuvers.hpp:149-153` `SuitDims` doc: the search is {disc true, fire_tick 0, jump_tick in {0,2,4,6,8,10}, aim_behind_mm in {0,500,1000,1500}, thrust_z 1, forward true}, best = largest reach, ties to the earlier run in jump_tick-major, aim-ascending order.
- `maneuvers.cpp`:
  - `k_search_jump_ticks` and `k_search_aim_behind_mm` (:38-39);
  - `runManeuver` (:139-167) computes `aim_target` at `t == 0` from `last`;
  - `measureSuit` (:205-224) loops jump × aim with `fire_tick = 0`.
- `tools/course_dims/maneuvers_test.cc:224-240` `MeasureSuitTest.BestDiscPlanReproducesAndBeatsTheCorners` iterates the corners of today's search.
- `src/unbound/tutorial/map_test.cc:698-715` `someDiscJumpLandsOnB`: jump {0,2,4,6,8,10} × behind {0,500,1000,1500} × jet ticks {100,150,200,250,300,−1}, `plan.fire_tick` 0 (default), via `fromA` (light, 2 m inside A's west edge, heading −x, 900 ticks).
- `src/unbound/tutorial/director_test.cc:1309-1360`: the same three loops with its own controller, which fires on `t == 0` and aims at the start feet + `behind` along +x.
- No other caller sets `FlightPlan::fire_tick` (`grep -rn "fire_tick" src tools` outside course_dims finds only unrelated locals).
- `probes/blast-t2-only-2/` (BASE 2af555a, rule hard-wired to Tribes 2 as part 2 makes it) measured the execution below.
  - Platform, search jump {0,5,10,20,30} × fire delay {5,10,15,20,25,30,40} × behind {0,500,1000,1500}, jet to the end:

    | suit | best-reach plan (jump, fire, behind) | reach mm | apex mm | jump+jet without disc: reach / apex mm |
    |---|---|---|---|---|
    | light | 20, 30, 500 | 733628 | 163803 | 104125 / 13650 |
    | medium | 30, 35, 500 | 304974 | 47579 | 83963 / 9637 |
    | heavy | 20, 30, 500 | 248780 | 23891 | 103596 / 6339 |

  - A shot 40 ticks after the jump aimed at or 0.5 m behind the feet no longer reaches the light (its flight equals the plain jump-jet), so the delays stop at 40.
  - Sanity: today's search reproduced the hard-wired light apex of round 1 (145021 mm).
- `probes/blast-t2-only-3/` (BASE 2af555a, B resized to 41/88): this execution from A, start 2 m inside the west edge, jet ticks {100,150,200,250,300,−1}, lands on B for the light in 97 of 840 plans, for the medium in 548 and for the heavy in 328.

## Design

Module: `tools/course_dims` (test-only library) and two tutorial tests. No edge change.

- `runManeuver`: the controller records `start_z_mm = last.z_mm` at `t == 0` and sets `aim_target` at `t == m.plan.fire_tick` from that tick's `last`:
  - x = `last.x_mm − llround(aim_behind_mm·cos(heading))`;
  - y = `last.y_mm − llround(aim_behind_mm·sin(heading))`;
  - z = `start_z_mm`.

  For `fire_tick == 0` this is exactly today's point.
- `maneuvers.cpp` search constants:
  - `k_search_jump_ticks = {0, 5, 10, 20, 30}`;
  - new `k_search_fire_delays = {5, 10, 15, 20, 25, 30, 40}` (ticks after the jump);
  - `k_search_aim_behind_mm` unchanged.

  `measureSuit` loops jump, then delay, then aim, with `fire_tick = jump_tick + delay`; best = largest reach, ties to the earlier run in that loop order.
- `map_test.cc` `someDiscJumpLandsOnB` and `director_test.cc` use the same four loops: jump {0,5,10,20,30} × delay {5,10,15,20,25,30,40} × behind {0,500,1000,1500} × jet {100,150,200,250,300,−1}.
  - `fire_tick = jump + delay`.
  - The director controller fires on `t == jump + delay` and aims, on that tick, at the ego's current feet + `behind` along +x (heading −x) at the start feet z, mirroring `runManeuver`.
  - Each returns or stops at the first landing, as today.

### Public API sketch

`tools/course_dims/maneuvers.hpp`, `FlightPlan` doc (the `disc` sentence):

```cpp
///   move_forward on every tick. `disc`: on `fire_tick` only, fire_pressed and fire_held are
///   set and aim_target is the point `aim_behind_mm` behind the feet of the state before
///   `fire_tick` (result[fire_tick]) along the heading, at sample 0's feet z (the take-off
///   surface); no aim_target on any other tick. With fire_tick 0 that is sample 0's feet.
```

`SuitDims` doc (the `disc_jump` / `disc_plan` sentence):

```cpp
/// \detail `disc_jump` / `disc_plan`: the best platform flight over the search
///   {disc true, jump_tick in {0,5,10,20,30}, fire_tick = jump_tick + d with d in
///   {5,10,15,20,25,30,40}, aim_behind_mm in {0,500,1000,1500}, thrust_z 1, forward true}: run,
///   jump, jet forward-up and fire at the ground under the feet while airborne. Best = largest
///   reach, ties to the earlier run in jump_tick-major, then d, then aim-ascending order;
///   flyFromPlatform(map, suit, disc_plan) reproduces disc_jump exactly.
```

No signature changes.

### Blast radius

| Header | Target | rdeps |
|---|---|---|
| `tools/course_dims/maneuvers.hpp` | `//tools/course_dims:maneuvers` | 11 |

Size: 5 files (`maneuvers.hpp/.cpp`, `maneuvers_test.cc`, `map_test.cc`, `director_test.cc`), 2 modules, about 25–40 coder turns.

### Derived data

None checked in: course_dims' JSON is printed, not stored. Since part 2, `gen_tutorial.py` no longer derives from it.
Run time: `measureSuit` flies 140 disc plans instead of 24 per suit.

## Acceptance criteria

1. `maneuvers.hpp`'s `FlightPlan` and `SuitDims` Doxygen read as in the sketch; `maneuvers.cpp`'s search sets are the ones named there.
2. `measureSuit(probeMap(), s).disc_plan.fire_tick > disc_plan.jump_tick` for every suit.
3. `map_test.cc` and `director_test.cc` set `fire_tick` (or fire) on `jump + delay` with delay ≥ 5 in every searched plan; no plan fires at tick 0.
4. `tools/run_tests.sh` passes; `tutorial_map_test` and `director_test` stay within their current size class (no timeout).

## Test contract

Coder: `MeasureSuitTest.BestDiscPlanReproducesAndBeatsTheCorners` iterates the corners of the new search (jump 0 and 30, d 5 and 40, behind 0 and 1500).

Tester:
- `runManeuver`, a disc plan with `fire_tick > jump_tick`:
  - equals `runScripted` with a controller that builds the documented aim from `result[fire_tick]`;
  - with `fire_tick == 0` it equals today's behaviour (the existing `AControllerReproducingADiscPlanGivesRunManeuversSamples` stays green).
- `measureSuit`, per suit:
  - `flyFromPlatform(map, s, disc_plan) == disc_jump`;
  - `disc_jump.reach_mm` ≥ the reach of every corner plan of the documented search;
  - `disc_plan.fire_tick − disc_plan.jump_tick` is one of the documented delays.
- Smoke, `measureAll(probeMap())`: per suit, `disc_jump.apex_gain_mm > jump_jet.apex_gain_mm` (the shot under the feet adds lift for every suit; probe 2: 163803 > 13650, 47579 > 9637, 23891 > 6339).
- Do not test: exact reach, apex or the winning plan's ticks.

## Playtest steps

None. P-WPN-107 (part 2) already covers how a disc jump from A to B feels with this execution.

## Sequencing

1. `maneuvers.hpp` docs, `maneuvers.cpp` aim and search, `maneuvers_test.cc` corners. Commit.
2. `map_test.cc` `someDiscJumpLandsOnB`; `director_test.cc` loops and controller. Commit.

Each step builds. Parallel with anything that does not touch `tools/course_dims` or the two tutorial tests.

## Out of scope / follow-ups

- Route follower flick `disc_45_behind` to the airborne execution (route plan).

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen for the two changed contracts.
- [x] Numbers from probe 2/3 (BASE 2af555a, sanity passed).
- [x] Current state cited from code read at HEAD 2af555a.
- [x] Manoeuvre premise probed (landing counts per suit on the resized map).
- [x] No playtest step of its own.
- [x] No "with tests".
- [x] No new edge.
- [x] Blast radius filled; 5 files.
- [x] Simulation invariants untouched.
- [x] Acceptance and test contract cover every "In" line.
- [x] Open questions empty.
