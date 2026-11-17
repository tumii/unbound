# PLAN-second-stow-gun: two tube guns on a stow path both keep their path

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md (pose continuity, VF-12); ISSUE 26-11-17-01
Concept sources: none (presentation only; `guidance/` has no row for switch poses, no deviation file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A medium or heavy carries two tube guns. Within one switch time both can be on a stow path (small gun put away, then the medium gun put away from the hand carry), but `TubeGunPaths::outgoing` holds one: the other drops out of every reader, snaps to its stow, its tubes show it stowed and it folds at once.
Both guns keep their paths; the hands follow one of them and the other travels on, unheld until its tube takes it.

## Scope

- In: a second stow-path role, `outgoing_other`, in `TubeGunPaths` and `TubeSwitchPoses`; the rule which of two stow-path guns the hands follow; the readers that pose guns, tube ends, the fold fraction and the arm lift read both.
- Out: the hands (`human_arm_pose.cpp` reads `outgoing` only, as today); a put-away from the hand carry that is itself interrupted (ISSUE 26-10-19-00 stays); `tubeSwitchPosesAt` and the tube search (one outgoing gun, unchanged); new geometry.

## Current state

- `src/unbound/animation/tube_switch.hpp/.cpp`:
  - `TubeGunPaths{incoming, outgoing, returning[k_stow_slot_count]}`, `TubeSwitchPoses` the same with poses. The `\todo ISSUE 26-11-17-01` line sits above `TubeGunPaths`.
  - `tubeGunPaths` walks `k_weapon_1..4`; a slot put away from the carry (`carryPutAwaySlot`, `handPutAwayProgress < 1`) or with a `k_stow` `slotPathAt` record assigns `paths.outgoing`, so a later slot overwrites an earlier one.
  - `tubeSwitchPoses` poses `outgoing` with `tubeOutgoingPoseOn(..., start)`, `start = handCarryPose(...)` when `from_carry`.
  - `tubeLiftWeight` takes the largest weight over `incoming`, `outgoing`, `returning`.
  - `tubeCurves`: a slot's gun is "outgoing" when `poses.outgoing->slot` is its slot.
- `src/unbound/animation/weapon_motion.hpp`: `weaponOpenFraction` (the stow-path branch reads `paths.outgoing`), `weaponBoxPoses` (reads `tube.outgoing->box`).
- `src/unbound/animation/human_arm_pose.hpp/.cpp`: the hand rules read `P.outgoing` (right hand to `k_take_over_end`, left hand to `k_hand_back_end`, then the left tube) and the `returning` guns.
- A suit has at most one gun per stow slot (`tubeCurves`: "the gun of a slot is the first numbered slot whose `tubeSlotOf` is that stow slot") and `k_stow_slot_count` stow slots (small, medium), so at most two tube guns exist and at most two can be on a stow path.
- `docs/issues/low-26-11-17-01-two-outgoing-tube-guns.md`: the sequence (heavy: small gun S, medium gun M, the large slot; S -> M, M -> large with M kept in the hand carry, large -> side arm or S) and "Needs a decision: which gun wins, or a second stow role".

## Design

One module (`src/unbound/animation`). No new geometry: the second gun is posed by the same `tubeOutgoingPoseOn` at its own path fraction, which the tube search already covers for every fraction.

**Roles.** `tubeGunPaths` collects every stow-path gun in slot order (the rule per slot is unchanged). With one, it is `outgoing`. With two, `outgoing` is the gun the hands follow and `outgoing_other` the other:

1. a reversed gun (the current slot's, coming back to the aim) is `outgoing`;
2. else the gun with the smaller `p` (the one earlier on its path: still in a hand or about to be);
3. on equal `p` the later slot (today's winner).

**Hands.** Unchanged: they read `outgoing`. `outgoing_other` is further along its path; from `p >= k_hand_back_end` its left tube holds it as on any stow path; before that it travels unheld (at most `k_hand_back_end` of a switch, 100 ms, in a sequence of three switches inside one switch time). The developer accepted an unheld stretch of this kind for the returning gun (runway, unattended decision 2).

**Readers.** `tubeSwitchPoses` poses `outgoing_other` as `outgoing`. `tubeLiftWeight` includes it. `tubeCurves`, `weaponOpenFraction` and `weaponBoxPoses` treat the gun of `outgoing_other` exactly as the gun of `outgoing` (a slot matches at most one of the two).

No probe: nothing is placed anew, and the rule is a selection between two existing records.

### Public API sketch

`src/unbound/animation/tube_switch.hpp`:

```cpp
/// \brief ... (as today) `outgoing`: a gun on its stow path (also the current slot's, coming back
///   after a switch back); with two guns on a stow path, the one the hands follow.
///   `outgoing_other`: the second gun on a stow path, engaged only when `outgoing` is; no hand
///   follows it. `returning[s]`: (as today).
struct TubeSwitchPoses {
    std::optional<SwitchGunPose> incoming;
    std::optional<SwitchGunPose> outgoing;
    std::optional<SwitchGunPose> outgoing_other;
    std::array<std::optional<SwitchGunPose>, k_stow_slot_count> returning{};
};

/// \brief The tube guns on a switch path, by role (as `TubeSwitchPoses`).
struct TubeGunPaths {
    std::optional<TubeGunPath> incoming;
    std::optional<TubeGunPath> outgoing;
    std::optional<TubeGunPath> outgoing_other;
    std::array<std::optional<TubeGunPath>, k_stow_slot_count> returning{};
};
```

`tubeGunPaths` `\detail`: the two bullets that say "`outgoing = ...`" and "`k_stow` gives `outgoing`" say "a stow-path gun" instead, and this paragraph is added before "So with every `slot_paths` record `k_none`":

```cpp
///   The stow-path guns (at most two: one per stow slot) take the roles `outgoing` and
///   `outgoing_other`: one gun is `outgoing`; of two, `outgoing` is the reversed one (the current
///   slot's) when there is one, else the one with the smaller `p`, on equal `p` the one in the
///   later slot; the other is `outgoing_other`. `outgoing_other` is never engaged without
///   `outgoing`, and the two never name one slot.
```

`tubeSwitchPoses` `\detail`: "`outgoing` is `tubeOutgoingPoseOn(...)`" becomes "`outgoing` and `outgoing_other` are `tubeOutgoingPoseOn(state, aim, g.slot, K(g), g.p, motion, start)` with `start = handCarryPose(state, aim, g.slot, motion)` when `g.from_carry`, else none", and the continuity sentence becomes "A gun's box is continuous in `now` across a switch that finds it on a tube draw or stow path, also when another gun is on a stow path at the same time".

`tubeLiftWeight` `\detail`: "(incoming, outgoing, `outgoing_other` and every returning gun)".

`tubeCurves` `\detail`: "on a stow path (the `outgoing` or `outgoing_other` pose of `tubeSwitchPoses`, `p_out` its `p`)" wherever it names the outgoing pose.

`src/unbound/animation/weapon_motion.hpp`: `weaponOpenFraction` "on a stow path (`outgoing` or `outgoing_other`)"; `weaponBoxPoses` "the box of whichever of its `incoming`, `outgoing`, `outgoing_other` and `returning[*]` poses has this slot".

`src/unbound/animation/human_arm_pose.hpp`, in the outgoing tube rule: one sentence, "A second gun on a stow path (`P.outgoing_other`) is followed by no hand; its left tube takes it at `k_hand_back_end` of its path."

### Blast radius

- `tube_switch.hpp` (`//src/unbound/animation:tube_switch`): 167 dependents; two struct fields and Doxygen (aggregate initialisers with designators stay valid). `weapon_motion.hpp` and `human_arm_pose.hpp`: Doxygen, and two branches in `weapon_motion.hpp`'s inline functions.
- Size: 5 files plus the issue file; one module; about 50 coder turns.

### Derived data

- None of kernel hash, snapshot version, hold tables, tube tables, layouts: no stored record changes (`slot_paths` already keeps a record per slot).
- Tests whose contract changes (the tester's): `tube_switch_test.cc` cases on `tubeGunPaths` roles; any test that pins "the later slot wins".

## Acceptance criteria

- With one gun on a stow path, every function of this plan returns what the parent commit returns (`outgoing_other` empty).
- In the issue's sequence on the heavy (S -> M, M -> large with M kept in the carry, large -> side arm, all inside one switch time): `tubeGunPaths` engages both S and M, one as `outgoing` and one as `outgoing_other`; `weaponBoxPoses` gives S's box on its stow path, not its stow box, until S's path ends, and the same for M; neither gun's box jumps at the last switch's stamp.
- `tubeCurves` shows each of the two guns' tubes by that gun's own path fraction; `weaponOpenFraction` of each follows its own fraction; `tubeLiftWeight` is 1 while either is mid-path.
- The hand targets in that sequence equal those computed with `outgoing_other` cleared (the hands read `outgoing` only).
- `docs/issues/low-26-11-17-01-two-outgoing-tube-guns.md` and its `\todo` line are gone.

## Test contract

`tubeGunPaths`:
- No stow-path gun, one (plain put-away; put-away from the carry; a switch back, reversed): as today, `outgoing_other` empty.
- Two: the three ordering rules, each with the guns in both slot orders (reversed present; different `p`; equal `p`); `outgoing_other` engaged implies `outgoing` engaged; different slots; `incoming` and `returning` unaffected.
- Medium and heavy (the light has one tube gun: `outgoing_other` always empty).

`tubeSwitchPoses`: `outgoing_other`'s box equals `tubeOutgoingPoseOn` at its fraction (with the carry start when `from_carry`); continuity of both boxes across the stamp of the switch that makes them two.

`tubeLiftWeight`, `tubeCurves`, `weaponOpenFraction`, `weaponBoxPoses`: for the gun in the `outgoing_other` role the same relation to its `p` as for a gun in the `outgoing` role (same inputs with the roles swapped give the same per-gun results).

Hands: the targets do not depend on `outgoing_other`.

Smoke: the issue's sequence stepped through `stepWorld` with the presentation folded, sampled every 10 ms: while a tube gun's path fraction is below 1 its box in `weaponBoxPoses` is its path box (`tubeOutgoingPoseOn` at that fraction), never its stow box, for both guns.

Not to be tested: which gun is unheld for how long, internal iteration order beyond the documented tie rule.

## Playtest steps

- P-ARM-58 Two guns going home (heavy, loadout with a small-slot gun, a medium-slot gun and a large gun: `sword,chaingun_s,impaler_m,pistol,mortar,railgun`; switch small -> medium -> large -> pistol as fast as the keys allow, third person from behind and from the side): both tube guns travel back to their stows on their tubes. Correct: two guns in motion at once, each ending on its stow; the hands stay with the later one. Wrong: a gun popping onto its stow while the other is still moving; a tube pointing at a gun that is elsewhere; a gun folding in mid-air at once. Over: nothing to overdo; a gun drifting unheld for a moment in this sequence is expected.

## Sequencing

1. `tube_switch.hpp/.cpp`: the two fields, `tubeGunPaths`' role rule, `tubeSwitchPoses`, `tubeLiftWeight`, `tubeCurves`; Doxygen; the issue's `\todo` line removed. Builds alone (other readers ignore the new field).
2. `weapon_motion.hpp`: `weaponOpenFraction`, `weaponBoxPoses`. `human_arm_pose.hpp`: the sentence.
3. Delete the issue file.

Not in parallel with another plan on `tube_switch` or `weapon_motion.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none needed (no new placement; the poses are existing path functions at fractions the tube search covers).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.

Not established: whether the unheld gun passes through the hands or the other gun on the way (two guns on stow paths at once were never measured against each other); the look.
