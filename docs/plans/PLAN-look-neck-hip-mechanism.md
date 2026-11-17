# PLAN-look-neck-hip-mechanism: the look rig can bend the neck and move the hips back

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity-body-modelling.md ("transition from upper body to neck looks highly unnatural ... shall be more human-like"), and the developer's direction of 2026-11-16 recorded in docs/plans/PLAN-RUNWAY-visual-fidelity.md: "mimic a human looking down (head forward to 70 to 80 degrees, hip slightly back, so you can look between your feet)".
Concept sources: none (no guidance row describes the look rig; no deviation file touches it).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Looking down shall read as a neck bending and the hips moving back over planted feet, instead of the head pivoting into the chest. This plan adds the mechanism to the look rig, the drawn skeleton and the hold frame, with schedule numbers that reproduce today's poses exactly, so nothing a player sees and no derived data changes. The follow-up plan (`PLAN-look-down-numbers`, not written) then only sets three numbers and re-makes the data that depend on them.

## Scope

- In:
  - `LookPose` and `BodyMotion` each gain `neck_pitch` and `hip_back`; `lookPointOffset` and `torsoSkeletonPose` pose them, by one shared rule.
  - `lookNeckPitch`, `lookHipOffset` (new, `unbound/kinematics/look_rig.hpp`): the one definition simulation, hold frame and drawing read.
  - `lookPose` fills both fields from its schedule; the torso's take-over point becomes a constant of its own (`k_look_bend_start_deg`), separate from the neck limit.
  - `detail::holdFrame`'s pivot moves with the hips.
  - `applyLookPose` sets both fields; `approachBodyMotion` blends `hip_back` and sets `neck_pitch` from the blended head pitch by `lookNeckPitch`, so a smoothed motion keeps the neck rule.
  - The schedule constants are `k_look_neck_share = 0`, `k_look_hip_back_share = 0`, `k_look_bend_start_deg = 49`: every existing result is unchanged bit for bit.
- Out (non-goals and follow-ups):
  - Any nonzero share, any change of `k_look_neck_down_limit_deg` (49), the CORE beard table, `k_hold_curves`, the steady intervals, `k_head_pitch_range`: all `PLAN-look-down-numbers`.
  - The neck's drawn shape (VF-14's mesh), the first-person view of the own body.
  - `joint_limits.cpp`'s clamp of a motion (it writes `head_pitch` and leaves `neck_pitch` as given): looked at in the follow-up.
  - No new test of yours; tests are the tester's.

## Current state

Read from the code at `9ffb071`.

- `unbound/kinematics/look_rig.hpp` (target `//unbound/kinematics:look_rig`):
  - `LookPose {torso_pitch, head_pitch}`; `lookPose(view_pitch)`: `torso = max(-θ * k_torso_look_down_share, min(k_look_bend_down_max, -θ - k_look_neck_down_limit))` for `θ < 0`, `head_pitch = clamp(θ + torso, -k_look_neck_down_limit, k_look_neck_up_limit)`. `k_look_neck_down_limit_deg` (49) serves both as the head's clamp and as the point where the torso takes over.
  - `lookPointOffset(suit, pose, carrier, rest_point)`: the sagittal restatement of `torsoSkeletonPose`; a `k_head` point is `C + rot_p(0, j[k_head].up - j[k_chest].up) + rot_{p - head_pitch}(...)`: the neck is rigid on the chest.
  - `lookEyeOffset(suit, view_pitch)`: promises `|forward| < describe(suit).radius`.
- `unbound/kinematics/weapon_pose.hpp` (`//unbound/kinematics:weapon_pose`): `detail::holdFrame(state, aim_frame)` has `pivot = feet + (0, 0, shoulder_up)`, on the capsule axis; `heldGunMuzzleAnchor` and `holdElbowPole` place the hold table's grip and elbow pole from it and read the curve at `detail::aimElevationDeg(aim_frame)`.
- `src/unbound/animation/body_motion.hpp` (`//src/unbound/animation:body_motion`): `BodyMotion` has `torso_pitch`, `head_pitch`, `drop`; `torsoSkeletonPose` gives `k_neck` the chest's axes, pitches only the head's axes by `-head_pitch`, lowers every bone above the legs by `T.up * drop` and re-poses the legs with `solveTwoBone` when `drop`, a step, `foot_lift` or `level` asks for it. The skeleton's leg joints lie in one sagittal plane per side (`unbound/modelling/suit/skeleton.hpp`: hip `(hhw, 0, hip_up)`, knee `(hhw, 20, knee_up)`, ankle `(hhw, 0, ankle_up)`).
- `src/unbound/animation/body_motion_drive.hpp` (`//src/unbound/animation:body_motion_drive`): `applyLookPose` sets `torso_pitch` and `head_pitch` (the latter compensated by `root_pitch` and clamped); `approachBodyMotion` blends an explicit list of fields.
- Callers of `applyLookPose`: `bodyMotionTarget` (same header), `render/renderer3d_impl.cpp:879`, `animation/arm_layout.cpp:1180` (`armLayoutMotion`, which the hold search and the layout tests pose the body with). No other code builds a `LookPose`.
- STATUS.md, "The look rig poses head and body from view pitch" (the `WeaponAim` paragraph).
- Issue `docs/issues/low-26-10-05-04-look-rig.md` stays open; its items (a) and (b) are closed by the follow-up, not here.

Why the pivot moves (probes, see Design): with the hips 164 to 194 mm back and the pivot left on the capsule axis, today's baked hold curves break a hard rule on 124 samples in five classes (joint limits at the steepest looks, the holding arm against the gun above them; the shoulder leaves the grip); with the pivot following they break none.

## Design

One module pair, no new file, no new dependency edge: `unbound/kinematics` (look rig, weapon pose) and `src/unbound/animation` (body motion, its drive). `animation` already includes `look_rig.hpp`. No thread, config, key, wire or map change. Simulation invariants: the look rig is already double arithmetic read by `eyePoint`; this plan adds terms that are skipped when their input is zero.

### The model

- **Neck.** The neck bone pitches by `neck_pitch` (radians, relative to the chest, positive up) about the neck joint and carries the head joint with it; the head's axes stay the chest's pitched by `-head_pitch`, as today. So `head_pitch` keeps its meaning (the head against the chest) and the neck only moves the head's origin forward and down.
- **Hips.** `hip_back` is a share of the leg height `h = j[k_right_thigh].up - j[k_right_foot].up`. Everything above the legs moves back by `hip_back * h` along the body's horizontal forward and drops just enough for the planted feet to stay in reach of the legs (`lookHipOffset`).
- **Hold frame.** The pivot moves by the same offset, read at the aim frame's elevation (the pitch the hold curve is read at), so the grip keeps its place relative to the shoulder.
- **Schedule.** `lookPose` gives `neck_pitch = lookNeckPitch(head_pitch)` and `hip_back = k_look_hip_back_share * w`, `w = t^2 (3 - 2t)`, `t = clamp((-θ - k_look_hip_back_start) / (C - k_look_hip_back_start), 0, 1)`.

### Numbers (all in `unbound/kinematics/look_rig.hpp`)

| Constant | Value | Source |
|---|---|---|
| `k_look_bend_start_deg` | 49 | today's take-over point (the value `k_look_neck_down_limit_deg` has); kept apart so the follow-up can raise the neck limit without moving the torso's schedule |
| `k_look_neck_share` | 0.0 | reproduces today; the follow-up sets 0.5 (probe `neck-1`) |
| `k_look_hip_back_start_deg` | 45 | probe `neck-3` (the start the probes ran with) |
| `k_look_hip_back_share` | 0.0 | reproduces today; the follow-up sets 0.19 (probes `neck-3`, `neck-5`) |
| `k_look_hip_back_limit` | 0.3 | engineering: the largest `hip_back` `lookHipOffset` accepts; at 0.3 the feet are still in reach on every suit (leg heights 865 / 945 / 1020 mm) |
| `k_look_hip_reach_margin_mm` | 0.5 | the leg stays this much short of straight, the value of `k_level_stance_reach_margin` (animation/body_motion.hpp), which kinematics cannot include |

Add `static_assert(k_look_bend_start_deg <= k_look_neck_down_limit_deg)`.

Probe results the mechanism rests on (measured with the follow-up's numbers on this mechanism; nothing of the probes is to be copied but the rules stated in the API sketch):
- `generated/probe/neck-3/` (BASE `62bc836`) and `generated/probe/neck-4/` (BASE `e55d67c`): with the neck and hip rule the drawn head carries the eye onto `lookEyeOffset`'s point to 0.000 mm, the feet do not move, and no body part overlaps another at any look from 60 to -89 degrees, on every suit.
- `generated/probe/neck-10/` and `generated/probe/neck-11/` (BASE `92e9d6d`, sanity lines held, no fixes), the deterministic report of today's baked hold curves (`//tools/arm_layout:search -- --hold --report`, no search): with the pivot following the hips, 0 hard failures in all 12 classes (as on today's `main`); with the pivot on the capsule axis, 124 (medium side 12, small 31, medium 50; heavy small 21, medium 10). So `k_hold_curves` stays as it is in the follow-up. (The hold search itself is not a usable judge: cut by its wall-time budget it ends worse than the baked curves even on unchanged `main`, probe `neck-9`.)

### Public API sketch

`unbound/kinematics/look_rig.hpp`:

```cpp
/// \brief The head pitch down, whole degrees, from which the torso takes the rest of a downward
///   look (`lookPose`). At most `k_look_neck_down_limit_deg`.
inline constexpr double k_look_bend_start_deg = 49.0;
inline constexpr double k_look_bend_start = k_look_bend_start_deg * k_look_degree;

/// \brief The share of the head's downward pitch the neck bone takes (`lookNeckPitch`).
inline constexpr double k_look_neck_share = 0.0;

/// \brief The downward look, whole degrees, from which the hips move back (`lookPose`).
inline constexpr double k_look_hip_back_start_deg = 45.0;
inline constexpr double k_look_hip_back_start = k_look_hip_back_start_deg * k_look_degree;

/// \brief `LookPose::hip_back` at the steepest downward look (`lookPose`).
inline constexpr double k_look_hip_back_share = 0.0;

/// \brief The largest `hip_back` `lookHipOffset` accepts.
inline constexpr double k_look_hip_back_limit = 0.3;

/// \brief How far short of straight (mm) the legs stay under `lookHipOffset`.
inline constexpr double k_look_hip_reach_margin_mm = 0.5;

/// \brief The upper body's bend, the head's and the neck's pitch and the hips' shift for one look.
///   `torso_pitch` as `BodyMotion::torso_pitch` (radians, positive bending forward at the waist),
///   `head_pitch` as `BodyMotion::head_pitch` (radians, the head's axes relative to the chest,
///   positive up), `neck_pitch` as `BodyMotion::neck_pitch` (radians, the neck bone relative to
///   the chest about the neck joint, positive up), `hip_back` as `BodyMotion::hip_back` (a share
///   of the leg height, `lookHipOffset`). All zero at a level look.
struct LookPose {
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    double neck_pitch = 0.0;
    double hip_back = 0.0;
    constexpr bool operator==(LookPose const&) const = default;
};

/// \brief The neck's pitch for a head pitch of `head_pitch` (both radians, relative to the chest,
///   positive up): `k_look_neck_share * min(head_pitch, 0)`.
/// \pre `head_pitch` finite.
/// \detail Zero for every `head_pitch >= 0` (the neck bends only looking down); never positive;
///   non-decreasing in `head_pitch`; `|result| <= |head_pitch|`. Pure.
[[nodiscard]] constexpr double lookNeckPitch(double head_pitch);

/// \brief How far everything above the legs of `suit` moves for a hip shift of `hip_back`:
///   `forward` along the body's horizontal forward and `up` along world up (mm), both `<= 0`.
/// \pre `suit` valid; `0 <= hip_back <= k_look_hip_back_limit`. Outside that the result is
///   unspecified.
/// \detail With `j = suitSkeleton(suit).joint`, the right leg's hip `P = j[k_right_thigh]`, knee
///   `K = j[k_right_shin]`, ankle `A = j[k_right_foot]` (they lie in one sagittal plane), `h =
///   P.up - A.up`, `r = |K - P| + |A - K| - k_look_hip_reach_margin_mm` (lengths in the
///   forward/up plane), `b = hip_back * h` and `x = (A.forward - P.forward) + b`:
///   `forward = -b`, `up = -max(0, h - sqrt(r * r - x * x))`. `hip_back == 0` gives exactly
///   `(0, 0)`. Continuous; `forward` is linear in `hip_back`; `up` is non-increasing in
///   `hip_back`. Consequence: with the hips moved by the result and the ankle at rest, the ankle
///   is within `|K - P| + |A - K|` of the hip (the leg reaches the planted foot). Pure.
[[nodiscard]] inline LookOffset lookHipOffset(suit::SuitType suit, double hip_back);

/// \brief The torso bend, head pitch, neck pitch and hip shift a body standing upright (no root
///   motion) takes to look at elevation `view_pitch` (radians, positive up).
/// \pre `view_pitch` finite.
/// \detail With `θ = clamp(view_pitch, -C, C)` (`C = k_aim_frame_max_elevation`), `K =
///   k_look_bend_knee`, `S = k_look_bend_start`, `D = k_look_neck_down_limit`, `U =
///   k_look_neck_up_limit`, `B = k_look_bend_down_max`, `H = k_look_hip_back_start`:
///   - `torso_pitch`: `0` for `0 <= θ <= K`; for `θ < 0`, `max(-θ * k_torso_look_down_share,
///     min(B, -θ - S))`; for `θ > K`, `-(θ - K) * k_look_lean_back_max / (C - K)`.
///   - `head_pitch = clamp(θ + torso_pitch, -D, U)`.
///   - `neck_pitch = lookNeckPitch(head_pitch)`.
///   - `hip_back = k_look_hip_back_share * t * t * (3 - 2 * t)` with `t = clamp((-θ - H) / (C -
///     H), 0, 1)`.
///   Consequences: every field is continuous in `view_pitch` and constant beyond `±C`;
///   `torso_pitch` is non-increasing in `view_pitch`, `0` exactly on `[0, K]`, `B` on `[-C, -(S +
///   B)]`, `-k_look_lean_back_max` at `+C`; `head_pitch` lies in `[-D, U]`; `neck_pitch` is `0`
///   for `view_pitch >= 0`; `hip_back` is `0` for `view_pitch >= -H`, non-increasing in
///   `view_pitch`, within `[0, k_look_hip_back_share]` and `k_look_hip_back_share` at `-C`;
///   `lookPose(0)` is `LookPose{}` exactly. `head_pitch - torso_pitch` (the head's world pitch)
///   equals `θ` (1e-12) for every `θ` with `-D <= θ + torso_pitch <= U`. Pure; independent of the
///   suit.
[[nodiscard]] inline LookPose lookPose(double view_pitch);

/// \brief Where body-frame point `rest_point` lies when carried by `carrier` of `suit`'s skeleton
///   bent by `pose` with the feet at the origin and no root motion (unchanged brief).
/// \pre `suit` valid; every field of `pose` finite; `0 <= pose.hip_back <=
///   k_look_hip_back_limit`.
/// \detail As today (keep the existing text for the waist and for `k_chest`), with these changes:
///   - `k_head`: with `n = pose.neck_pitch`, the neck joint `N = C + rot_p(0, j[k_neck].up -
///     j[k_chest].up)`, the head joint `H = N + rot_{p - n}(0, j[k_head].up - j[k_neck].up)`,
///     the point is `H + rot_{p - pose.head_pitch}(r.forward, r.up - j[k_head].up)`.
///   - Either carrier: the point is then moved by `lookHipOffset(suit, pose.hip_back)`.
///   The sagittal form of `torsoSkeletonPose` for `BodyMotion{.torso_pitch, .head_pitch,
///   .neck_pitch, .hip_back}` of the same values with no root motion, drop or stride (a test ties
///   the two to 1e-6 mm). With `neck_pitch == 0` and `hip_back == 0` the result is what it was
///   before these fields existed, bit for bit (the new terms are skipped, not added as zeros).
///   `neck_pitch` moves no `k_chest` point; a `k_head` point at the head joint (`rest_point =
///   j[k_head]`) moves on a circle about `N`; a negative `neck_pitch` moves it forward and down.
///   `hip_back` moves every point of either carrier by the same vector. Distances between two
///   points on the same carrier are preserved. Pure.
[[nodiscard]] inline LookOffset lookPointOffset(suit::SuitType suit, LookPose const& pose,
                                                LookCarrier carrier, FrameOffsetMm rest_point);
```

`lookEyeOffset`: signature and Doxygen unchanged (its capsule promise still holds: the pose is today's).

`unbound/kinematics/weapon_pose.hpp`:

```cpp
/// \brief The hold frame of `state` for the aim frame `aim_frame`: `pivot = feet + (0, 0,
///   shoulder_up) + forward * o.forward + (0, 0, o.up)` with `o = lookHipOffset(suit,
///   lookPose(e).hip_back)`, `e = asin(clamp(aim_frame.z, -1, 1))` (the elevation the hold curve
///   is read at), so the frame moves with the hips of the look-posed body; `right =
///   headingBasis(aim_frame).right`, `forward = headingBasis(aim_frame).horizontal`, `up = (0, 0,
///   1)`. Where `lookPose(e).hip_back == 0` the pivot is exactly `feet + (0, 0, shoulder_up)`
///   (the shift is skipped). Reads only `state.spawn.suit_type` and `state.live.body.position`.
///   Pure.
/// \pre `aim_frame` unit; `state.spawn.suit_type` valid.
[[nodiscard]] inline HoldFrame holdFrame(PlayerState const& state, Vec3<double> const& aim_frame);
```

In the Doxygen of `heldGunMuzzleAnchor` replace "`pivot = feet + (0, 0, shoulder_up)`" by "`pivot` as `detail::holdFrame` states it (the capsule axis at shoulder height, moved with the hips of the look)"; its other sentences stay true (the result still depends on the aim only through `aim_frame`'s heading and elevation, and turns about the vertical through the feet).

`src/unbound/animation/body_motion.hpp`, two fields after `head_pitch`, and the struct's comment extended by their two sentences:

```cpp
    /// The neck bone's pitch about the neck joint around the chest's `right` axis, radians,
    /// positive up; it carries the head joint. 0 at rest.
    double neck_pitch = 0.0;
    /// How far everything above the legs is moved back over the planted feet, as a share of the
    /// leg height (`lookHipOffset`, kinematics/look_rig.hpp); in [0, k_look_hip_back_limit]. 0 at
    /// rest.
    double hip_back = 0.0;
```

`torsoSkeletonPose`: `\pre` gains "`0 <= motion.hip_back <= k_look_hip_back_limit`". `\detail` changes (everything else stays):

```
///   - `k_neck`: origin `bonePoint(chest, j[k_neck] - j[k_chest])` as before; axes the chest's
///     pitched by `-neck_pitch` about the chest's `right`.
///   - `k_head`: origin `bonePoint(neck, j[k_head] - j[k_neck])` (on the pitched neck); axes the
///     chest's pitched by `-head_pitch` about the chest's `right`, as before.
///   - Drop and hip shift: with `o = lookHipOffset(suit, hip_back)`, `d = max(motion.drop,
///     -o.up)` and `F = R.bones[k_pelvis]` (the rest pelvis), every bone but thighs, shins and
///     feet is moved by `-T.up * d + F.forward * o.forward` after the rules above; the hip is the
///     thigh's rest origin under `T` moved by the same vector.
///   - Legs: re-posed as today, and also whenever `hip_back != 0`.
///   Exactness: with `neck_pitch == 0` and `hip_back == 0` every bone is what it is without these
///   two fields, bit for bit. `neck_pitch` changes only the neck's axes and the head's origin;
///   with no root motion and no torso pitch a negative `neck_pitch` moves the head origin forward
///   and down. `hip_back` (no root motion, no step, no drop of its own) leaves both foot origins
///   exactly at rest, keeps `|knee - hip| == a` and `|foot - knee| == b` (1e-6 mm), and moves
///   pelvis, abdomen, chest, neck, head and arm origins by one common vector, backward and down.
///   For `BodyMotion{.torso_pitch, .head_pitch, .neck_pitch, .hip_back}` with every other field
///   zero, a point rigid in the head or the chest lies where `lookPointOffset` of the same four
///   values puts it (1e-6 mm).
```

`src/unbound/animation/body_motion_drive.hpp`:

```cpp
/// \brief `motion` with its look fields set for elevation `view_pitch`: with `P =
///   lookPose(view_pitch)`, `torso_pitch = P.torso_pitch`, `head_pitch = clamp(clamp(view_pitch,
///   -C, C) + P.torso_pitch + motion.root_pitch, -D, U)`, `neck_pitch = lookNeckPitch(that
///   head_pitch)` and `hip_back = P.hip_back`; every other field unchanged, bit for bit.
/// (\pre and the rest of \detail as today, plus:) With `motion.root_pitch == 0` the four look
///   fields are exactly `lookPose`'s, and the head carries the eye onto `lookEyeOffset`'s point
///   for every `view_pitch`.
[[nodiscard]] inline BodyMotion applyLookPose(BodyMotion motion, double view_pitch);
```

`approachBodyMotion`: `hip_back` joins the list of blended fields in its `\detail` (same share, stays between its current and its target value). `neck_pitch` is not blended: with `elapsed_ns > 0` the result's `neck_pitch` is `lookNeckPitch(result.head_pitch)` (the neck follows the blended head by the one rule, whatever `current.neck_pitch` and `target.neck_pitch` hold); `elapsed_ns <= 0` returns `current` unchanged, its `neck_pitch` included. Reason: the joint-limit model (follow-up plan) accepts a trunk only when its neck pitch is `lookNeckPitch` of its head pitch, and a linear blend does not keep that where the head pitch crosses zero.

### Blast radius

`bazel query 'rdeps(//..., <target>)'`, counted at `9ffb071`:

| Target | Dependents |
|---|---|
| `//unbound/kinematics:look_rig` | 480 |
| `//unbound/kinematics:weapon_pose` | 474 |
| `//src/unbound/animation:body_motion` | 200 |
| `//src/unbound/animation:body_motion_drive` | 97 |

The two kinematics headers are included by most of the tree, so they are edited together in one step (step 1) and not again. `body_motion.hpp` is edited in one step too: the baked joint-limit tables are rebuilt from it (about 5 minutes of build the first time).
Expected size: 4 changed files, 2 modules, about 50 coder turns.

### Derived data

None changes, because every schedule value is today's: kernel hashes, snapshot version, `k_hold_curves`, cover residuals and yields, steady intervals, the CORE beard table and its `static_assert`, `k_head_pitch_range` and the joint-limit tables' content. If a kernel hash or any existing test moves, the zero path is not bit-exact: fix that, do not update the hash or the test.

## Acceptance criteria

- `tools/run_tests.sh` passes with no existing test file changed by the coder and both kernel hash constants unchanged in the diff.
- The diff touches only `unbound/kinematics/look_rig.hpp`, `unbound/kinematics/weapon_pose.hpp`, `src/unbound/animation/body_motion.hpp`, `src/unbound/animation/body_motion_drive.hpp` (plus the tester's test files).
- `k_look_neck_share == 0`, `k_look_hip_back_share == 0`, `k_look_bend_start_deg == k_look_neck_down_limit_deg == 49` in `look_rig.hpp`.
- `lookPointOffset`, `detail::holdFrame` and `torsoSkeletonPose` each skip the neck and hip terms by a branch on the field being zero (visible in the diff), so the zero path executes today's arithmetic.
- `lookHipOffset` is the only place the hip shift and its drop are computed; `lookPointOffset`, `detail::holdFrame` and `torsoSkeletonPose` call it.
- `lookNeckPitch` is the only place the neck share is applied; `lookPose` and `applyLookPose` call it.
- For every suit (light, medium, heavy), `BodyMotion{.torso_pitch, .head_pitch, .neck_pitch, .hip_back}` and the `LookPose` of the same values agree on a head-carried and a chest-carried point to 1e-6 mm, for nonzero `neck_pitch` and `hip_back` (the tester's tie test).
- The Doxygen of every declaration in the API sketch is in the headers as sketched, with the rules stated as they are implemented.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass (no new edge).

## Test contract

Tolerances: 1e-6 mm for positions, 1e-12 for angles, unless stated. "Every suit" is light, medium and heavy.

- `lookNeckPitch`: classes `head_pitch > 0`, `== 0`, `< 0`. Assert: zero for `>= 0`; result `<= 0`; non-decreasing; `|result| <= |head_pitch|`; equals `k_look_neck_share * min(head_pitch, 0)` (the relation, read from the constant).
- `lookHipOffset`, every suit: `hip_back == 0` gives exactly `(0, 0)`; classes just above 0 (`1e-6`), mid range, and `k_look_hip_back_limit` itself. Assert: `forward == -hip_back * h` with `h` from the skeleton's joints; `up <= 0`; `up` non-increasing and continuous over a fine sweep of `[0, k_look_hip_back_limit]` (no step at 0); the reach consequence (hip moved by the result, ankle at rest, distance within the two rest segment lengths). Out of range is unspecified: no test.
- `lookPose`: the existing contract, plus over a sweep of `view_pitch` in `[-pi/2, pi/2]`: `neck_pitch == lookNeckPitch(head_pitch)`; `hip_back` in `[0, k_look_hip_back_share]`, zero for `view_pitch >= -k_look_hip_back_start`, non-increasing in `view_pitch`, equal to `k_look_hip_back_share` at and beyond `-k_aim_frame_max_elevation`; continuity of all four fields; `lookPose(0) == LookPose{}`.
- `lookPointOffset`, every suit, hand-built `LookPose` values (the fields are inputs here; do not go through `lookPose`):
  - `neck_pitch` in `{-0.6, -0.2, 0, 0.2}` rad with `torso_pitch` in `{0, 0.3}`: a `k_chest` point does not move with `neck_pitch`; the head joint point stays at its rest distance from the neck joint point; a negative `neck_pitch` moves the head joint forward and down at `torso_pitch == 0`; two head-carried points keep their distance.
  - `hip_back` in `{0, 0.05, 0.19, 0.3}`: chest- and head-carried points all move by `lookHipOffset(suit, hip_back)` against the same pose with `hip_back == 0`.
  - `neck_pitch == 0`, `hip_back == 0`: equal to a `LookPose{.torso_pitch, .head_pitch}` of the same two values, exactly (`==`).
- `torsoSkeletonPose`, every suit: the exactness and consequence sentences of the sketch, each as written (neck axes, head origin on the pitched neck, feet at rest under `hip_back`, leg segment lengths, the common vector, `d = max(drop, -o.up)` with a `drop` below and above the hip drop); and the tie with `lookPointOffset` for a grid of the four look fields including nonzero `neck_pitch` and `hip_back`, for the eye rest point (head) and one chest point.
- `applyLookPose`: `neck_pitch == lookNeckPitch(result.head_pitch)` with and without a `root_pitch`; `hip_back == lookPose(view_pitch).hip_back`; every other field untouched; with `root_pitch == 0` the four fields equal `lookPose`'s.
- `approachBodyMotion`: `hip_back` moves toward the target by the same share as `torso_pitch`; the result's `neck_pitch == lookNeckPitch(result.head_pitch)` for `elapsed_ns > 0`, with `current` and `target` neck pitches that do and do not follow the rule, and with head pitches on both sides of zero; `elapsed_ns <= 0` returns `current` bit for bit.
- `heldGunMuzzleAnchor`, `holdElbowPole` (the public readers of `detail::holdFrame`), every suit and hold class the suit carries: at aim elevations from 89 to -89 degrees in whole degrees and two headings. With `e` the aim frame's elevation, `o = lookHipOffset(suit, lookPose(e).hip_back)`, `(R, F)` the aim heading's right and horizontal forward and `g = holdAt(suit, cls, e in degrees).elbow_hint_mm`: `holdElbowPole(state, aim_frame, cls) == feet + (0, 0, shoulder_up) + R * g.x + F * g.y + (0, 0, g.z) + F * o.forward + (0, 0, o.up)`. This is the relation that holds for any share (do not assert that the shift is zero). Translating the body still translates both results; turning the aim heading still turns them about the vertical through the feet.
- Smoke: `//src/unbound/app:look_pitch_smoke_test` and `//src/unbound/animation:look_pitch_view_test` pass unchanged (the drawn head on the sim's eye through the app's own path), and one new end-to-end case: for every suit and each whole degree of view pitch from 89 to -89, `torsoSkeletonPose(armLayoutState(suit, pitch), aim, applyLookPose(BodyMotion{}, pitch))` carries the eye rest point onto `eyePointForLook`.
- Must not be tested: the values of `k_look_neck_share`, `k_look_hip_back_share`, `k_look_bend_start_deg`, `k_look_hip_back_start_deg`, `k_look_hip_back_limit`, `k_look_hip_reach_margin_mm` (only relations to them); any eye or hip distance in mm; that the shares are zero; `detail::` internals other than through the public functions.

## Playtest steps

None. Nothing drawn or simulated changes with this plan; the look is judged in `PLAN-look-down-numbers`.

## Sequencing

Each step builds and leaves `tools/run_tests.sh` green on its own.

1. `unbound/kinematics/look_rig.hpp` and `unbound/kinematics/weapon_pose.hpp`, one commit (one rebuild of the tree): the constants, `LookPose`'s two fields, `lookNeckPitch`, `lookHipOffset`, `lookPose`, `lookPointOffset`, then `detail::holdFrame` and the Doxygen of `heldGunMuzzleAnchor`. `lookHipOffset` is declared before `lookPointOffset`.
2. `src/unbound/animation/body_motion.hpp`: `BodyMotion`'s two fields, `torsoSkeletonPose`. One commit (the joint-limit tables rebuild once).
3. `src/unbound/animation/body_motion_drive.hpp`: `applyLookPose`, `approachBodyMotion`.

Cannot run side by side with a plan that edits `body_motion.hpp` or `body_motion_drive.hpp` (`PLAN-flight-seated-pose`, `PLAN-hand-follow` if it touches `BodyMotion`); the orchestrator orders them.

## Out of scope / follow-ups

- `PLAN-joint-limits-neck` (next, ready; starts when this plan is merged): the joint-limit model learns the neck. Today `jointAngles` calls a trunk consistent only when the neck's axes are the chest's (`animation/joint_angles.cpp`), `clampToJointLimits` and the table build pose the trunk from torso and head pitch alone (`joint_limits.cpp` `clampedTrunk`, `joint_limit_build.cpp` `trunkPose`), and the build's sweep bound turns the head about the head joint only (`partSpeeds`). With a neck share all four must use `lookNeckPitch`. Probe `generated/probe/neck-6/` (BASE `118af2c`): with the follow-up's numbers, `joint_angles_test`, `joint_limits_test` and `joint_limits_scenarios_test` fail on exactly this (`trunk_consistent` false).
- `PLAN-look-down-numbers` (after that, not written): `k_look_neck_share` 0.5, `k_look_neck_down_limit_deg` 75, `k_look_hip_back_share` 0.19; the CORE beard table, the hold curves' residual and yield lists (the curves themselves stay), the heavy's steady intervals, `k_head_pitch_range`, `k_kernel_identity_hash` and the tests that state the 49 degree limit, in one merge. Closes items (a) and (b) of ISSUE 26-10-05-04.
- The drawn hips are smoothed (120 ms) while the hold frame follows the aim at once; whether a fast look down shows the arm stretching is a playtest point of the follow-up.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premises carry a probe result with a passed sanity line; derived data is listed.
- [x] No playtest or issue ID is claimed; the issue named exists; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants hold (the zero path is today's arithmetic).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
