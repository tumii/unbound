# PLAN-damage-model-4-probe-7: the approach field acts only on the surface the body would hit

Status: done (round 7 measured on branch `worktree-agent-a64e02b4157daf43d`, head `4bf2951`; branch kept until plan 4b3 is ready)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4), probe rounds 4-6 (`tools/course_dims/probe_results/part4.txt` on the probe branch).
Concept sources: none. Developer, on the field: "probing … ahead and starting to turn on a probable ground/terrain hit".
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `ab10b49`).
- No tester, reviewer or merge.
- May run beside 4b1, because it touches only the probe branch.
- Hand the planner the new head commit.

**Coder**
- Read `PLAN-damage-model-4-probe-4.md` (R8), `-probe-5.md` (R8′), `-probe-6.md` and the results file.
- Add the hit prediction below, measure, append round 7, commit, and stop.
- No test fixes and no docs.

## Goal

Round 6 showed the approach field turning a 42 m/s heavy toward a short 27° face at the far end of the pipe hole. The heavy would have flown past that face untouched, so the turn sent it up and out of the pipe.

The field acts against the nearest surface within 2 m, not the one on the body's path. The developer asked for a "probable hit" prediction, so the field must act only on a surface the body would actually reach.

## Current state (on the branch at `ab10b49`)

- R8′ is in the agent step after `new_v = ski_hold.velocity;`:
  - `s = skiSurfaceWithin(map, solids, start_feet, volume, feet_up, k_ski_field_depth + |new_v|·k_physics_tick)`;
  - d, n and w from s;
  - skip unless w > `k_contact_safe_speed` and d > `k_ski_range`;
  - band time and Δ;
  - the safe-speed cap;
  - `skiTurnVelocity`.
- Switch `k_probe_approach_field` and the debug record `g_probe_field` from round 6. The `pipe_trace` dash traces exist.

## Design (R9, hit prediction)

In R8′, after s, d, n and w are known and before the turn:
1. Time to contact along the current path: t_c = d / w.
2. Predicted contact point, ballistic, with world gravity g (−z, `k_gravity`): p_c = start_feet + new_v·t_c + ½·g·t_c².
3. `s_hit = skiSurfaceWithin(map, solids, p_c, volume, feet_up, k_ski_range)`.
4. The field acts only when `s_hit.found` and `dot(s_hit.normal, n) >= cos(30°)`, meaning the body would arrive at that same face, within the turn the field may give. Otherwise it skips this tick: no turn.

A body flying past a short face finds nothing at p_c, or a different surface, so it keeps flying. A body heading onto a floor or slope finds that floor at p_c, so the field acts as in round 5. The test at 30° is a branch constant, `k_probe_hit_normal_cos` = cos 30°.

## Measurements

Append `# Round 7 (R9, hit prediction)` to the results file:
1. `## contact_probe`: the full output, plus a line saying which ski rows differ from round 5. Expect none, since the probe surfaces are large.
2. `## tests`: `bazel test //... --keep_going`. List the failing targets and cases with their first assertion line. Expected: only the six known retargets (kernel, `landing_test` ×2, the crash case, the two fall deaths).
3. `## pipe dash`: the round 6 summary table (all three suits; field on only), plus the heavy's ticks 118-130 with `field_turn_mrad`.
4. `## notes`: at most 8 lines.

Expected run time: one build, the full suite, the probe and the traces.

## Acceptance criteria

1. The branch builds, and R9 is implemented as written.
2. Round 7 is committed ("probe: part 4 round 7, hit prediction (not for merge)").
3. Nothing is merged.

## Test contract

None.

## Playtest steps

None. The developer may play the branch.

## Sequencing

1. R9. Build.
2. Measurements, results, commit.

## Open questions

None.

## Out of scope / follow-ups

- 4b3, written from rounds 5-7.
