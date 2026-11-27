# PLAN-handover-large-hang: both heavy weapon arms idle straight back, clear of the tube switches

Status: ready
Pair: normal
Backlog source: docs/backlog/final-backside-redesign.md (series step 9): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons". Developer, planner session 2026-11-27: "there is plenty of time for the utility/large weapon arms to react".
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)". No `guidance/deviation-*.md` or `under-playtest-*.md` touches it.
Owner of the plan: planner + developer. Umbrella: `PLAN-backside-handover.md` (9e, third plan).

## Goal

On the heavy, every tube gun's switch path passes through the gun hanging on the large arm (up to 89 mm) and through the arm-slot gun hanging on the utility arm (up to 91 mm, never measured so far). Both arms' second segment also runs down through the tube stows (198 `armHangViolations` entries). On the heavy, both weapon arms now hang with segment 2 straight back instead of straight down. That clears every heavy tube path except the utility arm's impaler S and EX S, which keep a 15 mm residual. It also clears the heavy's hang rule entirely, so the switch reads as clean on the suit the series has carried a known clash on.

## Decided with the developer (2026-11-27)

- Both heavy weapon arms share the new hang. The heavy row's `arm_hang` becomes 90/90 (`rear_drop` stays 730 mm). There is no separate large-arm hang field. The light's and medium's hang stays 90/180.
- Bent hangs that keep the arm inside its soft reach were measured and rejected (probe large-hang-2). Every one of them cuts the heavy's medium-slot tube paths by 16 to 46 mm.
- Swinging the arm back on every tube switch was rejected earlier: on the draw the large gun is in the tube gun's way from 1 ms after the switch start (probe pivot-3).
- The light's and medium's utility arm-slot guns also clash with the tube paths (up to -88 mm, below). They are not fixed here: the new measure records them, and the orchestrator files an issue.

## Scope

- In:
  - The heavy row's `arm_hang` goes to `{90 deg, 90 deg, 730 mm}`, and the docs that state the hang shape follow.
  - New measure `measureTubeArmGun`: a tube gun's switch paths against the utility arm's hanging arm-slot gun.
  - Two new promises on the heavy:
    - its tube paths clear the stowed and large guns (`stowed_gun_mm >= 0`);
    - they clear every arm-slot gun, except the recorded impaler S/EX S medium-slot deviation.
  - A third promise: the heavy's hang has no violation at any pitch.
  - The 15 mm medium-stow residual and the large-gun tube deviation are removed from code and docs.
  - Scene headers that describe the old hang or expect the clash are updated.
- Out (non-goals; follow-ups at the end):
  - The light's and medium's utility hang.
  - The ready via or `large_via_hint`.
  - The `hint_chord` growth on the heavy's draws, which is measured, not asserted.
  - `tools/arm_layout` (search and report).
  - ISSUE 26-11-17-12 (interrupted and overlapping switches, 9d2).
  - Tube-into-stow figures (ISSUE 26-10-19-02 (b)).

## Current state (HEAD 13b979a)

- `unbound/modelling/suit/suit_geometry.hpp`:
  - `ArmHang {segment1_back, segment2_back, rear_drop}` (line 45) is one per suit row, `ArmGeometry::hang`, set from `SuitGeometryInputs::arm_hang`. The rows (lines 401, 480, 559) are all `90/180`, with `rear_drop` 280 on the light and 730 on the medium and heavy.
  - Two doc sentences state "straight back, then straight down" for every row: `ArmGeometry` "Sources" (line 126) and `SuitGeometryInputs`/row docs (line 712).
  - `armHolds` checks the steps and ranges; 90/90 is inside them.
- `src/unbound/animation/arm_rig.hpp`: `armKeyframeDirections(k_weapon_idle, suit, side)` reads `arm.hang` for both sides, side -1 mirroring x, and every x is 0. `hangingWeaponPose` uses it for the claw-anchor effector. `arm_ready_pose.cpp`, `large_arm_pose.cpp` and `idleWeaponPose` (large rest) go through these.
- `src/unbound/animation/arm_layout.hpp/.cpp`: `ArmLayout::hang` is the model's copy; `hangOn` (cpp line 789) is the model's FK.
  - `armHangViolations` Doxygen (hpp lines 412-416) records the accepted residual: the heavy's side -1 guns 15 mm into the medium chaingun's medium stow.
  - `arm_layout_test.cc` `TheHeavysHangingLargeGunsMeetOnlyTheMediumStowAtTheListedDepth` (line 1214) asserts it.
- `unbound/modelling/suit/tube_arms.hpp` line 145-148 (`k_tube_rows` doc): "on the heavy that leaves every hanging large gun 15 mm into the medium chaingun's medium stow (accepted, asserted in arm_layout_test; ...)".
- `src/unbound/animation/tube_layout.hpp` `measureTubePaths` Doxygen (lines 150-177):
  - heavy small "stowed guns -69.7 (disc launcher S, out 116.5)", heavy medium "-88.9 (chaingun M, in 8.0)";
  - a deviation bullet for the large gun.
  - `stowed_gun_mm` counts only numbered slots on small, medium or large carriers. The arm slot (`InventorySlot::k_arm`) is never measured.
- `tube_layout.cpp` `measureTubePaths` (line 392) builds its samples inline: for every share of `tubeSampleShares`, the incoming and outgoing box folded by `foldedOn`, with the time `p * duration`. `boxBoxMm` (line 269) is the box distance on a `sample_mm` grid.
- The hang is presentation only: no physics, sync or kinematics code reads `arm.hang` (grep). The kernel hash is unaffected.
- Issues touched (the orchestrator owns their text):
  - 26-10-19-02 (a): the large-gun deviation sentence goes.
  - 26-09-15-06 (d): the heavy's 15 mm medium-stow overlap is cleared.
  - 26-10-18-10 and 26-09-29-11: unchanged, re-judge in playtest.
  - None is closed whole.

## Measured (probes large-hang-1 and large-hang-2, BASE 13b979a, `generated/probe/large-hang-{1,2}/`)

All sanity lines passed. Each probe reproduced the header figures -69.7 and -88.9, and the 198 hang entries. Round 2 reproduced round 1's 90/90 figures exactly. Heavy, mm, today's 90/180 against both arms at 90/90:

| Measure | 90/180 | 90/90 |
|---|---|---|
| `measureTubePaths` `stowed_gun_mm`, small slot (least) | -69.7 (disc launcher S, out 116.5) | 86.8 (chaingun S, out 138.0) |
| same, medium slot | -88.9 (chaingun M, in 8.0) | 8.0 (chaingun M, in 15.25) |
| arm-slot gun vs tube paths, small slot | -34.8 to -70.8 | 44.0 (railgun) to 204.5 |
| same, medium slot | -71.8 to -90.7 | 8.0; impaler S and EX S -15.0 (chaingun M, in 15.25) |
| `armHangViolations` (side +1 / -1) | 72 / 126 (arm_stow, gun_stow, arm_gun) | 0 / 0 |
| `idleTiltViolations` | 0 | 0 |
| `armReadyViolations` asserted-class entries (+1 / -1) | 393 / 540 | 208 / 352 |
| gun top (side +1 / -1); helmet top 2200 | 1800 / 1840 | 2000 / 2040 |
| arm root to effector (soft-reach limit 380) | 282.8 | 400.0 |

- Ready path: at 90/90 the arm starts the draw fully stretched.
  - `hint_chord` (hint within 20 deg of the chord) grows from 14 to 98 entries on side -1 and from 40 to 56 on side +1. It now occurs at every in-band pitch except -45 and -30.
  - `uneven` and `unreached` are on every in-band pitch for every candidate, bent or not, so they are not caused by the stretch.
  - Every other ready kind shrinks (side -1: arm_gun 90→0, arm_stow 126→0, gun_stow 126→0).
  - Row ready violations are logged, not asserted (`ArmReadyPromiseTest.RowsReadyViolationsAreLogged`). The elbow at the draw start is a playtest item (P-ARM-71).
- `rail_arm.hpp` `k_rail_arm_soft_reach_band` (0.05): beyond 380 mm the claws may come off the rail by at most 7.4 mm while the anchor is within full reach. This can happen only in the first samples of a draw.
- Light and medium arm-slot gun against the tube paths (utility hang unchanged), least per slot:
  - light small: 13.0 (chaingun S path, in 15.0) for every arm gun; impaler S and EX S -10.0 (out 135.0);
  - medium small: 18.0; impaler S and EX S -5.0 (out 135.0);
  - medium medium: -79.0 (chaingun M, in 15.25); impaler S and EX S -88.4 (chaingun M, in 13.5).
- Large-only (round 1 scratch tree, full `bazel test //...`) failed only `arm_rig_test` (two mirror tests that hold again when both sides share the row) and `arm_layout_test:659` (`OnTheHeavyARootMovedToTheCentreMakesTheTwoSidesGunsClash`, which needs both sides on one hang). The shared-hang tree had no full test run (see "Not established").
- Rejected bent hangs (round 2), heavy medium-slot `stowed_gun_mm`: 70/110 and 110/70 -16.1; 65/115 and 115/65 -29.5; 60/120 -45.6; 120/60 -45.6 (plus 88 hang entries); 80/120 -21.8; 75/125 -35.0.

## Design

- Modules: `modelling` (row value and docs), `animation` (docs, one new measure), and `tools/scene_viewer/scenes` (header comments). No new dependency edge, no new file.
- No API change to `ArmHang`, `ArmGeometry`, `ArmLayout` or any pose function. Both arms already read the row.
- Numbers:
  - heavy `arm_hang = {.segment1_back = 90 * deg, .segment2_back = 90 * deg, .rear_drop = 730 * mm}` (developer decision; probes large-hang-1 and -2);
  - light and medium unchanged.
- New measure in `tube_layout.hpp/.cpp`: `measureTubeArmGun`. `measureTubePaths` and the new function build their samples through one shared file-local helper in `tube_layout.cpp`, so both sample identically. `measureTubePaths`' results stay bit-identical. The arm-slot gun is not added to `stowed_gun_mm`: that measure feeds the tube key search, and its contract stays as it is.
- Doc edits (exact content; wording is the coder's):
  - `suit_geometry.hpp` line 126 and line 712: `hang` is straight back, then straight down (90/180) on the light and medium. On the heavy both segments point straight back (90/90), which takes both hanging guns off the tube stows and the tube switch paths (developer decision).
  - `tube_arms.hpp` line 145-148: drop "on the heavy that leaves every hanging large gun 15 mm into the medium chaingun's medium stow (accepted, asserted in arm_layout_test; any `stow_right` that clears it puts the medium stows into the right shoulder thruster's downward jet)". Keep "`stow_right` is 0 on every row".
  - `arm_layout.hpp` `armHangViolations`: replace the "Accepted residual" paragraph with "On the heavy's row the list is empty (asserted in arm_layout_test); the light's and medium's entries are measured and logged."
  - `tube_layout.hpp` `measureTubePaths`:
    - heavy small "stowed guns 86.8 (chaingun S, out 138.0)";
    - heavy medium "stowed guns 8.0 (chaingun M, in 15.25)";
    - delete the large-gun deviation bullet (keep the trunk bullet);
    - add "Promised on the heavy: `stowed_gun_mm >= 0` for every gun of `tubeSlotGuns` on both slots (asserted)".
  - Scene headers:
    - `rig_a_idle_heavy.sh` line 6 and `rig_d_large_heavy.sh` line 3: "the mortar hangs muzzle up from the short two-segment arm held straight back from the pack's top left".
    - `tubes_a_switch.sh` line 22: replace "Expected on the heavy: the switching gun passes through the hanging large gun." with "On the heavy the switching gun clears the hanging large gun."
    - `arm_e_railgun_back_idle.sh` already describes "then straight back" and stays.

### Public API sketch

```cpp
// src/unbound/animation/tube_layout.hpp

/// \brief A switching tube gun against the utility arm's hanging arm-slot gun: `gun_mm` the least
///   clearance (mm), `gun_ms` the switch time (ms) of that minimum, `gun_incoming` whether it was
///   on the incoming path.
struct TubeArmGunClearance {
    double gun_mm;
    double gun_ms;
    bool gun_incoming;
};

/// \brief The clearance of `layout`'s gun on the paths of `keys` from the gun `arm_gun` hanging
///   idle on the utility arm (side +1).
/// \detail The samples are exactly `measureTubePaths`' (same `layout`, `keys`): the incoming and
///   the outgoing path at every share of `tubeSampleShares(layout, keys)`, pitch 0, zero motion,
///   each the folded box about its rear-face centre; a sample's time is its share times the suit's
///   switch duration. The obstacle is `hangingWeaponPose(S, (0, 1, 0), +1, arm_gun)` with `S` =
///   `layout.state` with `arm_gun` in `InventorySlot::k_arm`, the melee slot current and no switch
///   (whatever `layout.state` holds in its arm slot is replaced). `gun_mm` is the least, over the
///   surface points of either box on a `sample_mm` grid, of the point's signed distance to the
///   other box, minus `k_tube_gun_inflation_mm` (as `stowed_gun_mm`); negative means the inflated
///   box meets the hanging gun. `gun_ms` and `gun_incoming` are those of the first sample in share
///   order that reaches the minimum. Measured on the shipped rows at `sample_mm` 15 with the table's keys
///   (`tubeSwitchKeys`), least per suit and slot over `tubeSlotGuns` and every gun the utility arm
///   carries (railgun, grapple and every small weapon), with the tube gun, path and ms:
///   - heavy small: 44.0 (railgun; chaingun S, out 135.0);
///   - heavy medium: 8.0 (chaingun M, in 15.25) for every arm gun but `k_impaler_s` and
///     `k_impaler_ex_s`, which reach -15.0 (chaingun M, in 15.25);
///   - light small: 13.0 (chaingun S, in 15.0); `k_impaler_s`, `k_impaler_ex_s` -10.0 (chaingun S,
///     out 135.0);
///   - medium small: 18.0 (chaingun S, in 15.0); `k_impaler_s`, `k_impaler_ex_s` -5.0 (out 135.0);
///   - medium medium: -79.0 (chaingun M, in 15.25); `k_impaler_s`, `k_impaler_ex_s` -88.4
///     (chaingun M, in 13.5).
///   Promised on the heavy (asserted): `gun_mm >= 0` on both slots for every arm gun except
///   `k_impaler_s` and `k_impaler_ex_s` on the medium slot, a recorded deviation of at most 15 mm.
///   The light and medium figures are measured, not promised. Pure, deterministic.
/// \pre as `measureTubePaths` (`sample_mm > 0`, `keys`' directions unit within 1/1000);
///   `weaponRail(arm_gun, k_arm)` engaged (as `hangingWeaponPose` side +1).
[[nodiscard]] TubeArmGunClearance measureTubeArmGun(TubeLayoutState const& layout,
                                                   TubeSwitchKeys const& keys, double sample_mm,
                                                   weapon::WeaponType arm_gun);
```

Changed contracts, no signature change:
- `measureTubePaths` gets the heavy promise `stowed_gun_mm >= 0` and new figures, as above.
- `armHangViolations` says the heavy's list is empty.
- `suitGeometry(k_heavy).arm.hang` is `{90 deg, 90 deg, 730 mm}`.

### Blast radius

| Header | Target | Dependents (`rdeps`, incl. itself) |
|---|---|---|
| `unbound/modelling/suit/suit_geometry.hpp` | `//unbound/modelling:suit` | 603 of 1640 |
| `unbound/modelling/suit/tube_arms.hpp` (comment) | `//unbound/modelling:tube_arms` | 190 (inside the 603) |
| `src/unbound/animation/arm_layout.hpp` (comment) | `//src/unbound/animation:arm_layout` | 88 |
| `src/unbound/animation/tube_layout.hpp` | `//src/unbound/animation:tube_layout` | 19 |

- `suit_geometry.hpp` is included by most of the tree. Its value edit and the `tube_arms.hpp` comment are step 1 alone, so the tree rebuilds once.
- Size: about 9 changed files, in 2 modules plus scene scripts:
  - `suit_geometry.hpp`, `tube_arms.hpp`, `arm_layout.hpp`, `tube_layout.hpp`, `tube_layout.cpp`;
  - 3 scene scripts;
  - retargeted tests in `suit_geometry_test.cc` and `arm_layout_test.cc`.
- About 50-80 coder turns.

### Derived data

- Hold tables: not read by the hang (grep of `hold_search`, `hold_table`). Unchanged.
- Ready via rows (`ArmReadyPath`) are unchanged. The ready model's logged counts change (heavy asserted-class 933 → 560), but nothing pins them.
- Layout search (`tools/arm_layout:search`) is unchanged; it reads the row as its base.
- Kernel hash, snapshot version, maps and STATUS's version block are unchanged (presentation only).
- Relation tests the new value must satisfy, with margins at 90/90:
  - `armHangViolations` heavy: 0 entries at every pitch;
  - `idleTiltViolations` heavy: 0;
  - `measureTubePaths` heavy `stowed_gun_mm`: least 8.0;
  - `measureTubeArmGun` heavy: least 8.0, impalers -15.0;
  - `measureTubeClearance` `gun_mm` heavy: -18.0 on both slots (tubes into the other tube stow, ISSUE 26-10-19-02 (b); the large-gun figures -76.2 / -69.2 are gone);
  - silhouette: the arm's top is 1850 + segment radius, against 2200;
  - `armRootRelationsHold`, `armHolds` steps: 90 is a multiple of 5 in [0, 180].

## Acceptance criteria

- `suitGeometry(k_heavy).arm.hang == ArmHang{90 * deg, 90 * deg, 730 * mm}`. The light and medium rows are unchanged (`suit_geometry.hpp`).
- `armHangViolations(suitArmLayout(k_heavy), k_heavy)` is empty, asserted in `arm_layout_test`. The 15 mm residual test and its doc paragraph are gone.
- For every gun of `tubeSlotGuns(k_heavy, s)` on both slots, `measureTubePaths(*tubeLayoutState(...), *tubeSwitchKeys(...), 15)` has `stowed_gun_mm >= 0`, asserted in `tube_layout_test`.
- `measureTubeArmGun` exists as sketched. On the heavy, for every tube gun on both slots and every gun of `armGunSet(k_heavy, +1)`, `gun_mm >= 0`, except `k_impaler_s` and `k_impaler_ex_s` on the medium slot, which are `>= -15.5`. Asserted.
- `measureTubePaths` returns the same values as before on every suit for an equal input (the shared sample helper changes nothing).
- No comment states the 15 mm medium-stow residual or the heavy's large-gun tube deviation: `grep -rn "15 mm into\|through the hanging large gun\|carrier at its hang" src unbound tools` is empty. `grep -n "down-back" tools/scene_viewer/scenes/rig_a_idle_heavy.sh tools/scene_viewer/scenes/rig_d_large_heavy.sh` is empty. The medium's `rig_c_railgun_medium.sh` keeps its "down-back".
- `kernel_identity_test` passes unchanged; `tools/run_tests.sh`, `unused_deps.py --check`, `dependency-graph.sh --check` and `check_docs_refs.py --check` are green.

## Test contract

`measureTubeArmGun(layout, keys, sample_mm, arm_gun)`:
- Classes:
  - suit: light, medium, heavy;
  - slot: small, and medium where the suit has it (`tubeLayoutState` engaged);
  - every tube gun of `tubeSlotGuns`;
  - `arm_gun` from `armGunSet(suit, +1)`: railgun, grapple (its own half extents) and small weapons.
- Properties to assert:
  - `gun_mm` is finite, and `0 <= gun_ms <=` the suit's switch duration in ms;
  - deterministic, with identical calls giving identical results;
  - the result does not depend on what `layout.state` holds in `InventorySlot::k_arm` (none, or another arm gun);
  - `measureTubePaths` on the same layout is unchanged whether or not the layout's arm slot holds a gun, because the arm slot is not in `stowed_gun_mm`.
- Promise (heavy only, `sample_mm` 15, table keys): `gun_mm >= 0` everywhere, except `k_impaler_s` and `k_impaler_ex_s` on the medium slot, which are `>= -15.5` (the recorded -15.0 plus 0.5 slack). Print every heavy, light and medium least as a `[measured]` line.
  - Run time: the heavy matrix is 18 tube guns × 8 arm guns. Probe round 1 did about 550 such calls in 330 s, so keep the light and medium to a logged pass or a subset if the target's timeout needs it.
- Precondition violations (undefined; not tested): `sample_mm <= 0`; an `arm_gun` without a `k_arm` rail.

`measureTubePaths` (changed promise): heavy, both slots, every gun of `tubeSlotGuns`, `stowed_gun_mm >= 0`.

`armHangViolations` (changed promise): `armHangViolations(suitArmLayout(k_heavy), k_heavy)` is empty.

The heavy row: tests may assert the documented shape (heavy both segments straight back, light and medium straight back then straight down; `suit_geometry_test` `EveryRowsHangIsStraightBackThenStraightDown` is retargeted to this). Do not pin `rear_drop` or any via.

Must not be tested:
- the measured figures as exact values (8.0, 44.0, 86.8, ...);
- ready-violation counts or kinds on the rows (logged only);
- gun tops.

Smoke scenario: heavy, medium tube slot, `chaingun_m`, arm gun `k_railgun`.
- `measureTubeArmGun(*tubeLayoutState(k_heavy, k_medium, k_chaingun_m), *tubeSwitchKeys(...), 15, k_railgun).gun_mm >= 0`.
- `measureTubePaths` on the same layout has `stowed_gun_mm >= 0`.
- `armHangViolations(suitArmLayout(k_heavy), k_heavy)` is empty.

## Playtest steps

P-ARM-71, heavy weapon arms held straight back:
- Scenes: run `tools/scene_viewer/scenes/rig_a_idle_heavy.sh`, `arm_layout_a_hang.sh` (heavy back, side and front at 1400), `rig_d_large_heavy.sh` (shots 250, 340, 370, 450) and `tubes_a_switch.sh` (heavy, body and mesh, 300 to 950).
- Game: `./play`, heavy with the default loadout plus an arm-slot railgun, third person from behind and the side.
  - Switch 1, 2, 1 at full speed (60 Hz) and in a replay at 25 %.
  - Then draw the mortar (4) from the shotgun and back, and draw the railgun (arm slot) and back.
- Correct:
  - at rest the mortar on the left and the railgun on the right stand muzzle up at the end of a level two-segment arm reaching straight back from the pack top, their tops below the helmet;
  - every tube gun leaves and enters its stow clear of both hanging guns;
  - the mortar's draw lifts off the straight arm and bends the elbow outward or upward in one smooth motion.
- Wrong:
  - a switching gun through a hanging gun;
  - the elbow flipping sides in the first 50 ms of a draw;
  - a visible gap between claws and gun at the draw start (allowed: at most 7 mm);
  - an arm through the helmet.
- Over-corrected: a hanging gun standing off the arm's end (not on its claws), or a gun top above the helmet. The intended pose puts the large gun's rear face about 0.9 m behind the feet and its top about 16 cm below the helmet's top.
- Known: the utility arm's impaler S or EX S touches the medium chaingun's path by up to 15 mm. The light's and medium's arm-slot guns still clash with their tube paths (issue to be filed).

## Sequencing

1. Modelling, one commit:
   - heavy row `arm_hang` 90/90/730;
   - doc sentences at `suit_geometry.hpp` lines 126 and 712;
   - the `tube_arms.hpp` comment;
   - retarget `suit_geometry_test` `EveryRowsHangIsStraightBackThenStraightDown` to the documented per-suit shape;
   - fix any other existing test the row change breaks, keeping its intent and listing it in the report.
   
   Builds alone; this is the 603-target rebuild.
2. Animation docs:
   - `arm_layout.hpp` `armHangViolations` paragraph;
   - delete `arm_layout_test` `TheHeavysHangingLargeGunsMeetOnlyTheMediumStowAtTheListedDepth` (vacuous now; list it under "Tests I rewrote or deleted");
   - `tube_layout.hpp` `measureTubePaths` figures, deviation and promise text.
3. `measureTubeArmGun`:
   - the struct and declaration in `tube_layout.hpp`;
   - in `tube_layout.cpp`, extract the sample builder of `measureTubePaths` into a file-local helper used by both, then implement the new function with `boxBoxMm` and `hangingWeaponPose` (already included). The `tube_layout` BUILD deps already contain `:arm_rig`.
4. Scene headers: `rig_a_idle_heavy.sh`, `rig_d_large_heavy.sh`, `tubes_a_switch.sh`.

Each step builds and leaves `tools/run_tests.sh` green. Steps 2-4 touch disjoint files after step 1. The plan does not touch `tube_switch.*`, `human_arm*`, `hand_*` or render, so it can run beside any plan outside `modelling/suit` and `animation/{arm_layout,tube_layout}`.

## Out of scope / follow-ups

- The light's and medium's arm-slot gun against the tube paths (light small down to -10.0, medium medium down to -88.4; figures in `measureTubeArmGun`). The orchestrator files an issue. A later plan picks a hang or a switch-time lift for the centred utility arm.
- The heavy utility arm's impaler S/EX S medium-slot deviation (-15.0).
- `hint_chord` on every in-band heavy draw from the stretched hang. It is logged; if P-ARM-71 shows an elbow flip, a follow-up re-searches `via_hint` / `large_via_hint` (ISSUE 26-10-06-05).
- `tools/arm_layout --tubes --report` does not print `measureTubeArmGun`. Add it when the tube search should score the arm-slot gun.
- 9d2 (ISSUE 26-11-17-12) is unchanged.

## Not established

- The full test suite was run on the large-only scratch tree (3 failures, explained above), not on the shared-hang tree. Tests that pin the heavy utility arm's hanging pose (carry probe, weapon clearance) may move. The coder finds them in step 1.
- The visual read of the stretched arm at the draw start (P-ARM-71).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
