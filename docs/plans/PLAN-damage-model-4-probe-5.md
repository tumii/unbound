# PLAN-damage-model-4-probe-5: the approach field stops at the safe closing speed

Status: done (round 5 measured on branch `worktree-agent-a64e02b4157daf43d`, head `846b6a8`; branch kept until plan 4b is ready)
Pair: normal
Backlog source: the damage model series (`PLAN-damage-model-handover.md`, part 4), probe rounds 1-4 (`tools/course_dims/probe_results/part4.txt` on the probe branch).
Concept sources: none.
Owner of the plan: planner + developer.

**This plan is not merged.**

**Orchestrator**
- Run the coder only, on the probe branch `worktree-agent-a64e02b4157daf43d` (worktree `/ai/unbound/.claude/worktrees/agent-a64e02b4157daf43d`, head `398c155`).
- No tester, reviewer or merge.
- Hand the planner the new head commit.

**Coder**
- Read `PLAN-damage-model-4-probe-4.md` (R8) and the results file first.
- Add the one limit below, measure, append round 5, commit, and stop.
- Do not fix tests, re-pin hashes or edit docs.

## Goal

Round 4's approach field fixed the pipe rides, the caverns and the wall hits. It moved the float out into the 0.5-2 m band, though:
- 400°/s is 4° per tick, far more than gravity adds into the floor per tick, so a shallow or slow approach is turned parallel and never lands.
- In the probe, every 15° and 30° ski row and 45° at 20 and 30 m/s never came within 600 mm.
- Five more tests fail for that reason: `ski_step_test` (2), `ski_terminal_test`, `ski_board_smoke_test`, and `landings_test` `ProbeAllLandings`. `EverySuitDashesAcrossThePipeHole` likely fails the same way: the dashers float past the pipe end.

The field exists to take the hurt out of a landing, not to keep a body off the ground. The planner's decision, following the developer's intent ("the non-compensated part bleeds speed and hit points as usual") and the contact rule's own dead zone, is:
- The field acts only while the closing speed is above `k_contact_safe_speed` (15 m/s, `unbound/game/contact.hpp`).
- It never turns the approach below that speed.

An approach that would not hurt is left alone and lands. One that would hurt is turned until it would not, or until the field's band runs out. There is no new constant.

## Current state (on the branch at `398c155`)

- R8 is in the agent step after `new_v = ski_hold.velocity;`.
  - Δ = `k_ski_approach_turn_rate` · f · time.
  - `new_v = skiTurnVelocity(new_v, n, ski_fallback, Δ)`.
  - Skipped when w ≤ 0 or d ≤ `k_ski_range`.
- `skiTurnVelocity` keeps |v| and never turns past the plane.

## Design (R8′)

In R8, with s = |new_v| and w = −dot(new_v, n):
- Skip when w ≤ `k_contact_safe_speed`, instead of w ≤ 0.
- Otherwise cap the turn: with α = asin(min(1, w/s)) and α_min = asin(min(1, k_contact_safe_speed / s)), set Δ = min(Δ, max(0, α − α_min)) before calling `skiTurnVelocity`.

So after the turn, w′ ≥ `k_contact_safe_speed`, and equality holds when the cap binds.

Expected (derived, light, floor, ski):
- Every landing whose closing speed at 2 m is ≤ 15 m/s is untouched: no ski row floats, and the ski row equals the no-ski row in armor (0 %) but keeps its tangential speed.
- 30° at 60 m/s (w 30): turned until w = 15, arriving at about 15-15.5 m/s closing (gravity over the last 0.5 m adds about 0.3 m/s). Armor 0-1 %, speed about 58 m/s.
- 45° at 60 m/s and 90° rows: as round 4 (the band runs out before w reaches 15).

## Measurements

Append `# Round 5 (R8′, field stops at the safe speed)` to `tools/course_dims/probe_results/part4.txt`, with the same five subsections as round 4:
- `contact_probe`;
- `tests` (`bazel test //... --keep_going`, failing targets and cases with the first assertion line, `tutorial_map_test` wall time);
- `pipe trace` summary;
- `derived vs measured` for the three bullets above;
- `notes` (at most 10 lines). The notes must state:
  - whether any probe row reports `closing 0` (never within 600 mm);
  - whether `EverySuitDashesAcrossThePipeHole` passes, and if not, where each suit ends (pipe fraction t, z, skiing).

Expected run time: one build, the full suite, and the probe (under a minute).

## Acceptance criteria

1. The branch builds, and R8′ is implemented as written.
2. The round 5 section is committed ("probe: part 4 round 5, field stops at the safe speed (not for merge)").
3. Nothing is merged.

## Test contract

None (measurement branch).

## Playtest steps

None. The developer may play the branch.

## Sequencing

1. R8′. Build.
2. Measurements, results, commit.

## Open questions

None.

## Out of scope / follow-ups

- 4b, written from rounds 1-5.
