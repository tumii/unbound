# PLAN-tube-handover-low: the left hand leads the outgoing gun by its muzzle to a waist-height hand-over

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md); developer, 2026-11-16: "changing the target position of the left handover point; currently the weapon is held far too high, leading to unnatural hand poses and clipping tubes, a lower handover should fix that" (the hip key `hand_back`), and: "the left hand takes the gun on the topside of the muzzle, swings it in front of the body to the left handover point, where the left tube takes it on the underside of the muzzle and swings it around into the stow ... the path was initially apparently not implemented as planned".
Concept sources: none. Presentation only.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

On a put-away the left hand leads the gun by its muzzle end from the chest key to the left hand-over, and the left tube takes it there at the height where the right hand takes a drawn gun.
Today that leg steers the gun's rear end, and the hand-over stands the gun from that height upward, so its muzzle, the left hand and the tube end meet a gun length too high.

## Scope

- In:
  - `hand_back` in `tubeSwitchKeysOf`: one gun length lower, 60 mm further out.
  - The outgoing left-hand leg (`take_over -> hand_back`) driven by the muzzle face.
  - The step measure of `measureTubePaths`, the Doxygen and the measured figures that describe both.
- Out: `take_over` (the chest key), `hand_over`, `swing`, `swing_back`, the stows, timings, where on the muzzle the tube and the hand attach (`tubeMuzzleAttach`, `tubeFrontAttach`), the tube search tool, the interrupted switch (next plan). No simulation code reads the tube keys.

## Current state

- `unbound/modelling/suit/tube_arms.hpp` (`//unbound/modelling:tube_arms`), `tubeSwitchKeysOf`: `hand_back = mirroredKey(row.hand_over)` with `forward` reversed. `hand_over`'s anchor is the rear face with the barrel down (anchor `up` 1170 / 1310 / 1390 mm on light / medium / heavy); the reversal keeps the anchor and turns the barrel up, so the gun spans from the anchor up by its whole length.
- `src/unbound/animation/tube_switch.cpp`, `tubeOutgoingPoseOn`: the right-hand leg and the left-hand leg call `boxOn(legPose(path, a, b, share), ...)` (driven point: rear face); the tube leg calls `boxOnMuzzle(legPose(path, 2, 4, share, true), ...)` (driven point: muzzle face). `legPose` takes the spline through every key's anchor, or through every key's muzzle face with `by_muzzle`.
- `src/unbound/animation/tube_layout.cpp`, `measureTubePaths`: `by_muzzle = out.holder == Holder::k_left_tube` in two places (the leg lengths near line 228, the held step near line 307). The held step compares the current and the previous sample with the current sample's flag.
- Tests that pin the old rule: `unbound/modelling/suit/tube_arms_test.cc` `TubeSwitchKeysTest.HandBackMirrorsHandOverWithTheBarrelUp` (anchor equality); `src/unbound/animation/tube_switch_test.cc` `TubeSwitchMatrixTest.OutgoingRunsItsHoldersKeysAndTimelineContinuously` and `.WithinALegTheDrivenPointMovesAtUniformSpeed` (both sample the rear face on the left-hand leg).
- The measured clearance figures live in the Doxygen of `k_tube_rows` and in ISSUE 26-10-19-02 (a), (b); `bazel run //tools/arm_layout:search -- --tubes --report` prints them (about 20 s).

## Design

### Rule

```cpp
// tube_arms.hpp

/// \brief How far further out (left) than the mirrored right hand-over the left hand-over key
///   sits: 60 mm. Engineering (measured with `tools/arm_layout --tubes --report`: fewer
///   clearances worse than without it).
inline constexpr MilliMeterI32 k_tube_hand_back_out = 60 * mm;

// tubeSwitchKeysOf, the hand_back sentence of its \brief becomes:
///   `hand_back` is `mirroredKey(hand_over)` with `forward` then reversed (the barrel up instead
///   of down, the grip still back) and its anchor moved by `(-k_tube_hand_back_out, 0, -2 *
///   h.forward)` (`h = weaponFoldedHalfExtents(weapon)`): its muzzle face centre is at the
///   height of the right hand-over's anchor and the gun hangs below it, `k_tube_hand_back_out`
///   further from the mid-plane. It depends on the weapon through `h`.
```

```cpp
// tube_switch.hpp: tubeSwitchPosesAt \detail, the driven-point sentences become:
///   On the right hand's legs and the incoming tube leg the leg's driven point is the box's
///   rear-face centre (`center - forward * half_extents.z`, the key's anchor); on the outgoing
///   left-hand leg and the outgoing tube leg (`p_out` in `[k_take_over_end, 1)`) it is the box's
///   muzzle face centre (`center + forward * half_extents.z`): the left hand leads the gun by
///   its muzzle end to the left hand-over, where the left tube takes that end.
// and "at `k_take_over_end` its anchor is on `take_over`" stays true (both points agree with the
// key's box at a key). Its centre rule: `driven point + forward * half_extents.z` where the
// driven point is the rear face, `driven point - forward * half_extents.z` where it is the
// muzzle face. `tubeOutgoingPoseOn`'s \brief says the same in one clause.
// tubeCurves: "an attached end rides the gun's driven point" keeps its wording; the sentence on
// measured-only speeds gains: "and the gun's free rear end on the outgoing left-hand leg (up to
// about 24 mm per ms at pitch -60)".
```

```cpp
// tube_layout.hpp: TubePathMeasure::held_step_mm, Doxygen:
///   The largest distance the driven point moves between consecutive 1 ms samples of either
///   path at pitches -60, 0 and 60: both samples measured at the driven point of the earlier
///   sample's leg (rear face; muzzle face on the outgoing left-hand and tube legs).
```

Implementation:
- `tubeSwitchKeysOf`: declare `h` first; after the reversal `hand_back.anchor.up -= 2 * h.forward`, `hand_back.anchor.right -= k_tube_hand_back_out`.
- `tubeOutgoingPoseOn`, left-hand leg: `boxOnMuzzle(legPose(path, 1, 2, share, true), envelopeOf(weapon, 0.0))`.
- `measureTubePaths`: near line 228 `by_muzzle` is true for `k_left_tube` and `k_left_hand`; in the held-step loop `by_muzzle` is taken from `last_out->holder` with the same two holders.

### Numbers

Probes `generated/probe/tube-handover-1/` to `-4/` (BASE `23d2246`, `12c86b8`, `a7ded5c`; the three touched files unchanged between them). Every baseline and carry-over sanity line held (header figures reproduced; each round reproduced the previous one). Six variants were measured; the rule fixed before the runs (left reach and driven step within the promises, then fewest values more than 5 mm worse than today) picks this one. Today against this plan, least over the guns of a slot, mm:

| Suit, slot | left reach excess | driven step, mm per ms | gun to body | gun to waist orbs | left tube to main orbs | left tube to guns |
|---|---|---|---|---|---|---|
| light small | -272.4 to -65.0 | 15.5 to 15.2 | 0.0 to 0.0 | none | 39.9 to -23.0 | none |
| medium small | -301.0 to -83.7 | 16.2 to 15.0 | 0.0 to 0.0 | none | -7.5 to -30.8 | -39.5 to -39.5 |
| medium medium | -279.3 to -83.7 | 15.1 to 15.1 | 0.0 to 0.0 | none | 67.3 to 67.3 | -26.2 to -52.2 |
| heavy small | -213.2 to -52.0 | 18.2 to 18.2 | -2.7 to -2.7 | -47.6 to -1.2 | -10.2 to -16.3 | -34.7 to -34.7 |
| heavy medium | -213.2 to -52.0 | 18.6 to 18.6 | -2.0 to -1.3 | -22.3 to -22.3 | 54.3 to 54.3 | -22.0 to -30.9 |

- No gun-to-body, gun-to-main-orb or gun-to-waist-orb value is more than 5 mm worse than today; the heavy's small guns now clear the waist orbs.
- Five values are more than 5 mm worse, all of the left tube: against the main orbs on the three small slots, and against the stowed guns on the two medium slots. Accepted as measured residuals.
- With the rear end driven (today's leg) the same lowered key put the medium's medium disc launcher 5 to 10 mm into the chest; with the muzzle driven it does not.
- The gun's free rear end on the left-hand leg moves at most 24.3 mm per ms (pitch -60, the leg's last millisecond); measured, not promised.
- On this path (without the 60 mm) `left_hand_turn_test`, `tube_hold_test`, `arm_layout_test`, `hand_carry_test`, `human_arm_pose_test` and `motion_relations_test` passed unchanged. Not run on the exact variant: any test.

### Blast radius

- `//unbound/modelling:tube_arms`: 164 dependents; one constant, one function body.
- `//src/unbound/animation:tube_switch`: 165 dependents; one call in the `.cpp`, Doxygen in the header.
- `//src/unbound/animation:tube_layout`: 8 dependents.
- Size: 5 source files (`tube_arms.hpp`, `tube_switch.hpp/.cpp`, `tube_layout.hpp/.cpp`), 2 test files adjusted, 1 issue file; two modules; about 40 coder turns.

### Derived data

- The measured figures in `k_tube_rows`' Doxygen and in ISSUE 26-10-19-02 (a), (b): in scope, rewritten from a fresh report.
- The searched anchors (`hand_over`, `take_over`, `swing`): not re-searched.
- Hold tables, joint-limit tables, kernel hash, snapshot and replay versions: not affected.

## Acceptance criteria

- For every suit, slot and gun of `tubeSlotGuns`: `hand_back.anchor` equals the mirrored `hand_over.anchor` moved by `(-k_tube_hand_back_out, 0, -2 * h.forward)`; its muzzle face centre is at `hand_over.anchor.up`; `hand_back.forward` and `.up` are unchanged by this plan.
- For every suit, slot and gun, on the outgoing left-hand leg the muzzle face centre moves at uniform speed along its path and the box at `k_take_over_end` and at `k_hand_back_end` is the key's box.
- For every suit, slot and gun at pitches -60, 0 and 60: `measureTubePaths(...).held_step_mm <= 20` and both reach excesses are `<= 0` (the existing `TubeLayoutTest` assertion, unchanged).
- `left_hand_turn_test`, `tube_hold_test`, `arm_layout_test`, `hand_carry_test`, `human_arm_pose_test` and `motion_relations_test` pass unchanged.
- `k_tube_rows`' Doxygen and ISSUE 26-10-19-02 (a), (b) carry the figures of a report run on the coder's tree; the commit message quotes the report's "least" line per suit and slot.
- `tools/run_tests.sh` passes.

## Test contract

- `tubeSwitchKeysOf` / `tubeSwitchKeys`, every suit and slot (the light has no medium slot), a short and a long gun:
  - the anchor relation, componentwise; the muzzle face centre (`anchor + 2 h.forward` along `up`) at `hand_over.anchor.up`;
  - `hand_back.forward.up > 0`; `hand_back.up == mirroredDirection(hand_over.up)`; further left than the mirrored `hand_over` anchor by `k_tube_hand_back_out`;
  - two guns of different folded length in one slot: equal muzzle face centres, anchors differing only in `up`, by twice the difference of `h.forward`;
  - `small.hand_back == medium.hand_back` for the same weapon on a suit with both slots.
- `tubeOutgoingPoseOn` / `tubeSwitchPosesAt`, every suit, slot and gun:
  - holder by progress class: `[0, k_take_over_end)`, `[k_take_over_end, k_hand_back_end)`, `[k_hand_back_end, 1)`, boundaries one step inside each;
  - on the left-hand leg the muzzle face centre's steps between equal progress steps are equal within 5 %; on the right-hand leg the rear face's are; on the tube leg the muzzle face's are;
  - the driven point is continuous across both boundaries (per-millisecond step of the earlier leg's driven point at most 20 mm);
  - at each key the box is the key's box.
- `measureTubePaths`: `held_step_mm <= 20`, reach excesses `<= 0`, on every row.
- Must not test: 60 mm as a literal (read `k_tube_hand_back_out`), the measured clearances, the free end's speed, anchor heights in mm.
- Smoke: the existing put-away tests.

## Playtest steps

P-ARM-55 (`./play`, each suit, two tube guns, slow to 5 % with Keypad -, third person from the front left and from behind):
1. Switch between the two guns. Correct: the left hand takes the gun at its muzzle end in front of the chest and swings that end down to the left hip; the gun hangs below the hand; the left tube takes the muzzle there and swings the gun into the stow. Wrong: the muzzle rises above the shoulder, the left hand reaches above the shoulder, or the gun passes through the chest. Over-corrected: the gun's lower end drags through the thigh or the ground.
2. From behind, watch the left tube on a put-away. Known: on the small-slot guns it passes through the main thruster orbs (16 to 31 mm), on the medium slot it cuts up to 52 mm into the other stowed gun. Judge whether it shows.

## Sequencing

1. `tube_arms.hpp`: the constant, the rule, the Doxygen of `tubeSwitchKeysOf`, `TubeSwitchKeys` and `tubeSwitchKeys` (where they describe `hand_back`). In `tube_arms_test.cc` remove the anchor-equality line of `HandBackMirrorsHandOverWithTheBarrelUp`. Builds; `tube_switch_test` may fail until step 2 (say so in the commit).
2. `tube_switch.cpp` (the left-hand leg) and `tube_switch.hpp` (Doxygen); `tube_layout.cpp` (both `by_muzzle` places) and `tube_layout.hpp` (Doxygen). In `tube_switch_test.cc` make the two named tests sample the muzzle face on the left-hand leg (their driven-point helpers), nothing else.
3. Run `bazel run //tools/arm_layout:search -- --tubes --report`; rewrite the measured figures in `k_tube_rows`' Doxygen from it, including "driven point (rear face; muzzle face on the outgoing left-hand and tube legs)".
4. Update ISSUE 26-10-19-02 (a) and (b) with the same figures.

## Open questions

None.

## Out of scope / follow-ups

- The interrupted switch and the utility arm's lift (ISSUE 26-10-19-00, 26-11-08-05): the next plan of the series.
- Where the left hand and the left tube attach: today the hand holds the top face 30 mm behind the muzzle and the tube the muzzle face centre; the developer's picture has the tube on the underside of the muzzle.
- The chest key `take_over` at shoulder height (ISSUE 26-10-19-04 (a)) is unchanged.
- The left tube against the main orbs and the stowed guns is worse; moving the tube's base or rest end, or the search covering `hand_back` (ISSUE 26-10-19-05), would address it.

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
