# PLAN-hold-barrel-aim-arms: robot-arm guns point where their rounds fly, deviations listed

Status: ready
Pair: normal
Backlog source: docs/backlog/bugreports.md ("aiming down, the muzzle is not aligned to the bullets", "own laser-guided heavy weapon does not tilt anymore, projectile exits not from muzzle")
Concept sources: none. No `guidance/` row or deviation governs barrel alignment. Developer decisions of the planning session: the barrel stays within 2 degrees of the aim at every pitch for every class; where that conflicts with the robot arm's reach, with a clip or with the gun's view share, those yield ("accept clipping in edge cases with deviation record"), and every yielding sample is recorded individually so a later tuning pass knows where the work is.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The heavy's large-carrier gun and every suit's arm weapon (railgun, grapple launcher) keep their barrel within 2 degrees of the aim at every pitch, like the hand-held guns already do. So the tilted mortar and an upward rail shot leave along the drawn barrel. Where the robot arm cannot hold the gun that way cleanly, the sample is accepted and listed, one entry each, in a table the hold tool prints and a test keeps truthful.

## Scope

- In:
  - One aim rule for all five hold classes: aim error at most 2 degrees at every pitch.
  - A yield list (`k_hold_yields`): one entry per sample of a robot-arm class (`k_large`, `k_arm`) that breaks the reach, arm-clip, gun-clip or strict gun-share rule, with its measured value.
  - The tool prints the list (`search --hold --report`) and the search ranks unyielding rules first.
  - New rows for the light, medium and heavy `k_arm` curves and the heavy `k_large` curve (28 keys, verbatim below); regenerated cover residuals; the kernel hash re-pin.
- Out (non-goals and follow-ups):
  - Running the search, moving any key beyond the 28 listed, or trying to remove yields. That is the later tuning pass.
  - Arm geometry (segment lengths, roots, ready paths).
  - Hand-held rows and their rule: unchanged; a hand-held sample never yields.
  - The tilt wiring (`withLaunchFrame`, the renderer).
  - ISSUE 26-09-28-16 and ISSUE 26-10-04-00 stay open.

## Current state

- `tools/arm_layout/hold_search.hpp` (after `PLAN-hold-barrel-aim`): `k_hold_aim_error_max_deg = 20.0` (robot arms), `k_hold_hand_aim_error_max_deg = 2.0`, `holdAimErrorMax(cls)`, `holdAimBand(cls, pitch)` (every pitch for hand-held, [-10, 10] for `k_large`/`k_arm`). `holdHardFailure` (`hold_search.cpp:446-456`): reach margin below 0, joint limits, `clip > 0`, `barrel_up > sin 89`, strict cover, strict gun share, aim error in band. `HoldMeasure` carries `reach_margin_mm`, `clip`, `gun_clip` (gun samples inside the body), `holder_clip` (the rest: arm against gun, body, head, view), `cover.gun`, `aim_error_deg`. `holdResidual` and `k_hold_cover_residuals` (`unbound/modelling/suit/hold_table.hpp`) are the existing listed-residual pattern for view cover.
- `searchHold` scores a candidate lexicographically (`hold_search.cpp:268-281` `Score`: `hard`, `depth`, `residual`, `distance`, `aim`); `hard` counts `holdHardFailure` samples (`:556-559`).
- `tools/arm_layout/search_main.cpp`: `printHoldReport` prints `key`, `fail` (one per `holdHardFailure` sample: `fail <suit> <class> <weapon> <pitch> aim .. cover .. gun .. reach .. limits .. clip <gun>/<holder> up ..`) and `residual` lines and returns the residual C++ lines; `runHold` then prints `k_hold_curves` and `k_hold_cover_residuals` to paste. `--rows FILE` puts rows in place (`row <suit> <class> <key> grip(3) barrel(3) hint(3)`).
- `tools/arm_layout/hold_search_test.cc`: `HoldAimErrorMaxTest` (line 118), `HoldAimBandTest` (127, 138), `HoldHardFailureTest.HandHeldAimErrorAboveItsCeilingFailsAtASteepPitch` (149), `.LargeAimErrorCountsOnlyInsideItsBand` (159), `HoldFailureDepthTest` (166) use the names this plan removes; `HoldLargeRowsTest.TheShippedRowsKeepTheLevelCoverLimit` (176) and `HoldMatrixTest.EverySampleKeepsTheHoldRulesAndEveryResidualIsListedAtItsValue` (198) assert `!holdHardFailure` for every sample.
- Shipped robot-arm barrels against their key pitch (elevation error / yaw, degrees, keys -89, -60, -30, 0, 30, 60, 89): heavy `k_large` +16/-8, 0, 0, -4, 0, -20, -33/+16; heavy `k_arm` +8/-20, 0, 0, -8, -16, -28, -33; medium `k_arm` +8/-4, 0, 0, 0, 0, -20, -45/+9; light `k_arm` 0, 0, 0, 0, 0, -2/+8, -39/+26.
- `src/unbound/physics/kernel_identity_test.cc:62`: `k_kernel_identity_hash = 0x9c380fcb608cc694ULL`.

Probe `generated/probe/hold-arms-1/` (BASE `c7cb172aa8542a4a1f2e9ad9e17b618beb0a200d`, all sanity lines passed), the rule and the rows of this plan on `main`:

- Hold report: 166 samples break a hard rule, all of class `k_large` or `k_arm`, none by aim (largest aim error among them 1.14 degrees), none by joint limits. By kind (a sample can break two): reach 74, arm clip 92, gun clip 2, gun share 2, together 170 entries.
  - heavy `k_large` (156 samples; 14 guns each): -89: comfortable reach short by 0.1 mm (14), and for impaler L and impaler EX L one gun sample inside the body (2); +45, +50, +55, +60: reach short by 4.6, 12.8, 22.7, 34.1 mm (56); +65 to +89 (six pitches): one arm sample inside the gun (84); +10, impaler M and EX M: gun share 0.006 under the 0.008 floor (2).
  - medium `k_arm` (8 samples): -89 railgun and grapple reach short (2); +75 to +89 arm clip (6 entries over 6 samples, two of them at +89 also short of reach: 2 more reach entries).
  - light `k_arm` (2 samples): +89 railgun and grapple, one arm sample inside the gun.
  - heavy `k_arm`: none.
- Cover residuals: 377 entries.
- `bazel test //...`: 692 targets, 690 pass; failing are `hold_search_test` (the cases named above, rewritten by this plan) and `KernelIdentityTest.ScenarioHashMatchesCommittedHash` (computed `0xa3c833bcf3042596`; the ski-lock hash passes). `//:smoke` 2 of 2. No clearance, view-ray, muzzle-continuity, vertical-aim or held-arm test fails.
- Launch-frame sweep (body posed for view pitches -40 to +20, the large gun for launch elevations up to +85, 14 guns): at a level launch the barrel elevation is 0.00 (was -4.02). The gap between the arm's effector and the claw anchor is 0.000 mm for every launch up to +40, at most 0.48 mm at +45, 1.5 to 3.3 mm at +50, 7.6 to 9.1 mm at +55, 17.1 to 19.4 mm at +60 (the anchor is up to 1.04 arm lengths from the root there), and 0.000 again from +65. So between +50 and +60 the claws visibly sit off the rail; these are the reach entries of the list.
- Earlier rounds (`generated/probe/hold-aim-1/` run C, `hold-aim-2/`, `hold-aim-3/`, BASE `82ff3d3`): the rows come from a 2 degree search seeded with straightened barrels; without the +-89 keys' barrels set to `(0, 18, -+1000)` they break the vertical-aim heading and the 30 mm muzzle continuity, so that normalisation is part of the rows.

## Design

Modules: `//tools/arm_layout` (rule, list, tool output), `//unbound/modelling:hold_table` (rows and cover residuals, data only), one pin. One new leaf data header in the tool. No new dependency edge between packages, no thread, config, wire or map change. The simulation changes only through the rows (muzzle points of robot-arm guns move).

### Aim rule

`k_hold_aim_error_max_deg = 2.0` for every class at every pitch. `k_hold_hand_aim_error_max_deg`, `holdAimErrorMax` and `holdAimBand` are removed; `holdHardFailure` and `holdFailureDepth` compare `m.aim_error_deg` with `k_hold_aim_error_max_deg` unconditionally.

### Yield list

New header `tools/arm_layout/hold_yields.hpp`, Bazel target `:hold_yields` in `tools/arm_layout/BUILD.bazel` (deps `//unbound/modelling:hold_table`, `//unbound/common:suit`, `//unbound/common:weapon`, `//unbound/common:fundamental_types`; `:hold_search` depends on it and `hold_search.hpp` includes it). It holds `HoldYieldKind`, `HoldYield` and the table `k_hold_yields`. Data only; the predicates live in `hold_search.hpp`.

- A sample of a robot-arm class yields a kind when it breaks that kind's rule: `k_reach` (`reach_margin_mm < 0`), `k_arm_clip` (`holder_clip > 0`), `k_gun_clip` (`gun_clip > 0`), `k_gun_share` (inside `holdCoverStrict` and `holdGunBand`, `cover.gun < k_hold_gun_min`). A hand-held sample yields nothing.
- Values: `k_reach` the reach margin in mm rounded to tenths (negative); `k_arm_clip` and `k_gun_clip` the sample count; `k_gun_share` the gun share rounded to thousandths. Rounding half away from zero (`std::round`), as the cover residuals.
- Never yielding, for every class: the aim error, the joint limits, `barrel_up`, the strict cover limit. `holdUnyieldingFailure` is true for a sample that breaks one of these, and for any hard failure of a hand-held sample.
- `k_hold_yields` lists exactly the yields of the shipped rows' report, in the report's order (suit, class, weapon, pitch; kinds in enum order within a sample).

### Tool output and search (`search_main.cpp`, `hold_search.cpp`)

- `printHoldReport`: a `fail` line only for `holdUnyieldingFailure` samples (format unchanged); for every yield one line `yield <suit> <class> <weapon> <pitch> <reach|arm_clip|gun_clip|gun_share> <value>` (value `%.1f`, `%.0f`, `%.0f`, `%.3f`); it returns the yields' C++ lines beside the residuals' (change the return type to a small struct of two `std::vector<std::string>`). One C++ line per entry: `    {.suit = suit::SuitType::k_heavy, .cls = HoldClass::k_large, .weapon = weapon::WeaponType::k_mortar, .pitch_deg = 45, .kind = HoldYieldKind::k_reach, .value = -4.6},`.
- `runHold`: after the `k_hold_cover_residuals` block print `inline constexpr std::array<HoldYield, N> k_hold_yields{{`, the lines, `}};`. The `searched ...` line prints `<n> hard failures, <m> yields`.
- `HoldSearchResult` gains `std::size_t yields` (the yield entries of the result's report); `hard_failures` counts `holdUnyieldingFailure` samples.
- `Score` gains `std::size_t yields` and orders `hard` (unyielding failures), then `yields` (yield entries), then `depth`, `residual`, `distance`, `aim`. In `evaluate`: `++score.hard` when `holdUnyieldingFailure`; `score.yields += holdYieldKinds(...).size()`; `score.depth += holdFailureDepth(...)` whenever `holdHardFailure`. The small/medium spread still counts into `hard`. So a search never trades the barrel rule for reach, and removes yields before anything softer.

### Rows

The 28 keys below replace the same keys of `k_hold_curves` (`row suit class key grip(3) barrel(3) hint(3)`); every other key keeps its value. The same lines are `generated/probe/hold-arms-1/arms.rows` in the main checkout.

```
row light arm 0 230 243 195 0 18 -1000 100 -89 240
row light arm 1 250 86 128 -17 500 -866 100 -173 256
row light arm 2 170 7 140 0 866 -500 100 -210 257
row light arm 3 130 -140 280 0 1000 0 100 -240 255
row light arm 4 160 -120 340 0 866 500 100 -240 255
row light arm 5 160 -200 300 0 500 866 380 -240 255
row light arm 6 160 -320 160 0 18 1000 250 -312 42
row medium arm 0 230 241 227 0 18 -1000 100 -111 247
row medium arm 1 230 74 199 -17 500 -866 100 -203 260
row medium arm 2 230 -8 231 0 866 -500 100 -242 259
row medium arm 3 230 -90 250 0 1000 0 100 -275 255
row medium arm 4 180 -190 320 0 866 500 100 -275 255
row medium arm 5 260 -200 260 0 500 866 140 -275 255
row medium arm 6 300 -260 170 0 18 1000 170 -345 45
row heavy arm 0 330 318 163 0 18 -1000 330 -43 297
row heavy arm 1 330 97 231 -17 500 -866 330 -157 331
row heavy arm 2 290 13 267 0 866 -500 330 -207 338
row heavy arm 3 210 -70 370 0 1000 0 330 -250 340
row heavy arm 4 330 -90 420 0 866 500 490 -250 340
row heavy arm 5 250 -140 480 0 500 866 330 -170 340
row heavy arm 6 330 -240 270 0 18 1000 500 -170 120
row heavy large 0 -480 318 213 0 18 -1000 -400 -43 297
row heavy large 1 -400 97 391 0 500 -866 -400 -157 331
row heavy large 2 -400 173 267 0 866 -500 -400 -207 338
row heavy large 3 -320 70 320 0 1000 0 -400 -250 340
row heavy large 4 -400 0 400 0 866 500 -480 -250 340
row heavy large 5 -400 -140 480 0 500 866 -400 -250 340
row heavy large 6 -320 -240 190 0 18 1000 -570 -330 120
```

How the data is produced (no hand typing of tables): write the 28 lines to a scratch file outside the repo; with the rule and the tool output of this plan in place run `bazel run //tools/arm_layout:search -- --hold --report --rows <absolute path>`; it must print no `fail` line and 170 `yield` lines; replace the `k_hold_curves` and `k_hold_cover_residuals` blocks of `hold_table.hpp` and the `k_hold_yields` block of `hold_yields.hpp` by the printed blocks. `git diff` of the curves block touches only keys of the four curves above.

Doxygen of `k_hold_curves` (`hold_table.hpp`): the sentence about hand-held curves keeping their barrel within 2 degrees now reads "Every curve keeps its barrel within 2 degrees of the aim direction of the pitch it is read at ..." (all five classes). In its `\detail`, the hand-moved robot-arm keys it names no longer hold these values: remove from the list "the light's `k_arm` key -89 (grip `forward` -10 mm, ...)" and "the heavy's `k_large` keys -89 (...) and 0 and +30 (...)", and replace the closing sentence "On the shipped rows the report ... has no hard failure" by "On the shipped rows the report (every 5 degrees and +-89, every gun of every class) has no unyielding failure; the robot-arm samples that break the reach, clip or gun-share rule are listed in `k_hold_yields` (tools/arm_layout/hold_yields.hpp)". Keep the muzzle-continuity sentence. No history in comments.

### Public API sketch

```cpp
// tools/arm_layout/hold_yields.hpp

/// \brief Which hold rule a robot-arm sample is allowed to break: `k_reach` the holder's
///   comfortable reach, `k_arm_clip` the holder's clip count, `k_gun_clip` the gun's clip count,
///   `k_gun_share` the gun's view share inside the strict band.
enum class HoldYieldKind : U8 { k_reach, k_arm_clip, k_gun_clip, k_gun_share };

/// \brief One accepted deviation of the shipped hold rows: `suit` holding `weapon` on `cls`
///   (`k_large` or `k_arm`) at view pitch `pitch_deg` (whole degrees) breaks `kind`'s rule;
///   `value` the report's measure of that sample (`holdYieldValue`).
struct HoldYield {
    suit::SuitType suit;
    HoldClass cls;
    weapon::WeaponType weapon;
    std::int16_t pitch_deg;
    HoldYieldKind kind;
    double value;
};

/// \brief Every yield of the shipped rows (`k_hold_curves`), as `search --hold --report` prints
///   them, in its order (suit, class, weapon, pitch; kinds in `HoldYieldKind` order within one
///   sample). Complete and exact: every sample of `holdReport` with a `holdYieldKinds` entry has
///   its entry here at `holdYieldValue`, and every entry here is such a sample. The barrel rule
///   (2 degrees at every pitch) comes first; a tuning pass that moves a key to remove a yield
///   deletes its entry (the report prints the new list).
inline constexpr std::array<HoldYield, 170> k_hold_yields{{ /* printed by the tool */ }};
```

```cpp
// tools/arm_layout/hold_search.hpp

/// \brief The aim-error ceiling (degrees), every class, every pitch. Developer decision.
inline constexpr double k_hold_aim_error_max_deg = 2.0;

/// \brief Whether `m` of a sample of `cls` at `pitch_deg` breaks a hard rule: the reach margin
///   below 0, the joint limits, a clip, `|barrel.up| > sin 89 degrees`, the cover above
///   `holdCoverLimit` inside `holdCoverStrict`, the gun share below `k_hold_gun_min` inside
///   `holdCoverStrict` and `holdGunBand`, or the aim error above `k_hold_aim_error_max_deg` (at
///   every pitch). Pure.
[[nodiscard]] bool holdHardFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief The rules `m` breaks that a robot-arm class may break, in `HoldYieldKind` order, each
///   at most once; empty for a hand-held class (`handHold(cls)`).
/// \detail For `k_large` and `k_arm`: `k_reach` when `m.reach_margin_mm < 0`; `k_arm_clip` when
///   `m.holder_clip > 0`; `k_gun_clip` when `m.gun_clip > 0`; `k_gun_share` when
///   `holdCoverStrict(cls, pitch_deg)`, `holdGunBand(cls, pitch_deg)` and `m.cover.gun <
///   k_hold_gun_min`. Aim error, joint limits, `barrel_up` and the strict cover limit are never
///   in the result. Pure.
[[nodiscard]] std::vector<HoldYieldKind> holdYieldKinds(HoldClass cls, double pitch_deg,
                                                        HoldMeasure const& m);

/// \brief The value a yield of `kind` is listed at: `k_reach`: `m.reach_margin_mm` rounded to
///   tenths of a mm; `k_arm_clip`: `m.holder_clip`; `k_gun_clip`: `m.gun_clip`; `k_gun_share`:
///   `m.cover.gun` rounded to thousandths. Rounding half away from zero. Pure.
[[nodiscard]] double holdYieldValue(HoldYieldKind kind, HoldMeasure const& m);

/// \brief Whether `m` breaks a hard rule that does not yield: for a hand-held class
///   `holdHardFailure(cls, pitch_deg, m)`; for `k_large` and `k_arm` the joint limits,
///   `|barrel.up| > sin 89 degrees`, the cover above `holdCoverLimit` inside `holdCoverStrict`,
///   or the aim error above `k_hold_aim_error_max_deg`. So for every sample `holdHardFailure`
///   holds exactly when `holdUnyieldingFailure` holds or `holdYieldKinds` is not empty. Pure.
[[nodiscard]] bool holdUnyieldingFailure(HoldClass cls, double pitch_deg, HoldMeasure const& m);

/// \brief The refined curve and what it reached: the curve, the unyielding failures
///   (`holdUnyieldingFailure`) and the yield entries (`holdYieldKinds`) of its report, and the
///   seconds used.
struct HoldSearchResult {
    HoldCurve curve;
    std::size_t hard_failures = 0;
    std::size_t yields = 0;
    double seconds = 0.0;
};
```

`searchHold`'s `\detail` states the objective as: "(the unyielding failures, then the yield entries, then the summed `holdFailureDepth` of the hard-failing samples, then the cover residual, then the L1 distance from the seed, then the summed aim error)". `holdFailureDepth`'s Doxygen: the aim term applies at every pitch with `k_hold_aim_error_max_deg`. Removed: `k_hold_hand_aim_error_max_deg`, `holdAimErrorMax`, `holdAimBand`.

`k_hold_curves` `\brief` sentence: "Every curve keeps its barrel within 2 degrees of the aim direction of the pitch it is read at, at every whole-degree pitch from -89 to +89: with `b = holdAt(suit, cls, p).barrel` and `a = (0, cos p, sin p)`, `acos(dot(a, b)) <= 2 degrees`." (Measured on the rows of this plan: worst 0.97 degrees, the three `k_arm` curves at -60; heavy `k_large` 0.13 degrees.) The yield rule relies on `HoldMeasure::clip == gun_clip + holder_clip` (`hold_search.cpp:441`); state that in `HoldMeasure`'s Doxygen.

### Blast radius

- `//unbound/modelling:hold_table` (`hold_table.hpp`): 419 dependents; data and Doxygen only, in step 2.
- `//tools/arm_layout:hold_search` (`hold_search.hpp`, `.cpp`): 5 dependents. `:hold_yields` is new (dependents: `:hold_search`, through it the tool and its tests).
- `tools/arm_layout/search_main.cpp`: the `search` binary.
- `tools/arm_layout/hold_search_test.cc`, `src/unbound/physics/kernel_identity_test.cc`: test files (see Sequencing for what the coder touches there).
- Size: 8 files, 2 modules plus one pin, about 70 coder turns.

### Derived data

- `k_hold_cover_residuals`: regenerated (377 entries). `k_hold_yields`: created (170 entries).
- `k_kernel_identity_hash`: changes; re-pinned in step 3. `k_ski_lock_identity_hash` unchanged. Snapshot version unchanged. Replays recorded before no longer replay bit-identically; none are kept.
- Steady intervals, arm layouts, tube rows, hand carry, joint-limit tables: not regenerated; every test that binds them passes on the new rows (probe).
- Relation tests reading these rows, all passing on them without edits (probe): `weapon_pose_test` (muzzle continuity under 30 mm per degree, vertical-aim heading), `weapon_clearance_test`, `arm_layout_test`, `arm_ready_pose_test`, `body_no_clip_test`, `held_arm_model_test`, `held_arm_report_test`, `look_pitch_view_test`, `hold_table_test`, the launch-frame tests of `PLAN-tilt-launch-frame`. Margins: reach at the keys of heavy `k_large` -0.1, 15.3, 28.2, 68.1, 9.3, -34.1, 175.7 mm; medium `k_arm` at -89 negative (listed); light, medium and heavy `k_arm` at level 100.9, 52.6, 114.9 mm.
- Docs for the orchestrator: STATUS "Weapons" (every held gun's barrel within 2 degrees; deviations in `k_hold_yields`); one new issue "Robot-arm hold yields: tune them away" pointing at `tools/arm_layout/hold_yields.hpp`, with the groups of "Current state" as its checklist and the +50 to +60 claw gap named first; ISSUE 26-09-28-16 gets a note that the large impalers' gun share at +10 is a listed yield.

## Acceptance criteria

- `tools/arm_layout/hold_search.hpp` no longer declares `k_hold_hand_aim_error_max_deg`, `holdAimErrorMax` or `holdAimBand`; `k_hold_aim_error_max_deg` is 2.0; `holdYieldKinds`, `holdYieldValue`, `holdUnyieldingFailure` and `HoldSearchResult::yields` exist with the Doxygen of the sketch.
- `tools/arm_layout/hold_yields.hpp` exists with `HoldYieldKind`, `HoldYield` and `k_hold_yields`; its entries are of class `k_large` or `k_arm` only.
- `bazel run //tools/arm_layout:search -- --hold --report` on the committed tree prints no line starting with `fail `, and the `k_hold_cover_residuals` and `k_hold_yields` blocks it prints equal the committed ones entry for entry.
- In `k_hold_curves` the 28 keys listed in "Rows" have exactly the listed values and every other key is unchanged.
- For every suit and every hold class, at every whole-degree pitch from -89 to +89, the angle between `holdAt(suit, cls, p).barrel` and `(0, cos p, sin p)` is at most 2 degrees.
- For every sample of every suit, class, gun and check pitch: `holdUnyieldingFailure` is false; each `holdYieldKinds` entry is in `k_hold_yields` at `holdYieldValue`; and `k_hold_yields` has no entry without such a sample.
- `searchHold`'s score orders unyielding failures before yield entries before depth (readable in `Score::operator<`).
- `k_kernel_identity_hash` is the value the identity test computes; `tools/run_tests.sh` passes.
- No comment or Doxygen says how the rows or the list came about.

## Test contract

- `holdHardFailure`, aim: for a measure that keeps every other rule, every class, at pitches -89, 0, 45 and 89: an aim error one unit above `k_hold_aim_error_max_deg` fails, one unit below passes.
- `holdYieldKinds(cls, pitch, m)`:
  - hand-held classes: empty for a measure that breaks reach, both clips and the gun share at once.
  - `k_large`, `k_arm`: each kind alone (reach margin -1; `holder_clip` 1 with `clip` 1; `gun_clip` 1 with `clip` 1; gun share half the floor at pitch 0) gives exactly that kind; all four together give all four in enum order; a measure that keeps every rule gives none; the gun share below the floor at pitch 45 (outside the strict band) gives no `k_gun_share`; reach margin exactly 0 gives no `k_reach`.
  - an aim error above the ceiling, broken joint limits, `barrel_up` above sin 89 or the strict cover over its limit never add a kind.
- `holdYieldValue`: reach rounds to tenths half away from zero (for example a margin of -4.56 lists as -4.6 and -0.04 as -0.0); clip kinds return the counts; gun share rounds to thousandths.
- `holdUnyieldingFailure`: equals `holdHardFailure` for hand-held classes over the cases above; for robot-arm classes false for a measure that breaks only yielding rules and true when the aim error, the limits, `barrel_up` or the strict cover is broken as well; and for every case used: `holdHardFailure == (holdUnyieldingFailure || !holdYieldKinds.empty())`.
- Shipped rows (every suit, class with a carrier, gun of `holdGunSet`, pitch of `holdCheckPitches`, through `holdReport`): no sample has `holdUnyieldingFailure`; every yield of a sample is found in `k_hold_yields` with the sample's suit, class, weapon, pitch, the kind and `holdYieldValue`; the number of yields found equals `k_hold_yields.size()` (no stale entry); every cover residual is listed as before.
- `k_hold_yields` (data): every entry's class is `k_large` or `k_arm`; no two entries share suit, class, weapon, pitch and kind.
- `k_hold_curves`: the 2 degree barrel promise for all five classes of all three suits at every whole-degree pitch.
- Smoke scenario: as `PLAN-tilt-launch-frame`'s (a still heavy with a mortar on the large carrier, laser warm on the floor 30 m ahead, `A = withLaunchFrame(weaponAimOf(heavy), heavy, launch aim point)`): the angle between `heldWeaponPose(heavy, A).forward` and the round's direction `roundDirection(fired origin, weaponAim toward the launch aim point)` is at most 3 degrees (2 degrees of barrel rule plus the parallax between the eye and the muzzle at that range).
- Must not be tested: the literal rows; the number of yield or residual entries as a literal (compare against the table's size); any listed value as a literal; the kernel hash beyond the identity test; the search's result or timing beyond the existing smoke test.

## Playtest steps

- **P-WPN-76** (robot-arm barrels follow the aim). PLAY LOCAL, a free-heading map with a hill, `self_view` high; check first person and third person from the side.
  1. Heavy, mortar on the large carrier, laser off (dumb fire): sweep the view from level to +40. Correct: barrel on the view line throughout, shells leave along it. Wrong: barrel a few degrees low at level or falling behind the view above +30 (the old look).
  2. Same, laser on, marks near, far and on a hilltop: the barrel pitches to the launch and shells leave along it. Then look up past +45 to +60: the known deviation is the claws sitting up to about 2 cm off the gun's rail there; say whether it is visible enough to matter. Above +65 the arm touches the gun.
  3. Railgun or grapple on the arm, each suit: sweep from straight down to straight up and fire. Correct: barrel on the crosshair line at every pitch. Known deviations: the medium's arm touches the gun from +75 and stretches at -89; the light's at +89.
  4. Heavy, impaler L on the large carrier, look straight down: the gun's rear dips into the shoulder (listed). Over-corrected anywhere: a gun that jumps between neighbouring pitches or covers the crosshair at a level look.

## Sequencing

1. Tool API, no behaviour change for the shipped rows: `hold_yields.hpp` with the types and an empty `k_hold_yields` (`std::array<HoldYield, 0>`), its BUILD target and the dep; `holdYieldKinds`, `holdYieldValue`, `holdUnyieldingFailure`, `HoldSearchResult::yields`, the `Score` ordering; the `yield` lines and the `k_hold_yields` block in `search_main.cpp` (`fail` lines for unyielding failures only). Builds and passes: the shipped rows have no hard failure, so nothing yields yet.
2. One commit, rule and data together: `k_hold_aim_error_max_deg = 2.0`, removal of `k_hold_hand_aim_error_max_deg`, `holdAimErrorMax` and `holdAimBand`; the rows, cover residuals and yields pasted from the report as described under "Rows"; the Doxygen of `k_hold_curves`. In `tools/arm_layout/hold_search_test.cc`, only so that the file compiles and the two table tests state the new rule: delete the cases at lines 118 to 174 that use the removed names (`HoldAimErrorMaxTest`, both `HoldAimBandTest` cases, `HoldHardFailureTest.HandHeldAimErrorAboveItsCeilingFailsAtASteepPitch`, `HoldHardFailureTest.LargeAimErrorCountsOnlyInsideItsBand`, `HoldFailureDepthTest.HandHeldDepthIsTheAimErrorExcessOverItsCeiling`), and in `HoldLargeRowsTest.TheShippedRowsKeepTheLevelCoverLimit` and `HoldMatrixTest.EverySampleKeepsTheHoldRulesAndEveryResidualIsListedAtItsValue` replace `holdHardFailure` by `holdUnyieldingFailure`. Everything else in that file is the tester's. After this step all tests pass except `KernelIdentityTest.ScenarioHashMatchesCommittedHash`.
3. One commit: `k_kernel_identity_hash` in `src/unbound/physics/kernel_identity_test.cc` set to the printed value (`0xa3c833bcf3042596` on a tree whose simulation is otherwise that of BASE `c7cb172`). Green.

Parallelism: not in parallel with any plan that re-pins the kernel hash or edits `hold_table.hpp` or `tools/arm_layout` (`PLAN-flag-team-zero`, `PLAN-roof-walk` if it changes the hash).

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
