# PLAN-joint-limits-neck: the joint-limit model knows the neck rule

Status: ready
Pair: low
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md ("transition from upper body to neck looks highly unnatural ... shall be more human-like"); second of the three plans the developer's direction of 2026-11-16 was cut into (docs/plans/PLAN-RUNWAY-visual-fidelity.md, neck series).
Concept sources: none (no guidance row describes the joint-limit model; no deviation file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

**Starts only after `PLAN-look-neck-hip-mechanism` is merged.** It uses `BodyMotion::neck_pitch`, `lookNeckPitch` and `k_look_neck_share` from that plan. If `git grep -n lookNeckPitch unbound/kinematics/look_rig.hpp` finds nothing, stop and report.

## Goal

The joint-angle and joint-limit code shall treat a neck pitched by the look rig's rule as a valid trunk, rebuild a trunk with that rule, and bake tables that stay sound when the neck moves. Today a pitched neck is an "inconsistent" trunk. With the neck share at its current value 0 nothing changes: every verdict, every clamp result and the three baked tables are bit-identical. The follow-up `PLAN-look-down-numbers` then sets the share without touching this code.

## Scope

- In:
  - `jointAngles`: `trunk_consistent` asks for the neck pitched by `lookNeckPitch(head_pitch)` instead of the neck's axes equal to the chest's.
  - `clampToJointLimits`' trunk step and the generator's trunk pose set `neck_pitch` by the same rule.
  - The generator: the core neck part is a moving part of the arm's envelope field when `k_look_neck_share > 0` (a static part otherwise, as today); the sweep bounds of the head, jaw and neck grow by the neck's swing.
  - Two BUILD deps on `//unbound/kinematics:look_rig`.
- Out (non-goals and follow-ups):
  - Any change of `k_look_neck_share` or `k_head_pitch_range`: `PLAN-look-down-numbers`.
  - `TrunkAngles` gets no neck field: the neck is a function of the head pitch.
  - `hip_back` needs nothing here: it moves the pelvis and everything above it by one vector and re-poses the legs, which the model already reads as leg directions.
  - ISSUE 26-10-05-02 (clamp cost) and ISSUE 26-10-05-06 (test nits) stay as they are.
  - No new test of yours; tests are the tester's.

## Current state

Read from the code at `4369f95`.

- `src/unbound/animation/joint_angles.cpp`, `jointAngles`: `trunk_consistent` requires, among other things, `near(neck.right, chest.right) && near(neck.forward, chest.forward) && near(neck.up, chest.up)` (`near`: difference of unit axes at most `k_trunk_tolerance`, 1e-6). The header's `\detail` says "each of the neck's three axes is within 1e-6 of the chest's".
- `src/unbound/animation/joint_limits.cpp`, `clampedTrunk` (the trunk step of `clampToJointLimits`): builds a `BodyMotion` with `torso_pitch` and `head_pitch` only and takes abdomen, chest, neck and head from `torsoSkeletonPose`.
- `src/unbound/animation/joint_limit_build.cpp`:
  - `trunkPose(suit, torso_deg, head_deg)`: the same two fields.
  - `k_arm_static {k_yoke, k_chest, k_neck}`, `k_arm_moving {k_head, k_jaw, k_abdomen, k_pelvis}`, `k_leg_static {k_pelvis}`, `k_leg_moving {k_abdomen, k_chest, k_yoke, k_neck, k_head, k_jaw}`; `static_assert(!movingAdjacent(...))` for both kinds.
  - `partSpeeds(suit, kind, part)`: the head and jaw turn about the head joint only (`d_h`); in the leg's frame the neck is rigid on the chest.
  - `movingGroups` poses each moving part at the sub-interval centres through `trunkPose` and gives it the sweep `speed[0] * t.half_rad + speed[1] * h.half_rad`.
- The core neck part is the capsule `j[k_neck]` to `j[k_head]` on bone `k_neck` (`unbound/modelling/suit/body.hpp`, `bodyPartBones`: `{k_neck, k_head}`). It is not `partsAdjacent` to any arm part (the upper arm's parent is the chest, the neck's too; siblings do not touch), so the arm's `static_assert` holds with the neck in the moving list (probe `neck-7`: it compiled).
- Deps today (`src/unbound/animation/BUILD.bazel`): `:joint_limits` has `//unbound/kinematics:look_rig`; `:joint_angles` and `:joint_limit_build` do not (they reach `k_waist_abdomen_share` through `body_motion.hpp`).
- The only writers of `BodyMotion::head_pitch` are `applyLookPose`, `approachBodyMotion` (`body_motion_drive.hpp`), `clampedTrunk` and `trunkPose`. After the mechanism plan the first two set `neck_pitch = lookNeckPitch(head_pitch)`; this plan does the same for the other two.
- Callers of the verdicts: `held_arm_model.cpp` and `tools/arm_layout/hold_search.cpp` read `limb_ok` only; nothing calls `clampToJointLimits` per frame (ISSUE 26-10-05-02).

## Design

One module (`src/unbound/animation`), three translation units and their headers, no new file. New dependency edges `:joint_angles -> //unbound/kinematics:look_rig` and `:joint_limit_build -> //unbound/kinematics:look_rig` (the direction `:joint_limits` already has). Presentation only: no simulation code reads the joint-limit model; no thread, config, key, wire or map change.

### The rule

The neck bone is the chest's frame pitched about the chest's `right` by `lookNeckPitch(head_pitch)` (radians, positive up; `unbound/kinematics/look_rig.hpp`). A trunk is consistent only with that neck. Whoever builds a trunk from the two trunk angles sets `BodyMotion::neck_pitch = lookNeckPitch(head_pitch)`.

### Why the tables stay sound when the neck moves

In the arm's parent frame (the chest) the neck part turns about the neck joint `N` at `k_look_neck_share` per unit of head pitch (only while the head pitch is negative; bounding it at that rate everywhere is safe), and the head joint rides the neck: a head or jaw point moves at most `d_h + k_look_neck_share * |H - N|` per radian of head pitch (`d_h` its distance to the head joint `H`). In the leg's parent frame (the pelvis) the torso's turn carries points whose distance to the chest's pivot line is larger than at rest by at most the neck's largest swing `s = k_look_neck_share * max(0, -head_pitch.min)` (radians) times their distance to `N`. These are the only terms added, and each is `+ 0.0` or `* 0.0` when the share is 0, so the share-0 arithmetic gives today's values bit for bit. `lookNeckPitch` returns `-0.0` for a negative head pitch at share 0; `torsoSkeletonPose` skips the neck on `neck_pitch != 0.0`, which `-0.0` does not satisfy.

### Probe results

- `generated/probe/neck-7/` (BASE `4369f95`, sanity held, no fixes): this design on the follow-up's numbers (share 0.5, head limit 75 degrees). `joint_angles_test`, `joint_limits_test` and `//src/unbound/app:joint_limits_scenarios_test` pass; `joint_limit_build_test` fails only in `TrunkPartsTest.TheStaticAndMovingListsAreTheDocumentedParts`, which pins the lists. Both `static_assert`s compile with the neck in the arm's moving list.
- `generated/probe/neck-8/` (BASE `1befb8f`, no fixes; its sanity line on the hold search's absolute counts failed, so no count of it is used): the medium's hold search fails on the identical samples with the neck moving and with the neck static, so the moving neck takes no hold away. Not established: that the control's tables were regenerated rather than served from the disk cache of an identical earlier build.

### Public API sketch

`src/unbound/animation/joint_angles.hpp`, `jointAngles`: in `\detail` replace "and each of the neck's three axes is within 1e-6 of the chest's" by

```
///   and the neck is the chest's frame pitched about the chest's `right` by
///   `lookNeckPitch(head_pitch)` (kinematics/look_rig.hpp): `|N.right - C.right| <= 1e-6` and
///   `|atan2(dot(N.forward, C.up), dot(N.forward, C.forward)) - lookNeckPitch(head_pitch)| <=
///   1e-6`, with `head_pitch` the value extracted above.
```

and replace the sentence "For every pose `torsoSkeletonPose` or `posedSkeleton` returns, `trunk_consistent` is true and ..." by

```
///   For every pose `torsoSkeletonPose` or `posedSkeleton` returns for a motion whose
///   `neck_pitch` is `lookNeckPitch` of its `head_pitch` (every motion `applyLookPose` and
///   `approachBodyMotion` produce), `trunk_consistent` is true and `trunk` equals the motion's
///   `torso_pitch` and `head_pitch` within 1e-9; for a `neck_pitch` further than 1e-6 from that
///   rule it is false and `trunk` is still those two values.
```

Signature unchanged. `JointAngles`' comment stays true.

`src/unbound/animation/joint_limits.hpp`, `clampToJointLimits`: in the Trunk bullet replace "with that torso and head pitch (every other motion field zero)" by "with that torso and head pitch and `neck_pitch = lookNeckPitch` of that head pitch (every other motion field zero)". Signature unchanged; the Result sentence stays true.

`src/unbound/animation/joint_limit_build.hpp`:

```cpp
/// \brief The trunk parts of the core layer that are rigid in `kind`'s parent frame: arm `k_yoke`,
///   `k_chest`, and `k_neck` when `k_look_neck_share == 0` (the neck then never leaves the chest's
///   frame); leg `k_pelvis`. Pure.
[[nodiscard]] std::span<BodyPartKind const> staticTrunkParts(LimbKind kind);

/// \brief The trunk parts of the core layer that move in `kind`'s parent frame with the trunk
///   angles: arm `k_head`, `k_jaw` (head pitch), `k_abdomen`, `k_pelvis` (torso pitch), and
///   `k_neck` (head pitch) when `k_look_neck_share > 0`; leg `k_abdomen`, `k_chest`, `k_yoke`
///   (torso pitch), `k_neck`, `k_head`, `k_jaw` (both; the neck with head pitch only when
///   `k_look_neck_share > 0`). A part is in exactly one of the two lists of a kind or in neither.
///   The backpack is never a trunk part. No limb part is `partsAdjacent` to any of them. Pure.
[[nodiscard]] std::span<BodyPartKind const> movingTrunkParts(LimbKind kind);
```

`buildEnvelopeField`: in `\detail`, "through `torsoSkeletonPose` (zero motion except the two angles)" becomes "through `torsoSkeletonPose` (zero motion except the two angles and `neck_pitch = lookNeckPitch` of the head pitch)", and after "the head about the head joint (`H`) at 1 per `head_pitch`" add:

```
///   The neck turns on the chest about the neck joint (`N`) at `k_look_neck_share` per
///   `head_pitch` and carries the head joint, so a neck point moves at `k_look_neck_share` times
///   its distance to `N`, and a head or jaw point at its distance to `H` plus `k_look_neck_share
///   * |H - N|`. Under the torso's turn the neck's swing, at most `s = k_look_neck_share * max(0,
///   -head_pitch.min)` radians, puts a neck point up to `s` times its distance to `N`, and a head
///   or jaw point up to `s * |H - N|`, farther from the chest's pivot line than at rest; those
///   distances enter the torso speeds.
```

`buildLimbLimitTree` and `buildJointLimitTable`: Doxygen unchanged (they name the two lists).

Internal, but the implementation is this function (from probe `neck-7`); `PivotLines` gains `std::array<double, 2> neck` = `{0.0, mmOf(p.neck_up)}` and `movingGroups` passes its `head_pitch`:

```cpp
/// \brief The speeds (mm per radian) of `part`'s fastest point in `kind`'s parent frame per unit
///   of torso pitch (`[0]`) and head pitch (`[1]`), for head pitches in `head_pitch` (degrees).
std::array<double, 2> partSpeeds(suit::SuitType suit, LimbKind kind, BodyPart const& part,
                                 AngleRange head_pitch) {
    PivotLines const lines = pivotLines(suit);
    std::array<std::array<double, 2>, 1> const head{lines.head};
    std::array<std::array<double, 2>, 1> const neck{lines.neck};
    double const share = k_waist_abdomen_share;
    double const neck_share = k_look_neck_share;
    double const swing = neck_share * std::max(0.0, -head_pitch.min) * k_rad_per_deg;
    double const hn = planeDistance(lines.head, lines.neck);
    double const d_a = farthestFrom(part, lines.abdomen);
    double const d_h = farthestFrom(part, head);
    double const d_n = farthestFrom(part, neck);
    bool const head_part = part.kind == BodyPartKind::k_head || part.kind == BodyPartKind::k_jaw;
    bool const neck_part = part.kind == BodyPartKind::k_neck;
    double const d_e = farthestFrom(part, lines.chest) + (neck_part ? d_n * swing : 0.0);
    double const ae = farthestBetween(lines.abdomen, lines.chest);
    double const he = farthestBetween(head, lines.chest) + (hn * swing);
    if (kind == LimbKind::k_arm) {
        if (head_part) return {0.0, d_h + (neck_share * hn)};
        if (neck_part) return {0.0, neck_share * d_n};
        if (part.kind == BodyPartKind::k_abdomen) return {(1.0 - share) * d_e, 0.0};
        return {(share * d_a) + ((1.0 - share) * (d_a + ae)), 0.0};
    }
    if (part.kind == BodyPartKind::k_abdomen) return {share * d_a, 0.0};
    if (head_part) {
        return {((1.0 - share) * (d_h + he)) + (share * (d_h + he + ae)),
                d_h + (neck_share * hn)};
    }
    return {((1.0 - share) * d_e) + (share * (d_e + ae)), neck_part ? neck_share * d_n : 0.0};
}
```

The part lists: keep today's four arrays for `k_look_neck_share == 0` and add the arm's two for a moving neck (`k_arm_static_moving_neck {k_yoke, k_chest}`, `k_arm_moving_with_neck {k_head, k_jaw, k_neck, k_abdomen, k_pelvis}`); `staticTrunkParts` and `movingTrunkParts` return the second pair for the arm when `k_look_neck_share > 0.0`. Add `static_assert(!movingAdjacent(LimbKind::k_arm, k_arm_moving_with_neck), ...)` beside the two existing ones, so both variants are checked whatever the share.

### Blast radius

`bazel query 'rdeps(//..., <target>)'`, counted at `4369f95`:

| Target | Dependents |
|---|---|
| `//src/unbound/animation:joint_angles` | 35 |
| `//src/unbound/animation:joint_limits` | 33 |
| `//src/unbound/animation:joint_limit_build` | 20 |

No shared header outside this subtree is edited. Every step that changes one of the three regenerates the three baked tables (`joint_limits_<suit>.jlt`, in parallel, 7 to 9 minutes each; probe `neck-7`), so the plan has two code steps, not six.
Expected size: 7 changed files (three `.cpp`, three `.hpp`, `BUILD.bazel`), 1 module, about 35 coder turns.

### Derived data

- The baked joint-limit tables (`bazel-bin/src/unbound/animation/joint_limits_{light,medium,heavy}.jlt`, build outputs, not checked in): in scope as a check, their bytes do not change.
- Nothing else: no kernel hash, snapshot version, hold table, steady interval or STATUS version block depends on this code at share 0.

## Acceptance criteria

- `tools/run_tests.sh` passes with no existing test file changed by the coder.
- The three `.jlt` files are byte-identical before step 1 and after step 2: the commit message of step 2 carries the six `sha256sum` values (three before, three after), and they are pairwise equal. If they differ, the share-0 path is not today's arithmetic: fix that, do not accept the new tables.
- `git grep -n "neck.forward, chest.forward\|neck.up, chest.up" src/unbound/animation/joint_angles.cpp` finds nothing; the neck condition is the pitch rule through `lookNeckPitch`.
- `lookNeckPitch` is called in exactly three places of the diff: `jointAngles`, `clampedTrunk`, the generator's `trunkPose`. `k_look_neck_share` is read only in `joint_limit_build.cpp` (`partSpeeds` and the two list functions).
- `partSpeeds` is the function of the API sketch.
- For every suit (light, medium, heavy), a trunk posed with `neck_pitch = lookNeckPitch(head_pitch)` is `trunk_consistent` and one with a `neck_pitch` 1e-3 rad off the rule is not (the tester's cases).
- The Doxygen of `jointAngles`, `clampToJointLimits`, `staticTrunkParts`, `movingTrunkParts` and `buildEnvelopeField` reads as sketched.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass with the two new edges.

## Test contract

"Every suit" is light, medium and heavy. Test helpers that pose a trunk from two angles set `neck_pitch = lookNeckPitch(head_pitch)`.

- `jointAngles`, every suit, poses from `torsoSkeletonPose` with a hand-built `BodyMotion` (torso pitch in and out of `k_torso_pitch_range`; head pitch classes `> 0`, `== 0`, `< 0`):
  - `neck_pitch = lookNeckPitch(head_pitch)`: `trunk_consistent`, trunk angles recovered within 1e-9.
  - `neck_pitch` off the rule by `+1e-3` and by `-1e-3` rad: not consistent; trunk angles still recovered within 1e-9.
  - Tolerance: off by `5e-7` rad consistent, off by `2e-6` rad not (the bound is 1e-6; the two values sit clear of rounding).
  - The neck frame of a consistent pose turned by 1e-3 rad about the chest's `forward`, and about the chest's `up`: not consistent.
  - Limb directions are the same for the on-rule and the off-rule neck (the neck enters no limb).
- `withinJointLimits`, `withinAnatomy`: an in-range trunk with the neck off the rule has `trunk_ok == false` and the `limb_ok` of the on-rule pose.
- `clampToJointLimits`, every suit, on the baked table:
  - on-rule, in-range, limbs allowed: returned bit for bit (existing case).
  - neck off the rule, angles in range: the result is `trunk_consistent`, its trunk angles are the input's within `k_clamp_inset_deg`, the pelvis and the leg bones are the input's bit for bit, the arms keep their directions relative to the chest (1e-9), and clamping the result again returns it unchanged.
  - head pitch out of range below and above: the result is `trunk_consistent` (so its neck is `lookNeckPitch` of the clamped head pitch) and `all_ok`.
- `staticTrunkParts`, `movingTrunkParts`: relations, not lists pinned to today's share. `k_neck` is in the arm's moving list iff `k_look_neck_share > 0`, otherwise in its static list, never in both; `k_yoke`, `k_chest` static and `k_head`, `k_jaw`, `k_abdomen`, `k_pelvis` moving for the arm; the leg's lists as documented; no backpack; no limb part `partsAdjacent` to a moving part. The existing case that pins the arm's lists is rewritten to these relations.
- `buildEnvelopeField` / `envelopeLowerBoundMm`: the existing lower-bound property (at sampled trunk angles in the ranges, the bound is at most the exact `bodyPartOutsideMm` distance to every moving part posed there) with the trunk posed by the rule. It must hold for whatever value `k_look_neck_share` has.
- Smoke: `//src/unbound/app:joint_limits_scenarios_test` passes unchanged (walking, skiing and looking with a gun, checked and clamped every frame, on the baked tables).
- Must not be tested: the value of `k_look_neck_share`; that it is zero; speeds, sweeps, node counts or byte hashes of the tables; `partSpeeds`, `trunkPose`, `clampedTrunk` or any other internal directly.
- Not covered by a test here: the generator's moving-neck path runs only when the share is positive. Probe `neck-7` ran it against these same test targets; `PLAN-look-down-numbers` runs them again when it sets the share.

## Playtest steps

None. No pose, table or picture changes.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green on its own. Before step 1, build the tables on the untouched tree and note their checksums: `bazel build //src/unbound/animation:joint_limit_tables && sha256sum bazel-bin/src/unbound/animation/joint_limits_*.jlt`.

1. `src/unbound/animation/BUILD.bazel` (add `"//unbound/kinematics:look_rig"` to the deps of `:joint_angles` and `:joint_limit_build`), `joint_angles.hpp`, `joint_angles.cpp` (include `unbound/kinematics/look_rig.hpp`; the neck condition), `joint_limits.hpp`, `joint_limits.cpp` (`clampedTrunk` sets `motion.neck_pitch = lookNeckPitch(motion.head_pitch)`). One commit.
2. `joint_limit_build.hpp`, `joint_limit_build.cpp` (include `unbound/kinematics/look_rig.hpp`; `trunkPose` sets `neck_pitch`; the two arm lists and their `static_assert`; `PivotLines::neck`; `partSpeeds`; `movingGroups` passes `head_pitch`). One commit, with the six checksums in its message.

Cannot run side by side with a plan that edits these six files. Disjoint from `PLAN-hand-follow` unless that plan touches `joint_limits.*`; the orchestrator checks.

## Out of scope / follow-ups

- `PLAN-look-down-numbers` (next, not written): sets `k_look_neck_share`, `k_look_neck_down_limit_deg` and `k_look_hip_back_share` and re-makes the data. Two things it inherits from here: the arm's table then takes the neck as a moving part (table generation was 433 to 536 s per suit on a loaded machine in `neck-7`), and the hold search is not used: today's baked hold curves keep every hard rule on the model with the moving-neck tables in all 12 classes (probe `generated/probe/neck-10/`, BASE `92e9d6d`, sanity held), so only the residual and yield lists are re-made.
- The generator's moving-neck path has no test while the share is 0. Making the share a parameter of the generator's public functions would give one, at the price of a wider API; not done.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no signature or precondition changes).
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line (`neck-7`); what `neck-8` could not establish is named; derived data is listed.
- [x] No playtest ID is claimed; the issues named exist; no "with tests" in coder steps.
- [x] New dependency edges named and in the direction a sibling target already has; no include cycle.
- [x] Blast radius filled in; the plan fits the size limit.
- [x] Simulation invariants hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
