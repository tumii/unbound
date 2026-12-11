# PLAN-pa12-duel-map-clock: the duel map clock on the harness; ISSUE 26-12-12-02 closes as documented

Status: ready
Pair: low (one test appended to an existing file, one comment line deleted; both checked by the prober)
Backlog source: ISSUE 26-12-12-02 ("Duel: both players ready, no countdown, with a short map clock") and the map-clock clause of P-MOD-32, both left open by PLAN-pa12-mod-duel. Runway: `docs/plans/PLAN-RUNWAY-playtest-automation.md`, PA-12 MOD route (d).
Concept sources: none.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

The "stall" in ISSUE 26-12-12-02 is the documented warmup rule, not a defect. `src/unbound/rules/match.hpp:236–251`: a ready countdown starts only when `phase_ticks + k_ready_countdown_s >= warmup_s`, so "the live phase thus starts at max(warmup_s, ready + k_ready_countdown_s)". Readiness never shortens warmup. The probe that raised the issue used `warmup_s 30` with a 15 s wait, so it could not reach live in time.

With a short warmup, the map-clock rule converts to the harness. When the clock runs out with the duelists tied, the map plays on, and the next set's end ends it with that set's winner (match.hpp:288–295).

## Current state

- `tests/loopback/duel_ladder_test.cc` (merged a39a247) holds two tests and the helpers `hasEvent`, `isLive` and others.
- `src/unbound/rules/match.hpp:173` holds `// ISSUE 26-12-12-02 duel ready countdown seen stalled when the map clock ran out in warmup`.
- P-MOD-32 (docs/PLAYTEST.md:1521) keeps the map-clock clause as a human check.

## Probe

`probes/pa12-duel-5` (BASE 3763541):
- The new test passes 3 of 3, 8.85 s each.
- The two existing tests pass 3 of 3 at their earlier times (20.08 s and 2.03 s; sanity against `probes/pa12-duel-4`).
- No fixes were needed.

## Design

1. **`tests/loopback/duel_ladder_test.cc`:** append the test `DuelLadderTest.AnExpiredMapClockOnATieEndsTheMapWithTheNextSet` verbatim from `probes/pa12-duel-5/probe.patch`, with its leading comment. It does the following:
   - Rules overlay: `score_limit 1`, `match_limit 0`, `warmup_s 2`, `intermission_s 1`, `map_time_limit_s 3`.
   - The host on team 1 and alpha on team 2 spawn; both `/ready`; live within 15 s.
   - No `k_map_end` within the next 5 s (the clock has run out, and the tie plays on); still live.
   - The host suicides. `k_map_end` names alpha, team 2.
2. **`src/unbound/rules/match.hpp:173`:** delete the `ISSUE 26-12-12-02` line. The orchestrator deletes the issue file at merge.

### Blast radius

- The test file has 0 rdeps.
- `match.hpp` is a comment-only change, but it rebuilds its dependents; the rebuild is cheap because nothing else changes.
- 2 files; about 5–10 coder turns.

### Derived data

None.

## Acceptance criteria

1. `//tests/loopback:duel_ladder_test` holds three tests, the third as in the probe patch, and passes.
2. `grep -rn '26-12-12-02' src tests` finds nothing.
3. `bazel build //...`, `tools/run_tests.sh` and `python3 scripts/check_docs_refs.py --check` pass. The last one fails on an issue link without its file, or the reverse, so the orchestrator deletes the issue file in the same merge.

## Test contract

No public API change. The appended test is the deliverable, and the tester adds nothing. Do not test the warmup or clock lengths.

## Playtest steps

**P-MOD-32:** delete the sentence "With `map_time_limit_s = 60` and nobody winning a set for a minute, the map plays on, and the next set's end ends it." and, from its Wrong list, ", the map ending on the clock in the middle of a tied set". Then append to its rules sentence ", and the map clock on a tie" after "set and map rotation".

## Sequencing

1. Append the test.
2. Delete the issue line.

Each step builds alone.

## Out of scope / follow-ups

- Next in line:
  - P-MOD-33, the CTF warmup flag. It needs a flag grab driven through `play`: a movement script that reaches the enemy stand. This is a probe-heavy plan.
  - Alternatively, PA-3b (the shell part of `dump`) or PA-4 (soak runs on the impaired harness), if the orchestrator prefers tooling first.

## Open questions

None.

## Ready checklist (planner)

- [x] The rule is cited (match.hpp:236–251, 288–295); the issue's suspicion is refuted by the documented rule and by the probe passing with a short warmup.
- [x] The probe passed 3 of 3, with the existing tests as sanity.
- [x] No product behaviour change.
