# PLAN-backside-handover-tubes: the outgoing right tube reaches for its stow grip

Status: ready
Pair: low
Backlog source: docs/backlog/final-backside-redesign.md (series step 9, umbrella `docs/plans/PLAN-backside-handover.md`, sub-plan 9c): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons"
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms (...)". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When a gun goes back onto the pack, the right tube has to grip it again. Its free end now moves straight from its rest stub to the grip on the stow box, where the gun is about to land. It no longer chases the gun's swinging rear face at up to 718 mm per ms. That one change does three things:
- the tubes clear the ridge thruster trunks and the main orbs on every switch path;
- the 20 mm per ms tube-end promise loses its only exception;
- every moving tube end now runs between two chest-fixed points, so its tangent turn is bounded at every pitch the tests run.

## Scope

- In:
  - `tubeCurves`: the outgoing right tube's end on `[k_hand_back_end, 1]` aims at its grip on the stow box (`tubeKeyPose(..., keys.stow, ...)`), not at the live box.
  - Promises:
    - `tubeCurves`' end-speed promise without the exception;
    - a tangent-turn bound and a per-tube shape-step bound at pitches -60, 0 and 60;
    - `TubeClearance.main_mm >= 0`;
    - with the rest trunks as `extra`: `extra_mm`, `stow_extra_mm` and `rest_extra_mm` all `>= 0`.
  - Closes ISSUE 26-11-23-08, 26-11-23-09 and 26-10-19-01.
- Out:
  - The gun's own paths, keys and `k_tube_rows`. Nothing here moves a gun; the tube search does not run.
  - Tubes against the core body: the roots sit inside the ridge, so the depths stay measured (ISSUE 26-10-19-02 (b), (f)).
  - Tubes against the other stowed guns (26-10-19-02 (b)), the released right tube crossing the rising gun (26-10-19-04 (c)), and the pacing pops (26-10-19-04 (f)).
  - Gun against gun on overlapping switches: that is 9d, `backside-handover-overlap`.
  - The end-speed promise at pitches other than 0 (it stays measured only, as today).
  - A tube shape that routes around obstacles. The probe shows the end path alone clears every trunk, so none is needed.

## Current state

- `src/unbound/animation/tube_switch.cpp`, `tubeCurves`: outgoing branch, right side (one line, around line 712):
  `end = moving(rest, on(outgoing->box), shareOf(p_out, k_hand_back_end, 1.0));`
  - `outgoing->box` is the live box. On the outgoing tube leg the left tube drives that box by its muzzle face (`tubeOutgoingPoseOn`, `boxOnMuzzle`), so its rear face, which `R(B)` grips, swings free.
  - `moving(from, to, a)` blends the points linearly. It turns the tangent with `turnedDirection(from.tangent, to.tangent, a, axis)` about `axis = from.attached ? from.axis : to.axis`. Here `axis` is the live box's `up`, and the target tangent is the live `box.forward`.
- Every other moving end already runs between two chest-fixed ends:
  - the incoming left tube: from `F` of the stow key box to rest, over `[0, k_tube_in_end]`;
  - the released right tube: from `R` of the `hand_over` key box to rest, over `[k_tube_in_end, k_tube_in_end + k_tube_release_share]`;
  - the outgoing left tube: from rest to `F` of the `hand_back` key box, over `[k_hand_back_end - k_tube_in_end, k_hand_back_end]`.
- `src/unbound/animation/tube_switch.hpp`, `tubeCurves` Doxygen (lines 357–421):
  - it states the end-speed promise "except the right tube's end on the outgoing tube leg (`p_out >= k_hand_back_end`)" and the "Measured only, not promised" paragraph;
  - it carries `\todo ISSUE 26-10-19-01` (line 357), `26-11-23-08` (417) and `26-11-23-09` (418);
  - `turnedDirection` in the .cpp carries `\todo ISSUE 26-11-23-09` (line 287).
- `src/unbound/animation/tube_layout.hpp`, `TubeClearance` Doxygen promises (asserted):
  - `own_stow_mm >= 0`;
  - `shape_step_mm[i] <= end_step_mm[i] + 20` (measured excess at most 15.6);
  - `stow_body_mm`, `rest_body_mm`, `rest_main_mm >= 0`.

  `main_mm` and `extra_mm` are measured only.
- Tests:
  - `src/unbound/animation/tube_switch_test.cc` `TubeEndsAreContinuousAndHoldTheGunAtItsAttachPoints` skips the outgoing right end (`chasing_rear`) and asserts at pitch 0 only.
  - `TubeLayoutTest.EverySlotGunsSwitchPathsStayInReachAndLogTheirClearance` asserts the `TubeClearance` promises above.
  - `src/unbound/render/thruster_trunk_test.cc` `TubeClearanceMeasuresTheTrunksAndLeavesTheOtherFields` checks that the `extra` fields are finite and logs them.
- Issues closed here:
  - `low-26-11-23-08-tubes-through-ridge-trunks-on-switch.md`: outgoing tubes cross the trunks at -36.7 / -31.4 / -36.7 on the light / medium / heavy small slots. The switching gun's heavy-small -4.0 at the stow is already a recorded deviation in `measureTubePaths`.
  - `low-26-11-23-09-tube-tangent-turn-unbounded.md`.
  - `low-26-10-19-01-outgoing-right-tube-end-speed.md`: the end moves 210.8 / 229.1 / 324.5 mm per ms. Done when it stays under 20 mm per ms.

### Probe trunks-1 (BASE d6e568e, `generated/probe/trunks-1/`)

The sanity lines reproduce the report and the issue figures exactly:
- light / medium / heavy small `chaingun_s` out: trunk -36.7 / -31.4 / -36.7, main -13.0 / -44.9 / -30.4;
- medium medium `disc_launcher_m` out: trunk 54.5.

`tube_switch_test` passes on the probe tree.

Where the crossings are, at HEAD:
- Every trunk crossing on a switch path belongs to the own small slot's right tube, free, on the outgoing tube leg. The worst is at ms 113–114 of 150, near the tube end (q 28–32 of 32): main trunk pods 0–2 on the light and medium, pods 6–7 on the heavy.
- The main-orb crossings are the same tube at ms 121 (light, medium) and ms 130 (heavy).
- The left (attached) tubes clear the trunks by at least 48.7.

The fix (variant 1, the rule above), least per suit and slot over every gun of `tubeSlotGuns` (light small / medium small / medium medium / heavy small / heavy medium):

| measure (mm) | HEAD | this plan |
|---|---|---|
| tubes vs trunks, out | -36.7 / -31.4 / 54.5 / -36.7 / 6.1 | 55.1 / 54.6 / 53.2 / 41.0 / 48.7 |
| tubes vs trunks, in | 55.1 / 55.0 / 53.2 / 38.6 / 48.7 | unchanged |
| tubes vs main orbs, out | -13.0 / -44.9 / 78.2 / -30.4 / 65.0 | 107.4 / 56.4 / 78.2 / 64.1 / 65.0 |
| tubes vs other stowed guns, out | inf / -16.0 / -62.7 / -32.0 / -51.9 | inf / -16.0 / -16.0 / -32.0 / -18.0 |
| tubes vs body, out | -15.0 / -8.8 / -27.5 / -5.2 / -32.5 | unchanged |
| outgoing right end, mm per 1 ms (pitch -60, 0, 60) | 469 / 537 / 718 / 260 / 448 | 2.3 / 2.0 / 1.2 / 1.9 / 1.9 |
| largest end-tangent turn per 1 ms, ends not held at both samples (all three pitches) | 78.4 / 92.2 / 97.4 / 81.7 / 79.9 deg | 3.6 / 3.6 / 4.1 / 3.6 / 4.6 deg |
| largest per-tube shape-step excess (Hausdorff minus that tube's end step, all three pitches) | 32.0 / 29.6 / 57.1 / 9.6 / 41.9 | 9.9 / 10.4 / 15.6 / 8.5 / 13.2 |

- Unchanged on every gun line: `own_stow`, `stow_body`, `rest_body`, `rest_main`, the stow and rest trunk clearances (least 48.6 and 49.2) and the incoming figures.
- The least incoming main-orb clearance is 59.6.
- The least out `own_gun` per slot is unchanged (it is measured, not promised).
- After the fix the largest turn sits at `p_in = k_tube_in_end` (ms 50), the step where the medium slot's right tube lets go of the gun. That step shows the gun's own turn in 1 ms, not a moving end's.
- A moving end between two fixed ends turns at most pi over its shortest window, 50 ms: 3.6 deg per ms.
- Variant 2 (the same target over the last 25 ms) was rejected: its excess reaches 21.6 and 22.2 on the medium slots, over the 20 mm promise.

## Design

- One module, `//src/unbound/animation`, plus the docs that link the closed issues. No new file, no new dependency edge.
- `tube_switch.cpp`, `tubeCurves`, outgoing branch, right side: replace the line quoted above with
  `end = moving(rest, on(tubeKeyPose(state, aim, *gun_slot, keys.stow, motion)), shareOf(p_out, k_hand_back_end, 1.0));`

  `keys`, `on`, `moving` and `rest` are already in scope there. `tubeKeyPose(..., keys.stow, ...)` is the box `tubeStowPose` returns, and `outgoing->box` tends to it as `p_out -> 1`. So the end is continuous into the stowed state, and a reversed gun plays the same end path backward.
- Delete the `\todo ISSUE 26-11-23-09` line over `turnedDirection` (tube_switch.cpp:287). The function itself stays.
- `tube_switch.hpp`, `tubeCurves` Doxygen: rewrite the stow-path bullet and the speed paragraph as in the sketch below. Delete the three `\todo` lines 357, 417 and 418.
- `tube_layout.hpp`, `TubeClearance` Doxygen: add the two promises in the sketch. Keep the `\todo ISSUE 26-10-19-02` on `measureTubePaths`.
- Numbers:
  - **The turn bound, 6 degrees per 1 ms.** Engineering: the measured most is 4.6, at the release step on the heavy medium slot at pitch 60, so the margin is 1.4.
  - **The shape-step bound, the tube's own end step plus 20 mm.** The existing 20 mm, now per tube and step, at three pitches: measured most 15.6, margin 4.4.
  - Every other number is quoted from probe trunks-1, as measured and not promised.
- Threads, config, keys, wire and map: none. Presentation only. `tubeCurves` stays pure.

### Public API sketch

No signature changes. Changed Doxygen:

```cpp
/// \brief The tubes of `state` at `now`: (unchanged)
/// \pre as `tubeSwitchPoses`.
/// \detail (unchanged up to the stow-path bullet)
///   - on a stow path (the `outgoing` or `outgoing_other` pose of `tubeSwitchPoses`, `p_out` its
///     `p`): the left tube attached on `F(B)` from `k_hand_back_end` on, before that free, its end
///     moving linearly from its rest end to `F` of the left hand-over box over `[k_hand_back_end -
///     k_tube_in_end, k_hand_back_end]`; the right tube free, its end moving linearly from its rest
///     end to `R(S)` over `[k_hand_back_end, 1]`, `S` the gun's stow box (`tubeStowPose`, the box
///     it arrives in; not the live box `B`), its tangent turning from the rest tangent to
///     `S.forward` about `S.up`: it reaches for the grip the gun lands in instead of following
///     the gun's free rear face, and is on `R(S)` when the gun arrives.
///   So every moving end runs between two ends fixed to the chest: (keep the `attached` and
///   continuity sentences as they are). Promised on the shipped rows (asserted, every gun of every
///   slot of every suit, 1 ms samples of the suit's switch duration on both paths):
///   - end speed, at pitch 0: a tube end that is not attached at both of two consecutive samples
///     moves at most 20 mm between them (no exception; measured: the outgoing right end at most
///     2.3 mm). An end attached at both samples is not speed-bounded: it lies on its grip
///     (`tubeGraspPoint`), so it moves as the gun's grip edge does;
///   - tangent turn, at pitches -60, 0 and 60: the end tangent of a tube that is not attached at
///     both of two consecutive samples turns by at most 6 degrees between them (measured most
///     4.6, at the right tube's release at `k_tube_in_end`), the end tangent being the unit
///     direction of `shape.bend_mm[3] - shape.bend_mm[2]`, or of `shape.leg_mm[3] -
///     shape.leg_mm[2]` where that is shorter than 1e-9 mm, or of `shape.leg_mm[3] -
///     shape.leg_mm[0]` where that is too;
///   - shape step, at pitches -60, 0 and 60: for each tube and each pair of consecutive samples,
///     the symmetric Hausdorff distance (from a vertex of either polyline to the other polyline)
///     between its polylines `tubeCurvePoint(curve, q / 32)`, `q = 0..32`, is at most that tube's
///     end move between the two samples plus 20 mm (measured most excess 15.6).
///   Measured only, not promised: the gun's free rear end on the outgoing left-hand leg (up to
///   about 24 mm per ms at pitch -60), and the end speed at pitches other than 0. The shape is
///   (keep the `tubeShapeBetween` sentence and the "Consequences, asserted" paragraph unchanged).
[[nodiscard]] std::vector<TubeCurve> tubeCurves(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now, BodyMotion const& motion = {},
                                                AgentPresentation const& presentation = {});
```

`TubeClearance` (tube_layout.hpp): append to the "Promised on the shipped rows" paragraph:

```cpp
///   `main_mm[i] >= 0` (measured least: 59.6 incoming, 56.4 outgoing); and with `extra` the rest
///   thruster trunks (`render::trunkObstacles(render::restThrusterTrunks(suit))`,
///   render/thruster_trunk.hpp): `extra_mm[i] >= 0`, `stow_extra_mm >= 0` and `rest_extra_mm >= 0`
///   (measured least: 38.6 incoming, 41.0 outgoing, 48.6 and 49.2).
```

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/animation/tube_switch.hpp` (Doxygen only) | `//src/unbound/animation:tube_switch` | 189 of 1641 |
| `src/unbound/animation/tube_layout.hpp` (Doxygen only) | `//src/unbound/animation:tube_layout` | 20 |
| `src/unbound/render/thruster_trunk_test.cc` (tester) | `//src/unbound/render:thruster_trunk_test` | 0 (`thruster_trunk` itself: 7) |

No shared header changes behaviour. Both header edits go into the same commit as the one-line rule change, so the tree rebuilds once.

Size:
- code: 3 files (tube_switch.cpp, tube_switch.hpp, tube_layout.hpp);
- docs: 3 issue files deleted, plus link removals in `docs/status/animation.md`, `docs/PLAYTEST.md` and `docs/issues/low-26-10-19-04-tube-switch-motion-reads.md`;
- 1 code module;
- about 30 coder turns.

### Derived data

None of these change:
- `k_tube_rows`, the tube search score (`tubeRowScore` reads gun paths only) and the gun paths;
- `measureTubePaths`' and `measureTubeRightArm`' figures;
- hold tables, snapshot version and kernel hash (presentation only).

These change:
- **The tube report's per-line `tubes ... out` figures** (`search --tubes --report`), as in the table above.
- **ISSUE 26-10-19-02, by the orchestrator after the merge** (that file stays open):
  - (b): the main-orb clause (light small out -13.0, medium small out -44.9, heavy small out -30.4) is cleared; tubes into other stowed guns out become medium medium -16.0 and heavy medium -18.0;
  - (f): the main-orb figures become +107.4 / +56.4 / +78.2 / +64.1 / +65.0.
- **`TubeClearance`'s new promises** are the relation tests this plan adds. Their margins are in the table.

## Acceptance criteria

1. In `tubeCurves` (tube_switch.cpp), the outgoing right tube's end on `[k_hand_back_end, 1]` is `moving(rest, on(tubeKeyPose(state, aim, *gun_slot, keys.stow, motion)), shareOf(p_out, k_hand_back_end, 1.0))`. That branch no longer reads `outgoing->box`.
2. The `tubeCurves` Doxygen carries the stow-path bullet and the three promises from the sketch. The words "except the right tube's end on the outgoing tube leg" are gone.
3. The `TubeClearance` Doxygen carries the `main_mm` and trunk promises from the sketch.
4. Neither `ISSUE 26-10-19-01`, `ISSUE 26-11-23-08` nor `ISSUE 26-11-23-09` appears anywhere in the tree, outside git history:
   - the three issue files are deleted;
   - the `docs/status/animation.md` clauses "outgoing tubes cross the trunks (ISSUE 26-11-23-08)" and "tangent turn bounded only at pitch 0 (ISSUE 26-11-23-09)" are removed;
   - the PLAYTEST "Known" clauses naming them are removed: P-ARM-05 "the outgoing right tube end chases the gun fast (26-10-19-01)"; P-ARM-63 the 26-11-23-08 and 26-10-19-01 clauses and "on the small slots the right tube passes the main thrusters reaching for the gun at the end of a stow"; P-ARM-65 "on a switch the tubes still cross the thruster trunks (ISSUE 26-11-23-08)";
   - 26-10-19-04 (f) no longer cites 26-10-19-01. Its sentence becomes "Pace the tube legs by their faster end and the lift with them.";
   - `python3 scripts/check_docs_refs.py --check` passes.
5. The tests in the test contract pass for every suit, every stow slot and every gun of `tubeSlotGuns`, at the pitches each one names. `tools/run_tests.sh` is green.

## Test contract

`tubeCurves` (tube_switch_test.cc; states as the existing matrix builds them: `tubeLayoutState`, an incoming switch from melee and an outgoing switch to melee, 1 ms samples of the suit's switch duration):
- **The outgoing right tube's end.** For every suit, slot and gun, at pitches -60, 0 and 60, and at `p_out` in `[k_hand_back_end, 1)`:
  - the own slot's right curve is not attached;
  - its end (`shape.bend_mm[3]`) equals `E0 + (R - E0) * (p_out - k_hand_back_end) / (1 - k_hand_back_end)` within 0.01 mm, where `E0` is that tube's end at `p_out = k_hand_back_end` and `R` is `tubeGraspPoint(tubeStowPose(state, aim, slot), gun, k_right, radius, tubeGraspRight(suit, stow slot, gun, radius))`;
  - at `p_out = k_hand_back_end` the end is its rest end, the same point the drawn state's free tube ends on (within 0.01 mm).

  Boundary: one 1 ms sample before the switch ends, the end lies within 20 mm of `R`. At the end, and in the stowed state after it, the curve is attached on `R` (within 1 mm, as the existing attach check).
- **End speed, pitch 0.** Every tube end not attached at both of two consecutive samples moves at most 20 mm, on both paths, every tube of the suit, with no exception. Drop `chasing_rear`.
- **Tangent turn, pitches -60, 0 and 60.** For every tube not attached at both of two consecutive samples, the angle between its end tangents (as the Doxygen defines them) is at most 6 degrees, on both paths.
- **Shape step, pitches -60, 0 and 60.** Per tube and per pair of consecutive samples, the Hausdorff distance between its 33-point polylines is at most that tube's end move plus 20 mm.
- **Reversal.** A switch back to the gun's slot at the outgoing share 0.8 (inside the tube leg) leaves the right tube's end continuous: the end 1 µs before and after the new stamp agree within 0.5 mm. From there the end moves back toward its rest end; it does not move toward the gun's rear face.

`measureTubeClearance`:
- tube_switch_test `TubeLayoutTest`: `main_mm[0] >= 0` and `main_mm[1] >= 0`, for every suit, slot and gun.
- thruster_trunk_test `TubeClearanceMeasuresTheTrunksAndLeavesTheOtherFields`: with the trunk spheres, `extra_mm[0]`, `extra_mm[1]`, `stow_extra_mm` and `rest_extra_mm` are all `>= 0`, for every suit, slot and gun.

Smoke: for each suit, take the layout state with a `chaingun_s` on the small slot and switch it to melee at pitch 0, sampling `tubeCurves` at 1 ms:
- the small slot's right tube is free over the whole tube leg and its end never moves more than 20 mm per sample;
- after the switch it is attached on its stow grip;
- `measureTubeClearance` of that layout with the trunk spheres has `extra_mm[1] >= 0` and `main_mm[1] >= 0`.

Do not test:
- the measured figures (2.3, 4.6, 15.6, 41.0, 56.4, …);
- the 50 ms window length;
- exact tangents or control points;
- body and other-stowed-gun clearances (measured, not promised);
- the end speed at pitches other than 0.

## Playtest steps

- P-ARM-68 The right tube re-grips at the stow:
  - Setup: `./play`, local match, `suit_model mesh`, each suit. The light has a chaingun S and switches 1 → 0 → 1. The medium and heavy have a chaingun S on the small carrier and a disc launcher M on the medium carrier, and switch 1 → 2 → 1. View in third person from behind and from the left side at about 2 m, in a recorded replay at 25 %. Also run `tools/scene_viewer/scenes/tubes_b_hand_back.sh` and look at its shots from 900 to 960.
  - What to watch: the last third of each put-away, from the left hip onto the pack.
  - Correct: the right tube stretches calmly out of the ridge flank toward the right end of the stow and meets the gun's rear face as the gun lands. No tube end crosses a thruster trunk or a main orb, and none whips across the back.
  - Wrong: a tube end through a trunk or an orb; a tube end jumping or flicking between frames; the right tube sweeping low across the lower back.
  - Over-corrected: the right tube stays at rest and snaps onto the gun at the end; or it waits at the empty grip long before the gun arrives.
  - Known: the swing into the stow itself still reads as a pop (ISSUE 26-10-19-04 (f)).

## Sequencing

1. **`animation: outgoing right tube reaches for its stow grip`.**
   - Change the line in `tubeCurves` (tube_switch.cpp).
   - Delete the `\todo ISSUE 26-11-23-09` over `turnedDirection`.
   - Rewrite the `tubeCurves` Doxygen and delete its three `\todo` lines (tube_switch.hpp).
   - Add the `TubeClearance` promises (tube_layout.hpp).
   - Build: `bazel build //...`. `bazel test //src/unbound/animation/... //src/unbound/render:thruster_trunk_test //src/unbound/app:hand_carry_test` stays green: the old `chasing_rear` skip only exempts an end that now passes anyway.
2. **`docs: tube trunk and turn issues closed`.**
   - Delete the three issue files.
   - Remove the clauses listed in acceptance criterion 4.
   - Run `python3 scripts/check_docs_refs.py --check`.

Step 1 touches only `src/unbound/animation/tube_switch.{hpp,cpp}` and `tube_layout.hpp`. It can run in parallel with `PLAN-backside-finish` (render only) and with `PLAN-backside-slide-rows`, as long as neither edits those files. It cannot run in parallel with 9d, which edits `tube_switch.cpp`.

## Open questions

None.

## Out of scope / follow-ups

- 9d `backside-handover-overlap` is next in the umbrella. Its first item: the heavy's large arm raises its hanging gun during a tube switch.
- The end-speed promise at pitches -60 and 60: the probe measured the turn and the shape step there, but not the speed of the ends held at one sample. Promising it would need a measurement first.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (signatures unchanged; preconditions unchanged).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (probe trunks-1 WORST and P lines; 3.6 deg = 180 deg / 50 ms).
- [x] Every "Current state" claim is cited from code read for this plan (tube_switch.cpp `tubeCurves`, `moving`, `turnedDirection`; tube_layout.hpp/.cpp `measureTubeClearance`; the tests named).
- [x] The premise carries a probe result with passed sanity lines (`generated/probe/trunks-1/`, BASE d6e568e); derived data listed.
- [x] P-ARM-68 is free; the three issue IDs exist; scene shots are the existing script's (multiples of 10 ms); no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; header edits are Doxygen only and share the one code step; well under the size limit.
- [x] Simulation invariants hold (presentation only, pure).
- [x] Acceptance criteria and the test contract cover every "In" line.
- [x] Open questions empty.
