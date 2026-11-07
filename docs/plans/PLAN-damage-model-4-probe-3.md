# PLAN-damage-model-4-probe-3: diagnose the pipe and cavern failures on the part 4 probe branch

Status: done (diagnosis on branch `worktree-agent-a64e02b4157daf43d`, head `86bfa74`; branch kept until plan 4b is ready)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4), probe rounds 1 and 2 (`tools/course_dims/probe_results/part4.txt` on the probe branch).
Concept sources: none.
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `1ae71d0`).
- No tester, reviewer or merge.
- Hand the planner the new head commit.

**Coder**
- Read `PLAN-damage-model-4-probe.md`, `PLAN-damage-model-4-probe-2.md` and the results file first.
- This round adds no rule. It is a diagnosis: an ablation of the two ski turns, and per-tick traces of the failing pipe rides on the branch and on `main`.
- Do not fix tests, re-pin hashes or edit docs.

## Goal

Rounds 1 and 2 leave failures that cannot be explained from the code alone, so plan 4b cannot be written yet:
- **The three tutorial pipe courses** (`EverySuitDashesAcrossThePipeHole`, `ALightRiderSkiingAroundTheHoleOnTheLeftWallReachesTheTopFloor`, `EverySuitRidesFromTheCatchSegmentIntoSegmentTen`) fail with output identical in both rounds. The turn at contacts (R7) apparently changes nothing for them.
  - The assertion text "stopped at the 8/9 joint" is a fixed message in the test, not a finding. Where the riders actually lose speed is unknown.
  - Candidates: the riders drop below `k_ski_min_speed` (8 m/s, `kinematics/suit.hpp:25`) while holding forward, so the ski field is not engaged and they run on their legs, where the contact rule removes what today's rule redirected. Or the loss is in a code path the turns do not reach.
- **Two `volume_contact_test` cases** started failing in round 2 (`AConvergingCavernEnclosesAndNeverLiftsAtAnySpeed`, `SkiingTheSurfaceAboveACavernNeverTouchesTheVoid`): the body lifts above the ski layer. **`surface_impact_test` `HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor`** now deals no damage. A tick can turn twice (R6′ at tick start, R7 at the contact), 60° in total, which may cause both.

## Current state (on the branch at `1ae71d0`)

- R6′: `physics_world.cpp`, after `new_v = ski_hold.velocity;`: `if (ski_turns) new_v = skiTurnVelocity(new_v, ski.surface.normal, ski_fallback, k_ski_turn_per_tick_rad);` with `ski_turns = ski.engaged && !ski.lock`.
- R7: `body_contacts.cpp` `resolve_contact`: `if (ski_engaged) new_v = skiTurnVelocity(new_v, n, ski_fallback, k_ski_turn_per_tick_rad);` before `resolveContactVelocity`.
- The pipe rides are in `src/unbound/tutorial/map_test.cc`:
  - `ridePipe` (around line 1335);
  - the left-wall ride (1434-1487);
  - pipe constants `k_pipe_a` {70, −12, 39}, `k_pipe_b` {−5, −22.5, 32}, `k_pipe_r` 3 m, 15 segments, catch segment 9 (1137-1142);
  - `pipeT`, `pipeAxisZ` (1290-1300).
- `course_dims::Sample` has `grounded` and `ski_locked`, but not whether the ski field is engaged (`live.body.skiing`).

## Design

**D1. Sample.skiing.** On the branch, `course_dims::Sample` gains `bool skiing` (from `live.body.skiing`), filled in `sampleOf`.

**D2. Turn switches.** Two branch-only switches in `src/unbound/physics/constants.hpp`:
- `inline constexpr bool k_probe_tick_turn = true;`, which gates R6′;
- `inline constexpr bool k_probe_contact_turn = true;`, which gates R7.

**D3. Pipe trace.** A testonly `cc_binary` `pipe_trace` in `src/unbound/tutorial/BUILD.bazel` (same deps as `tutorial_map_test` minus gtest). Its `pipe_trace.cpp` copies `ridePipe`, `pipeT`, `pipeAxisZ`, the pipe constants and the left-wall manoeuvre from `map_test.cc` verbatim, so the inputs are exactly the tests'. It prints three traces, each headed `## <name>`, with one TSV line per sample:

`tick\tt_permille\tseg\tx_mm\ty_mm\tz_mm\taxis_dz_mm\tspeed_mm_s\tgrounded\tskiing\tski_locked`

- `t_permille` = llround(1000·pipeT);
- `seg` = floor(pipeT·15);
- `axis_dz_mm` = z − pipeAxisZ(t)·1000;
- booleans are 0/1.

The traces:
1. `lead_light`: `ridePipe(k_light, 0.5·seg, 3000, none)`, the lead run of the dash test.
2. `catch_light`: `ridePipe(k_light, (9 + 0.05)·seg, pipeEntrySpeed(k_light), none)`.
3. `left_wall_light`: the left-wall manoeuvre of `ALightRiderSkiingAroundTheHoleOnTheLeftWallReachesTheTopFloor`.

**D4. The same trace on `main`.**
- Make a local branch `probe/pipe-trace-main` from `main`.
- Cherry-pick only the commit that adds D1 and D3: keep D1/D3 in their own commit, separate from D2.
- Run `bazel run -c opt //src/unbound/tutorial:pipe_trace` there.
- Never push or merge that branch; delete it after the run.

## Measurements

Append `# Round 3 (diagnosis)` to `tools/course_dims/probe_results/part4.txt`.

1. `## ablation`: for each of four variants of the two switches:

   | Variant | Tick turn | Contact turn |
   |---|---|---|
   | A | off | off |
   | B | on | off |
   | C | off | on |
   | D | on | on (round 2) |

   Record pass or fail for these test cases:
   - the three pipe courses and `ALightRiderWithoutADashFallsIntoThePipeHole`;
   - `AConvergingCavernEnclosesAndNeverLiftsAtAnySpeed`;
   - `SkiingTheSurfaceAboveACavernNeverTouchesTheVoid`;
   - `HeadOnSkiIntoAWallAtThirtyCostsPartOfTheArmor`.

   For a failing case, give its first assertion line. Also give the probe's ski rows that differ from variant D, as `surface suit angle speed armor_lost_pct speed_after_mm_s`. One table per variant is fine.
2. `## pipe traces (branch, variant D)`: the `pipe_trace` output.
3. `## pipe traces (main)`: the `pipe_trace` output on `probe/pipe-trace-main`.
4. `## first divergence`: for each of the three traces, the first tick where the branch's speed differs from main's by more than 1 %, and both lines at that tick and the 5 ticks before it.
5. `## notes`: what the coder concludes, in at most 10 lines. For example: "the rider is not skiing (skiing 0) from tick N, speed below 8 m/s", or "the speed drops on a tick with skiing 1".

Expected run time:
- each ablation variant is one build plus the three test targets (`tutorial_map_test` about 40 s) plus `contact_probe` (under a minute);
- the traces take seconds;
- about 15 minutes in total.

## Acceptance criteria

1. The branch builds with all four switch settings, and the switches are left at variant D on the final commit.
2. The results file has the round 3 section with the five subsections, committed on the branch ("probe: part 4 round 3, diagnosis (not for merge)").
3. `probe/pipe-trace-main` is deleted after its run. Nothing is merged.

## Test contract

None (measurement branch).

## Playtest steps

None.

## Sequencing

1. D1 + D3 in one commit (cherry-pickable onto `main`).
2. D2 in a second commit.
3. Ablation runs (switch edits not committed except the final D state), traces on both trees, results, commit.

## Open questions

None for this round. Its findings decide 4b's design for the pipe and the cavern, together with the developer if a new choice arises.

## Out of scope / follow-ups

- 4b.
