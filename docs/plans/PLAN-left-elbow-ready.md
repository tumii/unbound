# PLAN-left-elbow-ready: the left elbow leaves the ready pose without a jump

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md (via ISSUE 26-11-28-07, found while planning the side-arm series)
Concept sources: none (presentation of the arm; no guidance row covers elbow bend directions)
Runway: docs/plans/PLAN-RUNWAY-sidearms.md (decision 20; probes `elbow-pop-1` to `-4`)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The left elbow jumps 145 mm (light), 158 mm (medium) or 172 mm (heavy) in one frame in two situations:
- when the left arm leaves the ready pose on a switch into a gun it steadies (from a side arm the left hand does not support at that pitch, from an empty slot, or out of a tube gun);
- in a settled hold, when the view pitch or reach crosses the end of a steady or support interval.

The hand itself does not move; only the elbow flips from hanging down to "out and down".
The fix bends every left arm that is still near the ready target toward the ready elbow, and fades that bend out as the target leaves the ready target. The elbow then moves continuously: at most 2 mm, the ready pose's own offset from a two-bone solve.

## Scope

- In:
  - `animation/human_arm_pose`: a "ready share" carried with the left hand target through every rule that turns or blends it (`detail::HoldTargets::left_ready_share`). The solved left arm's elbow hint blends from `detail::readyElbowHint` to its usual hint by that share.
  - The settled eased steady and support get the share `max(0, 1 - 2w)`.
  - The doc paragraphs of `human_arm_pose.hpp` that describe the left elbow hint.
  - `k_hold_cover_residuals` regenerated: the eased left arm is part of the view cover.
  - ISSUE 26-11-28-07 closed: the file and its code link at `human_arm_pose.cpp` (`// ISSUE 26-11-28-07 ...` above `tubeSwitchPoses`).
- Out:
  - The right arm, the reload rule (it keeps its own `ready_elbow_share` blend), the hand-follow, buckler, lance and melee rules.
  - The hold rows, the steady intervals and the yields: they do not change (probe `elbow-pop-4`).
  - ISSUE 26-11-28-08 (the eased steady's inner-reach test) and ISSUE 26-11-28-17 (how the released and half-released hand reads): untouched.
  - SA-4b (`PLAN-sidearm-hold-medium.md`) also regenerates `k_hold_cover_residuals`. Do not run beside it (see Sequencing).

## Current state

- `src/unbound/animation/human_arm_pose.cpp` `detail::solvedHoldArms`:
  - The left arm is the ready pose (`detail::readyArmPose`) when its hold is `k_ready` and `left_eased` is false.
  - Otherwise it is `detail::solvedArmPose(..., hint, ...)` with `hint = left_hint` for `k_reload`, else `targets.left_hint.value_or(-chest.right - chest.up)`: the default "elbow out and down".
- `detail::readyArmPose` (`animation/hand_target.hpp`) takes the skeleton's bones. Its elbow hangs where the bones put it, not where a two-bone solve with the default hint puts it.
- Measured (probe `elbow-pop-1`, BASE `0cfb6cb`, sanity passed): solving the ready arm toward its own ready target puts the elbow off the ready elbow by
  - 144.7 / 158.2 / 172.1 mm (light / medium / heavy) with the default hint;
  - 1.3 / 1.4 / 1.5 mm with `readyElbowHint(ready, ...)`.
  - The wrist is exact in both cases. The ready pose's segments differ from the suit's by about 1 mm (light upper arm 324.3 against 325.0), so the solve cannot reproduce it exactly.
- Where that jump shows today (probe `elbow-pop-1`):
  - The incoming-tube rule of `humanArmPoses` sets the left target to the ready target with the incoming gun's hold (`k_steady`) for `t < k_tube_in_end`. The side-arm put-away rule then makes the hold `k_ready` with `left_eased` set. Either way the arm is solved, not the ready pose. First switch tick from the ready pose: elbow step 144.7 / 158.2 / 172.1 mm, wrist step 0. This holds for the switch from a side arm below its support row and from an empty slot.
  - The settled eased steady and support (`settledHoldTargets`, `0 < w < 1`): at `w = 0` the arm is the ready pose; at `w = 0.001` it is solved with the default hint. The same jump appears at every pistol-support end and small-steady end inside -89..89, e.g. heavy pistol -40 and +35, heavy chaingun S +40.
  - The reload rule already avoids it (`readyElbowHint` plus `ready_elbow_share`). The hand-follow rule uses `readyElbowHint` for a `k_ready` arm.
- `support_hold_test` `FromAHeavyPistolTheFirstTickShowsTheReadyPose` asserts the first switch tick's hold, wrist and hand axes and the suit's segment lengths. Its comment says the header does not tie the elbow to the ready elbow.
- ISSUE 26-11-28-07 (low): "Done when the elbow moves continuously over such a switch and a test bounds the elbow step."

## Design

### The ready share

Every left target the rules produce carries `r = left_ready_share` in [0, 1]: how much of it is still the ready target.
- The ready target has `r = 1`.
- A target that owes nothing to it has `r = 0`: steady, support, grip on a front attach point, laser.
- Every turn or blend between two targets `a` and `b` with share `s` (`detail::turnedHand(a, b, s, ...)` or `detail::blendedHand(a, b, s, ...)`) gives `r = (1 - s) r_a + s r_b`.

In `solvedHoldArms`, a solved left arm whose hold is not `k_reload` and whose `r > 0` bends toward `blendedHint(readyElbowHint(ready_left, Hu), Hu, 1 - min(r, 1))`, where `Hu` is the unit vector of its usual hint. With `r = 0` the hint is exactly the usual one, so every arm not near the ready target is unchanged.

Settled eased steady and support: `r = max(0, 1 - 2w)`. It is 1 at `w = 0` (continuous with the ready pose), falls to 0 at `w = 1/2` where the hold switches, and stays 0 for `w >= 1/2`.
- Linear `r = 1 - w` was measured and rejected (probe `elbow-pop-2`). It moves the `w = 1/2` arms that held_arm_model A4 checks into 7 left joint-limit breaks, and it shifts two light steady intervals.
- `max(0, 1 - 2w)` leaves every `w >= 1/2` pose as it is today (probe `elbow-pop-3` variant A).

Sites in `human_arm_pose.cpp` (the rule for each; read the code next to each site):

| Site | Target | `left_ready_share` |
|---|---|---|
| `settledHoldTargets`, after building `targets` | ready target | 1 |
| side-arm branch, `support_weight >= 1` | support | 0 |
| side-arm branch, eased | `turnedHand(ready, support, w)` | `max(0, 1 - 2w)` |
| steady branch, `weight >= 1` | steady | 0 |
| steady branch, eased | `turnedHand(ready, steady, w)` | `max(0, 1 - 2w)` |
| laser block | laser target | 0 |
| `humanArmPoses` incoming tube, `t < k_tube_in_end`, `left_off_ready` | ready target | 1 |
| incoming tube, `t >= k_tube_in_end`, `left_off_ready` | `turn(ready, left, s)`, `s = share(t, k_tube_in_end, 1)` | `(1 - s) + s r` |
| any other switch, `t < 1`, `left_off_ready` | `blend(ready, left, t)` | `(1 - t) + t r` |
| switch back | ready target | 1 |
| outgoing, `t_out < k_take_over_end` | `turn(from, front, s)`; `from` the own settled left or `left` | `(1 - s) r_from` (`r_from` the own targets' share, or the current one) |
| outgoing, up to `k_hand_back_end` | front attach | 0 |
| outgoing, after | `turn(front, left, s)` | `s r` |
| side-arm put-away, swing back | `turn(own.left, left, ss)` | `(1 - ss) own.r + ss r` |
| carry lowering | `turn(own.left, left, t_out')` | `(1 - t_out') own.r + t_out' r` |
| reload | `k_reload` | unchanged; `solvedHoldArms` ignores the share for `k_reload` |

The outgoing rule's first branch has to compute `own_targets(slot)` once and take both `.left` and `.left_ready_share` from it.

Measured with this rule (probe `elbow-pop-4`, BASE `065af40`, sanity passed: M1 lines equal round 1, every summary `hard 0`):

| | light | medium | heavy |
|---|---|---|---|
| first-tick elbow step from the ready pose (side arm below its row; empty slot) | 1.3 mm | 1.4 mm | 1.5 mm |
| largest elbow jump at an interval end | 1.3 mm | 1.5 mm | 1.5 mm |
| largest 1 ms elbow step later in the switch | 5.19 mm | 7.16 mm | 7.78 mm |

The last row was 5.19 / 6.91 / 7.31 mm before the fix: unchanged where nothing changed, slightly faster where the elbow now starts from the ready side.
The full suite was green (854 targets) after `k_hold_cover_residuals` was regenerated.

### Modules, files, dependencies

- `src/unbound/animation/human_arm_pose.hpp`, `human_arm_pose.cpp` (target `//src/unbound/animation:human_arm`): the field, the hint rule, the share at each site, and the doc paragraphs. `blendedHint` and `readyElbowHint` are already in `hand_target.hpp` in the same target. No new dependency edge.
- `unbound/modelling/suit/hold_table.hpp`: `k_hold_cover_residuals` pasted from `bazel run //tools/arm_layout:search -- --hold --report`. Nothing else from that output.
- `docs/issues/low-26-11-28-07-heavy-left-elbow-pop-into-tube-gun.md` deleted, with its code link.

### Public API sketch

`src/unbound/animation/human_arm_pose.hpp`:

```cpp
/// \brief The hand targets of a hold before the arms are solved: ... (as today) ...
///   `left_ready_share`: how much of the left target is still the ready target `ready_T`
///   (`r` in [0, 1]): 1 for `ready_T` itself, 0 for a target that owes nothing to it (steady,
///   support, laser, a front attach point), and for a turn or blend of `a` and `b` by share `s`
///   (`turnedHand`, `blendedHand`) `(1 - s) r_a + s r_b`. `solvedHoldArms` bends a solved left arm
///   near the ready target toward the ready elbow by it (below).
struct HoldTargets {
    WeaponBoxPose grip_box{};
    HandHold left_hold = HandHold::k_ready;
    HandTarget left;
    bool left_eased = false;
    double left_ready_share = 0.0;
    HandHold right_hold = HandHold::k_ready;
    HandTarget right;
    std::optional<Vec3<double>> left_hint;
    std::optional<Vec3<double>> right_hint;
    double right_open_share = 0.0;
};

/// \brief The settled hold targets ... (as today), with `left_ready_share` 1 for the ready
///   target, 0 for a full steady, a full support and the laser, and `max(0, 1 - 2w)` for an
///   eased steady or support of weight `0 < w < 1` (1 at `w -> 0`, 0 from `w = 1/2` on).
HoldTargets settledHoldTargets(...);  // signature unchanged

/// \brief Both arms solved from `targets` on `torso` (the last step of `humanArmPoses`): the left
///   arm is the ready pose when its hold is `k_ready` and it is not `left_eased`; otherwise
///   `solvedArmPose` toward `targets.left` with the hint `H`: `left_hint` for a `k_reload` hold,
///   else `targets.left_hint` or, when that is empty, `-K.right - K.up` (`K` the torso's chest);
///   and when the hold is not `k_reload` and `r = targets.left_ready_share > 0`, the hint is
///   instead `blendedHint(readyElbowHint(ready left arm, Hu), Hu, 1 - min(r, 1))` with `Hu = H /
///   |H|`. So at `r = 0` the hint is `H` itself, and at `r = 1` the arm solved toward the ready
///   target has its elbow within the ready pose's own offset from a two-bone solve (at most 2 mm
///   on the shipped suits) of the ready elbow. For a `k_reload` hold the elbow is then moved toward
///   the ready elbow by `ready_elbow_share` (as today). The right arm: as today.
/// \pre `torso` is `torsoSkeletonPose(state, aim.frame, motion)`; the targets' forwards unit; `H`
///   not zero.
HumanArmPoses solvedHoldArms(...);  // signature unchanged
```

In the `settledHoldArms` Doxygen ("The eased support", "The eased steady"), add one sentence to each paragraph: "The arm is solved with the left ready share `max(0, 1 - 2w)` (`solvedHoldArms`): at `w -> 0` the elbow is within 2 mm of the ready elbow, so the arm leaves the ready pose without a jump; from `w = 1/2` on the hint is the default one."

In the `humanArmPoses` Doxygen, the "Elbow:" paragraph ("every arm is solved with its default hint ...") gains a sentence: "The left arm's hint is blended toward the ready elbow by the target's left ready share (`detail::HoldTargets`, `detail::solvedHoldArms`). Every switch rule that turns or blends the left target carries the share linearly. So a left arm leaving or reaching the ready pose (a switch into or out of a steadied gun, the side-arm put-away, the carry lowering, the outgoing tube's take-over) moves its elbow by at most 2 mm in the tick it leaves the ready pose, the ready pose's own offset from a two-bone solve."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `src/unbound/animation/human_arm_pose.hpp` | `//src/unbound/animation:human_arm` | 183 |
| `unbound/modelling/suit/hold_table.hpp` (residual array only) | `//unbound/modelling:hold_table` | 530 |

The `hold_table.hpp` edit is one paste in the last step. Size: 4 files (2 code, 1 data, 1 issue file deleted), 1 module plus data, about 40 to 60 coder turns.

### Derived data

- `k_hold_cover_residuals` (`hold_table.hpp`): 421 -> 422 entries on main at `065af40`, all kind `k_cover`, all heavy:

  | class | weapon | pitch | old | new |
  |---|---|---|---|---|
  | medium | chaingun_s | -75 | 0.418 | 0.490 |
  | medium | disc_launcher_s | -75 | 0.306 | 0.378 |
  | medium | shuriken_launcher_s | -70 | not listed | 0.337 |
  | small | chaingun_s | -75 | 0.424 | 0.497 |
  | small | disc_launcher_s | -75 | 0.320 | 0.392 |
  | small | shuriken_launcher_s | -70 | 0.307 | 0.349 |

  Regenerate with the tool on your tree; do not type these values. If SA-4b has landed first, its medium side-arm entries are in the output as well.
- Hold rows, steady intervals, yields: unchanged (probe `elbow-pop-4`).
- Kernel hash: unchanged (presentation only; `kernel_identity_test` passed in probe `elbow-pop-4`). Snapshot and replay versions: unchanged.

## Acceptance criteria

1. On every suit, the first tick of a switch from the settled side arm (pistol) at a view pitch below its support row minus `k_steady_release_pitch_band` into the default small (tube) gun moves the left elbow by at most 2 mm, and the left wrist by at most 0.01 mm. So does the switch from an empty slot at pitch 0 into that gun.
2. On every suit, for the pistol's support interval and the default small gun's steady interval, at each end inside (-89, 89): the settled left elbow at the end and 0.1 degrees inside it differ by at most 2 mm.
3. Over those switches, sampled every 1 ms until both progresses reach 1, no 1 ms left elbow step exceeds 10 mm.
4. A settled eased steady or support with `w >= 1/2` has exactly the left arm `solvedArmPose` gives toward its target with the default hint. These are the arms held_arm_model A4 checks at `w = 1/2`.
5. `bazel test //...` is green, with `k_hold_cover_residuals` regenerated by the tool and no change to `k_hold_curves`, `k_steady_pitch_intervals` or `k_hold_yields`.
6. ISSUE 26-11-28-07's file and its `// ISSUE 26-11-28-07` link are gone; `python3 scripts/check_docs_refs.py --check` passes.

## Test contract

- `detail::solvedHoldArms` (public detail; tests call it with hand-built `HoldTargets`):
  - Hold not `k_reload`, `left_ready_share` 0: the left arm equals `solvedArmPose(state, ready_left, targets.left, H, hold, K.right)` with `H` the usual hint (bit for bit).
  - Share 1, target the ready target `readyHand(suit, ready_left)`, hold `k_steady`, every suit: wrist equal to the ready wrist (within 0.01 mm); elbow within 2 mm of the ready elbow; both segment lengths the suit's.
  - Share in (0, 1): the hint is the documented blend, checked by solving with `solvedArmPose` and `blendedHint(readyElbowHint(...), Hu, 1 - r)` yourself.
  - Share above 1 behaves as 1 (the `min`); share 0 with `left_hint` set uses `left_hint`.
  - Hold `k_reload`: the share is ignored (the result equals the share-0 result).
- `settledHoldArms` (eased support and steady), every suit, pitches read from the shipped table:
  - Interval-end continuity as acceptance 2.
  - At a pitch where `w` is in (0, 1/2), the elbow lies on the ready side: closer to the ready elbow than the default-hint solve toward the same target.
  - At a pitch where `w` is in [1/2, 1), the left arm equals the default-hint solve (acceptance 4).
  - Find these pitches by sweeping and computing `w` as `support_hold_test` does; do not pin pitches.
- `humanArmPoses` switches, every suit: acceptance 1 and 3.
- Update `support_hold_test` `FromAHeavyPistolTheFirstTickShowsTheReadyPose`: add the elbow bound (within 2 mm of the ready elbow) and drop the comment that says the header does not tie the elbow.
- Smoke: the heavy at the pistol row's minimum minus the release band minus 1 degree, settled on the pistol, switches to its default small gun. Sample `humanArmPoses` every 1 ms until both progresses reach 1. The left elbow never steps more than 10 mm, and the first tick steps at most 2 mm.
- Do not test: the 1.3 to 1.5 mm offsets, the 7.78 mm step, residual values, the share at intermediate switch progresses beyond the documented linear rule.

## Playtest steps

P-ARM-74 (heavy and light, 720p, `./play`, any map with room):
1. Heavy, pistol drawn, look down to about -50 degrees (left hand off the gun). Switch to the chaingun S (slot 2). Correct: the left arm swings from hanging to the barrel without a flick of the elbow. Wrong: the elbow snaps outward on the first frame (today).
2. Heavy, chaingun S drawn, look slowly from level up past +40 (the steady releases). Correct: the left elbow folds smoothly back to hanging. Wrong: a sudden elbow flip at the release.
3. Light, pistol drawn, look slowly down past -40 and back. Correct: the left hand eases off and on the gun with a continuous elbow. Over-corrected: the elbow stays tucked against the body while the hand is already near the gun.

## Sequencing

1. **Switch rules, settled poses unchanged.**
   - Add `left_ready_share` to `HoldTargets` and the hint rule to `solvedHoldArms`.
   - Set the share at every site in the table, except the two settled eased sites, which get 0 in this step.
   - Update the `HoldTargets`, `solvedHoldArms` and `humanArmPoses` Doxygen.
   - Builds and is green as it stands: probe `elbow-pop-3` variant B, 854 targets green. Settled poses are bit-identical to main.
2. **Settled eased share.**
   - Set the two eased sites to `std::max(0.0, 1.0 - (2.0 * w))`.
   - Add the `settledHoldArms` sentences.
   - Run `bazel run //tools/arm_layout:search -- --hold --report` and paste only its `k_hold_cover_residuals` array, element count included, into `hold_table.hpp`.
   - Delete ISSUE 26-11-28-07 and its code link.
   - Green: probe `elbow-pop-4`.
   - This step must run on a tree with no other change to `hold_table.hpp` pending.
- Not beside SA-4b (`PLAN-sidearm-hold-medium.md`): both regenerate `k_hold_cover_residuals`. Whichever runs second regenerates on top of the other. SA-6 and SA-7 also edit `human_arm_pose.cpp`; not beside them either.

## Out of scope / follow-ups

- The same "solved toward the ready target with the wrong hint" pattern could exist for the right arm on draws; nothing measured it. Not in scope.
- The ready pose's own 1 to 2 mm offset from a two-bone solve stays. The reload rule's elbow blend removes it exactly; extending that blend to these rules would change segment lengths in the blend window. Not wanted.

## Open questions

None.
