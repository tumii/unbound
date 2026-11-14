# PLAN-ground-lean: the body leans into running, strafing and direction changes on foot

Status: ready
Pair: high
Backlog source: docs/backlog/improve-visual-fidelity.md "running shall make the upper body also react (lean into the right direction ...)" and "this also holds for sidewards strafing ... the body more or less makes a line with the feet that excert the force" (runway piece VF-11 of `PLAN-RUNWAY-visual-fidelity.md`)
Concept sources: none in `guidance/` (presentation only; no CSV row or deviation covers body lean).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On foot the drawn body stands bolt upright at every speed, which reads as a stiff, strange run.
The body now leans about its shoulder point, as it already does in flight: a steady lean into the running direction that grows with speed, and a stronger, short lean into every start, stop and reversal.
Head and shoulders stay on the hit capsule; hips and legs swing out behind the push, and the feet stay level on the ground.
Presentation only: nothing the simulation reads changes, and the first-person eye (the sim's eye point) does not move.

## Scope

- In:
  - A new `BodyMotion::feet_level` share and the leg rule that keeps the feet on the level ground under a leaned body.
  - `levelStanceDrop`: the exact knee bend that lets both feet reach their ground targets.
  - The on-foot lean target (`groundLean`), its look taper, and a lagged velocity in the per-agent motion memory.
  - One canned scene.
- Out:
  - The flight lean, the ski crouch, the ski lock, the gait (`gait.hpp`): unchanged.
  - `bodySoleFrame`: unchanged (it keeps returning the leaned sole point; only its Doxygen gains one sentence).
  - The hold tables. Follow-up for the orchestrator to file as an issue: "Medium impaler M and impaler EX M enter the right thigh by up to 2.8 mm when leaning backward 3 degrees while looking 15 to 45 degrees down (probe `generated/probe/ground-lean-2/`); fix in the hold, then raise `k_ground_lean_back_max`."
  - The 2D view, `WorldState`, wire, replays, `AgentPresentation`.

## Current state

- `src/unbound/animation/body_motion.hpp`:
  - `BodyMotion { root_pitch, root_roll, torso_pitch, head_pitch, drop, left_foot, right_foot, foot_pitch, foot_roll, board_roll, foot_lift }`. `root_pitch` / `root_roll` turn the whole body about the shoulder point `P0 = position + (0, 0, shoulder_up)`.
  - `torsoSkeletonPose(state, aim_dir, motion)`: root transform `T`; legs re-posed when `drop`, `foot_lift` or a `FootStep` is nonzero; per side the ankle target is "the foot's rest place under `T` plus `T.forward * S.forward + T.right * S.right + T.up * (S.lift + foot_lift)`"; the hip is the thigh's rest origin under `T` lowered by `drop` along `T.up`; `solveTwoBone` gives knee and foot; the foot's axes are `T`'s pitched by `foot_pitch + S.pitch`, rolled by `foot_roll` (lambdas `turn_foot`, `pose_leg`).
  - So under a root lean the feet swing with the body: a walker's front foot would sink and its rear foot float.
  - `restLegLength(suit)`, `bodySoleFrame`.
- `src/unbound/animation/body_motion_drive.hpp`:
  - `bodyMotionTarget(state, aim, presentation = {}, stride_phase = 0)`: `root_pitch` / `root_roll` are the flight lean (`k_air_lean_max` 15 degrees at `k_air_lean_full_speed` 20 m/s) when airborne, the lock lean when ski-locked, else 0. Walking sets the feet from `steadyFootStep` and `drop = walkDrop(suit) * walkLookScale(theta)`.
  - `approachBodyMotion` blends every field with one share (`k_body_motion_time_constant_ns` 120 ms).
  - `BodyMotionHoldEntry { motion, gait, gait_share, last_ns, seen }`; `resolveBodyMotion(hold, state, aim, pose_ns, presentation)` snaps on a new entry, a backward `pose_ns` or a gap above `k_body_motion_snap_ns`; otherwise advances the gait, approaches the target and then overwrites the feet with the gait's.
  - The file comment states promises A to H; E is walking (view pitch -45 to +45: every gun clear, the right hand reaches the grip); D and the reach half of E are measured, not promised.
  - `walkDrop`: light 60, medium 60, heavy 70 mm, the smallest 10 mm multiple that lets every stance foot reach; `legSweepRadius`.
- `unbound/kinematics/suit.hpp`: `k_run_top_speed = 10000 mm/s`.
- `unbound/state/agent_presentation.hpp`: `structure_supported`: "the body stands on a walkable structure top".
- `src/unbound/animation/weapon_clearance_test.cc` holds the promise sweeps (`BodyMotionPromisesTest`: helpers `posed`, `viewAim`, `motionClash`, `reachShortfallMm`, `handHeldCases`).
- `src/unbound/render/view_cameras.hpp`: the first-person eye offset is the simulation's `eyePointForLook`, so no body motion moves the own view.
- STATUS "Arms, animation, rig": "Relation tests (thin margins) bind every geometry change".

## Design

One module: `animation` (`body_motion.hpp`, `body_motion_drive.hpp`). The renderer calls `resolveBodyMotion` as before; no render change, no new dependency edge. Render thread only.

**Leg rule under `feet_level`** (the function the probe ran; `R` the rest skeleton, `T` the root transform, `level = (root_pitch != 0 || root_roll != 0) && feet_level != 0`, `F = R.bones[k_pelvis]`, per side `S` the step, `A` the foot's rest place under `T`):

```
swung    = A + T.forward * S.forward + T.right * S.right + T.up * (S.lift + foot_lift)
base     = (A.x, A.y, R.bones[foot].origin.z)
levelled = base + F.forward * S.forward + F.right * S.right + F.up * (S.lift + foot_lift)
target   = swung + (levelled - swung) * (level ? feet_level : 0)
```

- With `level` the legs are re-posed even without drop or step, and the foot's origin is the solver's effector.
- The feet's base axes (before `foot_pitch`, `S.pitch`, `foot_roll`): `T`'s without `level`; with it, `forward = unit(T.forward + (F.forward - T.forward) * feet_level)`, `up = unit(cross(T.right + (F.right - T.right) * feet_level, that forward mix))`, `right = cross(forward, up)`. At `feet_level == 1` they are exactly `F`'s: level soles.
- So at `feet_level == 1` a stance foot stands at its rest height, under the leaned body's line; at 0 the rule is today's, bit for bit.

**Knee bend.** `levelStanceDrop` returns the smallest drop for which both ankle targets are within reach of their lowered hips. Per leg, with `h0` the thigh's rest origin under `T`, `u = T.up`, `c = target - h0`, `r = a + b - k_level_stance_reach_margin` (`a`, `b` the leg's rest segment lengths): the hip at drop `d` is `h0 - u d`, and `|c + u d| <= r` holds for `d` between `-(c . u) -/+ sqrt((c . u)^2 - |c|^2 + r^2)`. The leg's drop is the lower root, floored at 0; the result is the larger of the two legs', capped at `k_level_stance_drop_cap_share * restLegLength`.

**On-foot lean.** With `v` the horizontal velocity, `w` the lagged one, `h` the heading basis:

```
u     = v + k_ground_lean_push_gain * (v - w)
(a, r) = (dot(u, h.horizontal), dot(u, h.right)) * k_ground_lean_run / k_run_top_speed      (radians)
scale (a, r) so that hypot(a, r) <= k_ground_lean_max
a     = max(a, -k_ground_lean_back_max)
(root_pitch, root_roll) = (a, r) * groundLeanLookScale(theta)
```

- Applies when the body is on foot: `(body.grounded || presentation.structure_supported) && !body.skiing && !body.ski_locked && !presentation.ski_preparing`. Then also `feet_level = 1`; in every other case `feet_level = 0` and the lean is today's.
- Steady running: `w == v`, so the lean is `k_ground_lean_run` at top speed, into the travel. A start from rest to top speed: `(1 + gain) * 4 = 8` degrees. A reversal at top speed: `(1 + 2 * gain) * 4 = 12`, clamped to 8.
- `w` lives in the motion memory and approaches `v` with `k_ground_lean_lag_ns`; a snap sets `w = v`.
- The target's `drop` becomes `max(drop, levelStanceDrop(...))`, and `resolveBodyMotion` applies the same after it has set the gait's feet, so the drawn feet reach the ground every frame.

**Numbers.**

| Constant | Value | Source |
|---|---|---|
| `k_ground_lean_max` | 8 degrees | probe ground-lean-2: forward, left and right lean are clean at 8 on every suit |
| `k_ground_lean_back_max` | 3 degrees | probe: backward lean clashes on the medium (impaler M family, right thigh, looking down): 2.79 mm at 3, 16.92 at 5, 22.81 at 6, 35.46 at 8 |
| `k_ground_lean_run` | 4 degrees | engineering: half the maximum at `k_run_top_speed` |
| `k_ground_lean_push_gain` | 1.0 | engineering: a standing start reaches the maximum |
| `k_ground_lean_lag_ns` | 250'000'000 | engineering: the push lean lasts about a stride |
| `k_ground_lean_full_look` | 45 degrees | promise E's range, the probed range |
| `k_ground_lean_zero_look` | 60 degrees | probe ground-lean-1 sweep W: clean at 8 degrees at view pitches 50, 55, 60 both ways; beyond it today's steep-look promises are untouched |
| `k_level_stance_reach_margin` | 1 mm | engineering |
| `k_level_stance_drop_cap_share` | 0.45 | the probe's search bound; no pose reached it |

**Probe results** (`generated/probe/ground-lean-2/`, BASE `74d1377`; round 1 `generated/probe/ground-lean-1/`, BASE `afa88bb`; sanity: the 0-degree rows equal the existing `[measured] E walking` lines, light -239.25, medium -267.66, heavy -291.13 mm, clash 0, drop 60 / 60 / 70). Sweep: every suit and hand-held gun case, two speeds, five travel directions, eight stride phases, view pitches -45 to +45 in 15-degree steps, the lean fixed in the heading frame, the drop solved per pose by bisection plus 2 mm:

| Lean | Deepest clash (light / medium / heavy) | Least reach to spare | Largest drop (light / medium / heavy) | Foot miss |
|---|---|---|---|---|
| forward 8 | 0 / 0 / 0 | 193.8 mm | 108.7 / 118.8 / 128.3 mm | 0.00 |
| right 8 | 0 / 0 / 0 | 175.8 mm | 119.9 / 131.6 / 144.0 mm | 0.00 |
| left 8 | 0 / 0 / 0 | 212.6 mm | 119.9 / 131.6 / 144.0 mm | 0.00 |
| backward 3 | 0 / 2.79 / 0 mm | 232.6 mm | 72.7 / 79.5 / 85.9 mm | 0.00 |

Not probed: leans between the four axes (diagonals), the closed-form drop (the probe bisected), and the smoothed motion (the probe posed targets). The test contract measures the first, pins the second by property, and the third only blends probed poses.

### Public API sketch

`src/unbound/animation/body_motion.hpp`:

```cpp
struct BodyMotion {
    // ... existing fields, unchanged ...
    /// How far the feet stay on the level ground under a root lean, in [0, 1]: 0 swings the legs
    /// with the leaned body (flight, ski lock), 1 keeps each ankle target at its rest height with
    /// level soles (on foot). Without a root lean it has no effect. `torsoSkeletonPose` states
    /// the rule.
    double feet_level = 0.0;
};

/// \brief The margin (mm) `levelStanceDrop` keeps inside the leg's reach.
inline constexpr Length k_level_stance_reach_margin = 1.0 * mm;

/// \brief The largest drop `levelStanceDrop` returns, as a share of `restLegLength`.
inline constexpr double k_level_stance_drop_cap_share = 0.45;

/// \brief The smallest drop that lets both feet of `motion` reach their ankle targets.
/// \pre as `torsoSkeletonPose`.
/// \detail Per leg, with `T`, the ankle `target` and the segment lengths `a`, `b` as
///   `torsoSkeletonPose` defines them for `motion` (its `drop` is not read), `h0` the thigh's
///   rest origin under `T`, `u = T.up`, `c = target - h0`, `r = a + b -
///   k_level_stance_reach_margin`: the leg's drop is `max(0, -(c . u) - sqrt((c . u)^2 - |c|^2 +
///   r^2))`, or the cap when the term under the root is negative (no drop reaches). The result is the larger of the two legs',
///   at most `restLegLength(suit) * k_level_stance_drop_cap_share` (the cap). So with `drop` set
///   to a result below the cap, `torsoSkeletonPose` puts each foot on its target (1e-6 mm); with
///   2 mm less (when the result is above 2 mm) at least one foot is off its target. 0 for
///   `BodyMotion{}`. Does not depend on `torso_pitch`, `head_pitch`, the foot angles or
///   `board_roll`. Pure.
[[nodiscard]] inline Length levelStanceDrop(PlayerState const& state, Vec3<double> const& aim_dir,
                                            BodyMotion const& motion);
```

`torsoSkeletonPose`'s Doxygen: the leg paragraph's ankle-target sentence is replaced by the rule of "Design" (the four lines, the re-pose trigger with `level`, the feet's base axes), and its consequences gain: "With `feet_level == 0`, or without a root lean, every bone is what it is without this rule, bit for bit. With `feet_level == 1` and a root lean, a foot within reach has its origin at `(A.x, A.y, rest height) + F.forward * S.forward + F.right * S.right + F.up * (S.lift + foot_lift)` and, with `foot_pitch == foot_roll == S.pitch == 0`, exactly `F`'s axes." `bodySoleFrame`'s Doxygen gains: "It does not read `feet_level`: under a level-feet lean the drawn feet stand at `torsoSkeletonPose`'s foot bones, not here."

`src/unbound/animation/body_motion_drive.hpp`:

```cpp
/// \brief The largest on-foot lean, radians (8 degrees). Probed: forward and sideways leans keep
///   every gun clear on every suit.
inline constexpr double k_ground_lean_max = 8.0 * k_body_motion_degree;
/// \brief The largest backward on-foot lean, radians (3 degrees). Probed: more swings the legs
///   into the medium's impaler M at downward looks.
inline constexpr double k_ground_lean_back_max = 3.0 * k_body_motion_degree;
/// \brief The steady lean at `k_run_top_speed`, radians (4 degrees). Engineering.
inline constexpr double k_ground_lean_run = 4.0 * k_body_motion_degree;
/// \brief How strongly a change of velocity adds to the lean. Engineering.
inline constexpr double k_ground_lean_push_gain = 1.0;
/// \brief The time constant of the lagged velocity the push is taken against, ns (250 ms).
inline constexpr std::int64_t k_ground_lean_lag_ns = 250'000'000;
/// \brief Up to this view pitch (either way) the on-foot lean is whole, radians (45 degrees).
inline constexpr double k_ground_lean_full_look = 45.0 * k_body_motion_degree;
/// \brief From this view pitch (either way) the on-foot lean is 0, radians (60 degrees).
inline constexpr double k_ground_lean_zero_look = 60.0 * k_body_motion_degree;

/// \brief The share of the on-foot lean at view pitch `theta` (radians): 1 for `|theta| <=
///   k_ground_lean_full_look`, falling linearly to 0 at `k_ground_lean_zero_look`, 0 beyond.
///   Continuous, even in `theta`, in [0, 1]. Pure.
[[nodiscard]] inline double groundLeanLookScale(double theta);

/// \brief Whether `state` leans on foot: `(body.grounded || presentation.structure_supported) &&
///   !body.skiing && !body.ski_locked && !presentation.ski_preparing`. Speed plays no part. Pure.
[[nodiscard]] inline bool leansOnFoot(PlayerState const& state,
                                      AgentPresentation const& presentation);

/// \brief An on-foot lean: `pitch` positive forward, `roll` positive right, radians.
struct GroundLean {
    double pitch = 0.0;
    double roll = 0.0;
    constexpr bool operator==(GroundLean const&) const = default;
};

/// \brief The on-foot lean for horizontal velocity `velocity_mm_s`, its lagged value
///   `lagged_velocity_mm_s` and view pitch `theta`, in the heading basis `(forward, right)`.
/// \pre `forward` and `right` unit, horizontal and orthogonal; all inputs finite. The z parts of
///   the velocities are ignored.
/// \detail `u = v + k_ground_lean_push_gain * (v - w)`; `(a, r) = (dot(u, forward), dot(u,
///   right)) * k_ground_lean_run / k_run_top_speed`; when `hypot(a, r) > k_ground_lean_max` both
///   are scaled by `k_ground_lean_max / hypot(a, r)`; then `a = max(a, -k_ground_lean_back_max)`;
///   the result is `{a, r} * groundLeanLookScale(theta)`. So: zero for `v == w == 0`; with `w ==
///   v` it points along `v` and grows linearly with speed to `k_ground_lean_run` at
///   `k_run_top_speed`; its length never exceeds `k_ground_lean_max`; its backward part never
///   exceeds `k_ground_lean_back_max`; a velocity rising against `w` leans further into `v`.
///   Pure.
[[nodiscard]] inline GroundLean groundLean(Vec3<double> const& velocity_mm_s,
                                           Vec3<double> const& lagged_velocity_mm_s,
                                           Vec3<double> const& forward, Vec3<double> const& right,
                                           double theta);
```

`bodyMotionTarget` gains a fifth parameter and three rule sentences:

```cpp
/// ... (existing text) ...
///   - On foot (`leansOnFoot(state, presentation)`): with `G = groundLean(v, w, h.horizontal,
///     h.right, theta)`, `w = lagged_velocity` or `v` when it is empty: `root_pitch = G.pitch`,
///     `root_roll = G.roll`, `feet_level = 1`; after the feet and the walking drop are set,
///     `drop = max(drop, levelStanceDrop(state, aim.frame, m))` with `m` the motion so far. This
///     replaces "else 0" of the flight-lean rule for a body on foot. In every other case
///     `feet_level = 0`.
///   A level aim standing still on the ground without skis still gives the zero motion but for
///   `feet_level == 1`.
[[nodiscard]] inline BodyMotion bodyMotionTarget(
    PlayerState const& state, WeaponAim const& aim, AgentPresentation const& presentation = {},
    double stride_phase = 0.0, std::optional<Vec3<double>> const& lagged_velocity = std::nullopt);
```

`approachBodyMotion`'s list of blended fields gains `feet_level`.

`BodyMotionHoldEntry` gains `Vec3<double> lagged_velocity_mm_s{};` ("the horizontal velocity lagged by `k_ground_lean_lag_ns`, the on-foot lean's push reference").

`resolveBodyMotion`'s `\detail` gains:
- snap branch: `lagged_velocity_mm_s = v` (horizontal velocity), the target built with it;
- otherwise: `lagged_velocity_mm_s` moves toward `v` by `1 - exp(-elapsed / k_ground_lean_lag_ns)` first, then the target is `bodyMotionTarget(state, aim, presentation, gait.phase, lagged_velocity_mm_s)`;
- last, in both branches, after the feet are set: when `leansOnFoot`, `motion.drop = max(motion.drop, levelStanceDrop(state, aim.frame, motion))`.

The file comment gains promise I: "Leaning on foot (`leansOnFoot`), view pitches -45 to +45: with the lean of `groundLean` at its largest forward, left and right (8 degrees) every gun is clear on every suit and both feet stand on their targets; at its largest backward (3 degrees) the same but for the medium's impaler M family (measured: 2.79 mm into the right thigh). The right hand's reach is measured: at least 175 mm to spare."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `body_motion.hpp` | `//src/unbound/animation:body_motion` | 182 |
| `body_motion_drive.hpp` | `//src/unbound/animation:body_motion_drive` | 83 |

Both are widely included inside animation, render and their tests, so the edits are two steps of their own (steps 1 and 2), each leaving every existing call valid: `feet_level` defaults to 0, the new parameter is defaulted, `resolveBodyMotion` keeps its signature. Expected size: 2 changed headers, 1 new scene, one module, about 90 coder turns. `Pair: high`: a central pose rule with thin-margin relation tests.

### Derived data

- Kernel hash, snapshot, maps, hold tables: untouched (presentation only; `modelling` is not edited).
- Relation tests the change touches, with margins from the probe: promise E's reach (239 mm today, 175 mm at the largest lean); promise A/D for walkers beyond 60 degrees of view pitch are unchanged by construction (the lean is 0 there); the walking knee bend rises from 60 / 60 / 70 mm to at most 119.9 / 131.6 / 144.0 mm at the largest lean with a full stride.
- Tests that compare a standing or walking `bodyMotionTarget` with an exact `BodyMotion` now see `feet_level == 1` on foot; adjusting them is the tester's.

## Acceptance criteria

1. `BodyMotion::feet_level`, `levelStanceDrop` and the two constants exist in `body_motion.hpp` with the Doxygen above; `torsoSkeletonPose` implements the leg rule of "Design" and its Doxygen states it.
2. The seven lean constants, `groundLeanLookScale`, `leansOnFoot`, `GroundLean`, `groundLean`, the fifth parameter of `bodyMotionTarget`, `feet_level` in `approachBodyMotion`, `BodyMotionHoldEntry::lagged_velocity_mm_s` and the three `resolveBodyMotion` steps exist in `body_motion_drive.hpp` as sketched; the file comment carries promise I.
3. Airborne, skiing, ski-locked and ski-preparing targets are unchanged: for such states `bodyMotionTarget` returns what it returned before (with `feet_level` 0).
4. No file outside `src/unbound/animation` and `tools/scene_viewer/scenes` changes, apart from test files the tree needs to build.
5. `tools/scene_viewer/scenes/ground_lean_a_run_and_strafe.sh` exists, is executable and follows "Sequencing" step 3.
6. `tools/run_tests.sh` passes.

## Test contract

`torsoSkeletonPose` with `feet_level`:
- `feet_level == 0` with any root lean, and `feet_level == 1` without a root lean: equal to the pose without the field, bit for bit.
- `feet_level == 1`, a root lean, zero steps, a drop from `levelStanceDrop`: both foot origins are at their rest height and at the horizontal place of their rest point under `T`; foot axes equal the rest pelvis axes; knee and segment lengths as the leg paragraph states.
- With steps (stance and swing, forward and sideways): each foot at the documented target.
- `feet_level` between 0 and 1: each ankle target lies on the segment between the two rules' targets; frames orthonormal and right-handed.
- For each suit; lean forward, backward, left, right and one diagonal.

`levelStanceDrop`:
- `BodyMotion{}`: 0. A walking target without lean: at most `walkDrop(suit)` plus 1 mm.
- Property over suits, leans up to the maxima, steps on the `legSweepRadius` disc and lifts: with the returned drop each foot is on its target; with 2 mm less (when above 2 mm) one is not.
- Never above the cap; equal to the cap for a target placed out of reach (a step far beyond the sweep radius).
- Independent of `torso_pitch`, `head_pitch`, `foot_pitch`, `foot_roll`, `board_roll` and of `motion.drop`.

`groundLeanLookScale`: 1 inside, 0 beyond, linear between; boundaries one unit (1e-6 rad) inside and outside both ends; even in `theta`.

`leansOnFoot`: the truth table of its five inputs.

`groundLean`:
- Zero velocities: zero. `w == v`: along `v`, linear in speed, `k_ground_lean_run` at `k_run_top_speed` (as a relation to the constants), the same length forward, left and right while under the limits.
- Length never above `k_ground_lean_max`; pitch never below `-k_ground_lean_back_max`; a backward run and a hard stop are clamped there while their roll part is kept.
- A velocity opposite to `w` leans further into `v` than `w == v` does.
- Scaled by `groundLeanLookScale(theta)`; zero from `k_ground_lean_zero_look`.

`bodyMotionTarget`:
- On foot (grounded, and on a structure top): root lean equals `groundLean`'s, `feet_level` 1, `drop` at least `levelStanceDrop` of the result and at least the walking drop.
- Airborne, skiing, locked, preparing: the existing expectations, `feet_level` 0, whatever `lagged_velocity`.
- Empty `lagged_velocity` equals passing the current velocity.

`resolveBodyMotion`:
- A standing start: over successive frames the lean rises above the steady value for that speed and settles back to it within about a second; a reversal crosses zero and overshoots into the new direction.
- Steady running: the lean equals the steady target; both drawn feet stand at their rest height on every frame while in stance.
- Snap cases as today, with `lagged_velocity_mm_s` equal to the velocity afterwards.
- Take-off and landing: `feet_level` moves continuously between 1 and 0; no field jumps.

Promise I, in `weapon_clearance_test.cc` beside the other promises, by the existing helpers: walking at the two speeds, five travel directions, eight phases, view pitches -45 to +45 in 15-degree steps, the motion `bodyMotionTarget` with the root lean replaced by each of forward, left, right at `k_ground_lean_max` and backward at `k_ground_lean_back_max` (then `drop` raised to `levelStanceDrop`):
- Asserted: both feet within 1 mm of their targets on every suit; no clash for the forward, left and right lean on every suit and for the backward lean on the light and heavy; the backward lean on the medium at most 5 mm; reach shortfall at most -20 mm.
- Logged, not asserted (as promise D is): the same sweep at the four diagonals with the lean `groundLean` gives for them.
- This sweep is slow (the probe took about 10 minutes at `-c opt` for four angles); use the angles above only.

Smoke: through `stepWorld` in `src/unbound/app` (where animation tests that step the world live): an agent walking forward then reversing; `resolveBodyMotion` per 10 ms frame; the body leans forward while running, the lean changes sign within 300 ms of the reversal, and the stance foot's height stays at the ground on every frame.

Must not be tested: the values of the constants, the probe's millimetre figures, the exact lean at a given time after a start, any pixel.

## Playtest steps

- P-ARM-52 Ground lean. 3D, `suit_model = mesh`, third-person view, each suit; also `tools/scene_viewer/scenes/ground_lean_a_run_and_strafe.sh generated/sv/ground-lean`.
  - Do: run forward and stop; strafe left and right and reverse quickly; run backward; run while looking up and down; jump and land while running.
  - Correct: the body tilts into the run and tilts harder for a moment at every start and reversal, hips and legs out behind the push, head and shoulders in place, feet flat on the ground; the first-person view does not sway; beyond steep looks the body is upright as before.
  - Wrong: feet floating or sunk, a foot sliding during a lean, the body snapping between leans, the knees collapsing into a squat at every reversal, the own view moving.
  - Over-corrected: a run that looks like falling forward, or a body that keeps rocking after a stop. Say which manoeuvre; steady lean, push gain and lag are one constant each.

## Sequencing

Each step builds on its own.

1. `body_motion.hpp`: `feet_level`, the leg rule in `torsoSkeletonPose` (compute the ankle target in one `detail` helper that `pose_leg` and `levelStanceDrop` both call), `levelStanceDrop`, the two constants, the Doxygen changes. Nothing sets `feet_level` yet, so every pose is unchanged.
2. `body_motion_drive.hpp`: the constants, `groundLeanLookScale`, `leansOnFoot`, `GroundLean`, `groundLean`, `bodyMotionTarget`'s rule and parameter, `feet_level` in `approachBodyMotion`, the hold entry's field, `resolveBodyMotion`'s three steps, promise I in the file comment. Existing tests that pin an exact on-foot `BodyMotion` are adjusted only as far as the tree needs to build; their expectations are the tester's.
3. `tools/scene_viewer/scenes/ground_lean_a_run_and_strafe.sh`, in the form of `faction_d_thrusters.sh`. Per suit (`light`, `medium`, `heavy`), `--map flat --spawn-xy 0,0 --size 1280x720 --suit-model mesh --distance 4000`:
   - `run`: `--camera side --do "move:f:1500@0" --at 100,200,300,500,1000,1400`
   - `strafe`: `--camera back --do "move:r:800@0,move:l:800@800" --at 400,700,800,850,900,1000,1200,1500`
   - `back`: `--camera side --do "move:b:1200@0" --at 200,600,1000`
   - Output `<out>/<suit>/<shot>/`. Header comment: correct and wrong as P-ARM-52.

Parallel: disjoint from every other open plan; no other plan may edit `body_motion.hpp` or `body_motion_drive.hpp` meanwhile.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric premises carry probe results (`generated/probe/ground-lean-1/`, `ground-lean-2/`) with a passed sanity line. Not established: the prober's list of compile fixes for round 2 did not reach the planner; the saved patch carries the probe's key lines verbatim. Diagonal leans, the closed-form drop and the smoothed motion are unprobed and covered as "Design" says.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are steps of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (presentation only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
