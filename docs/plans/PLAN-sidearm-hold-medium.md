# PLAN-sidearm-hold-medium: the medium's side arm in the centred stance (SA-4b)

Status: ready
Pair: normal
Backlog source: docs/backlog/sidearm-improvements.md
Concept sources:
- guidance/unbound - armors - public summary.csv, row `side arm,is attached to right arm with some mechanic that can snap it into the right hand at any time`;
- guidance/unbound - weapons - public summary.csv, row `general,"... side arms are mounted to the right arm, always ready"`.
- No `guidance/deviation-*.md` or `under-playtest-*.md` touches them.

Runway: docs/plans/PLAN-RUNWAY-sidearms.md (piece SA-4b; decisions 22, 23, 25, 26, 27)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The draft: "primary hand is straighter, further forward to make the wrist angle smaller (currently, they would brake the wrist of the person firing a weapon...)".
SA-4 gave the light a centred two-handed side-arm stance under a wrist bound. This plan does the same for the medium.
- Today the medium holds its side arm folded, with the wrist bent 46 to 83 degrees ulnar.
- With the new rows, between -60 and +60 it bends at most 38 degrees ulnar and 41 degrees in flexion, the flexion maximum looking down at -60 where the bound is 45. At level aim it is about 28 ulnar and 0 flexion.
Two things make it possible:
- The side arm gets a visibility floor of its own (0.3 % of the first-person rays, decision 25). A centred pistol held at arm's length is a small target.
- Eight extreme airborne cases become a recorded deviation (decision 27).
The heavy keeps its rows (decision 26).

## Scope

- In:
  - `tools/arm_layout` hold search:
    - `k_hold_side_arm_gun_min` (0.003) and `holdGunMin(cls)`, used by every gun-share rule, the residual rule and the report;
    - `holdWristRuled` true for the medium.
  - `unbound/modelling/suit/hold_table.hpp`:
    - the medium's `k_side_arm` keys -60, -30, 0, +30 and +60 (below);
    - `k_hold_cover_residuals` regenerated;
    - the Doxygen sentences on the hand-moved keys, the grip-right floor and the gun floor.
  - `animation/held_arm_model`: `heldArmRecordedDeviation`, the predicate naming the 8 airborne cases, and the A4/A7 promise text that excepts them.
  - The kernel hash constant in `src/unbound/physics/kernel_identity_test.cc`.
- Out:
  - The heavy's side-arm rows and its wrist (decision 26; a follow-up).
  - The small and medium hand-held classes' wrists.
  - The steady intervals: the medium side-arm rows of `k_steady_pitch_intervals` come out unchanged from `search --suit medium --steady` (probes `sidearm-hold-14` and `-16`). Do not edit them.
  - `PLAN-left-elbow-ready.md` also regenerates `k_hold_cover_residuals`; do not run beside it.

## Current state

- **Rows.** `hold_table.hpp` `k_hold_curves[medium][k_side_arm]`, today (grip, barrel, elbow hint, mm and thousandths):
  - -89 (462, 395, -456), (0, 18, -1000), (1203, -125, 120)
  - -60 (162, 422, -308), (-8, 500, -866), (563, -164, -211)
  - -30 (142, 447, -151), (-4, 866, -500), (563, -145, -248)
  - 0 (142, 416, 22), (-5, 1000, 5), (563, -109, -274)
  - +30 (168, 366, 199), (-8, 864, 504), (563, -35, -293)
  - +60 (194, 245, 337), (-7, 496, 868), (563, 42, -292)
  - +89 (219, 2, 373), (0, 18, 1000), (563, 34, -307)
- **Hold search** (`tools/arm_layout/hold_search.hpp/.cpp`, after SA-4):
  - `k_hold_gun_min = 0.008` is used in `holdHardFailure`, `holdYieldKinds`, `holdFailureDepth`, `holdResidual` and `searchHold`'s residual term (`hold_search.cpp`), and in `printHoldReport` (`search_main.cpp`, the second `k_gun` entry of a sample).
  - `holdWristRuled(suit)` returns true for `k_light` only.
  - `holdGunBand` gives [-89, 30] for a hand-held class; `holdCoverStrict` gives [-30, 30].
- **Measured** (probe `sidearm-hold-11`, BASE `0cfb6cb`): today's medium rows under the wrist rule fail at 175 samples (deviation +46.5..+83.0, flexion -83..-61).
- **A4/A7.**
  - `held_arm_model.hpp` `heldArmReport`'s `\detail` promises no violation on the full set (held_arm_model_test A4) and no arm overlap on the driven states (body_no_clip_test A7). There is no exception mechanism.
  - `HeldArmCase` carries `driven` (`DrivenMotion`: `family`, `pitch_deg`, `label`), `carrier`, `weapon` and `laser`.
  - Airborne labels are `"airborne pitch <p> speed <s> mm/s dir <deg>"` (`drivenMotionSet` Doxygen).
- **Versions**: kernel hash `k_kernel_identity_hash` in `src/unbound/physics/kernel_identity_test.cc`, today `0xef993b0f32a3d353` (SA-4).
- The orchestrator's notes from SA-4's merge, both taken here:
  - `HoldSearchSmokeTest.TheLightSideArmRefinementKeepsTheGripRightFloorAndTheHardRules` asserts `hard_failures == 0` after a 0.7 s refinement, which `searchHold` does not promise.
  - The `k_hold_curves` `\detail` sentence "the search used its 2-degree aim-error slack to lower the wrist tier, which broke the barrel promise between keys" tells the history.

## Design

### The side-arm gun floor (decision 25)

`k_hold_side_arm_gun_min = 0.003` and `holdGunMin(cls)`: 0.003 for `k_side_arm`, `k_hold_gun_min` (0.008) for every other class. Every place that compares `m.cover.gun` with `k_hold_gun_min` compares it with `holdGunMin(cls)` instead (the six sites above).
Effect on the shipped data (probe `sidearm-hold-14`): side-arm gun residuals between 0.003 and 0.008 disappear. The heavy's side-arm residuals go 18 -> 13 without a row change.

### The rows

Searched in probes `sidearm-hold-6` (centred stance, smooth bend), `-11` (seeded under the new floor: hard 0) and `-12` (a grip and pole descent over keys -60..+60 against A4/A7), then hand-set:
- barrels of keys -60..+60 clamped to within 1.5 degrees of their key's aim, as the light's (the 2-degree barrel promise between keys);
- key -89 kept as today's. Probe `sidearm-hold-16`, 28 barrels tried: a sideways barrel part there moves the muzzle more than 30 mm per degree near -88 (`HoldContinuityTest`); a zero one with the searched grip puts the right arm out of its limits at -89; only today's key keeps both;
- key +89 kept as today's (its barrel `{0, 18, 1000}`; the searched `{-7, 16, 1000}` fails `weapon_pose_test`'s vertical-aim heading).

Paste these seven keys as the medium's `k_side_arm` curve (`hold_table.hpp`, the first `HoldCurve{{` inside the second `SuitHoldCurves{{`):
```
{.grip = {.right = 462 * mm, .forward = 395 * mm, .up = -456 * mm}, .barrel = {0, 18, -1000}, .elbow_hint = {.right = 1203 * mm, .forward = -125 * mm, .up = 120 * mm}},
{.grip = {.right = 252 * mm, .forward = 582 * mm, .up = -423 * mm}, .barrel = {-26, 499, -866}, .elbow_hint = {.right = -109 * mm, .forward = 231 * mm, .up = -367 * mm}},
{.grip = {.right = 31 * mm, .forward = 543 * mm, .up = -229 * mm}, .barrel = {-22, 859, -512}, .elbow_hint = {.right = -140 * mm, .forward = 267 * mm, .up = -338 * mm}},
{.grip = {.right = 14 * mm, .forward = 560 * mm, .up = -37 * mm}, .barrel = {-13, 1000, 23}, .elbow_hint = {.right = -66 * mm, .forward = 318 * mm, .up = -343 * mm}},
{.grip = {.right = 0 * mm, .forward = 552 * mm, .up = 185 * mm}, .barrel = {0, 862, 508}, .elbow_hint = {.right = -50 * mm, .forward = 405 * mm, .up = -219 * mm}},
{.grip = {.right = 204 * mm, .forward = 511 * mm, .up = 234 * mm}, .barrel = {-8, 489, 872}, .elbow_hint = {.right = 235 * mm, .forward = 517 * mm, .up = -188 * mm}},
{.grip = {.right = 219 * mm, .forward = 2 * mm, .up = 373 * mm}, .barrel = {0, 18, 1000}, .elbow_hint = {.right = 563 * mm, .forward = 34 * mm, .up = -307 * mm}},
```
Every key has `grip.right >= 0` (decision 22).
Measured on these rows (probes `-12` and `-16`, pistol):
- wrist in [-60, 60]: deviation -1.0..+38.3, flexion -5.5..+41.0, every sample inside `holdWristMaxDeg`; at 0 it is +27.8 / +0.1;
- support margin at least 50.4 mm in [-30, 30];
- gun share at least 0.0035 in [-30, 30];
- report `hard 0` on every suit and class.

The grip sits 543 to 560 mm forward and within 31 mm of the body axis from -30 to +30. The left hand supports in -40..50 as today (pistol and wrist crossbow; the other five -89..50); the reach releases it before the row ends on the way up.

### The recorded deviation (decision 27)

Eight cases of the full set break A4: medium, side-arm carrier, pistol or wrist crossbow, airborne at pitch -45, 40000 mm/s, directions 135 and 225, laser shown or not. The right arm is outside its joint-limit table (`k_limits`, depth 0).
Two of them (laser not shown, direction 225) also break A7: the right upper arm overlaps the abdomen by 2.34 mm.
Rounds 12 and 13 searched grip and pole shifts of every middle key: 452 of 3024 key -60 shifts clear these 8, but every one of them breaks a hold rule or another case.

`heldArmRecordedDeviation(suit, weapon, carrier, driven)` names them by the documented label.
- A4's test skips the violations of a case it names.
- A7's test skips the overlaps of a driven state it names.
- Every other case stays strict.
- The orchestrator files an issue for it at merge and adds the `\todo ISSUE` link to the predicate's Doxygen (`docs/ORCHESTRATION.md`: the orchestrator files new issues).

### Modules, files, dependencies

- `tools/arm_layout/hold_search.hpp`, `hold_search.cpp`, `search_main.cpp` (target `//tools/arm_layout:hold_search`, `:search`).
- `unbound/modelling/suit/hold_table.hpp` (`//unbound/modelling:hold_table`): the rows, the residual array and their Doxygen.
- `src/unbound/animation/held_arm_model.hpp`, `held_arm_model.cpp` (`//src/unbound/animation:held_arm_model`): the predicate. It needs only types the header already has (`DrivenMotion`, `weapon::WeaponType`, `weapon::WeaponCategoryType`, `suit::SuitType`). No new edge.
- `src/unbound/physics/kernel_identity_test.cc`: the hash constant only.

### Public API sketch

`tools/arm_layout/hold_search.hpp`:
```cpp
/// \brief The visibility floor of a side arm (developer decision): the gun is the first hit of at
///   least 0.3 % of the rays. A side arm held centred at arm's length is small in first person.
inline constexpr double k_hold_side_arm_gun_min = 0.003;

/// \brief The visibility floor of `cls`: `k_hold_side_arm_gun_min` for `k_side_arm`, else
///   `k_hold_gun_min`. Every gun-share rule of this header compares with it. Pure.
[[nodiscard]] constexpr double holdGunMin(HoldClass cls);

/// \brief Whether the side-arm rows of `suit` are held to the wrist rule: true for `k_light` and
///   `k_medium`, false for `k_heavy` (its rows are not re-searched). Pure.
[[nodiscard]] constexpr bool holdWristRuled(suit::SuitType suit);
```
In every other Doxygen of the header that names `k_hold_gun_min` as the floor of a rule (`holdGunBand`, `holdHardFailure`, `holdFailureDepth`, `holdYieldKinds`, `holdResidual`, `searchHold`), write `holdGunMin(cls)` instead. In `searchHold`'s `\detail`, add: "No budget promises `hard_failures == 0`; the result is the best found."

`unbound/modelling/suit/hold_table.hpp`:
- `HoldResidualKind`: "`k_gun` the gun's share below its class's floor (0.003 for `k_side_arm`, 0.008 otherwise; `holdGunMin`)".
- `k_hold_cover_residuals`' last sentence: "... and, inside its band, gun share at least its class's floor."
- `k_hold_curves` `\brief`: "Every light and medium `k_side_arm` key has `grip.right >= 0`."
- `k_hold_curves` `\detail`, hand-moved keys. Replace the light side-arm sentence with this current-state text:
  > the light's and the medium's `k_side_arm` keys -60..60 have their barrels within 1.5 degrees of their key's aim, so that the barrel stays within 2 degrees of the aim between keys; the light's key -60 is moved (105, 0, 60) mm with its pole, so that the right arm stays clear of the abdomen airborne at -45 (A4, A7); the medium's keys -89 and +89 are its one-handed row's, whose barrels have no sideways part: a sideways part at -89 moves the muzzle more than 30 mm per degree near -88, and one at +89 turns the gun's right axis off the fallback heading at vertical aim.

  Keep the rest of the paragraph.

`src/unbound/animation/held_arm_model.hpp`:
```cpp
/// \brief Whether the settled hold of `weapon` on `carrier` in the driven state `driven` of `suit`
///   is a recorded deviation from the A4/A7 promise (`heldArmReport`): true exactly for
///   `suit == k_medium`, `carrier == k_side_arm`, `weapon` `k_pistol` or `k_wrist_crossbow`,
///   `driven.family == k_airborne`, `driven.pitch_deg == -45` and `driven.label` equal to
///   `"airborne pitch -45 speed 40000 mm/s dir 135"` or `"airborne pitch -45 speed 40000 mm/s dir
///   225"` (with the laser shown or not). There the medium's centred side-arm hold puts the right
///   arm outside its joint-limit table, and at 225 without the laser the right upper arm enters the
///   abdomen by about 2.3 mm; no row change found clears them without breaking a hold rule or
///   another case. Pure.
[[nodiscard]] bool heldArmRecordedDeviation(suit::SuitType suit, weapon::WeaponType weapon,
                                            weapon::WeaponCategoryType carrier,
                                            DrivenMotion const& driven);
```
`heldArmReport`'s `\detail` promise: "... has no violation at all, except in the cases `heldArmRecordedDeviation` names ... no arm part overlaps another part of the core body, except in the driven states `heldArmRecordedDeviation` names for the gun drawn ...". `heldArmReport` itself still lists their violations: the predicate does not filter the report.

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `tools/arm_layout/hold_search.hpp` | `//tools/arm_layout:hold_search` | 5 |
| `src/unbound/animation/held_arm_model.hpp` | `//src/unbound/animation:held_arm_model` | 20 |
| `unbound/modelling/suit/hold_table.hpp` | `//unbound/modelling:hold_table` | 530 |

`hold_table.hpp` is edited once, in one step. Size: 7 files (6 code and data, plus the hash line), three modules (tool, modelling data, the animation predicate); each change is small. About 50 to 80 coder turns.

### Derived data

- `k_hold_cover_residuals`: regenerate with `bazel run //tools/arm_layout:search -- --hold --report` after the rows and the floor are in; paste only the array.
  - Probe `sidearm-hold-16` (BASE `065af40`): 421 -> 412 entries.
  - Side-arm entries: light 0 -> 0, medium 11 -> 7, heavy 18 -> 13.
  - The medium's seven are all `k_cover` at -65, 0.306 to 0.321, one per medium side arm (thumper 0.321).
  - Every summary line reads `hard 0`.
  - If `PLAN-left-elbow-ready.md` has landed, its heavy entries are in the output too; paste what the tool prints.
- `k_steady_pitch_intervals`: unchanged. Run `bazel run //tools/arm_layout:search -- --suit medium --steady` and confirm the seven medium side-arm rows match; do not edit if they do.
- Kernel hash: `0x7249197e28d0c224` (probes `sidearm-hold-14` and `-16`, BASE `8105fbc` and `065af40`). If the test prints another value on your tree (main moved), take the printed value.
- `k_hold_yields`: unchanged. Snapshot and replay versions: unchanged. STATUS's version block (hash): the orchestrator's.

### Expected test changes (the tester's)

From probe `sidearm-hold-16`'s full run (849 of 854 targets pass with the data in; the 5 failures are exactly these):
- `held_arm_model_test` `EverySettledHoldOfTheFullSetIsReachableWithinLimitsAndClipFree`: skip violations whose case `heldArmRecordedDeviation` names (the 8 above).
- `body_no_clip_test` `NoArmClipsWithAHandHeldGunAndTheLargeSetIsMeasured`: skip the overlaps of a driven state the predicate names for the gun drawn (the 2 above). Still log them as measured.
- `support_hold_test` `InsideTheBandAtTheRowsEndTheMediumPistolEasesBetweenReadyAndSupport`: at pitch 48.5 the medium's support weight is now 0, because its reach releases the support before the row ends. Find one pitch with `0 < w < 1/2` and one with `1/2 <= w < 1` by sweeping the pitch and computing `w` as the test does. Do not pin pitches.
- `hold_search_test`:
  - `HoldWristRuledTest`: light and medium true, heavy false.
  - `MeasureHoldTest.AMediumOrHeavySideArmMeasuresTheSupportAlone`: the medium now measures the wrist; split into medium (wrist and support) and heavy (support alone).
  - `HoldMatrixTest`: `gun_under` compares with `holdGunMin(cls)`.
  - `HoldResidualTest.EveryResidualBreaksTheRuleItRelaxes`: compare a `k_gun` residual with `holdGunMin(r.cls)`.
  - `EveryLightSideArmKeyIsAtOrRightOfTheBodyAxis`: extend to the medium.
- `hold_search_smoke_test` `TheLightSideArmRefinementKeepsTheGripRightFloorAndTheHardRules`: drop the `hard_failures == 0` assertion and rename it (the grip floor alone).
- `kernel_identity_test`: the coder updates the constant (Sequencing step 2).

## Acceptance criteria

1. `holdGunMin(HoldClass::k_side_arm) == k_hold_side_arm_gun_min` and `holdGunMin(c) == k_hold_gun_min` for every other class. No comparison of `cover.gun` with `k_hold_gun_min` remains in `hold_search.cpp` or `search_main.cpp`.
2. `holdWristRuled` is true for light and medium and false for heavy.
3. `search --hold --report` on the shipped table prints `hard 0` in every summary line and 0 `fail` lines.
4. Every medium `k_side_arm` key has `grip.right >= 0`; keys -89 and +89 have barrel `right == 0`.
5. For every medium side arm, every report sample in [-60, 60] has `holdWristExcessDeg == 0`, and every one in [-30, 30] has `holdSupportDeficitMm == 0` (HoldMatrixTest, through the hard rule).
6. `heldArmReport(table, k_medium, k_full)` lists exactly the 8 violations of the cases `heldArmRecordedDeviation` names, all right-arm `k_limits`. Light and heavy list none.
7. `bazel test //...` is green after the tester's changes. `kernel_identity_test` holds the printed hash.
8. The `k_hold_curves` `\detail` no longer contains "slack".

## Test contract

- `holdGunMin`: each `HoldClass` value (the side arm gets the side-arm floor; the four others the general floor).
- `holdWristRuled`: each suit.
- `holdHardFailure`, `holdResidual`, `holdYieldKinds`, `holdFailureDepth` with a gun share between the two floors (`(k_hold_side_arm_gun_min + k_hold_gun_min) / 2`) at a pitch inside `holdCoverStrict` and `holdGunBand`:
  - `k_side_arm`: no gun failure;
  - `k_small`: a failure;
  - `k_large` at pitch 0: a `k_gun_share` yield.
  - Outside the strict band but inside `holdGunBand` (pitch -45): `holdResidual` false for `k_side_arm`, true for `k_small`.
  - Boundaries one unit (1e-6) either side of each floor.
- `heldArmRecordedDeviation`:
  - true for the 8 named cases (2 weapons, 2 labels, laser either way; the predicate takes no laser flag);
  - false when any one field differs: light or heavy suit, the medium's revolver, the small carrier, pitch -45 with speed 20000, directions 180 and 135 at speed 20000, the standing family with the same pitch, a label differing in one character.
- Shipped data: as Acceptance 3 to 6 (HoldMatrixTest, the A4/A7 tests with the predicate).
- Smoke: the medium holding its pistol at view pitch 0, settled (`humanArmPoses` with `previous_slot == current`):
  - the right hand grips and the left holds `k_support`;
  - `wristAngles` of the right arm lies within `holdWristMaxDeg(0)`;
  - the grip point lies at or right of the body axis.
- Do not test: the row literals, the residual values or count, the wrist numbers above, the hash value beyond the constant.

## Playtest steps

P-ARM-75 (medium, 720p and 1080p, first and third person, `./play`):
1. Medium, pistol drawn, level aim, first person. Correct: the pistol sits low and centred under the crosshair, both hands on it, the forearm roughly along the barrel. Wrong: the gun to the right with the wrist folded (today's look).
2. Look slowly from -60 to +60. Correct: the gun stays visible at the bottom centre down to -30 and leaves the view looking up past about +30 (the side-arm floor is 0.3 %), with no wrist flip and no jump. The left hand lets go below about -40 and above about +45.
3. Third person, ski and jump with the pistol drawn at a steep downward look. The right shoulder may look over-rotated for an instant at full speed backwards-diagonal (the recorded deviation); anything visible at normal speeds is a failure.
4. The same for the wrist crossbow and the revolver.

## Sequencing

1. **The predicate** (`held_arm_model.hpp/.cpp`): `heldArmRecordedDeviation` and the amended `heldArmReport` `\detail`. Nothing uses it yet; the tree is green.
2. **Rule, rows and data, together** (all of these must land in one step; HoldMatrixTest compares the shipped table with the rules):
   - `hold_search.hpp/.cpp` and `search_main.cpp`: the floor and `holdWristRuled(medium)`, with their Doxygen.
   - The seven medium side-arm keys pasted, and the `hold_table.hpp` Doxygen above.
   - `search --suit medium --steady`: confirm the steady rows are unchanged.
   - `search --hold --report`: paste only `k_hold_cover_residuals`, element count included.
   - `kernel_identity_test.cc`: the printed hash.
   - After this step the tests listed under "Expected test changes" fail until the tester updates them. Every other test passes (probe `sidearm-hold-16`).
3. **Gates**: `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check`, `python3 scripts/check_docs_refs.py --check`.

- Not beside `PLAN-left-elbow-ready.md` (both regenerate `k_hold_cover_residuals`); whichever runs second regenerates on top.
- Not beside SA-6 or SA-7 if they touch `hold_table.hpp`.

## Out of scope / follow-ups

- The heavy's side-arm rows under the wrist rule (decision 26). In the centred stance its left hand misses the support by up to 220 mm at -30, and its wrist fails at 35 samples (probe `sidearm-hold-6`).
- The 8 recorded airborne cases (the issue the orchestrator files): a search that measures driven states (airborne lean) inside `searchHold` would let the rows avoid them.
- The small and medium classes' wrists (probe `sidearm-hold-1`: up to about 100 degrees).

## Open questions

None.
