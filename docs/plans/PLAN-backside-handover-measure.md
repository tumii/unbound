# PLAN-backside-handover-measure: a tube measure that sees every clash on the switch paths

Status: ready
Pair: normal
Backlog source: docs/backlog/final-backside-redesign.md (series step 9, sub-plan 9a of `PLAN-backside-handover`): "handover animations should not be blocked or clip, the place between hip and arm should suffice for all weapons, the arm can be animated outwards (lift right arm for handover taking the gun etc.)"
Concept sources: `guidance/unbound - armors - public summary.csv` row "arm array,(...) when weapon is inactive they hold it on the armors back, reload with help of the smaller arms, when active the gun is held such that the human arms can aim it (...)". No deviation file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Make the tube switch measure find the clashes that it misses today, without changing a single pose. Today it samples a switch every 2 ms, while a gun leaving its stow moves about 50 mm per ms, so it steps over the closest approach. It also never looks at the thruster trunks, the other stowed guns or the right arm. The re-keyed paths and the arm lift (`PLAN-backside-handover` 9b) are searched against this measure, so it has to be right first.

## Scope

- In:
  - Adaptive sampling of a switch path (`tubeSampleShares`), used by `measureTubePaths`.
  - Sphere obstacles passed in by the caller (`TubeObstacleSphere`), measured against the switching gun (`measureTubePaths`) and against the tubes (`measureTubeClearance`).
  - The switching gun against the suit's other stowed guns (`measureTubePaths`).
  - The switching gun against the right upper arm and forearm while the right hand does not hold it (`measureTubeRightArm`).
  - A public accessor for the rest thruster trunks, with their sphere list (`render/thruster_trunk.hpp`).
  - The tube report (`tools/arm_layout`) printing all of these, with the trunks.
  - The measured figures moved out of the `k_tube_rows` Doxygen into `measureTubePaths`' Doxygen and refreshed.
- Out (follow-ups, do not add):
  - Any change of a key, a row, a pose or a tube shape. 9b re-keys and lifts the arm; 9c routes the tubes.
  - New terms in `tubeRowScore`. 9b adds the trunk, stowed-gun and arm terms; here the score keeps its formula, only its sampling becomes adaptive.
  - MERC's stilts (MERC draws stilts, not trunks; the accessor is the trunk of CORE and DEEP).
  - Interrupted or overlapping switches and the large gun's own draw (9d).
  - Promising a clearance. Every new figure is measured, not asserted (developer: "measure, try to achieve the best result, record deviations for unavoidable edge cases").

## Current state

- `src/unbound/animation/tube_layout.hpp` (target `//src/unbound/animation:tube_layout`):
  - `k_tube_sample_share = 2.0 / 150.0`;
  - `measureTubePaths(layout, keys, sample_mm)` samples both paths at every `k_tube_sample_share` (76 shares per path). It measures the folded, inflated gun box against the core body without the arm parts, the main orbs and the waist orbs, plus reach, leg lengths and `held_step_mm`;
  - `measureTubeClearance(layout)` measures the tubes every 1 ms against body, main orbs and other guns, the stowed state and the rest stubs. It builds the state with the "extras": a chaingun M on the other tube slot (chaingun S when that is the small one) and `tubeStandInLargeGun()` on the large carrier, where the suit has them (`tube_layout.cpp` `measureTubeClearance`, start of the function);
  - `measureLiftArmClearance`, `tubeMaxStretch`.
- Measured figures today live in the `k_tube_rows` Doxygen (`unbound/modelling/suit/tube_arms.hpp`, the paragraph "Measured on these rows by `tools/arm_layout --tubes --report` …"), behind `\todo ISSUE 26-10-19-02`.
- `tools/arm_layout/tube_search.{hpp,cpp}` (target `//tools/arm_layout:tube_search`): `tubeRowScore`, `refineTubeRow`, `tubeReport`, `tubeRowText`. The binary is `//tools/arm_layout:search`, run as `bazel run //tools/arm_layout:search -- --tubes --report`.
- The rest trunks are composed only inside `render/thruster_root_test.cc` (`trunkTo` / `restTrunk`): `sampleTube({thrusterStalk(mmOf(root.point), root.tangent, mmOf(pod.center), k_thruster_idle_axis, k_pod_outlet_depth_share * radius, k_thruster_stalk_radius_mm, thrusterArrivalReachMm(root, k_thruster_idle_axis)).curve}, k_thruster_stalk_samples, k_thruster_stalk_radius_mm, k_thruster_stalk_radius_mm)`. `render/thruster_root.hpp` `thrusterRoots(suit)` gives one root per pod of `suitThrusters(suit)`; heel pods have no trunk.
- Dependency rules (`scripts/dependency_rules.txt`): `tools/arm_layout` may reach `animation`, `game`, `kinematics`, `modelling`, `state` only; render is listed per target. The developer allows tools to depend on anything, as long as nothing depends on a tool.
- Issues touched (the orchestrator updates the files, the coder keeps the code links): ISSUE 26-10-19-02 (tube clearance residuals; its (a) figures are stale against the header), ISSUE 26-11-23-08 (tubes through ridge trunks; asks for "a public trunk-geometry accessor").

Measured on this tree (probes `generated/probe/handover-1/`, `-2/`, `-3/`, BASE fe5095d, all sanity lines passed):
- The production report still gives the header's figures exactly. The probe harness reproduces them on the 2 ms grid.
- The adaptive rule below with M = 20 mm finds the main-orb minimum within 0.55 mm of a 1/16 ms reference on every suit, slot and gun. It uses 342–379 shares per path on average and 410 at most, against 76 today.

## Design

### Adaptive shares

`tubeSampleShares(layout, keys)`:
- Start from the grid `i / N`, `N = lround(1 / k_tube_sample_share)` (75), `i = 0..N`.
- A gap `[a, b]` between consecutive shares splits at its midpoint, recursively, while both hold: `b - a > 1.5 * k_tube_sample_share_min`, and some corner of the folded gun box moves more than `k_tube_sample_move_mm` between `a` and `b`, on the incoming path (`tubeIncomingPoseOn`) or the outgoing path (`tubeOutgoingPoseOn`).
- The folded box is `weaponFoldedHalfExtents` about the posed box's rear-face centre, as the measure uses it today.
- Corners are matched by their signs along `right`, `up` and `forward`.
- So every gap is `k_tube_sample_share / 2^j` with `j` in 0..5, and every gap with `j < 5` moves no corner more than M.

Why corners: for a rigid move, the displacement of a box point is affine in the point, so its largest norm is at a corner. Every surface point therefore moves at most M per gap, and a 1-Lipschitz distance can dip below the sampled minimum by about M/2 at most (measured: 0.55 mm).

- `k_tube_sample_move_mm = 20.0`. Source: probe handover-3, the largest M of {20, 10, 5} whose worst error against the 1/16 ms reference is at most 2 mm (it is 0.55).
- `k_tube_sample_share_min = k_tube_sample_share / 32.0` (1/16 ms).
- `k_tube_sample_share` stays the grid. `tubeMaxStretch` and `measureLiftArmClearance` keep their own sampling.

### `measureTubePaths`

- **Sampling:** `measureTubePaths(layout, keys, sample_mm, extra = {})` samples at `tubeSampleShares(layout, keys)`. The time of a sample is `share * D`, D the suit's switch duration in ms. The leg lengths sum over consecutive shares; `held_step_mm` keeps its own 1 ms loop at pitches -60, 0, 60.
- **The extras state:** one internal helper builds it from `layout` (the existing loop at the start of `measureTubeClearance`), and `measureTubeClearance` calls the same helper.
- **New fields** (each `+inf` when there is nothing to measure):
  - `stowed_gun_mm`, `stowed_gun_ms`, `stowed_gun_incoming`: the switching folded box against the stowed box of every other gun in the extras state. Every other numbered slot whose `carrierClass` is small, medium or large counts. Its box is `idleWeaponPose(stowed, aim, t0, slot)`, `stowed` the extras state with the current slot melee and no switch.
    The distance is symmetric: the least, over the surface points of either box (`sample_mm` grid), of the point's signed distance to the other box. Then minus `k_tube_gun_inflation_mm`.
  - `extra_mm`, `extra_ms`, `extra_incoming`: the exact box-to-sphere signed distance of the folded box to each sphere of `extra`, minus the sphere's radius and `k_tube_gun_inflation_mm`.
  - `share_count`: `tubeSampleShares(layout, keys).size()` (per path).

### `measureTubeClearance`

`measureTubeClearance(layout, extra = {})` adds three fields, each the least of `|p - c| - r_s - r_tube` over the tube samples and over the spheres (`+inf` with none):
- `extra_mm[2]` per path, over the existing 1 ms samples and the same 33 tube samples with the root skip;
- `stow_extra_mm`, the stowed state's tubes of the measured gun's slot;
- `rest_extra_mm`, the drawn state's two rest stubs of that slot.

### `measureTubeRightArm(layout, sample_mm)`

On the table's keys (`*tubeSwitchKeys(suit, stow slot, gun)`):
- At every share `s` of `tubeSampleShares(layout, table keys)`, on each path where the key pose's `holder` (`tubeIncomingPoseOn` / `tubeOutgoingPoseOn` at `s`) is not `Holder::k_right_hand`.
- The state is the layout state switched at `t0`: incoming, current = `layout.slot` and `previous_slot` = melee; outgoing, current = melee and `previous_slot` = `layout.slot`. `now = t0 + llround(s * D_ns)` ns.
- The arm is `R = humanArmPoses(state, aim, now, {}, presentation).right`.
- `upper_arm_mm`: the capsule from `R.shoulder` to `R.elbow`, radius `max(radius, end_radius)` of the right `k_upper_arm` part of `suitCoreBody(suit)`.
- `forearm_mm`: the capsule from `R.elbow` to the midpoint of `R.elbow` and `R.wrist`, radius likewise from the right `k_forearm` part. The wrist half is left out, because it closes on the grip at the hand-over.
- Each value is the least, over the folded box's surface points (`sample_mm` grid), of the distance to the capsule, minus `k_tube_gun_inflation_mm`. Each comes with its time and its path.

### Trunks

New leaf target `//src/unbound/render:thruster_trunk` (`thruster_trunk.hpp`, `.cpp`):
- `restThrusterTrunks(suit)`: every non-heel pod's rest trunk, composed exactly as quoted under Current state, in `suitThrusters` order. The shoulder trunks are included: probe handover-3 measured 3.30 mm from a stowed medium-slot gun to a shoulder trunk on the medium, while the ridge trunks alone gave 154.31 there.
- `trunkObstacles(trunks)`: the samples as spheres.

The trunk samples are 12 spheres of 25 mm per trunk. Between two samples the union of spheres undercuts the swept tube by a few mm at most; the measure accepts that.

### Report

`tubeReport` builds `trunkObstacles(restThrusterTrunks(suit))` once per suit and passes it to `measureTubePaths` and `measureTubeClearance`. Per gun it prints, beside today's fields:
- `trunk` (gun), `stowed`, `shares`;
- in the tube part, `trunk` for each path, plus `stow trunk` and `rest trunk`;
- on the `lift arm` line, `right arm upper … forearm …` (each with in/out and ms) from `measureTubeRightArm(layout, k_tube_report_mm)`.

`tubeRowScore` passes no spheres and keeps its formula.

### Dependency edges

Add to `scripts/dependency_rules.txt`, beside the other `render:thruster_root` lines:
```
render:thruster_trunk -> animation
render:thruster_trunk -> modelling
render:thruster_trunk -> render:thruster_root
render:thruster_trunk -> render:thruster_stalk
render:thruster_trunk -> render:tube_path
tools/arm_layout -> render:thruster_trunk
```
Keep only the edges the final BUILD actually has (`scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` decide). Nothing in `src/` or `unbound/` may depend on `tools/`.

### Figures

The paragraph of measured figures leaves the `k_tube_rows` Doxygen and becomes the measured list in `measureTubePaths`' `\detail`, refreshed from the new report. `k_tube_rows` keeps one sentence that names `measureTubePaths` and `measureTubeRightArm` (animation/tube_layout.hpp) as the place of its measured figures, and its `\todo` links. The table header has 184 dependents, `tube_layout.hpp` 13, so later refreshes stop rebuilding the tree.

Expected figures on the shipped rows (probe handover-3, M = 10 except the main row at M = 20; the coder's M = 20 report must lie within 1 mm of each, or the coder stops and reports). L, M and H are light, medium and heavy; S and M after them are the small and medium slot.

| measure | L S | M S | M M | H S | H M |
|---|---|---|---|---|---|
| main orbs | 0.72 | -25.53 | 142.56 | -67.18 | 74.21 |
| trunks (gun, every non-heel trunk) | 6.28 | -11.43 | 3.30 | -52.78 | -12.78 |
| stowed guns (raw −5) | inf | 28.19 | -22.80 | -72.65 | -90.58 |
| right upper arm | -14.38 | -34.68 | -64.83 | 15.21 | -80.65 |
| right forearm, elbow half | -16.83 | -20.68 | -50.68 | 13.45 | -62.88 |

- Waist orbs (heavy, 1 ms in probe handover-1): small -1.41, medium -26.43; the adaptive value may be a little lower.
- Tubes against the ridge trunks alone (1 ms, probe handover-1): stowed 52.50 / 52.99 / 52.99 / 45.39 / 45.39; switch paths -35.73 / -30.49 / 52.99 / -40.11 / -2.72. The shoulder trunks may lower these.

### Public API sketch

`src/unbound/animation/tube_layout.hpp` (the file's top comment gains: "… against the core body, the thruster orbs, caller-given sphere obstacles, the other stowed guns and the right arm …"):

```cpp
/// \brief The largest move (mm) of any corner of a measured gun box between two consecutive
///   shares that `tubeSampleShares` leaves unsplit: 20 mm (engineering: the least main-orb
///   clearance found stays within 0.6 mm of a 1/16 ms reference on every shipped suit, slot and
///   gun).
inline constexpr double k_tube_sample_move_mm = 20.0;

/// \brief The finest gap `tubeSampleShares` splits down to: `k_tube_sample_share / 32` (1/16 ms
///   of the 150 ms switch).
inline constexpr double k_tube_sample_share_min = k_tube_sample_share / 32.0;

/// \brief A sphere obstacle for the tube measures: centre (mm) in the layout state's frame (the
///   body at rest at the origin facing +y: `x` right, `y` forward, `z` up, the frame of
///   `FrameOffsetMm` body offsets) and radius (mm).
struct TubeObstacleSphere {
    Vec3<double> center_mm;
    double radius_mm;
};

/// \brief The switch shares (path fractions in [0, 1]) at which `measureTubePaths` samples
///   `layout`'s gun on the paths of `keys`.
/// \detail With `N = lround(1 / k_tube_sample_share)`: starts from the grid `i / N`, `i = 0..N`;
///   a gap `[a, b]` of consecutive shares is split at `(a + b) / 2`, recursively, while `b - a >
///   1.5 k_tube_sample_share_min` and some corner of the folded gun box (`weaponFoldedHalfExtents`
///   of the gun about the posed box's rear-face centre; corners matched by their signs along
///   `right`, `up`, `forward`) moves more than `k_tube_sample_move_mm` between `a` and `b` on the
///   incoming path (`tubeIncomingPoseOn(state, {0, 1, 0}, layout.slot, keys, ·)`) or on the
///   outgoing path (`tubeOutgoingPoseOn`, same arguments). So the result is strictly ascending,
///   starts at 0 and ends at 1, contains every grid share `i / N`, every gap is `1 / (N 2^j)` for
///   some `j` in 0..5, and in every gap with `j < 5` no corner of either path's box moves more than
///   `k_tube_sample_move_mm`. Pure, deterministic.
/// \pre `layout` from `tubeLayoutState`; `keys`' directions unit within 1/1000.
[[nodiscard]] std::vector<double> tubeSampleShares(TubeLayoutState const& layout,
                                                   TubeSwitchKeys const& keys);
```

`TubePathMeasure` gains these fields (after `held_step_mm`), and its `\detail` changes the sampling sentence and adds them:

```cpp
    double stowed_gun_mm;
    double stowed_gun_ms;
    bool stowed_gun_incoming;
    double extra_mm;
    double extra_ms;
    bool extra_incoming;
    std::size_t share_count;
```
```cpp
/// (in TubePathMeasure's \detail, replacing "The samples: the incoming and the outgoing path of
///  the gun at every `k_tube_sample_share` of the switch, ends included, at pitch 0, zero motion."):
///   The samples: the incoming and the outgoing path of the gun at every share of
///   `tubeSampleShares(layout, keys)` (`share_count` of them per path), at pitch 0, zero motion;
///   a sample's time is its share times the suit's switch duration. `stowed_gun_mm`: the suit's
///   other stowed guns, placed as `measureTubeClearance` places them (the layout's loadout plus
///   its extras), each the box `idleWeaponPose` gives it with the current slot melee and no
///   switch, counted when its `carrierClass` is small, medium or large: the least, over the
///   surface points of either box (`sample_mm` grid), of the point's signed distance to the other
///   box, minus `k_tube_gun_inflation_mm`. `extra_mm`: the spheres of `extra`, exact box-to-sphere
///   signed distance minus the sphere's radius and `k_tube_gun_inflation_mm`. Each with the time
///   and path of its minimum (`*_ms`, `*_incoming`); `+inf` (time 0, not incoming) with nothing
///   to measure. Both are measurements, like `body_mm`.
```
```cpp
/// \brief The measure of `layout`'s gun on the paths of `keys` (see `TubePathMeasure`), with the
///   caller's sphere obstacles `extra` (none by default).
/// \pre `sample_mm > 0`; `keys`' directions unit within 1/1000; every sphere of `extra` has a
///   finite centre and `radius_mm >= 0`.
[[nodiscard]] TubePathMeasure measureTubePaths(TubeLayoutState const& layout,
                                               TubeSwitchKeys const& keys, double sample_mm,
                                               std::span<TubeObstacleSphere const> extra = {});
```

`TubeClearance` gains (after `rest_main_mm`), and its `\detail` adds:

```cpp
    std::array<double, 2> extra_mm;
    double stow_extra_mm;
    double rest_extra_mm;
```
```cpp
///   `extra_mm[i]`, `stow_extra_mm`, `rest_extra_mm`: as `main_mm[i]`, `stow_body_mm` and
///   `rest_main_mm` (same tubes, samples and root skip) against the spheres of `extra`: the least
///   `|p - c| - radius_mm - r` over tube samples `p` (tube radius `r`) and spheres; `+inf` with no
///   sphere. Measured, not promised.
/// \brief The tube clearance (`TubeClearance`) over the switches of `layout`'s gun, ... (as today),
///   with the caller's sphere obstacles `extra` (none by default).
/// \pre `layout` from `tubeLayoutState`; `extra` as `measureTubePaths`.
[[nodiscard]] TubeClearance measureTubeClearance(TubeLayoutState const& layout,
                                                 std::span<TubeObstacleSphere const> extra = {});
```

```cpp
/// \brief How close the switching gun comes to the right arm while the right hand does not hold
///   it: per capsule the least distance (mm) and the time (ms of the switch) and path of that
///   least.
struct TubeRightArmClearance {
    double upper_arm_mm;
    double upper_arm_ms;
    bool upper_arm_incoming;
    double forearm_mm;
    double forearm_ms;
    bool forearm_incoming;
};

/// \brief The right arm against `layout`'s switching gun on the table's keys
///   (`tubeSwitchKeys`).
/// \detail At every share `s` of `tubeSampleShares(layout, keys)` and on each path whose gun pose
///   at `s` (`tubeIncomingPoseOn` / `tubeOutgoingPoseOn`) has a `holder` other than
///   `Holder::k_right_hand`: the layout state switched at `t0` (incoming: current `layout.slot`,
///   `previous_slot` melee; outgoing: current melee, `previous_slot` `layout.slot`), at `now = t0
///   + llround(s D)` with `D` the suit's switch duration in ns, its right arm `R =
///   humanArmPoses(state, {0, 1, 0}, now, {}, presentation).right`. `upper_arm_mm`: the capsule
///   from `R.shoulder` to `R.elbow` with radius `max(radius, end_radius)` of `suitCoreBody`'s right
///   `k_upper_arm` part; `forearm_mm`: the capsule from `R.elbow` to the midpoint of `R.elbow` and
///   `R.wrist` with the right `k_forearm` part's radius likewise (the wrist half closes on the grip
///   at the hand-over and is not counted). Each: the least, over the surface points of the folded
///   gun box at `sample_mm`, of the point's distance to the capsule surface, minus
///   `k_tube_gun_inflation_mm`; negative means the inflated box meets the arm. `+inf` (time 0,
///   not incoming) when no sample qualifies. Measured, not promised. Pure.
/// \pre `layout` from `tubeLayoutState`; `sample_mm > 0`.
[[nodiscard]] TubeRightArmClearance measureTubeRightArm(TubeLayoutState const& layout,
                                                        double sample_mm);
```

`src/unbound/render/thruster_trunk.hpp` (new; top comment: "The rest thruster trunks as data for measurements outside the renderer: the trunk `thrusterRoots` composes, sampled, and as sphere obstacles for the tube measures. Read by the tube report and tests; the draw path keeps its own composition."):

```cpp
/// \brief One pod's rest trunk: the pod's index in `suitThrusters(suit)` and its samples.
struct RestTrunk {
    std::size_t pod;
    std::vector<TubeSample> samples;
};

/// \brief The rest trunk of every pod of `suit` but the heel pods (`k_heel_outer`,
///   `k_heel_inner`), in `suitThrusters` order.
/// \detail With `pod = suitThrusters(suit)[i]` and `root = thrusterRoots(suit)[i]`: `samples =
///   sampleTube({thrusterStalk(o(root.point), root.tangent, o(pod.center), k_thruster_idle_axis,
///   k_pod_outlet_depth_share * pod.radius, k_thruster_stalk_radius_mm,
///   thrusterArrivalReachMm(root, k_thruster_idle_axis)).curve}, k_thruster_stalk_samples,
///   k_thruster_stalk_radius_mm, k_thruster_stalk_radius_mm)`, `o` a `FrameOffsetMm` as `(right,
///   forward, up)` mm: the trunk at rest toward the idle axis to the rest orb centre, in the body
///   frame at rest (the frame of `TubeObstacleSphere`). CORE's lead-in inside the body and MERC's
///   stilts are not part of it. Thread safe, deterministic.
/// \pre `suit` valid.
[[nodiscard]] std::vector<RestTrunk> restThrusterTrunks(suit::SuitType suit);

/// \brief Every sample of `trunks` as a sphere (`center_mm`, `radius_mm`), trunk by trunk in
///   order. Pure.
[[nodiscard]] std::vector<TubeObstacleSphere> trunkObstacles(std::span<RestTrunk const> trunks);
```

`tools/arm_layout/tube_search.hpp` `tubeReport` `\brief` adds: "…, the gun against the suit's rest thruster trunks (`trunkObstacles(restThrusterTrunks(suit))`) and the other stowed guns, its share count, the tubes against the trunks per path, stowed and at rest, and on the lift line the right arm (`measureTubeRightArm` at `k_tube_report_mm`)". `tubeRowScore`'s `\brief` adds: "(the measure samples at `tubeSampleShares`; no sphere obstacles)".

`unbound/modelling/suit/tube_arms.hpp` `k_tube_rows` `\detail`: the sentence starting "Measured on these rows by `tools/arm_layout --tubes --report`" up to "waist -26.4 (28 ms in)." is replaced by: "Their measured clearances (switching gun against body, orbs, trunks, stowed guns and the right arm) are listed under `measureTubePaths` and `measureTubeRightArm` (animation/tube_layout.hpp); measured, not promised." Everything from "Promised and asserted:" on stays.

### Blast radius

| header | target | rdeps |
|---|---|---|
| `src/unbound/animation/tube_layout.hpp` | `//src/unbound/animation:tube_layout` | 13 |
| `src/unbound/render/thruster_trunk.hpp` (new) | `//src/unbound/render:thruster_trunk` | 0 |
| `tools/arm_layout/tube_search.hpp` | `//tools/arm_layout:tube_search` | 3 |
| `unbound/modelling/suit/tube_arms.hpp` (comment only) | `//unbound/modelling:tube_arms` | 184 |

The 184-target edit is one comment-only change and gets its own last step. About 10 changed files (`tube_layout.hpp`, `tube_layout.cpp`, `thruster_trunk.hpp`, `thruster_trunk.cpp`, `src/unbound/render/BUILD.bazel`, `tube_search.hpp`, `tube_search.cpp`, `tools/arm_layout/BUILD.bazel`, `scripts/dependency_rules.txt`, `tube_arms.hpp`). Three modules (animation, render leaf, tools) and about 80–120 coder turns.

Run time: `measureTubePaths` grows by about 4.5 to 5.4 times (shares per path 342–410 against 76). The `--tubes --report` run (about 10 s today) should stay under 2 minutes. `//src/unbound/animation:tube_switch_test` (size large) calls it once per gun and should stay within its timeout. The coder states both times in the measure step's commit message.

### Derived data

- The measured figures move from `k_tube_rows` to `tube_layout.hpp` (in scope, refreshed).
- No key, row, hold table, kernel hash, snapshot version or map changes.
- `tubeRowScore` values change because the sampling is finer; no row is re-searched here, so no shipped data moves.
- ISSUE 26-10-19-02 and 26-11-23-08 are refreshed by the orchestrator from the new report.

## Acceptance criteria

- `tubeSampleShares` exists with the Doxygen above; `k_tube_sample_move_mm == 20.0` and `k_tube_sample_share_min == k_tube_sample_share / 32` in `tube_layout.hpp`.
- `measureTubePaths` samples at `tubeSampleShares`. With `extra` empty, its `body_mm`, `main_mm` and `waist_mm` are at most what the same function gave on the 76-share grid (the grid shares are a subset), on every suit, slot and gun.
- `measureTubePaths`, `measureTubeClearance` and `measureTubeRightArm` carry the new fields and parameters with the Doxygen above. The existing callers compile unchanged: `extra` defaults to empty.
- `render/thruster_trunk.hpp` exists as a leaf target. `restThrusterTrunks` returns one entry per non-heel pod of every suit, in order, composed as its `\detail` says.
- `bazel run //tools/arm_layout:search -- --tubes --report` prints, per gun, the trunk, stowed-gun, share-count and right-arm figures and the tube trunk figures. The report's least values per suit and slot lie within 1 mm of the expected-figures table above. The commit message of the measure step quotes the report's per-slot least lines.
- `k_tube_rows`' Doxygen holds no measured clearance figure and names `measureTubePaths` and `measureTubeRightArm`. `measureTubePaths`' Doxygen lists the refreshed figures per suit and slot, with the time and path of each.
- No value in `k_tube_rows`, `tube_switch.*`, `human_arm_pose.*`, `hold_table.*` or `thruster_root.*` changes (`git diff --stat` shows none of these but the `tube_arms.hpp` comment).
- `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass; `tools/run_tests.sh` is green.

## Test contract

`tubeSampleShares(layout, keys)`, on every suit, slot and gun of `tubeSlotGuns` with the table keys:
- strictly ascending, first 0, last 1;
- every grid share `i / N` is present (`N = lround(1 / k_tube_sample_share)`);
- every gap equals `1 / (N 2^j)` for some `j` in 0..5 (within 1e-12);
- for every gap with `j < 5`, the corner move of the folded box on both paths (recomputed by the test from `tubeIncomingPoseOn`, `tubeOutgoingPoseOn` and `weaponFoldedHalfExtents`) is at most `k_tube_sample_move_mm`;
- for every gap that is split (any share strictly inside a grid gap), the grid gap's own corner move exceeds `k_tube_sample_move_mm`;
- the same call twice gives the same vector.
- Boundary: a gun whose path moves no corner more than M within a grid gap keeps that gap unsplit (assert on any grid gap with no inner share that its corner move is at most M).

`measureTubePaths(layout, keys, sample_mm, extra)`:
- `share_count == tubeSampleShares(layout, keys).size()`.
- Relation to the grid: `main_mm` and `waist_mm` are at most the least box-to-orb clearance the test computes at the 76 grid shares from the public pose functions. Exact box-to-sphere, so compare within 1e-9.
- `extra` empty: `extra_mm` is `+inf`, and every other field equals the call without the argument.
- One sphere at a sampled box surface point (taken from `tubeIncomingPoseOn` at a grid share), radius 10: `extra_mm <= -10 - k_tube_gun_inflation_mm + 1e-9`.
- One sphere 2 m to the right (`(2000, 0, 1000)` mm), radius 10: `extra_mm` is positive and finite.
- `stowed_gun_mm` is `+inf` exactly when the extras state has no other small, medium or large stowed gun (the light's small slot has none: probe value inf). Otherwise it is finite.
- `extra_ms` and `stowed_gun_ms` lie in `[0, D]`.
- Precondition violations (`sample_mm <= 0`, non-finite sphere): undefined; not tested.

`measureTubeClearance(layout, extra)`:
- `extra` empty: `extra_mm` is `{+inf, +inf}`, `stow_extra_mm` and `rest_extra_mm` are `+inf`, and the other fields equal today's.
- `extra = trunkObstacles(restThrusterTrunks(suit))`: all three finite on every suit. Log them, don't assert a sign (measured).

`measureTubeRightArm(layout, sample_mm)`:
- On every suit, slot and gun: both values finite (every path has samples where the right hand does not hold the gun), and both times in `[0, D]`.
- The minimum's path and time never fall on a sample where the key pose's holder is the right hand. Assert by recomputing the holder at the reported time (`p = ms / D`) with the table keys.
- Log the values, don't assert their sign.

`restThrusterTrunks(suit)` (new `src/unbound/render/thruster_trunk_test.cc`):
- One entry per pod whose role is not a heel role, `pod` ascending, and every heel pod absent.
- Each entry's samples equal the composition in the `\detail`, recomputed in the test from the public pieces (`thrusterRoots`, `thrusterStalk`, `sampleTube`, `thrusterArrivalReachMm`), sample by sample within 1e-9.
- `trunkObstacles` has one sphere per sample, in order, with the sample's centre and radius.
- Smoke: the light, medium and heavy each give a non-empty list.

Smoke (through the app's entry point for this data, the tool): run `tubeReport(suit, k_tube_rows[suit])` for each suit. Every gun line contains the trunk, stowed, shares and right-arm fields (match on the field names in the `\brief`, not on the format).

Must not be tested: the constant values 20 and /32 beyond their stated relation; any measured clearance figure or its sign; the report's column layout; exact share counts.

## Playtest steps

None: this plan changes no pose and nothing drawn.

## Sequencing

1. **Render leaf:**
   - add `src/unbound/render/thruster_trunk.{hpp,cpp}` and its `cc_library` (`visibility` public) in `src/unbound/render/BUILD.bazel`;
   - it includes `tube_layout.hpp` for `TubeObstacleSphere`, so this step first declares `TubeObstacleSphere` (only the struct) in `tube_layout.hpp`;
   - add the `render:thruster_trunk -> …` rules.

   Builds on its own; the tester's `thruster_trunk_test` comes after.
2. **Adaptive sampling** in `tube_layout`: `k_tube_sample_move_mm`, `k_tube_sample_share_min`, `tubeSampleShares`, and `measureTubePaths` sampling at it with `share_count`. Builds; the tube tests stay green, because their asserted clauses (reach, `held_step_mm`, lift arm, tube promises) do not read the changed samples.
3. **New measures:**
   - the shared extras-state helper;
   - `stowed_gun_*` and `extra_*` in `measureTubePaths`;
   - `extra_mm`, `stow_extra_mm`, `rest_extra_mm` in `measureTubeClearance`;
   - `TubeRightArmClearance` and `measureTubeRightArm`.
4. **Tool:**
   - `tube_search` deps gain `//src/unbound/render:thruster_trunk`;
   - add the `tools/arm_layout -> render:thruster_trunk` rule;
   - `tubeReport` prints the new fields; `tubeRowScore`'s Doxygen sentence.

   Run the report and compare with the expected-figures table; outside 1 mm, stop and report. The commit message quotes the per-slot least lines and the report and `tube_switch_test` run times.
5. **Figures in `tube_layout.hpp`:** the refreshed measured list under `measureTubePaths` and `measureTubeRightArm`.
6. **`tube_arms.hpp`:** the comment-only replacement in `k_tube_rows` (184 dependents; its own commit, last).

Runs in parallel with `PLAN-backside-finish` and `PLAN-backside-slide-rows`: disjoint files, except that `slide-rows` may touch `thruster_root_test.cc`, which this plan does not. It does not run in parallel with any plan that edits `tube_layout.*` or `tools/arm_layout/tube_search.*`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probes handover-1..3, BASE fe5095d, sanity passed), and every criterion was recomputed from them.
- [x] Current state cited from `tube_layout.{hpp,cpp}`, `tube_search.{hpp,cpp}`, `thruster_root.hpp`, `thruster_root_test.cc`, `tube_arms.hpp`, `dependency_rules.txt`, BUILD files.
- [x] The search premise (adaptive sampling error and cost) carries probe handover-3; derived data listed.
- [x] No playtest; issue IDs 26-10-19-02 and 26-11-23-08 exist; no coder step says "with tests".
- [x] New edges named; render leaf to animation and modelling is the direction the existing render targets use; nothing depends on `tools/`.
- [x] Blast radius filled in; the 184-target comment edit is the last step of its own; about 10 files.
- [x] No simulation code touched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
