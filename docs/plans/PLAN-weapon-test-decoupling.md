# PLAN-weapon-test-decoupling: weapon tests that survive a retune

Status: ready
Pair: low
Backlog source: docs/backlog/weapon-balance-pass.md, issue 26-09-20-19 (Weapon tests coupled to tuning)
Concept sources: none; test code only. GUIDELINES.md and the developer's rule that tests enforce behaviour, not exact tuning values.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Last in the weapon rebalance. It runs after PLAN-weapon-numbers, so it decouples tests from the final numbers rather than chasing them. It closes 26-09-20-19.

## Goal

The next balance pass changes numbers without rewriting physics tests. The tests keep the behaviour and stop pinning values.

## Scope

- In: the issue's open items, as decided below.
- Out: production code, except deleting the two `\todo` links; new weapon behaviour; tuning-coupled tests the issue does not name.

## Current state

Checked against the tree; two parts of the issue have gone stale:

| Item | State | Decision |
|---|---|---|
| (a) `Explosion::impulse_percent`, `kineticImpulsePercent` | Neither exists any more. `explosion.hpp` is the one home of the blast rows | Done, nothing to do |
| (a) lower bound for impulse blasts | No test | Add a relation: each impulse row pushes more than its chassis' explosive row, and deals no explosive damage |
| (a) 1500 mm offset | `physics_world_test.cc` lines 8075 and 8154-8160 | Derive it: half the tested weapon's own radius, asserted past the falloff the test needs |
| (c) exact unearth threshold | `flag_step_test.cc` `APushOfExactlyTheThresholdDoesNotUnearth` line 2676 and `BlastsSummingToExactlyTheThresholdDoNotUnearthOneMoreDoes` line 2712 need a weapon's push to divide the threshold | Bracket it: sweep distance in 1 mm steps and assert the farthest blast that unearths and the next that does not sit on either side of the threshold |
| (c) self-hit assumption | `k_owner_collision_grace` is public in `projectile.hpp` now | Where a test relies on the grace being below the mortar's arm delay, `ASSERT_LT` it on the public constants |
| (d) `RestitutionIsThreeQuartersOfTheEarlierValueInBothPlaces` | `projectile_contact_test.cc` line 1395 pins 0.15 via 0.2 | Replace with one assertion that `MortarShell::restitution()` equals the table's |
| (d) mortar smoke | Line 1404 asserts only "at or after `arm_delay`" | Add "at the first ground contact past `bounce_window`" |
| (d) lower rebound | No test | Add: a shell dropped on the floor rebounds lower than a body of higher restitution dropped the same way |
| (d) `WeaponsWithoutAnArmDelayAreArmedAtLaunch` | Line 1244 pins that the disc has no fuse | Iterate weapons with no `Fuse` instead of naming the disc |
| (d) smoke needs a wide map | The smoke already builds its own wide floor | Done, nothing to do |

Links: `unbound/common/weapon/explosion.hpp` line 15 and `unbound/state/explosion.hpp` line 14.

## Design

Test edits only. No new helper unless two tests share it, and then it stays in that test file. Each rewritten test keeps its name unless the name states the old value; `RestitutionIsThreeQuartersOfTheEarlierValueInBothPlaces` becomes `RestitutionMatchesTheTableInBothPlaces`.

Deleting the links touches `explosion.hpp` (`//unbound/common:weapon`, 787 dependents), so that is the last step, alone.

### Public API sketch

None. No public declaration changes.

### Blast radius

| Header | Target | Dependents (of 1089) |
|---|---|---|
| `explosion.hpp` (comment line) | `//unbound/common:weapon` | 787 |
| `state/explosion.hpp` (comment line) | `//unbound/state` | not counted: same one-line rebuild |

Size: 4 test files (`physics_world_test.cc`, `flag_step_test.cc`, `projectile_contact_test.cc`, a blast relation test in `unbound/common/weapon/` or `explosion_test.cc`), plus the two comment lines. About 60 coder turns.

## Acceptance criteria

- Each row of the table above is done as decided.
- Doubling any disc or grenade blast's `peak_impulse` in a scratch build fails none of the rewritten tests for a tuning reason. The coder checks this once and reports it; it is not a committed test.
- No rewritten test contains a tuning literal from a weapon or projectile table.
- Issue file 26-09-20-19 and both links are gone.
- `tools/run_tests.sh` passes.

## Test contract

This plan is the tests. The tester reviews that each rewrite still fails if the behaviour breaks: for each, the coder names in the handover the one-line production change that would turn it red. Do not add constants or exact-value tests.

## Playtest steps

None; no behaviour change.

## Sequencing

1. `projectile_contact_test.cc`: items (d).
2. `physics_world_test.cc`: the offset, and the self-hit assertion if it lives there.
3. `flag_step_test.cc`: the bracket.
4. The blast relation test.
5. Delete the two links and the issue file, alone.

Requires PLAN-weapon-numbers. Can run in parallel with PLAN-dps-readouts and PLAN-ttk-model-gaps: disjoint files.

## Open questions

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
