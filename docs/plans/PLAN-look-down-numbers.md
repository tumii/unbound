# PLAN-look-down-numbers: the neck bends and the hips move back when looking down

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md ("transition from upper body to neck looks highly unnatural ... shall be more human-like"), and the developer's direction of 2026-11-16 recorded in docs/plans/PLAN-RUNWAY-visual-fidelity.md: "mimic a human looking down (head forward to 70 to 80 degrees, hip slightly back, so you can look between your feet)".
Concept sources: none (no guidance row describes the look rig; no deviation file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**Starts only after `PLAN-look-neck-hip-mechanism` and `PLAN-joint-limits-neck` are both merged.** Check before anything else, and stop and report if either finds nothing:
`git grep -n "k_look_hip_back_share" unbound/kinematics/look_rig.hpp` and `git grep -n "lookNeckPitch" src/unbound/animation/joint_angles.cpp`.

## Goal

Looking down, the neck takes half of the head's pitch, the head may pitch to 75 degrees on the chest, and the hips move back over the planted feet, so the player looks between the own feet and the chin stays out of the chest. The mechanism is merged with numbers that reproduce the old poses; this plan sets the three numbers and re-makes the data and tests that depend on them, in one merge.

## Scope

- In:
  - `k_look_neck_share` 0.5, `k_look_neck_down_limit_deg` 75, `k_look_hip_back_share` 0.19 (`unbound/kinematics/look_rig.hpp`), with the Doxygen that states their source, and one new `static_assert`.
  - The CORE beard's pitch table follows the new head range: `k_core_beard_entries` 70 (`src/unbound/render/core_beard.hpp`).
  - The hold table's two derived lists re-made from the tool's report: `k_hold_cover_residuals` (`unbound/modelling/suit/hold_table.hpp`) and `k_hold_yields` (`tools/arm_layout/hold_yields.hpp`).
  - `k_kernel_identity_hash` (`src/unbound/physics/kernel_identity_test.cc`) set to the value the test prints.
  - The existing tests that state the old limit, the old follow range or the old part lists, rewritten to the relation they mean (list under "Existing tests").
- Out (non-goals and follow-ups):
  - `k_hold_curves`: unchanged. No hold search (`search --hold` without `--report`) is run; it ends worse than the checked-in curves even on an unchanged tree (ISSUE 26-11-17-15).
  - `k_steady_pitch_intervals`: unchanged (see follow-ups).
  - `k_look_bend_start_deg`, `k_look_bend_down_max_deg`, `k_look_hip_back_start_deg`, `k_look_neck_up_limit_deg`: unchanged.
  - The beard's drape rule, the neck's drawn shape (`PLAN-neck-fillet`), the first-person camera.
  - `docs/` (STATUS's hash line, the issue file, PLAYTEST.md): the orchestrator's.
  - No new test of yours; new tests are the tester's.

## Current state

Read at `8057ef1`, with the two prerequisite plans' sketches for what they add.

- `unbound/kinematics/look_rig.hpp` (`//unbound/kinematics:look_rig`): `k_look_neck_down_limit_deg = 49.0` with a Doxygen that derives 49 from a self-overlap search of a head pivoting in place; `k_look_bend_down_max_deg = 25.0`; after the mechanism plan also `k_look_neck_share = 0.0`, `k_look_hip_back_share = 0.0`, `k_look_bend_start_deg = 49.0`, `k_look_hip_back_start_deg = 45.0`, `lookNeckPitch`, `lookHipOffset`, and `lookPose` filling `neck_pitch` and `hip_back`.
- `src/unbound/animation/joint_limits.hpp:41`: `k_head_pitch_range{-k_look_neck_down_limit_deg, k_look_neck_up_limit_deg}`, so the joint-limit tables' head range follows the constant. After `PLAN-joint-limits-neck`, `joint_limit_build.cpp` switches the arm's static and moving trunk part lists on `k_look_neck_share > 0.0`.
- `src/unbound/render/core_beard.hpp:29-33`: `k_core_beard_first_down_deg = -63`, `k_core_beard_step_deg = 2`, `k_core_beard_entries = 57` (63 up to 49 down); `core_beard.cpp:31-33` asserts the first entry is the up limit and the last the down limit. The strands are built at start-up from these (no checked-in strand data). `coreBeardTubes` places the strands at the posed head's origin in the chest's axes, so a head carried forward by the neck takes its beard with it.
- `unbound/modelling/suit/hold_table.hpp:585`: `std::array<HoldCoverResidual, 377> k_hold_cover_residuals`, "as `search --hold --report` prints them". `tools/arm_layout/hold_yields.hpp:41`: `std::array<HoldYield, 170> k_hold_yields`, the same. `tools/arm_layout/hold_search_test.cc` (`HoldMatrixTest`) holds every sample of `holdReport` against both lists.
- `src/unbound/physics/kernel_identity_test.cc`: `k_kernel_identity_hash`, `k_ski_lock_identity_hash`; the test prints "computed kernel identity hash: 0x...".
- `docs/issues/low-26-10-05-04-look-rig.md`: items (a) (below -74 degrees the eyes swivel inside the head) and (b) (the light's eye 15 mm inside its capsule) are closed by this plan; (d) stays, so the file and its code link (`src/unbound/animation/arm_layout.hpp:134`) stay. The orchestrator removes the two items.

## Design

Constants and derived data only; no new function, file, dependency edge, thread, config key, binding or wire field. The simulation reads `lookEyeOffset` and `heldGunMuzzleAnchor`, both pure double arithmetic already; they return other values for a downward look, which is why the kernel hash moves.

### Numbers

| Constant | New value | Source |
|---|---|---|
| `k_look_neck_share` | 0.5 | probe `neck-1`: with the neck taking this share, head, jaw and neck meet nothing of the body up to 95 degrees of head pitch on every suit (`bodySelfOverlaps`, core layer, torso bent 0 and 25 degrees); 0.35 stops at 75 with no margin, 0.65 at 85 (the jaw meets the chest) |
| `k_look_neck_down_limit_deg` | 75 | the developer's "head forward to 70 to 80 degrees"; standing, the head reaches only `C - B` = 89 - 25 = 64 degrees, the rest is room for a backward lean (`applyLookPose` adds `root_pitch`, up to 15 degrees) |
| `k_look_hip_back_share` | 0.19 | probes `neck-3`, `neck-5`: at the steepest look the eye is then about over the mid-foot (140 / 156 / 170 mm ahead of the feet on light / medium / heavy) |
| `k_core_beard_entries` | 70 | `-63 + 2 * 69 = 75`, the new down limit (the assert in `core_beard.cpp`) |

### What the probes established

All on the complete model (these numbers, the hold pivot following the hips, the moving-neck joint-limit tables). Nothing of a probe is to be copied.

- `generated/probe/neck-12/` (BASE `7858cdc`, sanity held, no fixes), the whole suite, 751 targets: 744 pass. The 7 failing targets fail only in the cases listed under "Existing tests" and in `HoldMatrixTest` (stale lists) and the kernel hash. Hand carry, tube switch, flag, throw, steady, clearance and every render target pass.
- `generated/probe/neck-10/` (BASE `92e9d6d`) and `neck-12/hold_report.txt`: `search --hold --report` on the unchanged `k_hold_curves` gives `hard 0` in all twelve classes. Residuals per class: light side 3, small 5, arm 7; medium side 0, small 46, medium 93, arm 4; heavy side 14, small 47, medium 98, large 84, arm 8 (409 in all; yields 174). Run time 53 s after the build.
- `neck-12/eyemax.txt`: the eye's largest distance ahead of the feet over all looks is 203.6 / 221.5 / 236.7 mm (capsule radii 300 / 500 / 700), so `lookEyeOffset`'s capsule promise holds with 96 mm to spare on the light.
- Kernel identity hash on the probes' tree: `0x5071f2d30ab16399` (twice, `neck-6` and `neck-12`); the ski-lock hash did not move.
- Joint-limit table generation with the neck moving: 277 to 325 s per suit.
- `generated/probe/neck-13/` (BASE `8057ef1`, sanity held, no fixes): `core_beard_test` with its pitch range widened to -75 degrees. Root on the chin, length, clamping, the bend at table pitches, clearance where the root is outside, and the 8 mm per degree continuity for every one-degree pair from -75 to 64 all hold on every suit. (Its one failing case compared -75 against the test's seed pitch of -50, which my edit had left in place; every adjacent pair passed.) So the beard's documented promises carry over the new range unchanged.

### Public API sketch

No signature changes. Doxygen that changes, to be in the headers as written here.

`unbound/kinematics/look_rig.hpp`:

```cpp
/// \brief The head's largest pitch down on the chest, whole degrees: a human's chin-to-chest
///   flexion, of which the neck takes `k_look_neck_share`. With that share head, jaw and neck
///   stay clear of the rest of the body up to this pitch on every suit (`bodySelfOverlaps`, core
///   layer). A body without root motion reaches only `k_aim_frame_max_elevation -
///   k_look_bend_down_max` (`lookPose`); the rest is room for a backward lean (`applyLookPose`).
inline constexpr double k_look_neck_down_limit_deg = 75.0;

/// \brief The share of the head's downward pitch the neck bone takes (`lookNeckPitch`): the
///   smallest of 0.2, 0.35, 0.5 at which the jaw clears the yoke with margin at
///   `k_look_neck_down_limit_deg`; from 0.65 on the jaw meets the chest instead.
inline constexpr double k_look_neck_share = 0.5;

/// \brief `LookPose::hip_back` at the steepest downward look (`lookPose`): the eye is then about
///   over the middle of the feet, inside the hit capsule on every suit.
inline constexpr double k_look_hip_back_share = 0.19;

static_assert(k_look_neck_down_limit >= k_aim_frame_max_elevation - k_look_bend_down_max);
```

Place the `static_assert` after `k_look_neck_down_limit` and `k_look_bend_down_max` are defined. It states what the next sentence promises.

`lookPose`, one sentence added to the `\detail` consequences (keep the rest as the mechanism plan left it):

```
///   Looking down the neck limit is never reached (`D >= C - B`, asserted), so for every
///   `view_pitch <= 0` the head's world pitch `head_pitch - torso_pitch` is `θ` (1e-12): the head
///   follows the look all the way down.
```

In `look_rig.hpp`, any comment that still names `k_look_neck_down_limit` (or `D`) as the pitch where the torso takes over, or gives a "currently ... degrees" for it, names `k_look_bend_start` instead and drops the "currently" figure.

`src/unbound/animation/body_motion_drive.hpp`, `applyLookPose` `\detail`: replace "that holds on `lookPose`'s follow range `[-(D + B), F]` (`B = k_look_bend_down_max`, `F` as `lookPose` defines it; currently [-74, 65.4] degrees)" by "that holds for every `view_pitch <= F` (`F` as `lookPose` defines it)". Nothing else in that header changes.

`src/unbound/render/core_beard.hpp`:

```cpp
/// \brief The table's pitch entries: `down = k_core_beard_first_down_deg + k_core_beard_step_deg
///   i` degrees for `i = 0 .. k_core_beard_entries - 1`: from `k_look_neck_up_limit_deg` up to
///   `k_look_neck_down_limit_deg` down, the head's range.
inline constexpr int k_core_beard_first_down_deg = -63;
inline constexpr int k_core_beard_step_deg = 2;
inline constexpr int k_core_beard_entries = 70;
```

`coreBeardStrands`: in the `\brief`, "clamped to `[-49, 63]` degrees" becomes "clamped to the head's range `[-k_look_neck_down_limit_deg, k_look_neck_up_limit_deg]` degrees"; in the `\detail`, "The first table entry (63 degrees up)" becomes "The first table entry (the up limit)". Every promise of the list stays as written.

`CoreBeardStrand`'s comment gains: "A neck pitch does not enter: `coreBeardTubes` places the strands at the posed head's origin, wherever the neck carries it."

`unbound/modelling/suit/hold_table.hpp` and `tools/arm_layout/hold_yields.hpp`: the two arrays' sizes and entries only; their Doxygen stays.

### Existing tests

You may change these, keeping each one's intent (the coder contract's rule for a behaviour change the plan asks for). Rewrite to the relation; pin no new number. Any failing case that is not in this list, and is not the hold lists or the kernel identity hash, is not to be rewritten: stop and report it.

| Test case | Why it fails | Rewrite |
|---|---|---|
| `look_rig_test` `LookPoseTest.OnTheFollowRangeTheHeadsWorldPitchIsTheLook` | its lower edge `-(D + B)` is now below `-C` | the lower edge is `max(-(D + B), -C)` |
| `body_motion_drive_test` `BodyMotionTargetTest.TheHeadsWorldPitchIsTheLooksPitchWhereTheNeckDoesNotClamp` | the same edge | the same |
| `body_motion_drive_test` `BodyMotionTargetTest.PastTheFollowRangeTheHeadHoldsTheNeckLimit` | expects a standing body to reach the down limit | keep every per-pitch assertion; drop `EXPECT_GT(clamped_down, 0)` |
| `body_motion_drive_test` `ApplyLookPoseTest.EveryOtherFieldIsCopiedBitForBit` | resets only `torso_pitch` and `head_pitch` before comparing | reset all four look fields (`neck_pitch`, `hip_back` too) |
| `core_beard_test` `CoreBeardStrands.HeldAtEveryPitchClass`, `ClampedBeyondTheHeadRange`, and the pitch loops of `KnotsMoveAtMostEightMmPerDegree` and `ClearOfTheTorsoWhereverTheRootIsOutside` | literal -49 and -70 | the limits from `k_look_neck_down_limit_deg` and `k_look_neck_up_limit_deg`; "beyond" is 5 degrees past each limit; the continuity sweep's seed (`rad(-50.0)`) is one degree below its first pitch |
| `joint_limit_build_test` `TrunkPartsTest.TheStaticAndMovingListsAreTheDocumentedParts` | pins the lists of a rigid neck | the lists `joint_limit_build.hpp` documents for a positive neck share |
| `motion_relations_test` `MotionRelationsTest.HeadPitchMovesOnlyThePartsOnTheHead`, `body_motion_test` `TorsoSkeletonPoseTest.HeadPitchChangesOnlyTheHeadsAxes`, `look_rig_test` `LookPointOffsetTest.HeadPitchMovesNoChestPointAndTurnsHeadPointsAboutTheHeadJoint` | failed on the probes' tree, where the neck was derived from the head pitch inside the pose; with the merged explicit `neck_pitch` field they are expected to pass unchanged | none if they pass; if one fails because a caller now sets `neck_pitch` from the head pitch, the neck part joins the parts that may move, nothing else |
| any test that asserts a look constant's old value | pins a tuning value | assert the relation it stands for, or delete the assertion |

### Blast radius

`bazel query 'rdeps(//..., <target>)' | wc -l` at `8057ef1`:

| Target | Dependents |
|---|---|
| `//unbound/kinematics:look_rig` | 484 |
| `//unbound/modelling:hold_table` | 483 |
| `//src/unbound/animation:joint_limits` (tables regenerate) | 33 |
| `//src/unbound/render:core_beard` | 25 |
| `//tools/arm_layout:hold_yields` | 6 |

Two headers nearly the whole tree includes. They cannot be separate green steps (the constants make the lists stale), so both are edited once, in the one commit of step 1. Expected size: 6 source files plus about 6 test files, three module subtrees (`unbound/kinematics` + `unbound/modelling`, `src/unbound/animation`/`render`, `tools/arm_layout`), about 60 coder turns, most of them waiting for two full builds.

### Derived data

| Data | In this plan |
|---|---|
| `k_hold_cover_residuals`, `k_hold_yields` | re-made (step 1) |
| `k_kernel_identity_hash` | updated to the printed value |
| `k_ski_lock_identity_hash` | must not move; if it does, stop and report |
| joint-limit tables (`.jlt`, build outputs) | regenerate by themselves: head range to -75, neck a moving part |
| CORE beard strands | rebuilt at start-up from the constants |
| `k_hold_curves`, tube and carry layouts, baked maps, snapshot version | unchanged |
| `k_steady_pitch_intervals` | unchanged; still valid (the suite passes with it); follow-up |
| STATUS.md's hash line | the orchestrator, from the commit message |
| The neck fillet (`PLAN-neck-fillet`) | reads the look limits; nothing to re-make, in either merge order |

## Acceptance criteria

- `tools/run_tests.sh` passes.
- `k_look_neck_share == 0.5`, `k_look_neck_down_limit_deg == 75.0`, `k_look_hip_back_share == 0.19`, `k_core_beard_entries == 70`; `k_look_bend_start_deg`, `k_look_bend_down_max_deg`, `k_look_hip_back_start_deg` and `k_look_neck_up_limit_deg` unchanged in the diff.
- The diff does not touch `k_hold_curves`, `k_steady_pitch_intervals` or `k_ski_lock_identity_hash`.
- The commit message of step 1 quotes the twelve `summary` lines of `search --hold --report`, each with `hard 0`, the two array sizes, and the computed kernel identity hash.
- `k_hold_cover_residuals` and `k_hold_yields` are the report's arrays (`HoldMatrixTest` passes unchanged for every hold class, on every suit that carries the class).
- The commit message lists every existing test case changed, each with its row of the "Existing tests" table; no other existing test is changed.
- The `static_assert` and every Doxygen text of the API sketch are in the headers as written; no comment in the touched headers states 49 degrees, -74 degrees or `[-49, 63]`.
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tolerances: 1e-12 for angles, 1e-6 mm for positions. "Every suit" is light, medium and heavy.

- `lookPose`, the added sentence: for every `view_pitch` in `[-pi/2, 0]` (a fine sweep, and beyond `-k_aim_frame_max_elevation`), `head_pitch - torso_pitch == clamp(view_pitch, -C, C)` and `head_pitch > -k_look_neck_down_limit`. Boundaries: `0`, `-k_look_bend_start`, `-k_aim_frame_max_elevation`, one step either side of each.
- `lookNeckPitch`, `lookHipOffset`, `lookPointOffset`, `torsoSkeletonPose`, `applyLookPose`, `approachBodyMotion`, `holdElbowPole`, `heldGunMuzzleAnchor`: the mechanism plan's relation tests hold for any share and stay as they are; nothing to add.
- `lookEyeOffset`, every suit, a sweep of `view_pitch` over `[-pi/2, pi/2]` in steps of at most 0.1 degree: `|forward| < describe(suit).radius` (its documented promise; the sweep matters because the largest offset is in mid range, not at the steepest look).
- `applyLookPose` with a backward lean: for `root_pitch` in `{-k_air_lean_max, -k_air_lean_max / 2}` and every whole-degree `view_pitch`, `-k_look_neck_down_limit <= head_pitch`, and where `clamp(view_pitch) + torso_pitch + root_pitch < -k_look_neck_down_limit` the result is exactly `-k_look_neck_down_limit`. This is where the down limit is reached now.
- `coreBeardStrands`, every suit: the documented promises over the documented range, read from the look constants: root on the chin, radii, length, mirror at pitches across `[-k_look_neck_down_limit_deg, k_look_neck_up_limit_deg]`; clamped beyond each end; the bend at every table pitch; continuity for every pair of pitches 1 degree apart from the down limit to the up limit (seed the sweep at the down limit itself).
- Hold lists: `HoldMatrixTest` is the contract and exists; it must pass without change.
- Joint limits: `k_head_pitch_range.min == -k_look_neck_down_limit_deg` (exists in `look_pitch_view_test`); `clampToJointLimits` of a motion whose head pitch is below the range returns a head pitch inside it with `neck_pitch == lookNeckPitch(head_pitch)`.
- Smoke: `//src/unbound/app:look_pitch_smoke_test` and `//src/unbound/animation:look_pitch_view_test` (the drawn head on the simulation's eye through the app's path) pass at every whole degree from 89 to -89 on every suit; and one case through `bodyMotionTarget` for a grounded player of every suit aiming straight down: the result's `neck_pitch < 0`, `hip_back > 0`, both feet's origins of `torsoSkeletonPose` at their rest places, and the head origin ahead of and below its place at a level aim.
- Must not be tested: the values 0.5, 75, 0.19, 70; any eye, hip or head distance in mm; the number of residuals or yields or any entry's value (the lists are tool output; `HoldMatrixTest` ties them to the report); the kernel hash beyond the existing test; table generation time.

## Playtest steps

Two steps; the orchestrator assigns the next free IDs (`P-MOV-29` and `P-ARM-60` when this was written).

- P-MOV: Looking down (`./play --host`, `bots 0`, 3D, 1280x720; each suit, each faction; third person from the side, then first person). Stand and move the view slowly from level to straight down, then back.
  - Correct: from about 45 degrees down the hips move back and the body sinks slightly while the feet stay planted; the neck bends forward and the chin stays out of the chest; straight down, in first person, the view passes between the own feet and the chest does not fill the picture.
  - Wrong: feet sliding; the knees snapping; the head or chin entering the chest or yoke; a step in the camera's path; the own chest or arms covering the middle of the view straight down.
  - Over-corrected: the body visibly squatting or the hips swinging back on a small look down (the hips shall not move above about 45 degrees).
  - Also: flick the view from level to straight down as fast as possible while holding a gun. The drawn hips follow in about 120 ms while the gun's place follows at once; wrong is an arm visibly stretching or a gun detaching for those frames.
  - Also: fly backward at full speed and look straight down (the head then reaches its limit). On the heavy the helmet's chin edge may touch the yoke (measured up to 10 mm at the limit); say whether it shows.
  - CORE only: the beard while looking down. It was draped for a chin up to 5 cm further back, so it hangs free ahead of the chest; wrong is strands through the chest or the chin, or strands jumping while the view moves.
- P-ARM: Held guns at a steep look down (same settings; each suit with a side arm, each tube gun size it carries, and a gun on the utility arm; first person, view between 60 degrees down and straight down).
  - Correct: the gun stays in the hands, aims where the crosshair is, and leaves most of the view free.
  - Wrong: the gun or the forearm covering the middle of the view (new accepted cover residuals: 15 samples on the light and 19 on the arm slots, where there were none), a hand off the grip, the left hand leaving and returning within a few degrees.

## Sequencing

One step that is green only as a whole, then nothing. The intermediate states (constants set, lists stale) do not pass the suite; do not commit them.

1. One commit:
   1. `unbound/kinematics/look_rig.hpp`: the three constants, their Doxygen, the `static_assert`, the `lookPose` sentence, the stale comments. `src/unbound/animation/body_motion_drive.hpp`: the `applyLookPose` sentence. `src/unbound/render/core_beard.hpp`: `k_core_beard_entries` and the Doxygen.
   2. `bazel run //tools/arm_layout:search -- --hold --report > "$TMPDIR/hold_report.txt"` (builds the tree and regenerates the joint-limit tables, about 5 minutes per suit; the report itself takes about a minute). Read the twelve lines starting with `summary`. Every one must end its hard count with `hard 0`. If one does not, stop and report: the merged mechanism differs from the probed model, and no list is to be pasted. The residual counts should be those under "What the probes established" give or take a few entries at a rounding edge; a class off by more than 10 is the same stop.
   3. Replace `k_hold_cover_residuals` in `unbound/modelling/suit/hold_table.hpp` by the report's block from `inline constexpr std::array<HoldCoverResidual,` to its closing `}};`, and `k_hold_yields` in `tools/arm_layout/hold_yields.hpp` by the block from `inline constexpr std::array<HoldYield,` to its `}};`. Keep the Doxygen and the `\todo` lines above both.
   4. `bazel test //... --keep_going`. Work through the failures by the "Existing tests" table. `kernel_identity_test`: set `k_kernel_identity_hash` to the printed value (expected `0x5071f2d30ab16399`; another value is fine if `k_ski_lock_identity_hash` still passes).
   5. `tools/run_tests.sh`, then commit with the message the acceptance criteria ask for.

Cannot run side by side with a plan that edits `look_rig.hpp`, `hold_table.hpp`, `body_motion_drive.hpp` or any hold, layout or body number (the lists are made on the tree as it is): `PLAN-hand-follow`, `PLAN-flight-seated-pose`, `PLAN-second-stow-gun`, `PLAN-foot-thruster-move`, `PLAN-tasset-rear-trim` if still open. A plan that changes body or arm geometry and merges before this one is fine; one that merges between step 1.2 and the merge of this plan makes the lists stale, and `HoldMatrixTest` says so. `PLAN-neck-fillet` may run side by side (disjoint files, no data in common).

## Out of scope / follow-ups

- Steady intervals: on the model the heavy's six chaingun, disc launcher and shuriken launcher entries could reach 10 to 15 degrees further down (`generated/probe/neck-12/steady_heavy.txt`: small sizes to -85, medium sizes to -89); light and medium come out as they are. Taking them needs the hold report re-run after them (the residual list is stated for the curves and the intervals together), which was not probed.
- The beard is draped for a head pivoting in place. Draping it with the neck rule (the head joint carried by `lookNeckPitch`) would let it lie on the chest again when looking down; it belongs with the parked beard-swing work.
- The drawn helmet against the yoke at the head's limit (probe `generated/probe/neck-form-2/`: 0 at 60 degrees, 0.3 / 3.1 / 10.0 mm at 75, reached only with a backward lean): a playtest point above; if it shows, lower `k_look_neck_down_limit_deg` toward 70 or trim the yoke's front edge.
- First-person picture straight down (own body in view) and the 120 ms lag of the drawn hips against the hold frame: playtest points above, no measurement exists.
- The aim elevation the hold pivot reads differs from the view pitch on the large carrier's own frame; not measured.

## Open questions

None.

## Ready checklist (planner)

- [x] Every changed declaration in the API sketch has its `\brief`; no precondition changes.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers (`-63 + 2 * 69 = 75`; `89 - 25 = 64 <= 75`; residuals sum to 409).
- [x] Every "Current state" claim is cited from code read for this plan, or from the two prerequisite plans' sketches where the code is not merged yet.
- [x] Geometric premises carry probe results with passed sanity lines; derived data is listed.
- [x] Playtest IDs are left to the orchestrator; ISSUE 26-10-05-04 and 26-11-17-15 exist; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edits are one commit; the plan fits the size limit.
- [x] Simulation invariants hold (pure functions, double arithmetic already read by the simulation; the kernel hash is updated with the change).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
