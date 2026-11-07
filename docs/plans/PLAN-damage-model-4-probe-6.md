# PLAN-damage-model-4-probe-6: why the heavy's pipe dash fails with the approach field

Status: done (round 6 measured on branch `worktree-agent-a64e02b4157daf43d`, head `ab10b49`; branch kept until plan 4b3 is ready)
Pair: low
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4), probe round 5 (`tools/course_dims/probe_results/part4.txt` on the probe branch).
Concept sources: none.
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `846b6a8`).
- No tester, reviewer or merge.
- May run before, after or beside `PLAN-damage-model-4b1-surface-contacts.md`: it touches only the probe branch.
- Hand the planner the new head commit.

**Coder**
- Read `PLAN-damage-model-4-probe-3.md` (the `pipe_trace` tool), `-probe-5.md` (R8′) and the results file.
- Measure, append round 6, commit, and stop.
- No rule change, no test fixes.

## Goal

With the approach field R8′, `EverySuitDashesAcrossThePipeHole` passes for light and medium but fails for the heavy: it ends at t 3.28, z 1.1 m, out of the pipe. Without any ski turn (round 3 variant A) the heavy passes. Plan 4b3 (the field) needs the cause before it can be written.

## Design

1. A switch `inline constexpr bool k_probe_approach_field = true;` in `physics/constants.hpp` gates R8′.
2. `pipe_trace` gains, per suit (light, medium, heavy), the two runs of `EverySuitDashesAcrossThePipeHole`:
   - `lead_<suit>`: `ridePipe(suit, 0.5·seg, 3000, none)`;
   - `dash_<suit>`: `ridePipe(suit, 5·seg, <lead speed at segment 4>, 7·seg)`.

   Use the same columns as the existing traces, plus `closing_mm_s` = −v·n of the nearest ski surface (`skiSurfaceWithin` at `k_ski_field_depth`, the field's own query) and `field_turn_mrad`, the turn R8′ applied that tick (0 when it did not act). Collect both through a branch-only debug output if needed; for example, the step's existing debug sample may carry them.

## Measurements

Append `# Round 6 (heavy pipe dash)` to the results file:
1. `## summary`: one line per suit and per tree:
   - trees: branch with the field on, branch with the field off, and `main` (the `main` dash trace through a temporary worktree as in round 3, without the debug columns);
   - columns: lead speed at segment 4, speed at the dash tick, highest z after the dash, the first grounded sample past t = 9/15 (t, z, speed), the end sample (t, z), and the total field turn after the dash (deg).
2. `## heavy dash trace (field on)`: the ticks from the dash tick to 40 ticks after the first sample past t = 8/15.
3. `## heavy dash trace (field off)`: the same span.
4. `## notes`: at most 8 lines. Say where the field-on heavy diverges from field-off, and whether the field acted against the pipe floor, the pipe wall, or something outside the pipe.

Expected run time: a few builds and seconds of tracing.

## Acceptance criteria

1. The results file has round 6, committed ("probe: part 4 round 6, heavy pipe dash (not for merge)"). The switch is left on.
2. Nothing is merged; the temporary `main` worktree is removed.

## Test contract

None.

## Playtest steps

None.

## Sequencing

1. Switch and trace additions. Build.
2. Runs on the three trees, results, commit.

## Open questions

None.

## Out of scope / follow-ups

- 4b3, written from rounds 5 and 6.
