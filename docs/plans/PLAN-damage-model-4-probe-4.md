# PLAN-damage-model-4-probe-4: the approach ski field on the part 4 probe branch

Status: done (round 4 measured on branch `worktree-agent-a64e02b4157daf43d`, head `398c155`; branch kept until plan 4b is ready)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4), probe rounds 1-3 (`tools/course_dims/probe_results/part4.txt` on the probe branch).
Concept sources: none.
Owner of the plan: planner + developer.

Developer, 2026-11-07, after round 3:
- "I do not like the tick dependency/discreteness of the 30 deg."
- The ski field should act only below the feet, or toward the attached face when attached: "a straight on hit into a wall should not be deflected by skiing".
- Chose:
  - a field of fixed thickness, turning at a fixed rate between 2 m and 0.5 m from the surface, calibrated to 30° at 20 m/s closing ("the faster you go, the more precise your landings must be");
  - the rate scaled by how directly the surface faces the feet.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `86bfa74`).
- No tester, reviewer or merge.
- Hand the planner the new head commit.

**Coder**
- Read `PLAN-damage-model-4-probe.md`, `-probe-2.md`, `-probe-3.md` and the results file first.
- Replace the two turns (R6′, R7) with the approach field R8 below, measure, append round 4, commit, and stop.
- Do not fix tests, re-pin hashes or edit docs.

## Goal

Round 3 showed two things:
- The tick-start turn, acting inside the 0.5 m ski range, cancels gravity's push into the floor every tick. The rider floats, loses grip and speeds up; that is the whole pipe failure.
- The turn at contacts lifts skiers up sloped rock (the cavern tests).

The developer's design replaces both with an approach field:
- it acts only on the way in, between 2 m and 0.5 m from a surface below the feet;
- it turns at a fixed rate, so a faster pass gets less turn;
- it is computed in continuous time, so the tick phase does not matter.

Inside 0.5 m the existing ski layer alone holds the body, as on `main`.

## Current state (on the branch at `86bfa74`)

- R1-R5 (contact rule for agents, crashes and rounds) are as in rounds 1-2.
- R6′: the tick-start turn in `physics_world.cpp` after `new_v = ski_hold.velocity;`, gated by `k_probe_tick_turn`.
- R7: the contact turn in `body_contacts.cpp` `resolve_contact`, gated by `k_probe_contact_turn`.
- Both switches are in `physics/constants.hpp`.
- `skiTurnVelocity(velocity, normal, fallback, max_turn_rad)` and the fallback rule (`ski.heading` when it has an in-plane part, else `keys.view_forward`) are in place.
- `skiSurfaceWithin(map, solids, feet, capsule, up, range)` (`physics/ski_field.hpp:58-72`): the nearest surface within `range` whose normal satisfies `dot(normal, up) >= -k_ski_overhang_slack`, with its capsule distance and outward normal.
- `skiUp(state)` is world +z today.
- `SkiStart::lock` and `SkiStart::surface` (the lock face while locked).

## Design (R8, the approach field)

Remove R6′ and R7: set both switches to false and leave the code. R8 replaces them.

New branch constants in `physics/constants.hpp`:
- `k_ski_field_depth` = 2000 mm, the outer edge of the field;
- `k_ski_approach_turn_rate` = 400°/s (in rad/s). That gives 30° for a 20 m/s closing across the 1.5 m band: 400°/s · 1.5 m / 20 m/s = 30°.

R8 sits in the agent step at the place R6′ was, after `new_v = ski_hold.velocity;`. It acts when `input.controls.ski_held` and not `jetting`:
1. `feet_up` is `ski.surface.normal` while `ski.lock` (the attached face), else `skiUp(prev)`.
2. `s = skiSurfaceWithin(map, solids, start_feet, volume, feet_up, k_ski_field_depth + |new_v|·k_physics_tick)`. If not found, skip. Let d = `s.distance` (capsule to surface at tick start), n = `s.normal`, and w = −dot(new_v, n). Skip if w ≤ 0 or d ≤ `k_ski_range`.
3. Time spent in the band during this tick, in continuous time:
   - entry offset t0 = max(0, (d − k_ski_field_depth)/w);
   - exit t1 = min(k_physics_tick, (d − k_ski_range)/w);
   - time = max(0, t1 − t0).
4. Facing scale f = max(0, dot(n, feet_up)). A wall in front is 0; the floor is 1.
5. Δ = `k_ski_approach_turn_rate` · f · time. Apply `new_v = skiTurnVelocity(new_v, n, ski_fallback, Δ)`. It never turns past the plane and keeps the speed.

Expected outcomes (derived, light, floor, f = 1; compare with the probe). The total turn is about 400°/s · 1.5 m / w, slightly more because turning lowers w:

| Landing | w before | Turn | Armor lost, ski (no ski) | Speed kept |
|---|---|---|---|---|
| 30° at 60 m/s | 30 | ≈ 20° | 0 % (21 %) | ≈ 59 m/s |
| 45° at 40 m/s | 28.3 | ≈ 21° | ≈ 2 % (19 %) | ≈ 36 m/s |
| 45° at 60 m/s | 42.4 | ≈ 14° | ≈ 21 % (37 %) | ≈ 51 m/s |
| 90° at 60 m/s | 60 | ≈ 10° | ≈ 58 % (59 %) | small |

The walls in the probe give no turn (f = 0), so wall rows with ski equal those without.

## Measurements

Append `# Round 4 (approach field R8)` to `tools/course_dims/probe_results/part4.txt`:
1. `## contact_probe`: the full output.
2. `## tests`: `bazel test //... --keep_going`. List every failing target and case, with the first assertion line, expected vs actual, truncated at 20 lines. Give the wall time of `tutorial_map_test`.
3. `## pipe trace`: `bazel run -c opt //src/unbound/tutorial:pipe_trace`. Give only the summary per trace: samples grounded, samples skiing, speed at the end.
4. `## derived vs measured`: the four rows of the table above, next to the probe's floor/light/ski rows.
5. `## notes`: at most 10 lines.

Expected run time: one build, the full test suite, and the probe (under a minute).

## Acceptance criteria

1. The branch builds. R6′ and R7 are switched off, and R8 is implemented as written with its two constants.
2. The results file has the round 4 section, committed ("probe: part 4 round 4, approach ski field (not for merge)").
3. Nothing is merged.

## Test contract

None (measurement branch).

## Playtest steps

None. The developer may play the branch.

## Sequencing

1. Constants, switches off, R8. Build.
2. Measurements, results, commit.

## Open questions

None.

## Out of scope / follow-ups

- 4b, written from rounds 1-4.
- A true swept prediction along the velocity instead of the nearest surface within range, only if round 4 shows the nearest-surface query picks the wrong surface (for example, a floor below masking a ramp ahead).
