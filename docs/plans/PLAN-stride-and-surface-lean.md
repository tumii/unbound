# PLAN-stride-and-surface-lean: legs that walk, and a body that leans onto the surface it rides

Status: ready (start only after PLAN-body-motion is merged)
High pair: no
Backlog source: none. The developer decided on 2026-09-30 that the planning conversation is the draft. His words, quoted:
- "we shall add better looking-animations (... walking, ski-crouch, jet-lean, ski-attached to surface (walls etc.)"
- "Animations could be disabled for weaker pcs."
- Body drift, asked and answered 2026-09-30: "Small, presentation only".
- 2026-09-30, on where this is heading: "it feels like the ego view and fireing position will become a function of the state (skiing, looking down, etc.) at some point, but not in this already rather large batch, just keep in mind that the current poses etc. are only a segway to the next development step."
Concept sources: `csvs/unbound - armors - public summary.csv` row "skiing-boots / general": "also build into armor, no distinct features when inactive".
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask.

## Goal

A suit that moves over the ground on foot steps with its legs instead of gliding, with feet that do not slide during their stance, and a suit that rides a wall or a structure face leans so its feet point at that face.
These are the two remaining states in which the animated body still looks like a statue being pushed.
Both are presentation only and obey the `body_motion` setting.

## Scope

- In:
  - `BodyMotion` gains a stride (phase, foot swing along the body's forward and right, foot lift); `torsoSkeletonPose` places each foot from it.
  - `bodyMotionTarget`: stride amplitudes while walking; a root lean from `attach_normal` while attached.
  - `resolveBodyMotion`: the stride phase advances with the ground distance covered.
  - A clearance promise for walking.
- Out (non-goals and follow-ups):
  - Feet do not follow the terrain's slope or height under them; the stride runs in the body's own ground plane.
  - No arm swing, no pelvis bob, no turn-in-place steps, no landing dip.
  - No change to the hit capsule, the camera, the firing points or anything else in `physics/` or `unbound/`.
  - No stride while skiing (the ski crouch of PLAN-body-motion stands) and none in the air.
  - No renderer change: both backends already resolve and pass one `BodyMotion` per suit.

## Current state

- `animation/body_motion.hpp`: `BodyMotion {root_pitch, root_roll, torso_pitch, head_pitch, drop}`; `torsoSkeletonPose` bends the legs for a drop with `solveTwoBone`, feet planted at their rest places under the root transform.
- `animation/body_motion_drive.hpp`: `bodyMotionTarget` (look, air lean, ski crouch), `approachBodyMotion`, `BodyMotionHold`, `resolveBodyMotion`, `heldBodyMotion`, `pruneBodyMotionHold`, the constants, `crouchDrop`.
- `physics/state.hpp` `AgentBody`: `velocity`, `grounded`, `skiing`, `structure_supported`, `wall_supported`, `attach_normal` ("the outward normal of the structure or shaft-wall face this agent was attached to last tick -- meaningful only when `structure_supported` or `wall_supported`").
- Promises A to D of PLAN-body-motion (clearance and reach for standing, skiing, airborne).
- STATUS.md section "PLAN-body-motion".

## Design

### Stride fields

`BodyMotion` gains, all zero at rest:

| Field | Meaning |
|---|---|
| `stride_phase` | where the right foot is in its cycle, in [0, 1); the left foot is half a cycle later |
| `stride_forward`, `stride_right` | the foot's peak offset from its rest place along the body's `forward` and `right` (signed; the travel direction times the half step) |
| `stride_lift` | the foot's peak height above its rest place during the swing |

### Foot path

For a foot at cycle position `u` in [0, 1) (right foot `u = stride_phase`, left foot `u = frac(stride_phase + 1/2)`):

- stance, `u < 1/2`: weight `w = 1 - 4u` (from +1 to -1), lift 0;
- swing, `u >= 1/2`: `w = 4u - 3` (from -1 to +1), lift `stride_lift * sin(2 pi (u - 1/2))`.

`w` and the lift are continuous over the whole cycle. The ankle target is the foot's rest place under the root transform `T`, plus `T.forward * stride_forward * w + T.right * stride_right * w + T.up * lift`.
The knee is `solveTwoBone(hip, ankle target, a, b, T.forward)` as for the drop; the foot bone's origin is that solve's effector (the target when it is within the leg's reach, else the reachable point toward it), its axes stay `T`'s.
During stance the foot moves backward in the body's frame at a constant rate; the target function chooses the amplitudes so that rate equals the body's ground speed, which keeps a standing foot still on the ground.

### Target

In `bodyMotionTarget`, with `v_h` the horizontal part of `state.body.velocity`, `s = |v_h|`, `leg` the suit's rest distance from hip to ankle:

- Walking: `grounded`, not `skiing`, and `s > k_walk_min_speed`. Then half step `A = min(leg * k_step_half_leg_share, s * k_step_half_time)`, travel direction `d = v_h / s`, `stride_forward = A * dot(d, h.horizontal)`, `stride_right = A * dot(d, h.right)`, `stride_lift = min(leg * k_step_lift_leg_share, A / 2)`. Otherwise the three are 0.
- Attached: `structure_supported` or `wall_supported`. With `n = attach_normal`, `n_h` its horizontal part, `tilt = min(k_attach_lean_max, acos(clamp(n.z, -1, 1)))`: when `|n_h| > 1e-6`, `root_pitch = tilt * dot(n_h / |n_h|, h.horizontal)` and `root_roll = tilt * dot(n_h / |n_h|, h.right)`; else both 0. The head leans away from the face and the feet, below the shoulder pivot, swing toward it. (Airborne and attached exclude each other, so the air lean and this lean never add.)
- `stride_phase` is not part of the target; `bodyMotionTarget` returns 0 for it.

### Phase

`approachBodyMotion` leaves `stride_phase` at `current`'s value; every other field approaches as before.
`resolveBodyMotion`, after the approach: with the target's half step `A_t = sqrt(stride_forward^2 + stride_right^2)` of the unsmoothed target, when `A_t > 0` the entry's `stride_phase` becomes `frac(phase + s * elapsed / (4 * A_t))` (`elapsed` in seconds, the same elapsed time the approach used); when `A_t == 0` it is unchanged. A snap (new entry, time going back, a gap beyond the snap time) sets the phase to 0.
One full cycle therefore covers `4 * A_t` of ground, and a stance (half a cycle) moves the foot by `2 * A_t` backward while the body covers `2 * A_t`: the stance foot stays put on the ground once the amplitudes have settled.

### Promise E

For every suit and every side arm, small and medium gun it can carry, walking at any speed and any travel direction, at every stride phase, view pitches -45 to +45: the clearance meaning of `firingWeaponPose`'s contract holds against `posedBodyPartPoses` with `bodyMotionTarget`'s motion at that phase, and the right hand reaches the grip.

### Files and dependency direction

`animation/body_motion.hpp`, `animation/body_motion_drive.hpp` and their tests only. No new target, no new edge, no renderer, config or tool change.

### Numbers

| Constant | Value | Where | Source |
|---|---|---|---|
| `k_walk_min_speed` | 0.3 m/s | `body_motion_drive.hpp` | engineering: below it the legs rest |
| `k_step_half_leg_share` | 7/20 of the leg length | same | engineering: a long walking step |
| `k_step_half_time` | 150 ms | same | engineering: about 1.7 cycles per second at low speed |
| `k_step_lift_leg_share` | 1/8 of the leg length | same | engineering |
| `k_attach_lean_max` | 20 degrees | same | engineering: on a vertical wall it brings the feet of every suit to about the capsule's surface (the capsule radius over the shoulder height is an angle of 12, 18 and 23 degrees for light, medium, heavy) |

First values to be judged in play; tests must not pin them.

### Fallbacks

1. Promise E fails: lower `k_step_half_leg_share` in steps of 1/20, not below 3/20; then `k_step_lift_leg_share` to 1/16.
2. Still failing, or the reach fails: stop and report the suit, weapon, pitch, phase and overlap. Do not edit a clearance relation.

### Public API sketch

```cpp
// src/unbound/animation/body_motion.hpp  (added fields)

struct BodyMotion {
    double root_pitch = 0.0;
    double root_roll = 0.0;
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    Length drop{};
    /// The right foot's position in its step cycle, in [0, 1); the left foot is half a cycle
    /// later. Stance is the first half of a cycle, swing the second.
    double stride_phase = 0.0;
    /// The foot's peak offset from its rest place along the body's forward axis (signed).
    Length stride_forward{};
    /// The foot's peak offset from its rest place along the body's right axis (signed).
    Length stride_right{};
    /// The foot's peak height above its rest place during the swing. Never negative.
    Length stride_lift{};
    constexpr bool operator==(BodyMotion const&) const = default;
};
```

`torsoSkeletonPose`'s `\pre` gains "`0 <= motion.stride_phase < 1`; `motion.stride_lift >= 0`". Its leg paragraph becomes:

```cpp
///   - Legs: per side with cycle position `u` (`stride_phase` for the right foot,
///     `frac(stride_phase + 1/2)` for the left): `w = 1 - 4u` and `lift = 0` for `u < 1/2`; `w =
///     4u - 3` and `lift = stride_lift * sin(2 pi (u - 1/2))` for `u >= 1/2`. The ankle target is
///     the foot's rest place under `T` plus `T.forward * stride_forward * w + T.right *
///     stride_right * w + T.up * lift`. The hip is the thigh's rest origin under `T`, lowered by
///     `drop` along `T.up` with the pelvis. `solveTwoBone(hip, ankle target, a, b, T.forward)`
///     gives the knee (its joint) and the foot's origin (its effector); `a`, `b` are the rest
///     distances hip to knee and knee to ankle. The foot's axes are `T`'s; the thigh's and the
///     shin's are `T`'s turned by the shortest rotation onto their posed directions, as before.
///   Consequences: `|knee - hip| == a`, `|foot - knee| == b` (1e-6 mm); the foot is on its target
///   whenever the target is within `a + b` of the hip; with all stride fields zero the legs are
///   the drop-only legs; `w` and `lift` are continuous in `u`, including from just below 1 to 0;
///   the two feet are half a cycle apart, so while one is in stance the other swings; during
///   stance a foot within reach moves in the body's frame by `-(T.forward * stride_forward +
///   T.right * stride_right) * 4` per unit of phase.
```

```cpp
// src/unbound/animation/body_motion_drive.hpp  (changed Doxygen; signatures unchanged)

/// `bodyMotionTarget` gains:
///   - Walking (`body.grounded`, not `body.skiing`, horizontal speed `s > k_walk_min_speed`): with
///     `leg` the suit's rest distance from hip to ankle, `A = min(leg * k_step_half_leg_share, s *
///     k_step_half_time)` and `d` the unit horizontal velocity: `stride_forward = A * dot(d,
///     h.horizontal)`, `stride_right = A * dot(d, h.right)`, `stride_lift = min(leg *
///     k_step_lift_leg_share, A / 2)`. Otherwise all three are 0.
///   - Attached (`body.structure_supported` or `body.wall_supported`): with `n =
///     body.attach_normal`, `n_h` its horizontal part and `tilt = min(k_attach_lean_max,
///     acos(clamp(n.z, -1, 1)))`: `root_pitch = tilt * dot(unit(n_h), h.horizontal)`, `root_roll =
///     tilt * dot(unit(n_h), h.right)`; both 0 when `|n_h| <= 1e-6`. So the head leans along the
///     face's outward normal and the feet swing toward the face.
///   - `stride_phase` is always 0 in the result.
///   It also depends on `body.attach_normal`.

/// `approachBodyMotion` gains: `stride_phase` is `current`'s, unchanged.

/// `resolveBodyMotion` gains: with `t = bodyMotionTarget(state, aim)`, `A_t = sqrt(t.stride_forward^2
///   + t.stride_right^2)` and `s` the horizontal speed: after the approach, when `A_t > 0` the
///   entry's `stride_phase` becomes `frac(stride_phase + s * elapsed_seconds / (4 * A_t))`; when
///   `A_t == 0` it is unchanged. A snap sets it to 0. So one cycle covers `4 * A_t` of ground.
```

## Acceptance criteria

Each holds for the light, the medium and the heavy suit.

1. Standing still, in the air and on skis, every pose equals its pose before this plan.
2. Walking forward, backward and sideways, each foot swings along the travel direction, lifts only during its swing, and the two feet are half a cycle apart.
3. At a steady walking speed with settled amplitudes, a stance foot's world position changes by less than 5 mm over its stance (the body's advance and the foot's backward motion cancel).
4. Stopping brings both feet back to their rest places without a jump; the phase stops advancing.
5. Attached to a vertical face, the body leans by `k_attach_lean_max` with the feet toward the face and the shoulder point unmoved; on a face whose normal points straight up there is no lean.
6. Promise E holds.
7. The held gun, the muzzle, the throw point and the camera do not depend on any of it; nothing under `src/unbound/physics/` or `unbound/` is modified; `replay_test` passes.
8. With `body_motion` off every picture equals the picture before PLAN-body-motion.
9. `bazel build //...`, `tools/run_tests.sh`, `scripts/dependency-graph.sh --check` pass; no edge line is added.
10. Pictures at 1280x720 and 1920x1080, side view, each suit: four phases of a forward walk (0, 1/4, 1/2, 3/4) and one of a sideways walk from the front; attached to a vertical wall on the suit's left, from behind. Feet are below the knees, no leg passes through the other, the wall picture shows the feet at the wall and the head away from it.

## Test contract

Relations only; no constant as a literal.

- `torsoSkeletonPose` with a stride (`//src/unbound/animation:body_motion_test`), per suit:
  - classes of `u`: start of stance, mid stance, the stance-to-swing boundary from both sides, mid swing, just below 1; `w` and lift as documented; continuity at both boundaries;
  - the feet half a cycle apart; lift only in swing; segment lengths kept;
  - a target beyond the leg's reach: the foot lies on the line from hip toward the target at full leg length;
  - stride with a drop and with a root pitch combined: lengths kept, finite frames;
  - all stride fields zero equals the PLAN-body-motion legs exactly.
  - `stride_phase` outside [0, 1) or a negative lift is undefined, not tested.
- `bodyMotionTarget` (`:body_motion_drive_test`):
  - walking classes: below, at and above the minimum speed; a speed where the time term limits the half step and one where the leg term does; forward, backward, left, right and diagonal travel against the heading (the two stride fields are the half step times the direction's components); each of airborne, skiing suppresses the stride;
  - attached classes: a vertical face to the front, back, left and right of the heading (the sign of `root_pitch` and `root_roll`); a face tilted less than the maximum (the tilt equals the face's angle from horizontal); a level face (no lean); neither support flag set (no lean from the normal);
  - `stride_phase` is 0.
- `approachBodyMotion`: the phase is untouched; the other new fields approach like the old ones.
- `resolveBodyMotion`: the phase advances by ground distance over `4 * A_t`; wraps into [0, 1); does not advance when standing; is 0 after a snap; two agents are independent.
- Criterion 3 as a test: step a walking state at constant velocity through `resolveBodyMotion` with a fixed tick until the amplitudes have settled, then follow one foot through a stance: its world position (the body's position plus the posed foot origin's offset) stays within the bound.
- Promise E (`:weapon_clearance_test`, `:human_arm_pose_test`): speeds just above the minimum and well beyond the leg-limited speed; travel forward, backward, sideways; phases in steps of at most 1/16; pitches in steps of at most 15 degrees.
- Smoke scenario: for each suit a world from `testing/map_fixtures.hpp` stepped through `stepWorld`: the agent walks forward, stops, walks backward. A `BodyMotionHold` is resolved every tick. While walking the phase increases and wraps; after stopping both posed feet return to within 1 mm of their rest places; every frame is orthonormal; the held gun's box never depends on the motion.
- Must not be tested: the constants' values, the cadence as a number, picture content, behaviour on sloped ground.

## Playtest steps

1. `./play`, third person (Z), each suit on flat ground. Walk forward slowly, then at full speed, backward, sideways.
   - Correct: the feet step in the direction of travel and do not slide while they are down.
   - Wrong: moon-walking (feet sliding), both feet in the air or on the ground through a whole cycle, knees bending backward, legs crossing.
   - Over-corrected: a blur of legs at running speed; note the suit and speed.
2. Stop from a run: the legs settle under the body without a snap.
3. Walk across a slope: the feet will float or sink on the slope; note how bad it looks (this is known and listed as a follow-up).
4. Ride a wall or a pipe: the body leans with its feet toward the face; leaving the face brings it upright.
5. `body_motion` off: legs rigid, body upright, everywhere.

## Sequencing

Each step builds and passes `tools/run_tests.sh` and is one commit.

1. `BodyMotion`'s stride fields and the foot path in `torsoSkeletonPose`; tests.
2. `bodyMotionTarget` (stride amplitudes, attach lean), `approachBodyMotion`, `resolveBodyMotion` (phase); tests.
3. Promise E and criterion 3 as tests; fallbacks if needed.
4. Gates; pictures.

All steps touch only `src/unbound/animation/`. Not parallel with any plan that edits `body_motion.hpp` or `body_motion_drive.hpp`.
The art critic judges criterion 10's pictures after the reviewer.

Orchestrator write-back: STATUS.md, PLAYTEST.md (the five steps), ISSUES.md (feet on slopes as an open item).

## Out of scope / follow-ups

- The direction this series is heading (developer, 2026-09-30): the ego view and the firing position are expected to become functions of the state (skiing, looking down and so on) in a later batch. The poses of this series keep the simulation's eye and firing points fixed and move the body around them; treat the promises and the small-drift rule as a stepping stone, not as the final contract. When that batch comes, the ski crouch's missing forward lean and the body-to-gun mismatches are the first things it should settle.
- Feet following the terrain (the renderers have the map; the pose functions do not).
- Arm swing for an empty-handed suit, pelvis bob, turn-in-place steps, a landing dip, a hit flinch.
- Death debris: next plan.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real (no function is added; the changed fields and paragraphs are given).
- [x] Every number has a source.
- [x] No new dependency edge violates MAP.md; no include cycle (two headers change).
- [x] Simulation invariants in GUIDELINES.md hold (no simulation code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
