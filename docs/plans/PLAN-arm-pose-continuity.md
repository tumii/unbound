# PLAN-arm-pose-continuity: the utility arm continues from where it is

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md (VF-12 in docs/plans/PLAN-RUNWAY-visual-fidelity.md, decision 17); docs/backlog/ZZZ-housekeeping.md, features: "animations shall always work with a target position rather than a fixed pose, i.e., a transition between 2 animations is not a teleport but a change of movement from the current state (this is pure visualization only)"
Concept sources: none. Presentation only; no guidance row describes arm animation.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

When the utility arm's animation changes mid-motion (a flag grabbed during a windup, a throw charged inside a flag pull-in, a cancelled windup, a flag reach right after a throw), the drawn arm turns from where it is toward the new pose instead of jumping.
Today these changes move the hand 0.5 to 1.4 m in one frame.
The authored pose (`armPose`) stays the only description of the motion: the drawn arm chases it at a bounded turn rate and is exactly on it whenever nothing interrupted.

This is the first of three pose-continuity plans (utility arm, tube switch, hands).
It runs after `PLAN-throw-in-view.md`, which reduces the throw to two coded poses (raised back, hand on the release point, a hold, back through the raised pose) and renames the return's first share to `k_arm_release_hold_share`. Read "Current state" with that plan landed. The probes below ran on the throw before that change: the undisturbed result is structural (the chase is exact on any timed path), the four pop cases of the acceptance criteria do not pass through the release pose, and the "reach after a throw" figures are indicative only.

## Scope

- In:
  - A per-agent, render-side follower of the three-segment utility arm in the 3D renderer.
  - The drawn arm reaches everything that reads the arm (gripper, held deployable, held round, carried flag) through `BodyMotion`.
  - A detour through a waypoint pose when the direct turn would pass through the body.
- Out (non-goals and follow-ups):
  - The two-segment arm (arm-slot gun, grapple launcher): never followed.
  - The tube-switch lift of the idle arm: drawn as today (snaps); ISSUE 26-11-08-05 and 26-10-19-00 belong to the tube-switch plan.
  - The human arms and held guns (third plan).
  - The 2D renderer: it keeps the authored pose.
  - Easing of the chase's start and stop; any change to `armPose`'s authored path, timings or keyframes.
  - No state, wire, replay or snapshot change.

## Current state

- `src/unbound/animation/arm_pose.hpp/.cpp` (`:pose`): `armPose(state, aim, now, flags, motion, presentation, flag_presentation)` is pure. For `ArmItem::k_weapon` and `k_grapple` it returns a two-segment arm (`segment_count 2`). Otherwise it returns three segments by `armMotion(state)` phase, as slerp blends between keyframes (`armKeyframeDirections`, `armForward`, `blendArmJoints` in `arm_rig.hpp`). A state change switches the branch at once.
- The sim changes the branch abruptly: `physics/flag_step.cpp` sets `arm.item = k_flag`, `charge_ns = 0`, `cooldown_remaining = 0` on a grab and reverts the item when the flag leaves.
- Readers of `armPose` that must follow the drawn arm, all passing `motion` through: `utilityGripperPose` (`gripper_pose.hpp`), `heldPlaceablePose`, `heldDeployableState`, `heldThrowableCenter` (`arm_pose.cpp`), the carried flag (`flag_pose.hpp`), and in render `addArm`, `robotArmChain`, `addHeldPlaceable`, `addHeldThrowable` (`render/entity_effects.cpp`).
- `src/unbound/animation/body_motion.hpp` (`:body_motion`): `struct BodyMotion`, defaulted `operator==`. `approachBodyMotion` (`body_motion_drive.hpp`) builds its result with designated initialisers, field by field.
- Per-agent render memory exists in two forms the new hold copies: `BodyMotionHold` with `resolveBodyMotion`, `heldBodyMotion`, `pruneBodyMotionHold` (`body_motion_drive.hpp`), and `ThrusterAimHold` with `slewedAxis`, `resolveThrusterAims` (`thruster_slew.hpp`). `slewedAxis(from, to, max)` returns `to` bit for bit when it is within reach.
- `src/unbound/render/renderer3d_impl.cpp` (`render:backend_3d`): `resolveBodyMotions(s)` fills `m_body_motion_hold` once per frame (cleared when `!s.body_motion`); `motionOf(agent_id)` and `egoMotion(s)` give the motion a suit is drawn with; both holds are pruned at the end of `drawFrame`. The arm draws take `s.flags` and `s.flag_presentation`.
- `tools/scene_viewer/scene_viewer.cpp` renders every 10 ms tick with one renderer, so a hold advances between shots.
- Issues: `low-26-09-20-12` (b) names "a throw started inside the 300 ms flag pull-in starts from the carry pose (a pop)"; this plan fixes that clause. ISSUE 26-11-09-04 notes that `armPose`'s Doxygen cites arm lengths the arm does not have; the arm is 200 + 200 + 400 mm on every suit (measured, probe below).

## Design

The authored pose is the target. The drawn arm keeps its three segment directions in the chest frame and turns each toward the target's direction by a bounded angle per frame.
The bound is the authored motion's own rate plus a constant catch-up rate, so the bound never binds on authored motion and always closes a gap.

### Rule (the implementation is this function of the probe)

Per agent and frame, with `P` the authored pose (`armPose` with `motion.utility_arm` unset), `target[i]` its segment directions in the chest frame (components along the chest bone's `right`, `forward`, `up`), `drawn[i]` the remembered directions, `rate` = `armAuthoredRate` now, `rate_prev` the stored one, `dt` the elapsed pose time in seconds:

1. Not followed: `P.segment_count != 3`, or `tubeLiftWeight(state, now, presentation) > 0`. The entry is marked invalid; the arm is drawn authored.
2. Snap: no entry, an invalid entry, `pose_ns < last_ns`, or a gap above `k_arm_follow_snap_ns`. `drawn = target`.
3. Otherwise `allowed = dt * (max(rate_prev, rate) + k_arm_follow_floor_rad_s)`.
   - If `slewedAxis(drawn[i], target[i], allowed)` equals `target[i]` for all three segments: `drawn = target` (on target).
   - Else pick the goal: `target`, unless `armSweepBlocked(drawn, target)`; then the first waypoint `W` of `k_flag_carry`, `k_fling_ready` (`armKeyframeDirections(W, suit, 1.0).segment`) with neither `armSweepBlocked(drawn, W)` nor `armSweepBlocked(W, target)`; with no such waypoint, `target`. Then `drawn[i] = slewedAxis(drawn[i], goal[i], allowed)`.
4. Store `rate`, `pose_ns`. On target the arm is drawn authored (no override); off target the override is `drawn`.

`armAuthoredRate` is `pi` over the duration of the authored sub-blend now running (a per-segment slerp between fixed ends turns at most `pi`), and for the flag reach, whose weight follows the distance, `2 pi * |dw/dt|` with `|dw/dt|` bounded by the horizontal speed over `k_flag_reach_lead_mm` (two sub-blends over the weight's range).

`armSweepBlocked(from, to)` samples the per-segment slerp at `t = 1/4, 1/2, 3/4` and is true when a sample lies more than `k_arm_follow_block_mm` deeper in the body than both ends and than the surface.

### Carrier

`BodyMotion` gains `utility_arm`, the override directions. `armPose` returns the forward kinematics of those directions when the field is set and the arm has three segments. Every reader of `armPose` already passes its motion, so the gripper, the held items and the carried flag follow with no signature change.

### Modules and files

- `src/unbound/animation/body_motion.hpp`: the field. `body_motion_drive.hpp`: `approachBodyMotion` names the field (result unset).
- `src/unbound/animation/arm_pose.hpp/.cpp`: the override branch and its Doxygen.
- New leaf `src/unbound/animation/arm_follow.hpp/.cpp`, target `:arm_follow` (deps `:pose`, `:arm_rig`, `:arm_chain`, `:body`, `:body_motion`, `:skeleton_frame`, `:thruster_slew`, `:tube_switch`, and the `//unbound` targets its includes need).
- `src/unbound/render/renderer3d_impl.cpp`: `m_arm_follow_hold`; resolve after the body motions, for the ego and every agent, whatever `s.body_motion`, with the motion the suit is drawn with (`egoMotion(s)`, `motionOf(id)`) and the aims `resolveBodyMotions` uses; `motionOf` sets `utility_arm` from `heldArmFollow`; prune beside the other holds.
- `src/unbound/render/BUILD.bazel`: `backend_3d` gains `//src/unbound/animation:arm_follow`. The edge render -> animation exists; no new rule line.
- One scene script under `tools/scene_viewer/scenes/`.
- Render thread only. No config key, binding or format change.

### Numbers

| Constant | Value | Source | Lives in |
|---|---|---|---|
| `k_arm_follow_floor_rad_s` | 540 deg/s | probe rule R4 (below) | `arm_follow.hpp` |
| `k_arm_follow_snap_ns` | 1 s | as `k_thruster_slew_snap_ns`, `k_body_motion_snap_ns` | `arm_follow.hpp` |
| `k_arm_follow_block_mm` | 5 mm | probe (the allowance the residuals were measured against) | `arm_follow.hpp` |
| sweep samples | `t` = 1/4, 1/2, 3/4; 21 points per segment | probe | `arm_follow.cpp` |

Probes (both with every sanity line passed and no prober fix):
- `generated/probe/pose-continuity-1/`, BASE `5628c5e`. Direct chase, no detour. Undisturbed throw and placement: on the authored pose in every frame at 60, 30 and 144 fps. Today's one-frame pops per segment: cancelled windup 75 deg, lost flag 90 deg, throw charged in a pull-in 101 to 107 deg, grab mid-windup 137 to 149 deg, reach after a throw 148 to 150 deg; hand jumps 520 to 1380 mm. The direct turn into the reach entered the helmet by 36 to 55 mm, and a flag closing at 20 m/s left the arm up to 170 deg behind. (Its segment-sum sanity line expected 1020/1300 mm from the stale Doxygen sentence of ISSUE 26-11-09-04; the measured 800 mm is the arm's length.)
- `generated/probe/pose-continuity-2/`, BASE `42d9c68`, the rule above. 540 rows over 8 scenarios, 3 suits, 5 body headings, floors 360/540/720 deg/s; round 1's `carry_lost` rows reproduced. At floor 540:
  - undisturbed throw and placement: off-target time 0 in every row;
  - flag closing at 20 m/s into a grab: off-target time 0, lag 0;
  - longest off-target time per case: cancelled windup 117 ms, lost flag 167 ms, throw in a pull-in 100 ms, grab mid-windup 150 ms, reach after a throw 500 ms (medium, six frames on a waypoint);
  - depth beyond the authored path of the same case: 0 everywhere except the reach after a throw with the flag ahead: light helmet 17.7 mm against 8.4 authored, medium helmet 5.0 mm against outside, medium body 5.5 mm against 5.0. Accepted as measured residuals (rule fixed before the run: under 15 mm).

### Public API sketch

```cpp
// body_motion.hpp, in struct BodyMotion, after feet_level:

    /// The utility arm's three segment directions in the chest bone's frame (components along
    /// its `right`, `forward`, `up`; unit), root segment first, when the drawn arm is off its
    /// authored pose; unset draws the authored pose. Read only by `armPose`'s three-segment
    /// branch; `torsoSkeletonPose` ignores it. Set by the renderer from `heldArmFollow`, never by
    /// `bodyMotionTarget`, `approachBodyMotion` or `resolveBodyMotion` (their results leave it
    /// unset).
    std::optional<std::array<Vec3<double>, 3>> utility_arm{};
```

```cpp
// arm_pose.hpp: armPose, added to \pre and \detail

/// \pre ... `motion.utility_arm`, when set, holds three unit vectors.
/// \detail ... Override. When `motion.utility_arm` is set and the arm has three segments (every
///   item but `k_weapon` and `k_grapple`), the result is `armForward(R, Q, {*motion.utility_arm},
///   lengths, 3)` whatever the phase, flags and presentation: `joint[0] == R`, every segment its
///   length, `segment_count 3`. For `k_weapon` and `k_grapple` the field is ignored. Every
///   statement above about phases, reach, clearance and the hand on `throwOrigin` is for an unset
///   `motion.utility_arm`. `heldPlaceablePose`, `heldDeployableState`, `heldThrowableCenter`,
///   `utilityGripperPose` and the carried flag read the hand of this result, so they follow the
///   override.
```

```cpp
// arm_follow.hpp

/// \brief The catch-up turn rate of the drawn utility arm, radians per second (540 degrees per
///   second). Engineering.
inline constexpr double k_arm_follow_floor_rad_s = 540.0 * std::numbers::pi / 180.0;

/// \brief The longest pose-time gap the drawn arm is continued over, ns (1 s); a longer gap
///   snaps to the authored pose.
inline constexpr std::int64_t k_arm_follow_snap_ns = 1'000'000'000;

/// \brief How much deeper than both of its ends a sweep may pass into the body before it counts
///   as blocked, mm.
inline constexpr double k_arm_follow_block_mm = 5.0;

/// \brief An upper bound of how fast `armPose` turns a segment of the three-segment arm by its
///   own authored motion at this state, radians per second; 0 where no timed motion runs.
/// \pre `state.spawn.suit_type` valid.
/// \detail With `per(D) = pi / D` (`D` in seconds), `m = armMotion(state)`, "placing" as
///   `armPlaces(state.live.arm.item, state.spawn.arm_weapon)`, `a = k_arm_release_hold_share`,
///   `b = k_arm_return_fling_share`:
///   - item `k_weapon` or `k_grapple`: 0.
///   - `k_windup`: placing `per(k_arm_spinup_ns / 2)`, else `per(k_arm_spinup_ns)`.
///   - `k_throw`: placing 0, else `per(k_arm_throw_swing_ns)`.
///   - `k_return`: placing `per(k_arm_throw_return_ns / 2)`; else 0 for `m.progress <= a` (the
///     hold on the release point), `per((b - a) T)` for `m.progress < b`, `per((1 - b) T)` from
///     `b` on (`T = k_arm_throw_return_ns`).
///   - `k_idle`, item `k_flag`, the carried flag (`holder == agent_id`, `k_carried`) inside its
///     pull-in (its presentation's `grabbed_at` set and `now - grabbed_at < k_flag_pull_in_ns`):
///     `per(k_flag_pull_in_ns)`.
///   - `k_idle`, `armCanHandleFlag(item)` and `detail::flagReach(state, flags)` engaged with a
///     weight above 0: `2 pi v / k_flag_reach_lead_mm`, `v` the horizontal speed of
///     `state.live.body.velocity` in mm/s.
///   - every other case: 0.
///   Never negative. Pure.
[[nodiscard]] double armAuthoredRate(PlayerState const& state, TickPoint now,
                                     std::span<FlagState const> flags,
                                     std::span<FlagPresentation const> flag_presentation = {});

/// \brief Whether turning the three-segment arm from directions `from` to `to` (chest frame of
///   `torso`, per-segment `slerpUnit` with the antiparallel axis `(1, 0, 0)`) passes through the
///   body.
/// \pre `torso` a `torsoSkeletonPose` of `state`; `from`, `to` unit.
/// \detail The arm at directions `d` is `armForward(restPointOn(suit, torso, k_chest,
///   suitGeometry(suit).arm.root), chest, {d}, detail::armSegmentLengths(suit), 3)`. Its depth is
///   the largest `segment_radius - posedBodyPartOutsideMm(state, k_drawn, part, p)` over 21
///   evenly spaced points `p` of each segment axis (ends included) and every part of
///   `bodyPartPosesOn(state, torso, k_drawn)` except `k_backpack` and the arm kinds
///   (`k_shoulder_joint` .. `k_hand`). True iff the depth at `t = 1/4`, `1/2` or `3/4` exceeds
///   `max(depth(from), depth(to), 0) + k_arm_follow_block_mm`. Equal ends give false. Pure.
[[nodiscard]] bool armSweepBlocked(PlayerState const& state, SkeletonPose const& torso,
                                   std::array<Vec3<double>, 3> const& from,
                                   std::array<Vec3<double>, 3> const& to);

/// \brief One agent's arm memory: the drawn directions in the chest frame, the authored rate
///   of the last resolve, its pose time, whether the arm was followed then (`valid`), whether
///   it was on the authored pose (`on_target`), and whether it was resolved since the last prune.
struct ArmFollowHoldEntry {
    std::array<Vec3<double>, 3> directions{};
    double rate_rad_s = 0.0;
    std::int64_t last_ns = 0;
    bool valid = false;
    bool on_target = true;
    bool seen = false;
};

/// \brief The presentation-only arm memory of every drawn agent, keyed by `agent_id`. Lives in a
///   renderer, never in the simulation.
using ArmFollowHold = std::unordered_map<std::uint64_t, ArmFollowHoldEntry>;

/// \brief Advances `state.spawn.agent_id`'s entry of `hold` to `pose_ns` and returns the drawn
///   arm's override: the chest-frame directions while the arm is off its authored pose, nullopt
///   while it is on it or not followed.
/// \pre as `armPose`; `now` is the tick of `pose_ns`.
/// \detail `motion.utility_arm` is ignored (treated as unset). With `P = armPose(state, aim, now,
///   flags, motion, presentation, flag_presentation)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim.frame, motion)`, `target[i]` the components of `unit(P.joint[i
///   + 1] - P.joint[i])` along `Q.right`, `Q.forward`, `Q.up`, `rate = armAuthoredRate(state,
///   now, flags, flag_presentation)`:
///   - Not followed: `P.segment_count != 3` or `tubeLiftWeight(state, now, presentation) > 0`.
///     The entry becomes invalid; nullopt.
///   - Snap: no entry, an invalid entry, `pose_ns < last_ns` or `pose_ns - last_ns >
///     k_arm_follow_snap_ns`. `directions = target`; nullopt.
///   - Otherwise, with `allowed = (pose_ns - last_ns) * 1e-9 * (max(entry.rate_rad_s, rate) +
///     k_arm_follow_floor_rad_s)`: when `slewedAxis(directions[i], target[i], allowed)` equals
///     `target[i]` component for component on all three segments, `directions = target`;
///     nullopt. Else the goal is `target`, unless `armSweepBlocked(state, torso, directions,
///     target)`: then the first `W` of `armKeyframeDirections(k_flag_carry, suit, 1.0).segment`,
///     `armKeyframeDirections(k_fling_ready, suit, 1.0).segment` for which neither
///     `armSweepBlocked(directions, W)` nor `armSweepBlocked(W, target)` holds (`target` when
///     there is none). `directions[i] = slewedAxis(directions[i], goal[i], allowed)`; the result
///     is `directions`.
///   In every case `rate_rad_s = rate`, `last_ns = pose_ns`, `seen = true`, `valid` and
///   `on_target` say which case ran. Consequences: no segment turns by more than `allowed` in a
///   followed, unsnapped step; while the authored pose moves only by its own timed motion (one
///   branch of `armPose`, fixed ends) the result stays nullopt at any frame rate; a second call
///   with the same `pose_ns` and arguments changes nothing and returns the same value. With the
///   target fixed and no waypoint taken, the arm is on target after at most `g /
///   k_arm_follow_floor_rad_s` seconds, `g` the largest segment angle. Entries of different
///   agents are independent.
[[nodiscard]] std::optional<std::array<Vec3<double>, 3>> resolveArmFollow(
    ArmFollowHold& hold, PlayerState const& state, WeaponAim const& aim, TickPoint now,
    std::span<FlagState const> flags, BodyMotion const& motion,
    AgentPresentation const& presentation, std::span<FlagPresentation const> flag_presentation,
    std::int64_t pose_ns);

/// \brief `agent_id`'s override in `hold`: its directions when its entry is valid and off
///   target, else nullopt. Changes nothing.
[[nodiscard]] std::optional<std::array<Vec3<double>, 3>> heldArmFollow(ArmFollowHold const& hold,
                                                                       std::uint64_t agent_id);

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark
///   on the rest. Call once per frame after the last suit is drawn.
void pruneArmFollowHold(ArmFollowHold& hold);
```

### Blast radius

- `//src/unbound/animation:body_motion`: 197 dependents (`bazel query 'rdeps(//..., ...)'`). The field is one additive, defaulted member; it is step 1 on its own and no caller changes.
- `//src/unbound/animation:pose` (`arm_pose.hpp`): 47 dependents; Doxygen plus one branch in the `.cpp`.
- `:arm_follow`: new leaf; one user (`render:backend_3d`).
- Size: 9 files (`body_motion.hpp`, `body_motion_drive.hpp`, `arm_pose.hpp`, `arm_pose.cpp`, `arm_follow.hpp`, `arm_follow.cpp`, `animation/BUILD.bazel`, `renderer3d_impl.cpp`, `render/BUILD.bazel`) plus one scene script; two modules; about 60 coder turns.

### Derived data

None. Hold tables, tube rows, layouts, joint-limit tables, the kernel hash, the snapshot version and replays do not read the drawn arm. The clearance promises on `armPose` stay promises of the authored pose (unset override); the chase's residuals are the probe rows above.

## Acceptance criteria

- `BodyMotion{}` has `utility_arm` unset; `bodyMotionTarget`, `approachBodyMotion` and `resolveBodyMotion` return it unset.
- For every suit and every three-segment item, `armPose` with `motion.utility_arm` set returns the forward kinematics of those directions from the authored root, and with it unset returns what it returned before this plan (existing `armPose` tests pass unchanged).
- For `k_weapon` and `k_grapple`, `armPose` ignores `motion.utility_arm`.
- Through an undisturbed throw and an undisturbed placement on every suit, stepped at 60, 30 and 144 frames per second, `resolveArmFollow` returns nullopt in every frame.
- For each of: a windup cancelled mid-way, a carried flag lost, a flag grabbed mid-windup, a throw charged inside a pull-in, on every suit: from the frame of the change on, no drawn segment turns by more than `allowed` per frame, and the arm is on the authored pose again within 250 ms at 60 frames per second.
- With a tube lift running or a two-segment arm, `resolveArmFollow` returns nullopt and the next followed frame snaps.
- `renderer3d_impl.cpp` resolves the arm hold once per drawn suit per frame, sets `utility_arm` in `motionOf`, and prunes the hold beside `pruneBodyMotionHold`.
- `docs/issues/low-26-09-20-12-throw-swing-animation-pops.md` (b) no longer lists the pull-in pop.
- `scripts/dependency-graph.sh --check` and `python3 scripts/unused_deps.py --check` pass.

## Test contract

- `armPose` override: set against unset for each three-segment item and suit; root equals the authored root; segment lengths exact; `k_weapon`/`k_grapple` unchanged by the field; `heldThrowableCenter` and `utilityGripperPose` move with the override (their hand is the overridden hand).
- `armAuthoredRate`: one case per bullet of its Doxygen (both placing and throwing; each of the three return shares, with boundaries at `progress` one step inside and outside `a` and `b`; pull-in at `now - grabbed_at` one ns inside and at `k_flag_pull_in_ns`; reach with weight 0, above 0, and zero speed); the relations "placing windup is twice the throwing windup" and "reach rate is proportional to horizontal speed"; never negative. Do not pin the numeric rates.
- `armSweepBlocked`: equal ends false; a sweep between two authored poses on one side of the body false (idle to fling-ready); a sweep that must cross the helmet true (construct ends on opposite sides of the head); symmetric in its ends.
- `resolveArmFollow`:
  - snap classes: first call, time backwards, a gap one ns above and at `k_arm_follow_snap_ns`, after an unfollowed frame;
  - not followed: two-segment item, tube lift above 0;
  - tracking: undisturbed throw and placement at three frame rates return nullopt throughout;
  - catch-up: after an abrupt state change the per-frame segment turn is at most `allowed` (recomputed from the Doxygen formula), the result converges to nullopt, and stays nullopt after;
  - idempotence at an equal `pose_ns`; independence of two agents;
  - a waypoint case: start directions and a target with the helmet between them; the drawn path's depth stays within `k_arm_follow_block_mm` of its ends' where the direct sweep's does not.
- `heldArmFollow`, `pruneArmFollowHold`: no entry, on target, off target, invalid; pruning drops only unseen entries.
- Smoke (in `//src/unbound/app` or `tests/render_sim`, where a test may step the world): an agent winds up a throw and grabs a flag mid-windup through `stepWorld`; frame by frame at 60 frames per second no segment direction of `armPose` with the resolved override, taken in the chest frame, turns by more than `allowed` from the frame of the grab on, and the arm ends on the authored carry.
- Must not test: 540 deg/s, 5 mm, the sample counts, the waypoint order beyond "a clear waypoint is taken when the direct sweep is blocked", convergence times as literals, entry fields other than through the functions above.

## Playtest steps

P-ARM-53, 3D view, third person, each suit:
1. Hold the arm key to wind up a grenade and release early (before the spin-up ends). Correct: the arm swings back down. Wrong: it jumps to the back in one frame. Over-corrected: it drifts down so slowly that it is still raised half a second later.
2. Wind up a grenade while running through the enemy flag. Correct: the arm turns from the raised pose into the flag carry. Wrong: a jump, or the arm passes through the helmet.
3. Throw a grenade while standing 2 m from the enemy flag. Correct: after the throw the arm rises and reaches for the flag without crossing the head (on the light a slight graze of the helmet is known). Wrong: the arm sweeps through the head.
4. Throw a grenade at full charge several times. Correct: the round leaves from the hand exactly as before this change.

## Sequencing

1. `body_motion.hpp`: the field; `body_motion_drive.hpp`: `approachBodyMotion` names it (unset) and the three Doxygen blocks say their result leaves it unset. Builds alone; behaviour unchanged.
2. `arm_pose.hpp/.cpp`: the override branch and Doxygen. Builds alone; behaviour unchanged while nothing sets the field.
3. `arm_follow.hpp/.cpp` and the `:arm_follow` target. Builds alone; no user yet.
4. `renderer3d_impl.cpp` and `render/BUILD.bazel`: the hold, the resolve, `motionOf`, the prune.
5. A scene script under `tools/scene_viewer/scenes/` that stages one pop case the script grammar can express (state which in its header), third person, per suit, shots every 10 ms over the 200 ms after the change, into `generated/sv/arm-pose-continuity/`.
6. Edit clause (b) of `docs/issues/low-26-09-20-12-throw-swing-animation-pops.md`.

Steps 1 and 2 touch headers many targets include; keep each to the lines named. The plan shares no file with `PLAN-seat-form`.

## Open questions

None.

## Out of scope / follow-ups

- Next plans of the series: the tube switch (ISSUE 26-10-19-00, the lift of 26-11-08-05), then the hands and held guns (joint limits checked with `limbAllowed`, which is cheap; the clamp of ISSUE 26-10-05-02 is not).
- The 2D renderer still draws the authored arm.
- The reach after a throw takes up to 500 ms on the medium; a rate above the floor while on a waypoint would shorten it.
- The chase starts and stops at full rate; easing is a later taste pass.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
