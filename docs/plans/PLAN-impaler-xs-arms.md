# PLAN-impaler-xs-arms: the wrist crossbows' bar 50 % longer

Status: ready
Pair: low (one constant, one test demotion, four regenerated residual entries; every number measured by probe)
Backlog source: none (developer request in the planning session of 2026-11-30); ISSUE 26-11-04-04 item (a) ("the developer asked for 13 cm half-limbs")
Concept sources: guidance/unbound - weapons - public summary.csv row ",wrist crossbow,\"arrow projectile, singleshot\"," (no geometry in the row; the length is the developer's call)
Owner of the plan: planner + developer.

Names: this plan uses the names at `ac23b32` (`k_wrist_crossbow`, `k_wrist_crossbow_limb_half_span`, ...). If `PLAN-weapon-rename-imploder.md` lands first, read every name through its mapping rules (`k_impaler_xs`, `k_impaler_xs_limb_half_span`, `k_imploder_xs`, ...). Nothing else changes.

## Goal

The wrist crossbow and its ex-tip variant get a bar that reads as a crossbow: each half-limb grows from 88 mm to 132 mm, hinge to tip (+50 %, developer). The 88 mm cap came from the first-person view-ray rule on the light suit. The developer decided the crossbows join the impalers as "measured, not promised" on that rule, so the bar may cross the screen centre at some pitches.

## Scope

- In: `detail::k_wrist_crossbow_limb_half_span` 44 -> 66 mm (each half-limb spans `2 * half_span` = 132 mm); both wrist crossbows demoted from the held-gun view-ray check in `look_pitch_view_test`; the four stale `k_hold_cover_residuals` entries regenerated and two removed.
- Out: hold rows, steady/support intervals, the impalers S/M/L, the folded look (the folded bar stays on the spine, see Current state), ISSUE 26-11-04-04 items (b) to (e).

## Current state

- `unbound/modelling/weapon/weapon_geometry.hpp`:
  - `detail::k_wrist_crossbow_limb_half_span = 44 * mm` (line 317), doc "each half-limb spans 88 mm from hinge to tip (developer)", linked `\todo ISSUE 26-11-04-04`.
  - `impalerLimbHalfSpan` returns it for one-bar types.
  - `wristCrossbowParts()` puts each half-limb box at `right = ±half_span` with half extent `half_span` (outer tip at `2 * half_span`), hinged at `forward = spine.forward * 3 / 5`.
  - `weaponBoxHalfExtents` for one-bar types: `right = max(spine.right, 2 * half_span)`, today 88 mm, after the change 132 mm.
  - `static_assert(foldedLimbsStayOnTheSpine(k_wrist_crossbow_parts, ...))` requires `f - 2s >= -spine.forward`; it still compiles at 66 (probe below).
- `src/unbound/animation/look_pitch_view_test.cc`: `demotedGun` (line 157) lists `k_impaler_s`, `k_impaler_m`, `k_impaler_ex_s`, `k_impaler_ex_m` as "measured, not promised" for the A6 held-gun box check. The file's header comment says so ("the impalers in the ray").
- `unbound/modelling/suit/hold_table.hpp` `k_hold_cover_residuals` (413 entries) holds, for the wrist crossbows: medium side -65 cover 0.309 (both types), heavy side -89 gun 0.000 and -85 gun 0.003 (both types).
- ISSUE 26-11-04-04 (a) names the 44 mm cap and the view-ray rule.

Probe `impaler-xs-arms-1` (`generated/probe/impaler-xs-arms-1/`, BASE `ac23b32`, no fixes, sanity passed: the unchanged tree's side-class report has hard 0 on every suit). With half span 66 and both crossbows in `demotedGun`:
- The side-class hold report is still hard 0 on every suit. Side `row`/`key` lines are unchanged except `key heavy side -89` cover 0.204 -> 0.205.
- Residual changes, for both crossbow types: medium -65 cover 0.309 -> 0.310; heavy -89 gun 0.000 -> 0.001; heavy -85 gun residual gone (share now at or above the floor). The table goes 413 -> 411 entries.
- `bazel test //...`: 876 of 877 pass. Only `//tools/arm_layout:hold_search_test` fails, and only on those residuals (lines 401, 422, 423). `look_pitch_view_test`, `weapon_geometry_test`, the kernel identity test, `weapon_clearance_test` and `held_arm_model` tests pass.

## Design

- `weapon_geometry.hpp`: `k_wrist_crossbow_limb_half_span = 66 * mm`; doc: "each half-limb spans 132 mm from hinge to tip (developer)". The ISSUE 26-11-04-04 link stays, because items (b) to (e) remain open.
- `look_pitch_view_test.cc`: `demotedGun` gains `k_wrist_crossbow` and `k_wrist_crossbow_ex`. The header comment's demoted list reads "the impalers and the wrist crossbows in the ray".
- `hold_table.hpp` `k_hold_cover_residuals`: regenerate the entries from `bazel run //tools/arm_layout:search -- --hold --report` (its `residual` C++ lines, in its order). Expected diff, exactly:
  - medium `k_side_arm` `k_wrist_crossbow` and `k_wrist_crossbow_ex` at -65: `.value = 0.310`;
  - heavy `k_side_arm` both crossbows at -89: `.value = 0.001`;
  - heavy `k_side_arm` both crossbows at -85: entries removed;
  - array size 413 -> 411.
  
  If the report prints any other change, stop and report it; the plan does not cover it.
- Kernel hash: unchanged (the kernel identity test passed in the probe).
- The rest of the code reads the half span through `impalerLimbHalfSpan` and the parts. No other edit.

### Public API sketch

No signature changes. Changed documented values:

```cpp
/// \brief A wrist crossbow half-limb's half span: each half-limb spans 132 mm from hinge to tip
///   (developer).
/// \todo ISSUE 26-11-04-04 Side-arm look leftovers after the 23 cm side arms
inline constexpr MilliMeterI32 k_wrist_crossbow_limb_half_span = 66 * mm;
```

The contract the tester relies on is the existing documentation: `weaponBoxHalfExtents(k_wrist_crossbow).right == max(spine.right, 2 * impalerLimbHalfSpan(k_wrist_crossbow))`, the folded limbs stay on the spine, and `impalerLimbHalfSpan` of a one-bar type equals the constant.

### Blast radius

- `//unbound/modelling:weapon`: 647 dependents. `//unbound/modelling:hold_table`: 549. Both edits are data-only and API-stable, and they go in one commit.
- 3 files, 2 modules (modelling, animation test), about 10 coder turns plus one full test run.

### Derived data

- `k_hold_cover_residuals`: regenerated (above).
- Hold rows, steady intervals, kernel hash, snapshot version: unchanged (probe).
- Every test that compares against the half span reads the constant (`weapon_geometry_test` passed unchanged).

## Acceptance criteria

1. `k_wrist_crossbow_limb_half_span == 66 * mm`, so `weaponBoxHalfExtents(k_wrist_crossbow).right` and `(k_wrist_crossbow_ex).right` are 132 mm, which is 1.5 times the value at `ac23b32` (88 mm).
2. `demotedGun` returns true for both wrist crossbows, and the file's header comment names them.
3. `k_hold_cover_residuals` differs from `ac23b32` exactly as listed in Design (4 values changed, 4 entries removed, size 411).
4. `tools/run_tests.sh` and the merge-gate scripts pass.

## Test contract

- Existing relation tests carry the change (`weapon_geometry_test`: envelope equals twice the half span, folded limbs on the spine; `hold_search_test`: residual table equals the report). No new test pins 66 or 132.
- Do not test the constant's literal value.

## Playtest steps

- P-WPN-90 Long crossbow bar: `./play --host` on `drop`, light, medium and heavy suits, loadout with the wrist crossbow (and once the ex-tip one).
  - (1) First person at eye level, 36 degrees down and 72 degrees down: the open bar reaches far out to both sides. At the light's -36 and -72 the left tip may touch the crosshair area (accepted).
  - (2) A bot holding it, from 5 m: it reads as a crossbow, not a pistol.
  - (3) Switch to and from it: the folded bar stays along the gun and never sticks out.
  - Wrong: the bar the old length; the bar sticking through the forearm while folded.
  - Over-corrected: the bar hides the target at level aim.

## Sequencing

1. One commit: the constant, `demotedGun` and its comment, the regenerated residuals; then `tools/run_tests.sh`.

Conflicts: `PLAN-weapon-rename-imploder.md` (same files; run one after the other) and the side-arm elbow plan (`hold_table.hpp` residuals and side-arm rows; run one after the other, and the second regenerates the residuals on the tree it finds).

## Open questions

None.

## Ready checklist (planner)

- [x] API: no new function; changed value documented.
- [x] Numbers: 44 -> 66 (+50 %, developer); envelope 88 -> 132 recomputed from `2 * half_span`.
- [x] Current state cited from code and probe `impaler-xs-arms-1` (BASE `ac23b32`, sanity passed, no fixes).
- [x] Geometry premise probed; derived data listed.
- [x] P-WPN-90 free; ISSUE 26-11-04-04 exists.
- [x] No new dependency edge.
- [x] Blast radius filled in.
- [x] Simulation invariants: kernel identity unchanged (probe).
- [x] Criteria cover the scope.
- [x] Open questions empty.
