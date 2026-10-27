# PLAN-tutorial-pipe-dash: the leaky pipe teaches the dash over a hole in its floor

Status: ready
Pair: normal
Backlog source: docs/backlog/PRIO1-tutorial-major-overhaul.md (tutorial playtest findings, developer 2026-10-27): "a logical step would be an F over the leaky pipe as well as adding a learning nugget here: dashing over a whole in the bottom (yes they can just ski around it, but tutor will do as he does now: tell them to repeat and use the mechanic." The letter F itself is PLAN-tutorial-signs.
Concept sources: guidance/unbound - movement.csv row `,direction + 2x jet,"dash in that direction (short burst, less energy-efficient but more punch)"` (input: KEYS.md "Dash is a double-tap of jet with a direction held"); guidance/deviation-dash-energy.md touches the dash's cost only, not the lesson. guidance/unbound - progression.csv `,core tutorials,...`.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The pipe ride becomes the dash lesson. Two consecutive pipe segments are open at the bottom (6 o'clock). The ride completes only when the player dashed while over that hole, like the other technique legs: whoever skis around it is told to retry with the dash. The dash is the one core movement the course never teaches yet.

## Scope

- In:
  - Map: segments 7 and 8 of the leaky pipe open at 6 o'clock (one 10 m hole); a course zone `pipe_hole` around segments 6..9.
  - Sim-facing logic in the tutorial: a new technique rule `k_in_zone_after_dash` for k_armory. A dash counts only inside `pipe_hole`. Its latch is not cleared by grounding (riding on after the hole).
  - Row texts: k_armory message and hint.
- Out: the letter F (signs plan); dash physics or input; any other pipe gap; a dash HUD.

## Current state

- `gen_tutorial.py` `pipe_gap_clocks()`: 12 for segment 0, then a fixed-seed LCG hour per segment. Today: [12, 1, 8, 3, 7, 1, 10, 5, 2, 3, 9, 3, 9, 11, 11], no 6. `leaky_pipe()` builds `PIPE_SEGMENTS` (15) concave arcs from `PIPE_A` to `PIPE_B` (PLAN-tutorial-armory-strips moves `PIPE_B` to (-5, -22.5, 32)).
- `tutorial/steps.hpp` k_armory: target "top_floor", rule `k_in_zone`, pickable. Technique rows (`isTechniqueRule`), `nextTechniqueLatch`, row hints: see the `CompletionRule` doc. `tutorial/course.hpp` `techniqueUsed(rule, prev, ego, damage, patches, now)`. Director `afterTick` ~601 updates the latch with `grounded_outside_target = grounded && !in_target`.
- A dash raises `AgentVitals::overcharge_remaining_ns` to at least the suit's dash overcharge (`unbound/state/agent.hpp`); a shock hit raises it too (and always comes with a DamageEvent on the target).
- `{forward}` and the `{jet}` fallback come from PLAN-tutorial-view-steps (this plan runs after it).

## Design

### Map

- `PIPE_HOLE_SEGMENTS = (7, 8)`; `pipe_gap_clocks()` returns 6 for those indices and the LCG hour elsewhere (the LCG still advances for them, so every other segment keeps today's hour). Docstring states it.
- `pipe_hole` course zone: a polygon around the axis from the start of segment 6 to the end of segment 9 (plan parameter t = 6/15 .. 10/15 along `PIPE_A` -> `PIPE_B`), `PIPE_R + 1.0` m to either side of the axis. Its z span runs from the lower end's axis z - PIPE_R - 1 to the higher end's axis z + PIPE_R + 1. Appended to `zones()` after the zones that exist when this plan runs.

### Rule

- `CompletionRule::k_in_zone_after_dash` (appended last); `isTechniqueRule` includes it.
- `techniqueUsed(k_in_zone_after_dash, prev, ego, damage, ...)`: `prev` set, `ego.live.vitals.overcharge_remaining_ns > prev->live.vitals.overcharge_remaining_ns`, and no `damage` event with `target_agent == ego.spawn.agent_id`.
- Director: for this rule the tick's "used" is `techniqueUsed(...) && egoInZone(ego, pipe_hole)`, and `nextTechniqueLatch`'s `grounded_outside_target` is false. The latch therefore clears only on the step's entry and on a director (re)spawn. The row hint latches, as for every technique row, on the first tick grounded inside the target zone with the latch clear.
- `CourseMap::pipe_hole_zone` (index of "pipe_hole"); `resolveCourseMap` requires "pipe_hole" after the existing names, with a z span (pass 3).
- k_armory: `rule = k_in_zone_after_dash`, still pickable, still target "top_floor".
- Texts: message "Ride the pipe down. Its open quarter turns every few metres, and halfway down its floor is open: dash across that hole. Hold {forward} and double-tap {jet}. If you fall out, {respawn} takes you back to the roof."; hint "You crossed the pipe without a dash over the hole. Press {respawn} to try again from the roof."

No sim, wire or snapshot change; the director reads state it already has.

### Public API sketch

```cpp
// tutorial/steps.hpp, CompletionRule (appended)
/// The ego's feet lie in the step's target zone AND the dash latch is set: a tick on which the
/// ego dashed (techniqueUsed) with its feet inside the "pipe_hole" course zone, since the step's
/// entry or the last director (re)spawn. Unlike the other technique rules, grounding outside the
/// target does not clear the latch.
k_in_zone_after_dash,

/// \brief Whether `rule` is one of the five technique rules (k_in_zone_after_wall_ride,
///   k_in_zone_after_blast_jump, k_in_zone_after_rubber_bounce, k_in_zone_after_grapple,
///   k_in_zone_after_dash). Pure.
[[nodiscard]] constexpr bool isTechniqueRule(CompletionRule rule);

// tutorial/course.hpp
/// \brief The course zone a dash must happen in for k_in_zone_after_dash: the leaky pipe's hole.
inline constexpr std::string_view k_pipe_hole_zone_name = "pipe_hole";

/// \brief (techniqueUsed, added class) k_in_zone_after_dash: `prev` is set, the ego's
///   overcharge_remaining_ns rose from prev's (a dash raises it, see state/agent.hpp), and
///   `damage` holds no event with target_agent == ego.spawn.agent_id (a shock hit raises it too).
///   The zone condition is the director's (see TutorialDirector::afterTick).
```

`TutorialDirector::afterTick`'s `\detail`: the technique sentence gains "for k_in_zone_after_dash a tick counts as used only with the ego's feet inside the pipe_hole zone, and grounding outside the target never clears the latch". The k_pipe/k_armory sentence becomes "k_pipe in its target zone; k_armory (k_in_zone_after_dash) in "top_floor" with the dash latch set".

## Acceptance criteria

1. Pipe segments 7 and 8 are open at 6 o'clock; every other segment keeps its current clock.
2. Reaching the top floor after a dash over the hole completes k_armory. Reaching it without one (skiing around the hole on the walls, or a jump without a dash) shows the hint and does not complete. A K respawn (on the roof) and a new run with a dash completes.
3. A dash on the roof before the pipe, or after the hole, does not count.
4. Works for light, medium and heavy (the hole is crossable by every suit's dash).

## Test contract

- `isTechniqueRule`: true for the five, false for k_in_zone and the rest.
- `techniqueUsed(k_in_zone_after_dash, ...)`: classes no prev -> false; overcharge equal or lower -> false; risen with no damage on the ego -> true; risen with a DamageEvent targeting the ego -> false; risen with damage on another agent only -> true.
- `resolveCourseMap`: "pipe_hole" missing -> its pass-1 line; without z span -> pass-3 line.
- Director (`director_test.cc`): at k_armory, (a) a real dash (ego input with `intents.dash_pressed` and a held direction, through the harness's GameServer input) while the ego's feet are inside pipe_hole (placed there with `GameServer::resetAgent`), then the ego placed grounded in top_floor -> complete; (b) the same dash outside pipe_hole -> hint, not complete; (c) dash in the hole, then grounded ticks outside both zones, then top_floor -> complete (latch survives grounding); (d) a K respawn clears the latch.
- Map (`map_test.cc`): segments 7 and 8's open quarter is centred at 6 o'clock; the others match the generator's clocks list. `pipe_hole` contains the axis points at segment 7's and 8's centres at axis z - PIPE_R + 0.5 m.
- Physics (`map_test.cc`, course_dims maneuver): a light, a medium and a heavy body sliding down the pipe axis from segment 6's centre at the speed a rider has there (start from the pipe mouth and let the maneuver run, no input but forward + ski), with a dash (forward + double jet) issued as the feet enter segment 7, land on the pipe floor past segment 8.
- Must not be tested: the LCG's other values, dash constants, text wording.
- Smoke: the physics test above plus director case (a).

## Playtest steps

Tutorial from k_pipe, 3D, light suit, then redo with M in medium and heavy:
1. Ride the pipe; halfway down the bottom is open over about 10 m.
2. Ski around the hole on the wall to the top floor: the tutor says to retry with a dash; the step stays open.
3. K, ride again, hold W and double-tap jet over the hole: you clear it; the step completes on the top floor.
Wrong: completing without a dash, or a dash failing to count while clearly over the hole. Over-corrected: the hole impossible to cross for the heavy.

## Sequencing

1. Map: `PIPE_HOLE_SEGMENTS`, clocks, `pipe_hole` zone; regenerate; map tests. Green (the zone is unused yet).
2. `CompletionRule::k_in_zone_after_dash`, `isTechniqueRule`, `techniqueUsed` class, `CourseMap::pipe_hole_zone`, resolveCourseMap; tests.
3. Director latch handling; k_armory rule and texts; director tests; physics test.
Runs after PLAN-tutorial-view-steps (needs `{forward}`) and PLAN-tutorial-armory-strips (pipe end); before PLAN-tutorial-signs.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (segments 7 and 8: the pipe's middle, an engineering choice; zone margins 1 m: an engineering choice).
- [x] No new dependency edge violates MAP.md.
- [x] Simulation invariants hold (director reads state between ticks).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
