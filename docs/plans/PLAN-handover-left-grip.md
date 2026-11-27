# PLAN-handover-left-grip: the left hand holds the outgoing gun with its fingers toward the rear

Status: ready
Pair: low
Backlog source: developer, planner session 2026-11-27 (on the tube hand-over: "the gun arriving barrel up at the takeover point (below the left arm ...) so it is physically grab-able (currently the wrist does funny things...)").
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)" (the human hands pass the gun to the tubes).
Owner of the plan: planner + developer.

## Goal

On a tube gun's put-away, the human left hand carries the gun from the take-over in front of the chest to the left hand-over beside the hip. Today its fingers point along the barrel. At the take-over the barrel points left, so the left hand has to bend its fingers outward. At the hand-over the barrel points up, so the fingers point up while the arm comes down from above. In both places the wrist bends 123–134°. With the fingers pointing toward the gun's rear the hand grips the way a hand reaches. The left wrist stops folding over, and the arm reaches no further than today.

## Scope

- In: `detail::frontAttachTarget` returns `forward = -box.forward` (fingers toward the gun's rear); palm point, `up` and grip are unchanged. Its Doxygen, the one test assertion that pins the old direction, and a playtest step.
- Out:
  - Moving the left hand-over key. Probe pivot-1 measured lowering it by 120 or 240 mm, with or without moving it 60 mm in. The arm locks straight (elbow 180°), overshoots its reach fraction by 16–147 mm, and the wrist bends more, up to 155°. The developer chose the flip instead.
  - The tube switch path. That is `PLAN-handover-pivot`, and this plan is independent of it.
  - The left hand's turn rule (`detail::turnedHand`). It is unchanged; only its end target changes.

## Current state

- `src/unbound/animation/hand_target.hpp:239-248`: `frontAttachTarget(box, type, suit)`: "the hand on the gun's front attach (`tubeAttachPoint(box, type, k_left)`, the barrel's top behind the muzzle), palm down on it: `palm = attach + box.up * suitHand(suit).palm_half.up` (...), `forward = box.forward`, `up = box.up` (the back of the hand up), grip `k_fist`. Moves with `box` under translation and rotation."
- `src/unbound/animation/hand_target.cpp:236-243` implements it with `.forward = box.forward`.
- Readers:
  - `human_arm_pose.cpp:365-379` (the left hand's outgoing rule): `turn(S_out, F(O), t_out / k_take_over_end)` on the right-hand leg, `F(O)` on the left-hand leg, `turn(F(O(k_hand_back_end)), T_left, …)` after.
  - `tube_layout.cpp:533-548` (`left_reach_mm`: wrist `palm - forward * wristToPalm`, the larger of take-over and hand-back).
  - Tests: `tube_hold_test.cc:137-155` (`FrontAttachTargetTest.IsThePalmDownOnTheFrontAttachAFistAlongTheBox` asserts `t.forward == box.forward`), `interrupted_switch_test.cc:724-760` (reach helper, direction-agnostic).
- The k_tube_rows Doxygen (`unbound/modelling/suit/tube_arms.hpp`) promises "every hand target at the keys within `k_hold_reach_fraction` of its arm's reach" (asserted in `tube_switch_test` `TubeLayoutTest.EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance`).

## Design

One line in `hand_target.cpp`: `.forward = box.forward * -1.0`. The wrist (`palm - forward * wrist_to_palm`) then sits on the muzzle side of the palm:
- at the take-over (barrel left) the wrist is outboard of the palm and the fingers point inward across the chest;
- at the left hand-over (barrel up) the wrist is above the palm and the fingers point down along the arm.

Measured, probe pivot-3 (`generated/probe/pivot-3/`, BASE 8e7a322, sanity lines passed). The left reach excess at the take-over and hand-back keys (wrist distance from the left shoulder minus `k_hold_reach_fraction` of the arm, larger of the two; negative is within reach), flipped against today:

| suit, slot, gun | today | flipped |
|---|---|---|
| light small chaingun S | -65.0 | -161.7 |
| medium small chaingun S | -83.7 | -189.1 |
| medium medium impaler M | -83.7 | -189.1 |
| heavy small chaingun S | -52.0 | -178.0 |
| heavy medium chaingun M | -52.0 | -178.0 |

The least margin over every suit, slot and gun goes from 52.0 to 161.7 mm.

The wrist bend comes from probe pivot-1 (`generated/probe/pivot-1/`, BASE 8e7a322). It is the angle between the forearm and the fingers, on the IK solved for today's target, so it is approximate. Over the left-hand leg it peaks at 123–134° today (at the take-over and at the hand-back), against 47–77° with the fingers flipped. The bend is measured, not promised: there is no public measure for it.

### Public API sketch

```cpp
/// \brief The left hand's target on `type` posed as `box` while it carries a tube-stowed gun
///   between the take-over and the left hand-over key: the hand on the gun's front attach
///   (`tubeAttachPoint(box, type, k_left)`, the barrel's top behind the muzzle), palm down on it,
///   fingers toward the gun's rear: `palm = attach + box.up * suitHand(suit).palm_half.up` (the
///   palm's inner face on the top face), `forward = -box.forward`, `up = box.up` (the back of the
///   hand up), grip `k_fist`. So the wrist (`palm - forward * wrist_to_palm`) lies on the muzzle
///   side of the palm: outboard at the take-over (barrel left), above the palm at the left
///   hand-over (barrel up). Moves with `box` under translation and rotation. Pure.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] HandTarget frontAttachTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                                           suit::SuitType suit);
```

### Blast radius

`hand_target.hpp` is in `//src/unbound/animation:human_arm`, which has 182 dependents (of 1641 targets). Only its Doxygen changes, so there is no API change. The behaviour change lives in `hand_target.cpp`. Size: two source files, one test assertion, about 15 coder turns.

### Derived data

None: no table, layout, bake or wire field reads the left hand's direction. The measured figures in `measureTubePaths`' Doxygen do not list `left_reach_mm`, so no figure needs refreshing.

## Acceptance criteria

- `detail::frontAttachTarget(box, type, suit).forward == -box.forward` for every box; `palm`, `up` and `grip` as before (`hand_target.cpp`, Doxygen as in the sketch).
- `TubeLayoutTest.EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance` passes unchanged: every hand target at the keys is within `k_hold_reach_fraction`, on every suit, slot and gun.
- `FrontAttachTargetTest.IsThePalmDownOnTheFrontAttachAFistAlongTheBox` asserts `-box.forward`; the test's name says the fingers point to the rear.
- `tools/run_tests.sh` green.

## Test contract

- `detail::frontAttachTarget`:
  - Classes: boxes at several orientations (barrel left, barrel up, an oblique one), every tube gun type, every suit.
  - Assert: `palm == tubeAttachPoint(box, type, k_left) + box.up * palm_half.up`; `forward == -box.forward`; `up == box.up`; `grip == k_fist`; the target moves rigidly with the box (palm in the box frame invariant, `forward` and `up` rotate with it).
  - Precondition: non-orthonormal box axes are undefined; do not test them.
- Through `humanArmPoses` on a put-away, on the left-hand leg (`k_take_over_end <= p_out < k_hand_back_end`): where the palm reaches its target, the left arm's `hand_forward` points along `-O.forward` (`O` the outgoing gun's box). That is, `dot(hand_forward, O.forward) < 0`.
- Smoke: one put-away per suit of its small gun, with the left hand in reach at the take-over and the hand-back keys (`measureTubePaths(...).left_reach_mm <= 0`).
- Do not test: wrist angles, reach margins as numbers, the turn's intermediate directions.

## Playtest steps

P-ARM-69. Scene viewer `tools/scene_viewer/scenes/tubes_a_switch.sh` (1280x720, body and mesh). Medium and heavy, the switch to slot 2 at 800; side and front cameras at 820, 850, 880 and 900 ms.
- Correct: at 820 the left hand closes on the barrel behind the muzzle, palm down, fingers pointing across the chest toward the gun's rear. Down to the left hip (900) the fingers point down along the arm, the wrist above the hand, and the arm stays bent.
- Wrong: fingers pointing up at the hip, the wrist folded back, or the hand flipping 180° at the take-over.
- Over-corrected: the hand wrapped around the muzzle face.

## Sequencing

1. `hand_target.cpp` and the Doxygen in `hand_target.hpp`. Update `FrontAttachTargetTest.IsThePalmDownOnTheFrontAttachAFistAlongTheBox` to the new direction (rename it to say fingers rearward). Run `bazel test //src/unbound/animation/...` and fix any other test that pins `t.forward == box.forward`. List each such test under "Tests I rewrote or deleted".

This plan runs in parallel with `PLAN-handover-pivot` (disjoint files). If the pivot plan lands first, nothing here changes: the take-over and hand-back key boxes are the same.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Reach premise carries a probe result (pivot-3, BASE 8e7a322, sanity passed); derived data listed (none).
- [x] Playtest ID free (P-ARM-69); shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in; fits the size limit.
- [x] Simulation invariants untouched (presentation only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
