# PLAN-backside-tube-roots: aux-arm roots fixed in the ridge, every gun gripped at the root's height

Status: ready (after `PLAN-backside-trunk-height` merges)
Pair: normal (two modules, a table and a grip rule; every number and Doxygen sentence is written below, but the grip rule and the doc contracts span three headers)
Backlog source: docs/backlog/final-backside-redesign.md (series step 5 of 9): "the aux arms should thus easily fit below the stowed guns, pointing outward from the ridge flat on the back, curving (u shaped) to grab the guns (this change recently landed, but the roots of the aux guns will have to be adjusted). The roots are vertically centered for the widest guns in the slots."; "all thruster, utility and aux arm roots shall be embedded into the back ridge, nothing shall float."
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,in pairs of two, orthogonal to spine. from bottom to top growing in size. when weapon is inactive they hold it on the armors back, reload with help of the smaller arms (...)". No deviation or under-playtest file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Each tube pair (the aux arms that carry the stowed guns) gets one fixed root per slot, embedded in the spine ridge, lying between the back and the guns. Today `tubeArmFor` lifts the root to each stowed gun's own centre, so the roots jump with the loadout and stand beside the ridge. A fixed root at the widest gun's centre would make the tubes clip 2 to 18 mm into every shorter gun (probe tube-roots-3). So the developer decided the following, and every stowed tube is now a flat U (bend at least 0.980 pi) clear of its gun:
- the root sits as close to the widest gun's centre as the slimmest gun allows;
- every gun is gripped on its end face at the root's height.

## Scope

- In:
  - New `k_tube_rows` root rows (`base`, `rest_end`) by a stated rule.
  - `tubeArmFor` deleted; every caller uses `tubeArm`.
  - The grip moves on the end face to the root's height: new `tubeGraspRight`, a `right_offset` on `tubeGraspOffset`/`tubeGraspPoint`, and `tubeCurves` passing it.
  - The contracts and measured figures that follow: `tube_switch.hpp` bend bound, `tube_layout.hpp` `TubeClearance` figures.
- Out:
  - The thruster roots (`PLAN-backside-trunk-height` freezes them first).
  - The stow rule and the stow keys (`tubeStowKey`, `swing`, `hand_over`, `take_over`): unchanged, so the gun paths and the `k_tube_rows` gun-clearance figures (`tools/arm_layout --tubes --report`, measured on gun boxes, independent of the roots) do not change.
  - The wedge of air under the 13° tilted launchers (accepted by the developer).
  - ISSUE 26-11-23-08 (tubes through trunks on a switch) and ISSUE 26-10-19-02 (tube residuals): stay open.

## Current state

- `unbound/modelling/suit/tube_arms.hpp` (target `//unbound/modelling:tube_arms`):
  - `TubeArmGeometry` (`base`, `base_tangent`, `radius`, `base_flatten`, `rest_end`); its `base` doc says "the root on the spine ridge's flank at the row's height (the stowed vertical centre of the slot's slimmest tube gun; on the heavy small row above it, see `k_tube_rows`)".
  - `k_tube_rows` `\detail`, lines 127-135: "`base.up` the stowed centre of `grenade_launcher_s` (...) on the light and medium small rows and on both medium rows, and 1280 mm on the heavy small row (...); small slots: `base.right` the smallest multiple of 5 at or past `spineRidgeHalfWidthMm` at `base.up`, `base.forward` the drawn back (...) less `radius + k_stow_gap`; medium slots: `base.forward = backpack_rear + radius` (...) and `base.right` the smallest multiple of 5 at or past the spine ridge's surface at that depth and height."
  - Rows (right tube `base` / `rest_end.right`, radius): light small (40, -114, 1065) / 100, r14; medium small (50, -140, 1186) / 130, r16; medium medium (50, -153, 1505) / 219, r16; heavy small (60, -176, 1280) / 170, r18; heavy medium (45, -195, 1665) / 272, r18.
  - `tubeArmFor(suit, slot, side, stowed)` (around line 390): root and rest end at the stowed gun's centre (small rows: at least the row). Callers: `src/unbound/animation/tube_switch.cpp:637`, `tube_switch_test.cc:752, 799, 866`, `tube_arms_test.cc:117-201` (`TubeArmForTest`).
  - `tubeGraspOffset(type, side, radius)` (line 493): `(0, ∓h.forward, h.up - radius)`. Callers: `tube_switch.cpp:581`, `tube_switch_test.cc:690`, `tube_arms_test.cc:668-683`.
- `src/unbound/animation/tube_switch.hpp`:
  - `tubeGraspPoint(box, type, side, radius)` (line 318);
  - `tubeCurves` `\detail`: "`G = tubeArmFor(suit, slot, side, w)`", "`R(B)`/`F(B)` the right/left tube's grip on it (`tubeGraspPoint(B, w, side, G.radius)`: the rear/muzzle face at the vertical centre, the tube's rim flush with the top face)", "stowed (both attached) every slot's `bend_rad` in [0.975 pi, pi] (untilted guns keep `pi` on the medium slots)".
- `src/unbound/animation/tube_layout.hpp` `TubeClearance` `\detail`: measured figures (own_stow least 3.8, shape excess 6.4, stow_body 12.9, rest_body 11.2, rest_main 56.4). They predate the 13° stow shingle and are stale: today's values are own_stow least 3.48 (light small `shuriken_launcher_s`), rest_body 11.08, rest_main 56.36 (probe tube-roots-2, BASE 330824c).
- The ridge (`src/unbound/render/pack_ridge.hpp`, landed): rear on the stow plane down to the stow floor. Today's small-row roots stand beside it (`spineRidgeOutsideMm` at the root centre +31.6 / +42.2 / +52.1, probe backside-ridge-1).
- `docs/issues/low-26-11-23-08-*`, `low-26-10-19-02-*`: touched, stay open.

## Design

Modules: `unbound/modelling` (`tube_arms.hpp`) and `src/unbound/animation` (`tube_switch.{hpp,cpp}`, `tube_layout.hpp` doc). No new dependency edge. Presentation only.

### The root rule

For each suit and slot, with `G` the slot's guns (`tubeSlotGuns(suit, slot)`, animation/tube_layout.hpp), `H_min` and `H_max` the smallest and largest `stowHalfHeight` over `G`, `r` the tube radius and `g = k_stow_gap`:
- the guns share one edge `E`: on `k_small` their lowest corner `F + g` (`F = stow_floor_up`); on `k_medium` their highest corner `min(L.backpack_top - g, arm.root.up - arm.segment_radius - k_stow_arm_root_gap)` (the stow rule of `tubeStowKey`);
- `base.up = E + 2 H_min - r - g` on `k_small`, `E - 2 H_min + r + g` on `k_medium`. Every gun's end face then spans the root's height with the tube's ball and `g` to spare. That is the height nearest the widest gun's centre (`E ± H_max`) every gun allows;
- `base.forward = max(-(torsoHalfForwardAt(p, base.up) + inflation / 2) - r - g, L.backpack_rear + r)`: 5 mm behind the drawn back, but the tube's rear surface never nearer than `g` to the stows' front plane (`L.backpack_rear - g`);
- `base.right`: the largest multiple of 5 at or below `x_s - r`, where `x_s` is the outermost `right` at which `spineRidgeOutsideMm(suit, ·, base.forward, base.up)` (inset 0, render/pack_ridge.hpp) is negative, searched in 0.25 mm steps. So the root's centre lies inside the ridge, one radius in from its flank;
- `rest_end`: the existing rule (`TubeArmGeometry`'s), at the new `base`.

Rows (probe tube-roots-4, BASE 9213af8, ROWS2 and FINAL lines):

| row | `H_min` / `H_max` | `E` | `base` | `rest_end.right` | root less widest centre | `spineRidgeOutsideMm` at the root |
|---|---|---|---|---|---|---|
| light small, r14 | 50 / 107 | 1015 | (15, -116, 1096) | 110 | -26 | -8.8 |
| medium small, r16 | 50 / 107 | 1136 | (15, -142, 1215) | 140 | -28 | -12.1 |
| medium medium, r16 | 50 / 136 | 1555 | (30, -153, 1476) | 219 | +57 | -8.8 |
| heavy small, r18 | 50 / 107 | 1216 | (25, -177, 1293) | 175 | -30 | -12.5 |
| heavy medium, r18 | 50 / 136 | 1715 | (35, -195, 1638) | 272 | +59 | -9.3 |

`rest_end.forward = base.forward`, `rest_end.up = base.up` on every row (the existing rule). Check: light small `1015 + 100 - 14 - 5 = 1096`, medium medium `1555 - 100 + 16 + 5 = 1476`, heavy medium `1715 - 100 + 18 + 5 = 1638`. The widest gun is `disc_launcher_s` (small slots) or `disc_launcher_m` (medium slots); the slimmest is `grenade_launcher_s` (`H_min` 50).

### The grip rule

`tubeGraspRight(suit, slot, type, radius)`: the gun-frame `right` offset that puts the stowed grip at the root's height. With `A = tubeStowKey(suit, slot, type)`, `h = weaponFoldedHalfExtents(type)`, `u_z = A.up.up / 1000` and `r_z` the `up` component of `cross(A.forward, A.up)` (per-mille inputs, `/ 10^6`): `ρ = (base.up - A.anchor.up - (h.up - radius) u_z) / r_z`, clamped to `[-(h.right - radius), h.right - radius]`, rounded half away from zero to whole mm. Untilted guns have `r_z = -1`, `u_z = 0`; tilted ones `r_z = -0.974`, `u_z = -0.225`. The grip then lies on the end face (rear face for the right tube, muzzle face for the left; the root height is the same on both sides) at `right = ρ`, `up = h.up - radius`, `forward = ∓h.forward`. Because `ρ` is constant in the gun's frame, the attached tube end follows the gun along its paths exactly as before, only `ρ` off the face centre. Measured (probe tube-roots-4 GRASP lines): `ρ` from -61 to 30 against limits 32 to 119, so no gun is clamped (tightest: heavy medium `grenade_launcher_s`, 27 of 32), and every stowed grip lies within 0.4 mm of the root's height.

The probe's `tubeGraspRight` and the `right_offset` plumbing (`generated/probe/tube-roots-4/probe.patch`) are the implementation to copy, except that the plan deletes `tubeArmFor` instead of stubbing it, and leaves the probe tests out.

### Public API sketch

`unbound/modelling/suit/tube_arms.hpp`:

`TubeArmGeometry` `\detail`, first sentence becomes: "`base` is the root inside the spine ridge at the slot's root height (`k_tube_rows`), `base_tangent` the direction it leaves in (straight out to its side), (...)" (the rest unchanged).

`k_tube_rows` `\detail`: the text from "`base.up` the stowed centre of `grenade_launcher_s`" through "past the spine ridge's surface at that depth and height." is replaced by:

```cpp
///   `base.up` the slot's root height: with `H_min` the smallest `stowHalfHeight` over the
///   slot's tube guns (`tubeSlotGuns`, animation/tube_layout.hpp) and `E` their common stow edge
///   (`k_small`: the lowest corner `stow_floor_up + k_stow_gap`; `k_medium`: the highest corner of
///   `tubeStowKey`'s rule), `E + 2 H_min - radius - k_stow_gap` on `k_small` and `E - 2 H_min +
///   radius + k_stow_gap` on `k_medium`, so every tube gun's end face spans the root's height with
///   the tube's ball and `k_stow_gap` to spare, as near the widest gun's stowed centre as that
///   allows (26 to 30 mm below it on the small rows, 57 and 59 mm above it on the medium rows);
///   `base.forward = max(-(torsoHalfForwardAt(p, base.up) + inflation / 2) - radius -
///   k_stow_gap, backpack_rear + radius)` (5 mm behind the drawn back, the tube's rear surface at
///   least `k_stow_gap` in front of the stows' front plane); `base.right` the largest multiple of
///   5 at or below `x_s - radius`, `x_s` the outermost `right` (0.25 mm steps) at which the spine
///   ridge (`spineRidgeOutsideMm`, inset 0, render/pack_ridge.hpp) is inside on the line
///   `(·, base.forward, base.up)`: the root's centre lies inside the ridge, one radius in from its
///   flank. The tubes grip every gun at the root's height (`tubeGraspRight`), so a stowed tube is
///   a flat U on every gun.
```

`k_tube_rows` values: the five `right_tube` rows of the table above (`base` and `rest_end`; nothing else changes).

Delete `tubeArmFor` and its Doxygen.

```cpp
/// \brief Where a tube of `radius` on `side` grips `type`, weapon frame (right, forward, up)
///   about the folded envelope's centre: on the end face, `right_offset` along the gun's right
///   axis, the ball's rim flush with the top face: `(right_offset, -h.forward, h.up - radius)` for
///   `k_right` (the rear face), `(right_offset, h.forward, h.up - radius)` for `k_left` (the
///   muzzle face), `h = weaponFoldedHalfExtents(type)`. With `right_offset` 0 the grip is at the
///   face's vertical centre. Pure.
[[nodiscard]] constexpr FrameOffsetMm tubeGraspOffset(weapon::WeaponType type, TubeSide side,
                                                      MilliMeterI32 radius,
                                                      MilliMeterI32 right_offset = 0 * mm);

/// \brief The `right_offset` (weapon frame, whole mm) at which the tubes of `suit`'s `slot` grip a
///   stowed `type`, so the grip lies at the slot's root height: `ρ = (R - A.anchor.up - (h.up -
///   radius) u_z) / r_z` with `R = tubeArm(suit, slot, k_right)->base.up`, `A =
///   *tubeStowKey(suit, slot, type)`, `h = weaponFoldedHalfExtents(type)`, `u_z = A.up.up /
///   1000`, `r_z = (A.forward.right A.up.forward - A.forward.forward A.up.right) / 10^6` (the
///   `up` component of the gun's right axis `cross(forward, up)`), clamped to `[-(h.right -
///   radius), h.right - radius]` (the ball stays on the face), rounded half away from zero. 0 for
///   `k_none` and where the suit has no such slot (`tubeArm` nullopt). The same offset serves the
///   left tube (the muzzle face; the left root has the same height). Consequence on the shipped
///   rows, asserted: for every gun of `tubeSlotGuns(suit, slot)` the offset is unclamped (`|ρ| <
///   h.right - radius`) and the stowed grip's height `A.anchor.up + ρ r_z + (h.up - radius) u_z`
///   lies within 1 mm of `R` (measured within 0.4 mm). Pure.
/// \pre `suit` valid.
[[nodiscard]] constexpr MilliMeterI32 tubeGraspRight(suit::SuitType suit, StowSlot slot,
                                                     weapon::WeaponType type,
                                                     MilliMeterI32 radius);
```

`src/unbound/animation/tube_switch.hpp`:

```cpp
/// \brief The point of `box` (a box of `type`) a tube of `radius` on `side` grips:
///   `tubeGraspOffset(type, side, radius, right_offset)` in the box's frame about its centre
///   (`center + right * o.right + up * o.up + forward * o.forward`), folded extents as
///   `tubeAttachPoint`. Pure.
[[nodiscard]] Vec3<Length> tubeGraspPoint(WeaponBoxPose const& box, weapon::WeaponType type,
                                          TubeSide side, MilliMeterI32 radius,
                                          MilliMeterI32 right_offset = 0 * mm);
```

`tubeCurves` `\detail` edits:
- "`G = tubeArmFor(suit, slot, side, w)`" becomes "`G = tubeArm(suit, slot, side)`".
- "(`tubeGraspPoint(B, w, side, G.radius)`: the rear/muzzle face at the vertical centre, the tube's rim flush with the top face)" becomes "(`tubeGraspPoint(B, w, side, G.radius, tubeGraspRight(suit, slot, w, G.radius))`: on the rear/muzzle face at the slot's root height when stowed, the tube's rim flush with the top face)".
- "stowed (both attached) every slot's `bend_rad` in [0.975 pi, pi] (untilted guns keep `pi` on the medium slots)" becomes "stowed (both attached) every slot's `bend_rad` in [0.980 pi, pi] (measured least 0.9822 pi, heavy small `disc_launcher_s`)".

`tube_switch.cpp`: `tubeGraspPoint` passes `right_offset` on; `tubeCurves` calls `tubeArm(suit, stow_slot, side)` and, in its `on` lambda, `tubeGraspPoint(box, weapon, side, tube.radius, tubeGraspRight(suit, stow_slot, weapon, tube.radius))`.

`src/unbound/animation/tube_layout.hpp` `TubeClearance` `\detail`, the measured figures become: "(measured least: 3.82 on heavy small `shuriken_launcher_s`, at least 3.9 on every other suit and slot)", "(measured excess `shape_step_mm[i] - end_step_mm[i]` at most 3.0)", "(measured least: 15.95, 15.03 and 80.89)". The promises themselves do not change.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `unbound/modelling/suit/tube_arms.hpp` | `//unbound/modelling:tube_arms` | 179 |
| `src/unbound/animation/tube_switch.hpp` | `//src/unbound/animation:tube_switch` | 177 |
| `src/unbound/animation/tube_layout.hpp` (doc only) | `//src/unbound/animation:tube_layout` | 13 |

`tube_arms` and `tube_switch` are mid-tree (about 120 test targets depend on them; probe tube-roots-4 ran all of them: 118 targets, 10 to 40 minutes). They are not whole-tree headers. Size: 4 source files plus mechanical test-call updates (see Sequencing), 2 modules, about 40 coder turns.

### Derived data

- Tube clearance figures (probe tube-roots-4 phase C against today, probe tube-roots-2 phase A; light / medium small / medium medium / heavy small / heavy medium):
  - `own_stow` least (promise `>= 0`): today 3.48 / 3.66 / 3.62 / 3.75 / 3.90, after 3.93 / 4.06 / 3.93 / 3.82 / 3.91;
  - `stow_body`, `rest_body`, `rest_main`, `shape_minus_end`: all promises hold; leasts after 15.95, 15.03, 80.89, largest excess 3.0.
- Measured only (not promised), the tubes on the switch paths:
  - against the core body, least: today -9.1 / -1.2 / -21.4 / 0.0 / -29.0, after -15.0 / -8.8 / -27.5 / -5.2 / -32.5. The roots now start further in, beside the spine;
  - against the main orbs: today -22.2 / -44.8 / +69.2 / -53.7 / +56.0, after -18.9 / -43.1 / +78.2 / -53.9 / +65.0.
  - These are ISSUE 26-10-19-02's residuals; the issue stays open and the orchestrator refreshes its figures at merge.
- Stowed bends: least 0.9822 pi after (today 0.9788 pi).
- The thruster roots: unchanged (`PLAN-backside-trunk-height`).
- `k_tube_rows` gun-clearance figures, hold tables, arm layouts, kernel hash, snapshot: unchanged. No sim code includes `tube_arms.hpp`, and the stow keys do not change.
- Not measured: the drawn small-slot stubs against the thruster trunks at rest (ISSUE 26-11-23-08's rest figures). DEEP's ridge (rear inset 19 / 28 / 31 mm) is shallower than the plain one, so on DEEP the rear rim of each root shows behind the ridge (the art critic judges it).

## Acceptance criteria

- The five `right_tube` rows of `k_tube_rows` equal the table above; every other field of `k_tube_rows` is unchanged.
- `tubeArmFor` no longer exists (`grep -rn tubeArmFor src unbound tools tests` empty).
- For every suit, slot and gun of `tubeSlotGuns`:
  - `tubeGraspRight` is unclamped;
  - the stowed grip height is within 1 mm of the root height;
  - both stowed tubes have `bend_rad` in [0.980 pi, pi] (`tube_switch_test`);
  - every root ball lies within the gun's vertical extent (`tube_switch_test` `EveryRootBallLiesWithinItsStowedGunsHeight`, unchanged).
- `measureTubeClearance` promises hold on every suit, slot and gun (`tube_switch_test` `TubeLayoutTest`).
- Root rule asserted per row: `base.up` (animation test, from `tubeSlotGuns` and `tubeStowKey`), `base.forward` (modelling test, from landmarks), `base.right` and the root centre inside the plain ridge (`pack_ridge_test`).
- `tools/run_tests.sh` and the three gates pass.

## Test contract

Tester: `unbound/modelling/suit/tube_arms_test.cc`, `src/unbound/animation/tube_switch_test.cc`, `src/unbound/render/pack_ridge_test.cc`.

- `k_tube_rows` root rule, for every row:
  - `base.up` equals the rule with `H_min` and `E` taken from `tubeSlotGuns` and `tubeStowKey` (animation test);
  - `base.forward` equals the `max(...)` rule (modelling test; `torsoHalfForwardAt`, `bodyLandmarks`);
  - `base.right` is a multiple of 5 with `x_s - radius - 5 < base.right <= x_s - radius`, `x_s` found as the header says, and `spineRidgeOutsideMm(base) < 0` (render test; replaces `EveryTubeRootSitsBesideTheRidgeBehindTheDrawnBackOrAtTheStowedLeg`);
  - left mirrors right; `rest_end` as today's test.
- `tubeGraspOffset`:
  - `right == right_offset` for 0, a positive and a negative offset;
  - `forward` and `up` as before;
  - the default argument equals 0.
- `tubeGraspRight`:
  - `k_none` gives 0; the light's medium slot gives 0;
  - for every weapon type `|ρ| <= h.right - radius`;
  - for every gun of `tubeSlotGuns` unclamped and its grip height within 1 mm of the root (animation test);
  - a gun stowed below the root gets `ρ < 0` on an untilted gun, one above `ρ > 0` (untilted: the right axis points down).
- `tubeGraspPoint`: the box-frame composition with `right_offset` (translation and rotation of the box move it rigidly, as the existing test does with offset 0 and one non-zero offset).
- `tubeCurves`:
  - attached ends lie on `tubeGraspPoint(B, w, side, G.radius, tubeGraspRight(...))`. This replaces the face-centre expectation in `TubeSwitchMatrixTest.TubeEndsAreContinuousAndHoldTheGunAtItsAttachPoints` and `TubeCurvesTest.AStowedGunsTubesHoldItAtItsAttachPoints`;
  - stowed bend in [0.980 pi, pi]; roots and rest ends from `tubeArm`.
- Delete `TubeArmForTest` (the function is gone).
- Must not be tested: the literal row numbers beyond "equals the rule", the measured clearance figures, the bend's measured least.

Smoke: `//src/unbound/app:arm_layout_smoke_test` and `//tools/scene_viewer:tube_switch_scene_test` pass (they passed on the probe patch).

## Playtest steps

- P-ARM-65 `./play`, team CORE then DEEP then MERC, each suit, loadouts with a grenade launcher S, a chaingun and a disc launcher in the tube slots, third person from behind and from the side at 2 m, 1280x720 and 1920x1080, then switch through every gun. Correct: on each side the tubes leave the ridge flat on the back at one fixed height per slot whatever gun is stowed, and grip each gun's end face at that height in a flat U, with no tube through a stowed gun. Wrong: a root standing off the ridge, a root jumping when the loadout changes, a tube through its own gun, a twisted or kinked U. Over-corrected: the tubes buried in the back or the ridge for most of their length. Known: on DEEP the root's rear rim shows behind the shallower ridge; on a switch the tubes still cross the thruster trunks (ISSUE 26-11-23-08).

## Sequencing

Starts after `PLAN-backside-trunk-height` has merged. Without it, the main thruster roots move with the new small rows and four trunk tests fail (probe tube-roots-3).

1. `tube_arms.hpp`:
   - add `tubeGraspRight` after `tubeGraspOffset`, and `right_offset` (default 0) on `tubeGraspOffset`;
   - in `tube_switch.{hpp,cpp}`, `right_offset` (default 0) on `tubeGraspPoint`, passed through.
   Nothing calls the new offset yet; green.
2. `tube_arms.hpp`: the new rows and the root-rule Doxygen; delete `tubeArmFor`. Callers:
   - `tube_switch.cpp` uses `tubeArm` and passes `tubeGraspRight` in `tubeCurves`;
   - `tube_switch.hpp` `tubeCurves` Doxygen;
   - mechanical test-call updates so the tree compiles: delete `TubeArmForTest` in `tube_arms_test.cc` (lines 102-208: `expectEqualButHeight` and the five `TubeArmForTest` cases, up to the comment above `drawnTorsoHalfWidthMm`), and replace `*tubeArmFor(suit, X, Y, gun)` by `*tubeArm(suit, X, Y)` at `tube_switch_test.cc:752, 799, 866`.
   The tree builds. These tests then fail, and the tester updates them:
   - `tube_switch_test`'s attach-point cases;
   - `pack_ridge_test`'s tube-root case.
3. `tube_layout.hpp` measured figures. Green build.

Shares `render/pack_ridge_test.cc` with any plan touching the ridge's tests (`PLAN-backside-anvil`): do not run both at once.

## Out of scope / follow-ups

- `PLAN-backside-anvil`, `PLAN-backside-main-roots` (the main roots at the ridge's foot replace `k_ridge_root_up_mm` for the mains), `PLAN-backside-shoulder-waist-roots`, `PLAN-backside-thruster-fields`, `PLAN-backside-handover` (switch-path clearances, ISSUE 26-10-19-02 and 26-11-23-08).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source and was recomputed: root heights from `E`, `H_min`, `r`, `g`; rows from probe tube-roots-4's ROWS2 and FINAL lines, which reproduce the rule.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Probes, each with a passed sanity line:
  - `generated/probe/tube-roots-1/` (BASE 330824c): rows at the widest centre;
  - `-2/` and `-3/` (BASE 330824c): the clip at the widest centre, and the stale `TubeClearance` doc found;
  - `-4/` (BASE 9213af8): this rule. Phase A reproduced round 3, so the sanity line passed; fixes none; 118 tests, failures only in the cases this plan's test contract replaces, plus the lane test `PLAN-backside-trunk-height` replaces.
- [x] Playtest ID P-ARM-65 is the next free; issues 26-11-23-08 and 26-10-19-02 exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; fits the size limit (4 source files, 2 modules).
- [x] Simulation invariants hold (presentation only; no sim code includes `tube_arms.hpp`).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
