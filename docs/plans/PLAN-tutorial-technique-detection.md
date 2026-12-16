# PLAN-tutorial-technique-detection: a wall ride and a dash count when they happened

Status: ready
Pair: low
Backlog source: docs/backlog/playtest-findings-12-16.md, Tutorial: ("detection of wall-run still buggy (user said he needed to wallrun again inside the blue box to be detected)", "detection of dashing seems to not always work (should be more forgiving, if they do dash at some point inside the tunnel => fine)")
Concept sources: none (tutorial course).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Leg A completes for a player who rode the wall and then dropped onto pillar A, and the armory leg completes for a player who dashed anywhere in the leaky pipe. Today a brief contact outside the target after the wall ride wipes the wall ride, and only a dash over the hole's few segments counts.

## Scope

- In: the technique latch (legs A, B, D, E) is cleared only by 0.5 s of continuous ground outside the target, not by one tick; the dash zone `pipe_hole` spans the whole leaky pipe; the armory hint text. The developer allows the coder, for this plan only, to edit `PIPE_HOLE_ZONE_SEGMENTS` in `maps/ubd_tutorial_source/gen_tutorial.py`, regenerate `ubd_tutorial.json` with the script, and follow the one generator test that pins the old span.
- Out: the tutorial's amount of information (separate backlog item), any other map geometry, the dash itself, renaming the zone.

## Current state

- `tutorial/director.cpp` `afterTick` (about lines 728-745): on a technique row the latch becomes `nextTechniqueLatch(latch, used, !dash_rule && grounded && !in_target)` (`tutorial/course.hpp`: `used_now || (latch && !grounded_outside_target)`), so ONE tick grounded outside the target clears it. `phaseComplete` needs target zone and latch.
- `physics/physics_world.cpp:671`: `grounded = on_ground_out || structure_supported_out || ski_end.bears`: the ski field still bearing on the wall counts as grounded. Leg A's text (`tutorial/steps.hpp`): "Where it ends, let go of the keys and drop onto pillar A." Letting go ends the lock (`ski_locked` false, no longer "used") while the field may still bear on the wall outside `pillar_a`: the latch clears on that tick, and only a wall ride inside the box (the "blue box") completes. Likely mechanism; not measured (the fix below does not depend on it).
- `techniqueUsed(k_in_zone_after_dash)` counts a rise of `overcharge_remaining_ns` with no damage event on the ego; the director also needs the feet in the `pipe_hole` zone. That zone (`gen_tutorial.py` `pipe_hole_zone`) spans `PIPE_HOLE_ZONE_SEGMENTS = (6, 9)` of `PIPE_SEGMENTS = 15`, with `PIPE_HOLE_ZONE_MARGIN = 1.0` m around the pipe radius `PIPE_R = 3.0` m; the hole itself is `PIPE_HOLE_SEGMENTS = (7, 8)`. A dash before segment 6 or after 9 does not count. The dash latch is not cleared by grounding.
- Generator test `maps/ubd_tutorial_source/gen_tutorial_test.py` `test_pipe_hole_zone_spans_its_segments_about_the_axis` checks the segments `first - 1` and `last + 1` lie outside; with (0, 14) those indices no longer exist.
- Armory row hint: "You crossed the pipe without a dash over the hole. Press {respawn} to try again from the roof."

## Design

Modules: `//src/unbound/tutorial` (course.hpp constant, director.{hpp,cpp}, steps.hpp text and doc), `maps/ubd_tutorial_source/` (one constant, regenerated JSON, one test assertion).

- `course.hpp`: `inline constexpr std::int32_t k_technique_clear_ground_ticks = 50;` (0.5 s at 100 Hz; engineering choice: longer than the release from a wall plus a landing bounce, shorter than walking into a pillar's box from the ground).
- `TutorialDirector` gains `std::int32_t m_grounded_outside_ticks = 0;`, reset wherever `m_technique_latch` is reset (`spawnEgo`, `advancePhase`). Each tick of a technique row with an ego: `used` -> 0; else `grounded && !in_target` -> +1; else 0. The latch call becomes `nextTechniqueLatch(m_technique_latch, used, !dash_rule && m_grounded_outside_ticks >= k_technique_clear_ground_ticks)`. The row hint condition (`grounded && in_target && !latch`) is unchanged.
- `gen_tutorial.py`: `PIPE_HOLE_ZONE_SEGMENTS = (0, PIPE_SEGMENTS - 1)`; run `python3 maps/ubd_tutorial_source/gen_tutorial.py` to regenerate `ubd_tutorial.json` (and the layer PNGs if they change); `--check` passes afterwards.
- `gen_tutorial_test.py`: the "outside" loop becomes: for each pipe end (`PIPE_A`, `PIPE_B` in plan), the axis point 1 m beyond the end, at that end's axis z, lies outside the zone. The "inside" loop is unchanged (now all 15 segments).
- `steps.hpp`: armory hint "You rode the pipe without a dash. Press {respawn} to try again from the roof."; the `k_in_zone_after_dash` doc names the zone as the whole leaky pipe. `course.hpp` `k_pipe_hole_zone_name` doc: "The course zone a dash must happen in for k_in_zone_after_dash: the whole leaky pipe."

### Public API sketch

```cpp
// tutorial/course.hpp
/// \brief How many consecutive ticks the ego must stand grounded outside a technique row's
///   target zone before the technique latch clears (a release from a wall or a bounce on
///   landing is shorter).
inline constexpr std::int32_t k_technique_clear_ground_ticks = 50;

// tutorial/director.hpp, the completion-rules paragraph, replace "the latch becomes
//   nextTechniqueLatch(latch, techniqueUsed(...), ego grounded and outside the target zone)" by:
///   the latch becomes nextTechniqueLatch(latch, techniqueUsed(rule, previous ego state, ego,
///   events.damage, state.rubber_patches, state.tick), the ego has been grounded outside the
///   target zone for at least k_technique_clear_ground_ticks consecutive ticks, counted from
///   the last tick the technique was used, reset on every spawn and phase entry); a tick
///   grounded inside the zone or airborne restarts that count;
```

### Blast radius

`//src/unbound/tutorial:course` 24 dependents, `:director` 17, `:steps` 25. The tutorial map rebakes (build product). Changed files: course.hpp, director.hpp, director.cpp, steps.hpp, gen_tutorial.py, ubd_tutorial.json, gen_tutorial_test.py. About 25 coder turns.

### Derived data

`maps/ubd_tutorial_source/ubd_tutorial.json` regenerated by its script; `ubd_tutorial.map.ubd` rebakes in the build (a local `./play` needs `cp -f bazel-bin/maps/*.map.ubd maps/`). No wire, snapshot or kernel change (the director is not in the kernel hash).

## Acceptance criteria

- A leg A run with ego states: wall ride (`ski_locked`) for 30 ticks outside `pillar_a`, then 10 ticks grounded outside (not locked), then 40 airborne ticks, then grounded inside `pillar_a`: completes.
- The same with 50 grounded-outside ticks before the flight: does not complete and shows the row hint on landing inside the box.
- Leg A reached by jetting without a wall ride: does not complete (unchanged).
- A dash (overcharge rise, no damage) with the feet over pipe segment 1 or 13 counts; the armory step then completes in `top_floor`.
- `python3 maps/ubd_tutorial_source/gen_tutorial.py --check` passes on the branch; `gen_tutorial_test.py` passes.
- The armory hint reads "You rode the pipe without a dash. ...".

## Test contract

- Director latch (scripted ego states through `beforeTick`/`afterTick`, as `director_test.cc` does): grounded-outside counts of 49 (latch kept) and 50 (cleared) after a used tick; a grounded-inside tick or an airborne tick restarts the count; a spawn or phase entry resets it; the dash row is never cleared by ground (unchanged).
- Map: the `pipe_hole` zone contains the floor point of every pipe segment 0..14 and not the axis points 1 m beyond either end (generator test); in the baked map, the director's `pipe_hole_zone` contains a point on segment 0's floor (C++ course test through `tutorialMap()`).
- Do not test: the value 50 beyond "the constant", hint wording beyond the row's text.

## Playtest steps

Rewrite the leg A line of the tutorial course step (PLAYTEST.md line "Leg A: jet straight to A without touching the wall: hint, task stays open, K back to the roof. Ride the wall from the roof to A (hold ski and forward, right side key) and land on A: completes."): append "Ride the wall, let go where it ends, touch the wall's foot or A's rim on the way and drop onto A: completes. Wrong: you must ride the wall again inside A's box."

- P-MOD-98 Tutorial pipe dash anywhere (tutorial from the pipe step, 3D, light suit): dash once in the first third of the pipe, then ski around the hole on the wall to the top floor. Correct: the step completes on the top floor. Wrong: the retry hint. Then dash only after the hole, in the last third: completes as well.

Supersedes: none (P-MOD-25's no-dash run still holds: without any dash the hint shows).

## Sequencing

1. `course.hpp` constant; `director.{hpp,cpp}` counter and latch call. Build `//src/unbound/tutorial/...`.
2. `gen_tutorial.py` constant, regenerate `ubd_tutorial.json`, `gen_tutorial_test.py` outside check; `steps.hpp` hint and docs; `course.hpp` zone doc. Build `//...` (rebakes the map).

Disjoint from every other plan of this backlog.

## Open questions

None.

## Ready checklist (planner)

- [x] API sketch Doxygen complete.
- [x] Numbers sourced (50 ticks: engineering; segments from the generator).
- [x] Current state cited from code (director, physics grounded rule, generator).
- [ ] The wall-release mechanism is not probed; the fix covers any short contact, and the acceptance tests pin the rule, not the mechanism.
- [x] Playtest only course feel; one rewritten line, one new step.
- [x] P-MOD-98 free.
- [x] No new edge.
- [x] Blast radius.
- [x] Simulation untouched (director only).
- [x] Criteria cover the scope; open questions empty.
