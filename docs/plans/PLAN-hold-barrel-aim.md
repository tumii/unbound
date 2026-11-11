# PLAN-hold-barrel-aim: hand-held guns point where their rounds fly

Status: ready
Pair: normal
Backlog source: docs/backlog/bugreports.md ("aiming down, the muzzle is not aligned to the bullets, see screenshot_20261110_215200 and screenshot_20261110_215228")
Concept sources: none. No `guidance/` row or deviation governs how a held gun's barrel relates to its aim; the rule below is a developer decision of the planning session ("2 deg at every pitch").
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A gun held in the hands (side arm, small and medium carrier) points along the aim at every pitch, so the barrel the player sees and the rounds leaving it agree. Today the hold table lets the barrel drift up to 20 degrees from the aim, and the medium and heavy suits' small and medium guns sit 16 degrees off when aiming down; rounds still fly at the crosshair, so they visibly leave the gun at an angle.

## Scope

- In:
  - The hold rule: for a hand-held class the barrel stays within 2 degrees of the aim at every pitch from -89 to +89 (tool `tools/arm_layout`).
  - New hold rows for the medium suit's `k_small` and `k_medium` and the heavy suit's `k_side_arm`, `k_small` and `k_medium` curves, given verbatim below, and the regenerated cover-residual list.
  - The kernel identity hash re-pin (muzzle points move).
- Out (non-goals and follow-ups):
  - The robot-arm classes `k_large` and `k_arm`: their rows and their rule (20 degrees inside -10..+10) stay as they are. They get the 2 degree rule in `PLAN-hold-barrel-aim-arms` (reach shortfalls and arm clips become listed residuals there).
  - The heavy's ballistic tilt (`PLAN-tilt-launch-frame`).
  - Running the hold search. The rows below are final; do not re-search, re-tune or "improve" any key.
  - Any other key of the table: the light suit's three curves, the medium's `k_side_arm`, every `k_large` and `k_arm` curve stay byte-identical.
  - ISSUE 26-11-05-03 (trail starts mid-barrel) and ISSUE 26-10-18-11 (own tracers in first person) stay open.

## Current state

- `unbound/modelling/suit/hold_table.hpp`: `k_hold_curves` (3 suits x 5 `HoldClass` x 7 keys at pitches -89, -60, -30, 0, 30, 60, 89) gives per key a grip, a `barrel` direction in thousandths (right, forward, up) and an elbow hint. `holdAt` interpolates keys linearly and normalises the barrel. `k_hold_cover_residuals` (383 entries) lists the accepted view-cover residuals of the shipped rows.
- `unbound/kinematics/weapon_pose.hpp`: `heldGunMuzzleAnchor` and `firingWeaponPose` pose the gun from `holdAt(suit, cls, elevation of aim.frame)`; the barrel is the row's, not the round's direction. `roundDirection` sends the round from the muzzle to `aim.target`. So a row whose barrel is off the aim draws a gun that does not point at what it hits. The simulation reads the same rows for the muzzle (`muzzlePoint`), so a row change moves spawn origins.
- Shipped barrels against their key pitch (elevation error / yaw, degrees; computed from the rows):
  - medium `k_small`: -60: 0 / -16; -30: -8 / -8.
  - medium `k_medium`: -60: -16 / 0; -30: -16 / 0.
  - heavy `k_small`: -60: 0 / -16; -30: -8 / -8.
  - heavy `k_medium`: -60: 0 / -16; -30: -16 / 0.
  - heavy `k_side_arm`: up to 2 / -4 at -60.
  - every light hand-held key and the medium `k_side_arm`: within 1 degree.
- `tools/arm_layout/hold_search.hpp`: `k_hold_aim_error_max_deg = 20.0`; `holdAimBand(cls, pitch)` is [-60, 30] for a hand-held class and [-10, 10] for `k_large` and `k_arm`; `holdHardFailure` and `holdFailureDepth` (`hold_search.cpp:446-471`) count an aim error above the ceiling inside the band. The aim error is the angle between the barrel and the line from the muzzle anchor to the point 30 m out on the view ray (`HoldMeasure::aim_error_deg`).
- `bazel run //tools/arm_layout:search -- --hold --report [--rows FILE]` prints, without searching, the `key`, `fail` and `residual` lines of the table (with the rows of FILE in place) and then the C++ of `k_hold_curves` and `k_hold_cover_residuals` to paste (`tools/arm_layout/search_main.cpp` `printHoldTable`, `printHoldReport`). FILE has one line per key: `row <suit> <class> <key 0..6> grip_right grip_forward grip_up barrel_right barrel_forward barrel_up hint_right hint_forward hint_up`, suit `light|medium|heavy`, class `side|small|medium|large|arm` (`withRows`).
- `src/unbound/physics/kernel_identity_test.cc:62`: `k_kernel_identity_hash = 0x4f2c19b7ae5579b6ULL`; `:486` `k_ski_lock_identity_hash` (not affected, see probe).
- STATUS "Weapons" bullet: "guns are held by the per-suit hold table (`suit/hold_table.hpp`), rounds leave `heldGunMuzzleAnchor`'s muzzle".

Probe results (all at BASE `82ff3d39825bc926f80e4edd2dbf9cb729c6f690`, sanity lines passed):

- `generated/probe/hold-aim-1/`: with the tool rule below, the shipped rows' report has 591 hand-held `fail` lines, every one an aim error above 2 degrees (heavy medium 192, heavy side 18, heavy small 90, medium medium 201, medium small 90); light side, light small and medium side have none.
- `generated/probe/hold-aim-4/`: with the tool rule and the rows of this plan, `search --hold --report` prints 0 `fail` lines and 377 residual entries; worst aim error at a key of the five changed curves 1.23 degrees (heavy side, -89), every other of their keys at most 0.64. `bazel test //...`: 690 tests, 687 pass; the one failure is `KernelIdentityTest.ScenarioHashMatchesCommittedHash` (computed `0x9c380fcb608cc694`); `suit_mesh_test` and `joint_limits_rigor_test` timed out under a parallel build and passed when rerun alone. `//:smoke` 2 of 2 pass. So reach, clearance, grip spread, view ray, muzzle continuity and steady-hand tests all hold on these rows without any test edit.
- `generated/probe/hold-aim-2/` (rows of a full search pasted for every class) is the reason this plan does not search: it broke the light's wrist-crossbow view ray, the vertical-aim heading and the 30 mm muzzle continuity.

## Design

One module for data (`//unbound/modelling:hold_table`), one tool (`//tools/arm_layout:hold_search`), one pin. No new file, no new dependency edge, no thread, config, wire or map change.

### Tool rule (`tools/arm_layout/hold_search.hpp`, `hold_search.cpp`)

- Add after `handHold`: the constant `k_hold_hand_aim_error_max_deg = 2.0` and the function `holdAimErrorMax(cls)` (sketch below). `k_hold_aim_error_max_deg` stays 20.0 and now is the robot-arm classes' ceiling; update its `\brief` to say so.
- `holdAimBand`: a hand-held class is in the band at every pitch (`pitch_deg >= -90.0 && pitch_deg <= 90.0`); `k_large` and `k_arm` keep [-10, 10].
- `hold_search.cpp`: in `holdHardFailure` and `holdFailureDepth` replace `k_hold_aim_error_max_deg` by `holdAimErrorMax(cls)` (two places). Update the two Doxygen blocks of `holdHardFailure` and `holdFailureDepth` in the header that name the constant.
- Numbers: 2.0 degrees is the developer's decision; -90..90 covers the report's grid (every 5 degrees and +-89).

### Rows (`unbound/modelling/suit/hold_table.hpp`)

The 35 rows below replace the same keys of `k_hold_curves`; every other key keeps its value. Format as in "Current state" (`row suit class key grip(3) barrel(3) hint(3)`).

```
row heavy side 0 599 427 -424 0 18 -1000 937 -138 -227
row heavy side 1 219 378 -339 0 500 -866 617 -179 -234
row heavy side 2 159 485 -166 0 866 -500 617 -158 -271
row heavy side 3 159 452 24 0 1000 0 617 -119 -297
row heavy side 4 187 398 216 0 866 500 617 -38 -318
row heavy side 5 215 266 366 0 500 866 617 46 -317
row heavy side 6 242 3 401 0 18 1000 617 38 -339
row heavy small 0 195 416 -414 0 18 -1000 617 -138 93
row heavy small 1 195 402 -275 0 500 -866 617 -179 -234
row heavy small 2 195 399 -143 0 866 -500 617 -158 -271
row heavy small 3 195 357 0 0 1000 0 617 -119 -297
row heavy small 4 219 342 154 0 866 500 617 -38 -318
row heavy small 5 243 245 277 0 500 866 617 46 -317
row heavy small 6 266 2 303 0 18 1000 617 38 -339
row heavy medium 0 195 400 -409 0 18 -1000 617 -138 -67
row heavy medium 1 195 386 -276 0 500 -866 617 -179 -234
row heavy medium 2 195 384 -150 0 866 -500 617 -158 -271
row heavy medium 3 195 345 -12 0 1000 0 617 -119 -297
row heavy medium 4 219 337 138 0 866 500 617 -38 -318
row heavy medium 5 243 246 261 0 500 866 617 46 -317
row heavy medium 6 266 11 288 0 18 1000 617 38 -339
row medium small 0 175 385 -373 0 18 -1000 643 -125 120
row medium small 1 175 371 -249 0 500 -866 563 -164 -51
row medium small 2 175 328 -170 0 866 -500 563 -145 -248
row medium small 3 175 328 0 0 1000 0 563 -109 -274
row medium small 4 197 316 141 0 866 500 563 -35 -293
row medium small 5 219 227 255 -17 500 866 563 42 -292
row medium small 6 240 1 283 0 18 1000 563 34 -307
row medium medium 0 175 370 -368 0 18 -1000 563 -45 40
row medium medium 1 175 356 -250 0 500 -866 563 -164 -131
row medium medium 2 175 354 -216 0 866 -500 563 -145 -248
row medium medium 3 175 318 -11 0 1000 0 563 -109 -274
row medium medium 4 197 311 127 0 866 500 563 -35 -293
row medium medium 5 219 228 240 0 500 866 563 42 -292
row medium medium 6 240 9 270 0 18 1000 563 34 -307
```

What they are: the heavy's three hand-held curves keep their grips and elbow hints and get each barrel along its key pitch (`(0, 1000 cos p, 1000 sin p)` rounded; +-89 as `(0, 18, -+1000)`). The medium's `k_small` and `k_medium` curves were refined under the 2 degree rule; their -30 keys sit lower (grip `up` -170 and -216) to keep the view cover at or below 0.30, and their two grips stay within 60 mm at every key (53 mm at -30). The same file with these 35 lines is `generated/probe/hold-aim-4/r4.rows` in the main checkout.

How the header is produced (no hand typing of the table):

1. Write the 35 lines to a scratch file outside the repo.
2. With the tool rule in place: `bazel run //tools/arm_layout:search -- --hold --report --rows <absolute path>`. The output must contain no line starting with `fail `.
3. Replace the `k_hold_curves` block of the header (from `inline constexpr std::array<SuitHoldCurves, 3> k_hold_curves{{` to its closing `}};`) by the block of the same name at the end of the output, and the `k_hold_cover_residuals` block likewise (the array size changes from 383 to 377). The pre-commit hook formats the result.
4. Check: `git diff` of the curves block touches only keys of the five curves above (the tool prints every other key as it reads it from the header).

Doxygen of `k_hold_curves` (`hold_table.hpp:114-139`): keep the paragraph, and add to the `\brief` this sentence: "Every hand-held curve (`k_side_arm`, `k_small`, `k_medium`) keeps its barrel within 2 degrees of the aim direction of the pitch it is read at, at every whole-degree pitch from -89 to +89." The `\detail` list of hand-moved keys stays true as written (the grips it names are unchanged by these rows); do not add how the rows came about (comment rule: no history).

### Public API sketch

```cpp
// tools/arm_layout/hold_search.hpp

/// \brief The aim-error ceiling (degrees) of a hand-held class (`handHold`), at every pitch.
///   Developer decision.
inline constexpr double k_hold_hand_aim_error_max_deg = 2.0;

/// \brief The aim-error ceiling (degrees) of the robot-arm classes (`k_large`, `k_arm`) inside
///   their aim band (`holdAimBand`).
inline constexpr double k_hold_aim_error_max_deg = 20.0;

/// \brief The aim-error ceiling (degrees) of `cls` inside `holdAimBand`:
///   `k_hold_hand_aim_error_max_deg` when `handHold(cls)`, `k_hold_aim_error_max_deg` otherwise.
///   Pure.
[[nodiscard]] constexpr double holdAimErrorMax(HoldClass cls);

/// \brief The aim band of `cls`: every pitch in [-90, 90] for a hand-held class (`handHold`),
///   [-10, 10] for `k_large` and `k_arm`; inside it the aim error stays within
///   `holdAimErrorMax(cls)`. Both ends included.
[[nodiscard]] constexpr bool holdAimBand(HoldClass cls, double pitch_deg);

/// \brief Whether `m` of a sample of `cls` at `pitch_deg` breaks a hard rule: the reach margin
///   below 0, the joint limits, a clip, `|barrel.up| > sin 89 degrees`, the cover above
///   `holdCoverLimit` inside `holdCoverStrict`, the gun share below `k_hold_gun_min` inside
///   `holdCoverStrict` and `holdGunBand`, or the aim error above `holdAimErrorMax(cls)` inside
///   `holdAimBand`. Pure.
[[nodiscard]] bool holdHardFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m);
```

`holdFailureDepth`'s Doxygen changes the same way ("plus the aim error's excess over `holdAimErrorMax(cls)` (degrees) inside `holdAimBand`"). No signature changes.

```cpp
// unbound/modelling/suit/hold_table.hpp, added to the \brief of k_hold_curves:
///   Every hand-held curve (`k_side_arm`, `k_small`, `k_medium`) keeps its barrel within 2
///   degrees of the aim direction of the pitch it is read at, at every whole-degree pitch from
///   -89 to +89: with `b = holdAt(suit, cls, p).barrel` (hold frame: right, forward, up) and
///   `a = (0, cos p, sin p)`, `acos(dot(a, b)) <= 2 degrees`.
```

(Measured on the rows of this plan: worst 0.97 degrees, medium `k_small` at +60; a suit without a carrier of a class holds the row of the next smaller class, so the statement covers all nine suit and class pairs.)

### Blast radius

- `//unbound/modelling:hold_table` (`hold_table.hpp`): 419 dependents. Data-only edit (rows and one array size), no declaration changes; it is one step of its own (step 1) together with the tool rule that makes the tool's tests agree with it.
- `//tools/arm_layout:hold_search` (`hold_search.hpp`, `.cpp`): 5 dependents.
- `src/unbound/physics/kernel_identity_test.cc`: a test file, one literal.
- Size: 4 files, 2 modules plus one pin, about 30 coder turns. A full rebuild follows the header edit (the probe's full test run took 16 minutes).

### Derived data

- `k_hold_cover_residuals`: regenerated in step 1 (383 to 377 entries).
- Kernel identity hash `k_kernel_identity_hash`: changes (muzzle points of the medium's and heavy's hand-held guns move); re-pinned in step 2. `k_ski_lock_identity_hash` does not change (probe: `SkiLockScenarioHashMatchesCommittedHash` passed).
- Snapshot format version: unchanged (no state field changes). Recorded replays made before this plan no longer replay bit-identically; none are kept in the repo.
- `k_steady_pitch_intervals` (`unbound/modelling/suit/steady_pitch.hpp`), tube rows, arm layouts, hand carry, baked joint-limit tables: not regenerated; every test that binds them to the hold rows passes on the new rows (probe `hold-aim-4`). If a later `search --steady` run prints different intervals, that is a follow-up, not part of this plan.
- Relation tests that read these rows and their state on the new rows (probe `hold-aim-4`, all pass): `hold_table_test` (small/medium grip spread at most 60 mm: 53 mm at the medium's -30 key, was 15 mm), `weapon_pose_test` (`MuzzlePointTest` whole-degree sweep under 30 mm per degree; vertical-aim heading), `hold_search_test` (`HoldMatrixTest`, `HoldContinuityTest`, `HoldResidualTest`, `HoldLargeRowsTest`), `body_no_clip_test`, `held_arm_model_test`, `held_arm_report_test`, `look_pitch_view_test`, `weapon_clearance_test`. Reach margins from the report: at least 133 mm on the medium's and 13 mm on the heavy's hand-held keys (heavy side at -89: 13.3 mm, the shipped grip).
- STATUS: the orchestrator adds to the "Weapons" bullet that hand-held barrels follow the aim within 2 degrees; its sentence "below it long medium guns reach 6 cm into the legs" was not re-measured by this plan.

## Acceptance criteria

- `tools/arm_layout/hold_search.hpp` declares `k_hold_hand_aim_error_max_deg` (2.0) and `holdAimErrorMax`; `holdAimBand` returns true for `k_side_arm`, `k_small` and `k_medium` at -90, 0 and 90 and keeps [-10, 10] for `k_large` and `k_arm`; `hold_search.cpp` uses `holdAimErrorMax(cls)` in `holdHardFailure` and `holdFailureDepth` and no longer reads `k_hold_aim_error_max_deg` directly.
- In `k_hold_curves` the 35 keys listed in "Rows" have exactly the listed values, and every other key is unchanged (`git diff` shows changes only inside the medium's `k_small` and `k_medium` curves and the heavy's `k_side_arm`, `k_small` and `k_medium` curves; no light curve, no `k_large` and no `k_arm` line changes).
- `bazel run //tools/arm_layout:search -- --hold --report` on the committed tree prints no line starting with `fail `, and the `k_hold_cover_residuals` block it prints equals the committed one entry for entry.
- For every suit and every hand-held class, at every whole-degree pitch from -89 to +89, the angle between `holdAt(suit, cls, p).barrel` and `(0, cos p, sin p)` is at most 2 degrees.
- `k_kernel_identity_hash` is the value `KernelIdentityTest.ScenarioHashMatchesCommittedHash` computes; `k_ski_lock_identity_hash` is unchanged.
- `tools/run_tests.sh` passes with no test file edited by the coder other than the hash literal.
- The Doxygen of `k_hold_curves`, `k_hold_aim_error_max_deg`, `holdAimBand`, `holdHardFailure` and `holdFailureDepth` reads as in the API sketch, with no mention of how the rows were found.

## Test contract

- `holdAimErrorMax(cls)`: two classes of input. Hand-held (`k_side_arm`, `k_small`, `k_medium`) gives `k_hold_hand_aim_error_max_deg`; `k_large` and `k_arm` give `k_hold_aim_error_max_deg`. Assert the relation to the named constants, not 2 or 20.
- `holdAimBand(cls, pitch)`: hand-held: true at -90, -89, 0, 89, 90; false at -91 and 91. `k_large`, `k_arm`: true at -10, 0, 10; false at -11 and 11.
- `holdHardFailure`: for a measure that keeps every other rule (positive reach, limits ok, no clip, cover and gun share inside their limits, `barrel_up` below sin 89), a hand-held sample at pitch 75 with `aim_error_deg` one unit above `holdAimErrorMax(cls)` fails and one unit below passes; a `k_large` sample at pitch 75 with an aim error of 30 passes (outside its band), at pitch 0 one unit above its ceiling fails and one unit below passes.
- `holdFailureDepth`: for the failing hand-held sample above the depth is the excess over `holdAimErrorMax(cls)`; 0 for the passing one.
- `k_hold_curves` (header promise): for each of the three suits and each hand-held class, every whole-degree pitch -89..89: `acos(dot(holdAt(suit, cls, p).barrel, (0, cos p, sin p))) <= 2 degrees`. Do not assert the same for `k_large` or `k_arm` (not promised).
- Existing promises that must keep passing unchanged: the report's "no hard failure and every residual listed at its value" (`HoldMatrixTest`), the 30 mm muzzle continuity, the 60 mm small/medium grip spread.
- Smoke scenario (through `stepWorld`, as `MuzzleAlignmentSmokeTest` does for the heavy's large chaingun): a medium suit with a medium chaingun in a hand slot looks 30 degrees down at an aim point on its view ray 10 m out and fires; the round's origin is `muzzlePoint` of the post-step author within 1 mm per axis, its line passes within 1 mm of the aim point, and the angle between `heldWeaponPose(author, weaponAimOf(author)).forward` and the round's launch direction (velocity minus shooter velocity) is at most 4 degrees (2 degrees of barrel rule plus the parallax of a muzzle up to 0.35 m from the eye at 10 m).
- Must not be tested: the literal rows, grips or residual values; the number of residual entries; the kernel hash value beyond the existing identity test; exact reach or cover numbers.

## Playtest steps

- **P-WPN-74** (hand-held barrel follows the aim). PLAY LOCAL, any flat map, first person, `self_view` high.
  1. Medium suit, chaingun M in the hands. Hold fire and sweep the view slowly from level to straight down and up to straight up. Correct: the tracers leave the barrel tip along the barrel at every pitch; the barrel points at the crosshair. Wrong: the barrel dips or yaws away from the tracer line around 30 to 60 degrees down (the old look). Over-corrected: the gun jumps or snaps between pitches, or covers the crosshair.
  2. Repeat with the heavy suit holding chaingun M and impaler M, and with the medium suit holding a small disc launcher. Also look at each in third person from the side: the gun must not enter the legs or chest more than before between 30 and 60 degrees down.
  3. Light suit, any small gun: nothing changes against the previous build.

## Sequencing

1. One commit: the tool rule (`hold_search.hpp`, `hold_search.cpp`) and the header (`hold_table.hpp`: rows, residuals, Doxygen), produced as described under "Rows". The two cannot be committed apart: the rule alone fails `hold_search_test` on the old rows. After it, everything passes except `KernelIdentityTest.ScenarioHashMatchesCommittedHash`.
2. One commit: set `k_kernel_identity_hash` in `src/unbound/physics/kernel_identity_test.cc` to the value the test prints ("computed kernel identity hash: ..."). On a tree whose simulation is otherwise that of BASE `82ff3d3` it is `0x9c380fcb608cc694`; if another simulation change landed first, take the printed value. The tree is green after this step.

Parallelism: not in parallel with any plan that re-pins the kernel hash or edits `hold_table.hpp` (`PLAN-flag-team-zero`, `PLAN-roof-walk` if it changes the hash, `PLAN-hold-barrel-aim-arms`). Disjoint from `PLAN-tilt-launch-frame` in files, but land this one first so its screenshots show aligned hand-held guns.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
