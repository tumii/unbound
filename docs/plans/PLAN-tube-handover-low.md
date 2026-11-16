# PLAN-tube-handover-low: the left tube takes the outgoing gun at waist height

Status: draft (paused by the developer: being re-planned)
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md); developer, 2026-11-16: "changing the target position of the left handover point; currently the weapon is held far too high, leading to unnatural hand poses and clipping tubes, a lower handover should fix that", confirmed as the hip key (`hand_back`), not the chest key.
Concept sources: none. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a put-away, the left hand lowers the gun beside the left hip and the left tube takes it there. Today the gun stands from waist height upward, so its muzzle, the left hand and the tube end meet at about head height.
After this plan the gun's centre is at the height of the right hand-over, 60 mm further out: the muzzle, the hand and the tube end are half a gun length lower than today.

## Scope

- In: the rule for `hand_back` in `tubeSwitchKeysOf`; the Doxygen and measured figures that describe it.
- Out: `take_over` (the chest key), `hand_over`, `swing`, `swing_back`, the stows, timings, the tube search tool, the interrupted switch (next plan). No simulation code reads the tube keys.

## Current state

- `unbound/modelling/suit/tube_arms.hpp` (`//unbound/modelling:tube_arms`), `tubeSwitchKeysOf`: `hand_back = mirroredKey(row.hand_over)` with `forward` reversed. `hand_over`'s anchor is the gun's rear face with the barrel down (anchor `up` 1170 / 1310 / 1390 mm on light / medium / heavy); the reversal keeps the anchor and turns the barrel up, so the gun spans from the anchor up by its whole length.
- A key's anchor is the centre of the box's rear face (`tubeKeyPose`, `src/unbound/animation/tube_switch.hpp`). On the outgoing tube leg the driven point is the muzzle face.
- `unbound/modelling/suit/tube_arms_test.cc`, `TubeSwitchKeysTest.HandBackMirrorsHandOverWithTheBarrelUp` asserts `hand_back.anchor == mirroredAcrossRight(hand_over.anchor)`.
- The measured clearance figures live in the Doxygen of `k_tube_rows` and in ISSUE 26-10-19-02 (a), (b); `tools/arm_layout --tubes --report` prints them (`bazel run //tools/arm_layout:search -- --tubes --report`, about 30 s).

## Design

### Rule

```cpp
// tube_arms.hpp

/// \brief How far further out (left) than the mirrored right hand-over the left hand-over key
///   sits: 60 mm. Engineering: with it the lowered gun passes the chest and the waist orbs no
///   closer than before on every suit (measured, `tools/arm_layout --tubes --report`).
inline constexpr MilliMeterI32 k_tube_hand_back_out = 60 * mm;

// tubeSwitchKeysOf, the hand_back sentence of its \brief becomes:
///   `hand_back` is `mirroredKey(hand_over)` with `forward` then reversed (the barrel up instead
///   of down, the grip still back) and its anchor moved by `(-k_tube_hand_back_out, 0,
///   -h.forward)` (`h = weaponFoldedHalfExtents(weapon)`): the gun's centre is at the height of
///   the right hand-over's anchor, so the gun reaches half its length above and below it, and
///   `k_tube_hand_back_out` further from the mid-plane. It depends on the weapon through `h`.
```

Implementation: after the reversal, `hand_back.anchor.up -= h.forward` and `hand_back.anchor.right -= k_tube_hand_back_out` (declare `h` first).
`TubeSwitchKeys`' and `tubeSwitchKeys`' Doxygen keep "beside the left hip"; add "its centre at the right hand-over's height" where they describe `hand_back`. `tubeSwitchKeys`' statement "`hand_back.forward` points up" stays.

### Numbers

Probes `generated/probe/tube-handover-1/` and `tube-handover-2/`, BASE `23d2246`; the baseline report reproduced the header's figures (light small body 0.0 / main 29.0, heavy small -2.7 / -42.7 / -47.6, heavy medium -2.0 / 76.1 / -22.3, step at most 18.6), and round 2 reproduced round 1. Four variants were measured; the rule fixed before the run (left reach and step within the promises, then fewest values more than 5 mm worse than today) picked this one. Today against this rule, least over the guns of a slot, mm:

| Suit, slot | left reach excess | step, mm per ms | gun to body | gun to waist orbs | left tube to main orbs |
|---|---|---|---|---|---|
| light small | -272.4 to -189.0 | 15.5 to 15.2 | 0.0 to 0.0 | none | 39.9 to -5.9 |
| medium small | -301.0 to -206.9 | 16.2 to 15.1 | 0.0 to 0.0 | none | -7.5 to -28.2 |
| medium medium | -279.3 to -206.9 | 15.1 to 15.1 | 0.0 to 0.0 | none | 67.3 to 67.3 |
| heavy small | -213.2 to -187.1 | 18.2 to 18.2 | -2.7 to -2.7 | -47.6 to -31.5 | -10.2 to -55.8 |
| heavy medium | -213.2 to -187.1 | 18.6 to 18.6 | -2.0 to -1.7 | -22.3 to -22.3 | 54.3 to 54.3 |

- The only values more than 5 mm worse are the left tube against the main thruster orbs on the three small slots (last column): the tube now reaches down past the orbs. Accepted as measured residuals.
- The lower alternative (a full gun length down) put the medium's medium disc launcher 5 to 10 mm into the chest and the left tube 26 mm deeper into the gun; it was rejected by the rule.
- Not measured: the test suite on this exact variant (with the full-length variant, 101 of 105 dependent test targets passed, one failed as below, three timed out under load: `suit_mesh_test`, `weapon_clearance_test`, `joint_limits_rigor_test`).

### Blast radius

- `//unbound/modelling:tube_arms`: 164 dependents. One constant added, one function body changed, no signature change.
- Size: `tube_arms.hpp`, `tube_arms_test.cc` (one test trimmed), one issue file; one module; about 20 coder turns.

### Derived data

- The measured figures in `k_tube_rows`' Doxygen and in ISSUE 26-10-19-02 (a), (b): in scope, rewritten from a fresh report.
- The searched anchors (`hand_over`, `take_over`, `swing`): not re-searched; the search does not touch `hand_back`.
- Hold tables, joint-limit tables, kernel hash, snapshot and replay versions: not affected.

## Acceptance criteria

- For every suit, slot and gun of `tubeSlotGuns`: `hand_back.anchor` equals the mirrored `hand_over.anchor` moved by `(-k_tube_hand_back_out, 0, -h.forward)`; `hand_back.forward` and `hand_back.up` are unchanged by this plan.
- For every suit, slot and gun, the `hand_back` box's centre is at `hand_over.anchor.up`.
- `tube_switch_test`, `tube_hold_test`, `left_hand_turn_test`, `arm_layout_test`, `human_arm_pose_test`, `hand_carry_test` and `motion_relations_test` pass unchanged (they hold the reach and the 20 mm per ms promises).
- `k_tube_rows`' Doxygen and ISSUE 26-10-19-02 (a), (b) carry the figures of a report run on the coder's tree; the commit message quotes the report's five "least" lines.
- `tools/run_tests.sh` passes.

## Test contract

- `tubeSwitchKeysOf` / `tubeSwitchKeys`, every suit and slot (the light has no medium slot), at least a short and a long gun:
  - the anchor relation above, componentwise;
  - `hand_back.forward.up > 0`, `hand_back.anchor.right < mirrored hand_over anchor's right` (further left), `hand_back.up == mirroredDirection(hand_over.up)`;
  - two guns of different folded length in one slot: their `hand_back` anchors differ in `up` by the difference of their `h.forward` and agree in `right` and `forward`; their box centres are at the same height;
  - `small.hand_back == medium.hand_back` for the same weapon on a suit with both slots.
- Must not test: 60 mm as a literal (read `k_tube_hand_back_out`), the measured clearances, anchor heights in mm.
- Smoke: none beyond the existing put-away tests; the path's promises are theirs.

## Playtest steps

P-ARM-55 (`./play`, each suit, two tube guns, slow to 5 % with Keypad -, third person from the front left and from behind):
1. Switch between the two guns. Correct: the left hand lowers the outgoing gun beside the left hip, the gun's middle at the height where the right hand takes a drawn gun, and the left tube takes it at its muzzle. Wrong: the gun stands with its muzzle above the head, or the left hand reaches above the shoulder. Still too high: say so; a full gun length lower was measured and costs 5 to 10 mm of chest clipping on the medium's disc launcher. Over-corrected: the gun's lower end touches the ground or drags through the thigh.
2. From behind, watch the left tube on the put-away of the small-slot gun. Known: it passes through the main thruster orbs (up to about 55 mm on the heavy). Judge whether it shows.

## Sequencing

1. `tube_arms.hpp`: the constant, the rule, the three Doxygen blocks. In `tube_arms_test.cc`, remove the anchor line of `HandBackMirrorsHandOverWithTheBarrelUp` (the other lines stay).
2. Run `bazel run //tools/arm_layout:search -- --tubes --report`; rewrite the measured figures in `k_tube_rows`' Doxygen from it.
3. Update ISSUE 26-10-19-02 (a) and (b) with the same figures.

## Open questions

None.

## Out of scope / follow-ups

- The interrupted switch and the utility arm's lift (ISSUE 26-10-19-00, 26-11-08-05): the next plan of the series.
- The chest key `take_over` at shoulder height (ISSUE 26-10-19-04 (a)) is unchanged.
- The left tube against the main orbs on the small slots is now worse; moving the tube's base or rest end, or the search covering `hand_back` (ISSUE 26-10-19-05), would address it.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result with passed sanity lines; derived data is listed.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (no simulation code touched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
