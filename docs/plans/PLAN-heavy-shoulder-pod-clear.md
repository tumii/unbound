# PLAN-heavy-shoulder-pod-clear: the heavy's shoulder thruster fires down past its waist thruster

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (thrusters shall be able to fire in most situations), and the follow-up recorded in docs/plans/PLAN-RUNWAY-visual-fidelity.md ("the heavy's shoulder pod is stopped by its waist pod at 2 degrees of lean"); the developer asked for the fix on 2026-11-18.
Concept sources: none (no guidance row places thrusters; no deviation file touches them).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On the heavy the shoulder thruster sits almost straight above the waist thruster, so its downward flame is cut off as soon as the suit leans forward 3 degrees. The shoulder thruster moves 40 mm outward, by a rule, so the flame passes the waist thruster at every lean.

## Scope

- In: one term of the shoulder rule in `thrusterLayout` (`unbound/modelling/suit/thruster_placement.hpp`), its Doxygen, and one sentence of `packBrackets`' Doxygen (`src/unbound/animation/pack_shell.hpp`) that names which suit takes which branch.
- Out (non-goals and follow-ups):
  - The waist thruster, the mains, the foot thrusters: not moved.
  - The light and the medium: their layouts must come out unchanged.
  - The shoulder thruster's flame toward the body (stopped by the upper main at 6 degrees of sideways lean) and the waist thruster's own forward limit (6 degrees, the rear foot thruster): follow-ups.
  - No new test of yours; tests are the tester's.

## Current state

Read at `c1fe000`.

- `unbound/modelling/suit/thruster_placement.hpp` (`//unbound/modelling:suit`), in the function that computes the layout: `chest_right` is the largest `right` of the suit's chest-borne twins (mains and waist); the shoulder's `right` is `ceilToFive(max(stow_half + r, chest.top_half_right + half_inflation + c, chest_right))`. The Doxygen calls the third term `m`. With `R` the pod radius 40 mm, `c = R / 2 + k_thruster_exhaust_margin + k_thruster_layout_slack = 30`, `K = R + c = 70` (named `k` in the code).
- The heavy today: shoulder `(320, -270, 1905)`, waist `(290, -190, 1411)`: 30 mm apart sideways, the waist 80 mm ahead and 494 mm below. Medium shoulder `(290, -225, 1730)`, light `(240, -180, 1555)`; neither has a waist thruster.
- `src/unbound/animation/pack_shell.hpp:68-82` (`packBrackets`): the bracket's elbow is at `x_e = max(|c.right| - (R + r_s + k_pack_clear_mm), x_arm)`; the text says the first branch is taken on "light, medium" and the arm-root branch on "heavy".
- The clearance tables, thruster roots, trunks, pack shell and brackets are computed from the layout at start-up; nothing derived from pod positions is checked in.

## Design

A flame of radius `R / 2` leaving a pod straight down in the body's sagittal plane clears another pod when the two are `R + R / 2 + margin` apart sideways; `K` is that distance with the layout's slack, the spacing the layout already keeps between a pod and a flame column (`k_waist` against `k_main_upper`). So the shoulder keeps `K` to the side of the waist thruster below it.

Rule: in the shoulder's `right`, the third term becomes `w.right + K` when the suit has a `k_waist` twin `w`, and stays `m` otherwise.

```cpp
    I64 const shoulder_clear =
        has(ThrusterRole::k_waist) ? wholeMm(waist.right) + k : chest_right;
    I64 const shoulder_right = ceilToFive(std::max(
        {stow_half + r, wholeMm(p.chest.top_half_right) + half_inflation + c, shoulder_clear}));
```

Result (probe): heavy shoulder `(360, -270, 1905)`; light and medium unchanged; `forward` and `up` unchanged (the capsule bound `q` does not bind).

Probe `generated/probe/shoulder-pod-1/` (BASE `c1fe000`; sanity held: today's shoulder clears to 2 degrees, stopped by the waist pod; no fixes). Exact flame test over 3 m, whole degrees of lean, the heavy at rest:

| Shoulder `right` | forward | backward | outward | inward |
|---|---|---|---|---|
| 320 (today) | 2 | 40 | 40 | 3 |
| 350 | 6 | 40 | 40 | 5 |
| 355 | 40 | 40 | 40 | 5 |
| 360 (the rule) | 40 | 40 | 40 | 6 |

(40 is the end of the test.) The same probe ran the whole suite with the rule in place: 753 of 754 targets pass. The one failure is `pack_shell_test` `PackBracketsTest.TheElbowClearsTheOrbSilhouetteOrTheArmRootOnItsSide`, and only its last line: the heavy's bracket now takes the orb-silhouette branch too, so no shipped suit takes the arm-root branch (`EXPECT_GT(arm, 0U)`); the elbow relation itself holds on every bracket. Arm, stow, tube, held-gun, root, trunk, firing and kernel-hash tests all pass.

### Public API sketch

No signature changes.

`thruster_placement.hpp`, the `k_shoulder` bullet of the layout's `\detail`: replace "and `m` the largest `right` of the suit's other twins whose `thrusterBone` is `k_chest` (0 when none)" by:

```
///     and `m` = `w.right + K` when the suit has a `k_waist` twin `w` (the shoulder's straight-down
///     flame then passes beside the waist orb at every forward or backward lean), else the largest
///     `right` of the suit's other twins whose `thrusterBone` is `k_chest` (0 when none)
```

`pack_shell.hpp`, `packBrackets`: in the sentence that starts "So the level arm leaves the orb straight inward", drop the two parentheses' suit names: "(light, medium: `|c.right| - |elbow.right| = R + r_s + k_pack_clear_mm`, a straight post to the foot)" becomes "(then `|c.right| - |elbow.right| = R + r_s + k_pack_clear_mm`)", and "where that is further out (heavy)" becomes "where that is further out". Add: "On a suit with an arm root on that side the bracket still drops by the knee rule." Nothing else changes; the function's behaviour is untouched.

### Existing tests

- `pack_shell_test` `PackBracketsTest.TheElbowClearsTheOrbSilhouetteOrTheArmRootOnItsSide`: delete `EXPECT_GT(arm, 0U)` and the `arm` counter (which branch a shipped suit takes is layout data, not contract). Keep everything else.
- Any test that pins the heavy's shoulder centre as numbers: rewrite to the rule (`right >= waist.right + K`), per the coder contract. None failed in the probe.

### Blast radius

| Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`) |
|---|---|
| `//unbound/modelling:suit` | 556 |
| `//src/unbound/animation:pack_shell` (comment only) | 67 |

One edit to a header the whole tree includes: step 1, one commit. Expected size: 2 source files, 1 test file, about 20 coder turns.

### Derived data

None checked in. Kernel hashes passed unchanged in the probe (if one moves, stop and report). The heavy's clearance tables, roots, trunks and brackets rebuild at start-up.

## Acceptance criteria

- `tools/run_tests.sh` passes.
- `suitThrusters(k_heavy)`'s right shoulder twin is `waist.right + K` from the mid-plane or further; `suitThrusters(k_light)` and `suitThrusters(k_medium)` are unchanged (their existing layout tests pass untouched).
- The diff touches `unbound/modelling/suit/thruster_placement.hpp`, `src/unbound/animation/pack_shell.hpp` (comment only) and `src/unbound/animation/pack_shell_test.cc`, plus the tester's files.
- Both kernel hash constants are unchanged in the diff.
- The commit message names the shot folder `generated/sv/heavy-shoulder-pod/` with `before/` and `after/` (see Playtest steps).

## Test contract

- Layout rule, every suit: with a `k_waist` twin `w`, the `k_shoulder` twin `s` has `|s.right| >= |w.right| + K` (`K = R + R / 2 + k_thruster_exhaust_margin + k_thruster_layout_slack` from the header's constants); mirror twins stay mirrored; `s.right` is a multiple of 5 mm.
- Consequence, the heavy at rest: the shoulder pod's straight-down exhaust, tilted forward or backward in whole degrees from 0 to `k_air_lean_max` and on to 40 degrees, is not stopped by the waist pod: `flameObstaclePart`'s sampling (`animation/thruster_exhaust.hpp`) along `(0, ±sin t, -cos t)` keeps `R + R / 2 + k_thruster_clearance_margin_mm` from the waist pod's centre at every sample.
- Smoke: through `buildThrusterClearance(k_heavy, k_thruster_flame_length)`, the right shoulder pod's cell for straight down is clear, and so is the cell for the exhaust tilted forward by `k_air_lean_max`.
- Must not be tested: 360, 320 or any centre in mm; which `packBrackets` branch a shipped suit takes; the inward limit.

## Playtest steps

One step, the next free `P-REN-<NN>` (104 when this was written).

- Heavy shoulder thrusters (heavy, each faction; in game from behind and the front quarter; jet up while running forward). Correct: the shoulder thrusters stay lit and their flames pass outside the waist thrusters while leaning into the run; the pods sit a hand's width further out than before and still read as part of the shoulders. Wrong: a shoulder flame through a waist thruster or an arm; MERC's bracket crossing the arm. Over: the pods standing off like outriggers, wider than the held large gun.

Shots for the art critic, in `generated/sv/heavy-shoulder-pod/{before,after}/<faction>/`, written as a script `generated/sv/heavy-shoulder-pod/shots.sh` modelled on `generated/sv/thruster-roots-stacked/shots.sh` (before from `main`'s scene viewer binary, after from the branch's). Per faction (`--ego-team` 0 MERC, 1 CORE, 2 DEEP), `--suit heavy --suit-model mesh --size 1280x720`: `--camera back --distance 3000 --at 500`; `--camera front --distance 3000 --at 500`; `--camera side --distance 3000 --at 500`; and jetting up, `--camera back --distance 3000 --do "jet:800@0,thrust_z:u:800@0" --at 300`.

## Sequencing

1. `thruster_placement.hpp` (rule and Doxygen), `pack_shell.hpp` (Doxygen), `pack_shell_test.cc` (the counter). Take the `before/` shots first. One commit, then the `after/` shots.

Cannot run side by side with a plan that edits `thruster_placement.hpp` or moves pods; disjoint from everything else.

## Out of scope / follow-ups

- Shoulder flame toward the body: stopped by the upper main (pod index 3) at 6 degrees of sideways lean; the body does not roll that far in play today.
- Waist thruster: its straight-down flame is stopped by the rear foot thruster at 6 degrees of forward lean at rest; whether the flight tuck frees it was not measured here.

## Open questions

None.

## Ready checklist (planner)

- [x] No new declaration; changed Doxygen is quoted.
- [x] Every number has a source; `K = 40 + 20 + 5 + 5 = 70`, `290 + 70 = 360`, recomputed.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] The geometric premise carries a probe result with a passed sanity line; derived data is listed.
- [x] The playtest ID is left to the orchestrator; no issue ID is claimed; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; the shared-header edit is one commit.
- [x] Simulation invariants untouched (kernel hashes unchanged in the probe).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
