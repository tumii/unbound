# PLAN-throw-in-view: the throw ends on a release point inside the first-person frame

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md); developer decisions of 2026-11-16: "the authored throw animation is weak ... just coding the raised back position and a throwing position that is barely in view again"; the release point of the simulation moves with it; the arm holds there 60 ms.
Concept sources: none. `guidance/unbound - gunplay.csv` names throwing ("you can throw the flag like a grenade") but no release point; no `deviation-*` or `under-playtest-*` file touches it.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A thrown item leaves from a point the thrower sees: the release point (`throwOffset`) becomes a literal per suit inside the 90 degree, 16:9 first-person frame, and the drawn arm ends its swing with the hand on it and rests there before it returns.
The throw is two coded poses: the raised-back pose (`k_fling_ready`) and the hand on the release point. The follow-through pose is removed.
This plan runs before `PLAN-arm-pose-continuity.md` (same files).

## Scope

- In:
  - `throw_offset` as a literal row input per suit (simulation change: grenades, hover mines and thrown flags spawn there).
  - `armPose`'s throwing `k_return`: hold the release pose, then back through `k_fling_ready` to idle.
  - Removal of `derivedArmReleaseOffset`, `derivedThrowOffset`, `ArmKeyframe::k_follow_through_level`, `k_arm_follow_through_deg`.
- Out (non-goals):
  - The windup, the swing's timing (`k_arm_throw_swing_ns`, `k_arm_throw_return_ns`), the placing path, the flag poses, the two-segment arm.
  - Throws aimed below -60 degrees still start inside the thrower (ISSUE 26-09-29-08 stays open).
  - No serialized field, snapshot version or replay format change.

## Current state

- `unbound/modelling/suit/suit_geometry.hpp` (`//unbound/modelling:suit`): `SuitGeometry::throw_offset` is `derivedThrowOffset(arm_root, derivedArmReleaseOffset(l), eyeRestPoint(body_proportions))`, set in `makeSuitGeometry`; the row check requires `throw_offset.right > 0` and equality with that derivation; `SuitGeometryInputs` has no throw field. `throwOffset(suit)` reads the row.
- `unbound/kinematics/weapon_pose.hpp`: `throwOrigin(state, aim_dir)` = `eyePoint(state)` plus `throwOffset` in the aim basis. Read by `physics/projectile.cpp` and `physics/action_gate.cpp`, and by `armPose`.
- `src/unbound/animation/arm_pose.cpp`, throwing branch: `k_throw` blends `FK(k_fling_ready)` to `release = armReachJoints(root, throwOrigin, lengths, world(k_release_level d1))`; `k_return` blends release to `follow` (hand segment 30 degrees lower) for `p < k_arm_follow_through_share`, then to `FK(k_fling_ready)` until `k_arm_return_fling_share`, then to idle.
- `src/unbound/animation/arm_rig.hpp`: `ArmKeyframe::k_follow_through_level` and `k_arm_follow_through_deg` are read only by the follow pose and by `arm_rig_test.cc`; `k_release_level` stays in use as the elbow hint.
- Measured today (probe below; offsets as right, up, forward in mm; `hx = right / forward`, frame edge 1.0; `vy = up / forward`, frame edge 0.5625):

| Suit | `throwOffset` | hx | vy |
|---|---|---|---|
| light | (229, 123, 234) | 0.98 | 0.53 |
| medium | (229, 98, 197) | 1.16 | 0.50 |
| heavy | (459, 158, 220) | 2.09 | 0.72 |

- ISSUE 26-11-09-04: `armPose`'s release paragraph cites arm lengths of 1020 and 1300 mm; the arm is 800 mm on every suit.

## Design

### Numbers

| Suit | `throw_offset` (right, up, forward) mm | hx | vy | farthest from the arm root, any pitch | capsule clearance at pitch -60 (today) |
|---|---|---|---|---|---|
| light | (200, 113, 250) | 0.80 | 0.45 | 675.0 mm | 377.3 mm (385.5) |
| medium | (200, 38, 250) | 0.80 | 0.15 | 667.1 mm | 114.2 mm (146.1) |
| heavy | (240, 135, 300) | 0.80 | 0.45 | 772.1 mm | 16.6 mm (69.9) |

Source: `generated/probe/throw-in-view-1/`, BASE `2cb6a1e`. 72 candidates per suit (forward 250 to 500 mm, hx 0.6 to 0.8, vy 0 to 0.45), look along the aim, zero body motion, pitch -89 to 89.
- Rule fixed before the run: reach at most 799 mm at every pitch; round clear of the capsule for pitch >= -60 (the existing invariant); release pose and swing no more than 5 mm deeper in head or body than today's at the same pitch within +-45 degrees; then the largest hx, then the largest vy.
- Light and heavy are the rule's picks. Light: 3.0 mm deeper in the head and 2.8 mm in the body than today at worst. Heavy: no deeper than today within +-45 degrees; 27.1 mm deeper in the body at some pitch beyond.
- Medium: no candidate met the 5 mm rule. The row is the hx 0.8 candidate with the smallest excess: 1.9 mm into the helmet (today clear by 2.7 mm) and 9.8 mm deeper in the body (51.1 against 41.7 mm, the yoke the root rests on). Accepted as a measured residual.
- No single offset serves all suits: the heavy needs forward >= 300 mm and a high point to clear its capsule, and at 300 mm the light and medium go 12 to 27 mm deeper.
- Sanity lines: hand on `throwOrigin` at `k_return` progress 0 (0.000000 mm), arm 800 mm, and today's offset clear of the capsule for pitch >= -60 all held. Two did not match their expected value and neither feeds a number above: the level release pose is 0.544 mm from `FK(k_release_level)` (the header says 0.5), and the light's depth at pitch -83 is 165.6 mm, not the 47.4 mm in `throwOrigin`'s Doxygen. That Doxygen sentence about pitches below -60 is stale and is replaced by step 2.

Timing: the hold is the first `k_arm_release_hold_share` (0.3, 60 ms) of the return; the constant replaces `k_arm_follow_through_share` with the same value. `k_arm_return_fling_share` stays 0.65.

### Modules and files

- `unbound/modelling/suit/suit_geometry.hpp`: `SuitGeometryInputs::throw_offset`; the three rows; `makeSuitGeometry` copies it; the row check; remove the two derivation functions.
- `unbound/modelling/suit/suit_geometry_test.cc`, `src/unbound/animation/arm_rig_test.cc`, `src/unbound/animation/arm_pose_test.cc`: the coder deletes the tests of removed names and of the follow-through, so the tree builds; nothing else in them.
- `unbound/kinematics/weapon_pose.hpp`: `throwOrigin` Doxygen only.
- `src/unbound/animation/arm_rig.hpp`: remove the follow-through keyframe and angle; Doxygen of `k_arm_throw_tilt_deg`, `k_arm_release_lean_deg`, `k_release_level`.
- `src/unbound/animation/arm_pose.hpp/.cpp`: the return path, the renamed share, Doxygen.
- `src/unbound/physics/kernel_identity_test.cc` and its constants, only if the hash moves.
- Issue files (step 6). No new target, no new dependency edge, no config key.

### Public API sketch

```cpp
// suit_geometry.hpp

/// \brief The literal inputs of one `SuitGeometry` row; everything else is derived.
struct SuitGeometryInputs {
    suit::SuitType type;
    BodyProportions body_proportions;
    DegreeI32 idle_tilt_back;
    FrameOffsetMm arm_root;
    /// Where a thrown item leaves, in the aim frame with its origin at the eye. Engineering,
    /// picked by measurement over the frame, the arm's reach and the capsule clearance.
    FrameOffsetMm throw_offset;
    ArmHang arm_hang;
    ArmReadyPath arm_ready;
};

// makeSuitGeometry: `throw_offset` copied from `in`.

// The per-suit row check (the bullet that names throw_offset) becomes:
///   - `throw_offset` lies inside the 90 degree, 16:9 first-person frame with a margin:
///     `0 < right`, `0 < forward`, `5 * right <= 4 * forward` (at most 0.8 of the half width)
///     and `0 <= up`, `2 * up <= forward` (at most 0.5 against the 0.5625 half height); and
///     within the arm's reach of the eye-relative root at a level aim:
///     `|arm.root + (-eye) - throw_offset|` (componentwise in the body frame, `eye =
///     eyeRestPoint(body_proportions)`) below `l + l + k_utility_arm_hand_segment_length`.
///     Static_asserted on every row.

/// \brief `suitGeometry(t).throw_offset`: where a thrown item leaves suit `t`, in the aim frame
///   with its origin at the eye; inside the first-person frame as the row check states.
[[nodiscard]] constexpr FrameOffsetMm throwOffset(suit::SuitType t);
```

`derivedArmReleaseOffset` and `derivedThrowOffset` are removed.

```cpp
// weapon_pose.hpp: throwOrigin, Doxygen only. Replace "(the utility arm's fling-end tip ...
// above and to the right of the head)" by:
///   (a point inside the first-person frame, right of and above the view centre, which the
///   utility arm's hand reaches at the end of the throw swing)
// and replace the sentence listing pitches below -60 by:
///   Below -60 degrees the round can still be inside the thrower at its last graced position
///   and then hits its own thrower (measured, not promised).
// The invariant for pitch >= -60 stays as written.
```

```cpp
// arm_pose.hpp

/// \brief The share of the throw's `k_return` phase (`k_arm_throw_return_ns`) the hand rests on
///   the release point before the arm swings back, so the thrower sees the hand for as long as
///   the swing itself took (`k_arm_throw_swing_ns`). Engineering.
inline constexpr double k_arm_release_hold_share = 0.3;

// armPose \detail, the throwing bullets become:
///   - `k_throw`: placing -> `FK(k_hold_in_view)`; throwing -> `blend(FK(k_fling_ready),
///     release, p)`. `release = reach(throwOrigin(state, aim.frame), world(k_release_level
///     d1))`: its hand is on `throwOrigin` within 1e-6 mm whenever `|throwOrigin - R| <= l1 + l2
///     + l3` (800 mm), else the arm points straight at it. With the look along the aim and the
///     zero motion that distance is below 800 mm at every pitch on every suit (675, 667 and 772
///     mm at most, measured).
///   - `k_return`: placing -> `via(FK(k_hold_in_view), FK(k_idle), p)`; throwing -> with `a =
///     k_arm_release_hold_share`, `b = k_arm_return_fling_share`: exactly `release` for `p <=
///     a` (so on the tick the projectile spawns, `p = 0`, the hand is on `throwOrigin`, and it
///     stays there while the aim holds); `blend(release, FK(k_fling_ready), (p - a) / (b - a))`
///     for `a < p < b`; `blend(FK(k_fling_ready), FK(k_idle), (p - b) / (1 - b))` from `p = b`
///     on.
// The "Body clearance" paragraph keeps its grid; its measured exceptions for the throw are
// re-measured by the coder with the existing clearance test and written as measured, not
// promised.
```

```cpp
// arm_rig.hpp
// enum ArmKeyframe loses k_follow_through_level; k_arm_follow_through_deg is removed.
// armKeyframeDirections, `k_release_level` bullet, gains:
///     Read only as the elbow hint of the throw's release reach (`armPose`); the arm is not
///     drawn in this pose.
// k_arm_throw_tilt_deg and k_arm_release_lean_deg: reword to "the direction segments 1 and 2
// lean toward in the release reach's elbow hint"; drop the references to the removed
// derivation and to the release point lying outside the capsule.
```

### Blast radius

- `//unbound/modelling:suit`: 522 dependents. Step 1 on its own; `throwOffset`'s signature is unchanged and only `suit_geometry_test.cc` names the removed functions.
- `//unbound/kinematics:weapon_pose`: 443 dependents; Doxygen only.
- `//src/unbound/animation:arm_rig`: 166 dependents; one enum value and one constant removed, read only by `arm_pose.cpp` and two test files.
- `//src/unbound/animation:pose`: 47 dependents.
- Size: 5 source files, 3 test files trimmed, up to 2 for the hash, 4 issue files; two modules; about 50 coder turns.

### Derived data

- Kernel hash (`k_kernel_identity_hash`, `k_ski_lock_identity_hash`): in scope if `kernel_identity_test` fails after step 1; the coder updates the constants and names both old and new values in the commit message, and the orchestrator updates STATUS's version block.
- Snapshot version, replay format: unchanged (no serialized field). Recordings that contain a throw no longer reproduce.
- Hold tables, layouts, baked maps: do not read the throw offset.

## Acceptance criteria

- For every suit, `throwOffset(suit)` equals the Numbers row and meets the row check's frame and reach relations (static_asserted).
- For every suit, every thrown arm item and every pitch from -60 to 89, the existing test `SpawnThrownProjectileTest.LeavesTheThrowersCapsuleBeforeTheOwnerGraceEndsAtPitchMinus60Up` passes unchanged.
- For every suit, with the look along the aim and the zero motion, at every whole pitch from -89 to 89: at `k_return` progress 0 and at progress `k_arm_release_hold_share` the hand of `armPose` is on `throwOrigin` within 1e-6 mm.
- For every suit, a throwing arm at `k_return` progress `k_arm_return_fling_share` is `FK(k_fling_ready)` and at the end of the phase `FK(k_idle)`.
- `grep -rn "follow_through\|derivedArmReleaseOffset\|derivedThrowOffset" src unbound` finds nothing.
- `kernel_identity_test` passes; if a hash constant changed, the commit message names the old and new value.
- ISSUE 26-11-09-04 is closed (file and code link gone); ISSUE 26-09-07-10 (b), 26-09-29-12 (d) and 26-09-15-09 (c) no longer name the removed derivation.
- `tools/run_tests.sh` passes.

## Test contract

- `throwOffset` / row check: the frame relations and the level-aim reach relation hold on every suit; `throwOffset(t) == suitGeometry(t).throw_offset`; a `makeSuitGeometry` call with another `throw_offset` returns that offset. Do not pin the three offsets.
- `throwOrigin`: existing relation tests stay (distance from the eye equals the offset's length, translation, vertical aims finite). Added relation: at a level aim the point projects inside the frame, `right / forward <= 0.8` and `up / forward <= 0.5` in the aim basis, on every suit.
- `armPose`, throwing arm, every suit:
  - `k_throw` progress 0 is `FK(k_fling_ready)`; the hand's distance to `throwOrigin` does not grow over the swing;
  - `k_return`: progress 0, one step inside `a`, and exactly `a`: hand on `throwOrigin` and the three poses equal joint for joint; one step past `a`: not equal to release; `b`: `FK(k_fling_ready)`; end: `FK(k_idle)`;
  - pitch classes -89, -60, 0, 45, 89 with the look along the aim: hand on `throwOrigin` at progress 0;
  - out of reach (a `motion` that moves the root away until `|throwOrigin - R| > 800 mm`): segments in line toward the point, every segment its length.
- `heldThrowableCenter`: ends on the release tick as before; during `k_throw` its distance to `throwOrigin` shrinks to 0.
- Placing arm: unchanged by this plan (existing tests pass unchanged).
- Smoke: an agent charges and throws a grenade through `stepWorld`; on the tick the projectile appears its position equals `throwOrigin` rounded to mm and `armPose`'s hand is within 1 mm of it.
- Must not test: the offsets' values, 0.3, 60 ms, the probe's depth numbers, the hint direction.

## Playtest steps

P-ARM-54 (`./play`, each suit, grenades on the arm):
1. First person, level aim, throw at full charge. Correct: the hand and the round appear at the right edge of the view (upper right on the light and heavy, right of centre on the medium), rest for a moment, then leave. Wrong: nothing of the arm is seen. Over-corrected: the hand covers the crosshair area or stays long enough to block the view.
2. First person, aim 45 degrees up and 45 degrees down, throw. Correct: the hand appears at the same place in the view.
3. Third person, side and front, throw. Correct: the round leaves from the hand; on the heavy the hand is beside the head, no longer far out to the side. Wrong: the arm passes through the helmet. Known: on the medium the arm grazes the helmet by about 2 mm and sits about 10 mm deeper in the shoulder yoke than before.
4. Throw at a wall 2 m ahead and at the floor 5 m ahead. Correct: grenades land where they did before, within a hand's width. Wrong: the heavy's grenade hits its own body at aims above 60 degrees down.

## Sequencing

1. `suit_geometry.hpp`: the input field, the three rows, `makeSuitGeometry`, the row check and static_asserts, removal of the two derivation functions and their Doxygen mentions (`SuitGeometry`, the row list near "the throw position is derived"); delete the tests in `suit_geometry_test.cc` that call the removed functions. Run `kernel_identity_test`; update its constants if it fails. Builds and passes alone except `arm_pose_test`'s level-aim release test (`TheReleaseHandIsOnThrowOriginAndAtLevelAimIsTheReleaseKeyframe`), which the coder reduces to its hand-on-`throwOrigin` half in this step.
2. `weapon_pose.hpp`: `throwOrigin` Doxygen.
3. `arm_pose.hpp/.cpp`: rename the share, the return path, the Doxygen bullets; delete the follow-through test in `arm_pose_test.cc` and rename the constant where the remaining tests read it.
4. `arm_rig.hpp`: remove `k_follow_through_level` and `k_arm_follow_through_deg`, reword the three Doxygen blocks; delete the follow-through cases in `arm_rig_test.cc`.
5. Re-measure the throw's body-clearance exceptions with the existing clearance test and write them into `armPose`'s clearance paragraph.
6. Issues: delete `docs/issues/nit-26-11-09-04-throw-release-reach-bound-arm-lengths.md` and its code link in `arm_pose.cpp`; in `low-26-09-07-10` rewrite (b) to the heavy's new offset or remove it if nothing remains to decide; remove the derivation clause from `low-26-09-29-12` (d) and the "throw tilt lives in modelling" clause from `nit-26-09-15-09` (c).

## Open questions

None.

## Out of scope / follow-ups

- `PLAN-arm-pose-continuity.md` runs next and reads `k_arm_release_hold_share`.
- Throws below -60 degrees start inside the thrower (ISSUE 26-09-29-08); the heavy's margin at -60 is now 16.6 mm.
- The medium's release point sits lower in the frame than the others' because of its helmet; a different elbow hint may allow the corner position.
- The release reach was measured for an upright body only.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result; derived data is listed. Two sanity lines missed their expected value; neither feeds a plan number (see Numbers).
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
