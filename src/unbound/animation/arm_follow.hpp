/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <unordered_map>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"

// The drawn utility arm's continuity: a per-agent, presentation-only memory that turns the drawn
// three-segment arm toward its authored pose (armPose) at a bounded rate, so a change of the arm's
// animation turns the arm from where it is instead of jumping, with a detour through a waypoint
// pose when the direct turn would pass through the body. Lives in a renderer, never in the
// simulation.
namespace unbound {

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
///   `b = k_arm_return_fling_share`, `T = k_arm_throw_return_ns`:
///   - item `k_weapon` or `k_grapple`: 0.
///   - `k_windup`: placing `per(k_arm_spinup_ns / 2)`, else `per(k_arm_spinup_ns)`.
///   - `k_throw`: placing 0, else `per(k_arm_throw_swing_ns)`.
///   - `k_return`: placing `per(T / 2)`; else 0 for `m.progress <= a` (the hand holds on the
///     release point), `per((b - a) T)` for `a < m.progress < b`, `per((1 - b) T)` from `b` on.
///   - `k_idle`, item `k_flag`: `per(k_flag_pull_in_ns)` while the flag `detail::carriedFlag`
///     finds is inside its pull-in (its entry of `flag_presentation`, a default one past the end,
///     has `grabbed_at` set and `now - grabbed_at < k_flag_pull_in_ns`, a `now` before
///     `grabbed_at` included); else 0.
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
///   the largest `segment_radius - posedBodyPartOutsideMm(state, k_drawn, part, p)` (mm) over 21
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
///   flags, motion, presentation, flag_presentation)`, `torso = torsoSkeletonPose(state,
///   aim.frame, motion)`, `Q` its chest bone, `target[i]` the components of `unit(P.joint[i + 1] -
///   P.joint[i])` along `Q.right`, `Q.forward`, `Q.up`, `rate = armAuthoredRate(state, now, flags,
///   flag_presentation)`:
///   - Not followed: `P.segment_count != 3`. The entry becomes invalid; nullopt.
///   - Snap: no entry, an invalid entry, `pose_ns < last_ns` or `pose_ns - last_ns >
///     k_arm_follow_snap_ns`. `directions = target`; nullopt.
///   - Otherwise, with `lifting = tubeLiftWeight(state, now, presentation) > 0` and `allowed =
///     (pose_ns - last_ns) * 1e-9 * max(max(entry.rate_rad_s, rate) + k_arm_follow_floor_rad_s,
///     lifting ? k_switch_lift_turn_rad_s : 0)`: when `slewedAxis(directions[i], target[i],
///     allowed)` equals `target[i]` component for component on all three segments, `directions =
///     target`; nullopt. Else the goal is `target`, unless `armSweepBlocked(state, torso,
///     directions, target)`: then the first `W` of `armKeyframeDirections(k_flag_carry,
///     suit, 1.0).segment`, `armKeyframeDirections(k_fling_ready, suit, 1.0).segment` for which
///     neither `armSweepBlocked(directions, W)` nor `armSweepBlocked(W, target)` holds (`target`
///     when there is none). `directions[i] = slewedAxis(directions[i], goal[i], allowed)` (left as
///     they are when `pose_ns == last_ns`); the result is `directions`.
///   In every case `rate_rad_s = rate`, `last_ns = pose_ns`, `seen = true`; `valid` is false only
///   when not followed, `on_target` is false only in the last case. Consequences: no segment
///   turns by more than `allowed` in a followed, unsnapped step; while the authored pose moves
///   only by its own timed motion (one branch of `armPose`, fixed ends) and no tube switch lifts
///   the arm, the result stays nullopt at any frame rate; through a tube switch's lift the
///   authored idle arm jumps by its hand segment's quarter turn (`k_switch_lift_blend`) and the
///   drawn arm turns after it: toward the lift at up to `k_switch_lift_turn_rad_s` while
///   `lifting`, back at the floor rate after it, so a lift shorter than the turn never reaches
///   the lifted pose. `k_idle` and `k_switch_lift` differ only in the hand segment and
///   `armSweepBlocked` is false between them in both orders on every suit (view pitches -89, -60,
///   -30, 0, 30, 60, 89 measured), so through a lift from or back to the idle pose no waypoint is
///   taken, only the hand segment turns and the first two segments stay on target; a blocked sweep
///   would take the waypoint rule above, at the same `allowed`. A second call with the same
///   `pose_ns` and arguments changes nothing and returns the same value. With the target fixed and
///   no waypoint taken, the arm is on target after at most `g / k_arm_follow_floor_rad_s` seconds,
///   `g` the largest segment angle. Entries of different agents are independent.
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

}  // namespace unbound
