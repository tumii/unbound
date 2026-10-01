#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <unordered_map>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/suit/suit_type.hpp"

// What drives a suit's `BodyMotion` (PLAN-body-motion): the target motion an agent's state calls
// for (head and torso following the look, the lean into the flight, the ski crouch), its smoothing
// over presentation time, and the per-agent memory a renderer keeps of it. Presentation only; no
// simulation code reads it. Header-only.
//
// The promises the constants below are bounded by (the body posed by `posedBodyPartPoses(state,
// aim, now, bodyMotionTarget(state, aim))` of animation/body_pose.hpp, a settled hold, the target
// on the view ray 10 m and 1 km out, `state.look.view_yaw` the view's yaw; "a gun" is every side
// arm, small and medium gun on every carrier of that class or a larger one the suit has, as in
// `firingWeaponPose`'s clearance contract; "clear" is that contract's clearance: no point of a
// weapon part but the trigger box strictly inside a body part other than the arm parts that hold
// it; "reaches" means the right wrist target `humanArmPoses` derives for the gun's grip lies within
// `upper_arm_length + forearm_length` of the posed right shoulder):
//   A. Standing (grounded, not skiing), view pitches -89 to +89 degrees: every gun is clear.
//   B. Skiing, view pitches -45 to +45 degrees: every gun is clear.
//   A and B hold as well with `body.structure_supported` or `body.wall_supported` set and any
//   horizontal `body.attach_normal` (orchestrator decision D22), and so does D for them; an
//   attached rider neither leans onto the face nor strides (orchestrator decision D25), so its
//   motion is that of the same state unattached and standing still.
//   C. Airborne at any horizontal velocity, view pitches -45 to +45 degrees: every gun is clear.
//   D. In A, B and C the right hand reaches the grip of every gun but the ball launcher (a
//      development tool that never blocks, developer decision D9, outside `firingWeaponPose`'s
//      reach contract too).
//   E. Walking (the walking state of `bodyMotionTarget`) at any speed and travel direction, at
//      every `stride_phase` of the motion, view pitches -45 to +45 degrees: every gun is clear and
//      the right hand reaches the grip of every gun but the ball launcher
//      (PLAN-stride-and-surface-lean). A walker is also standing, so A and D cover it at every
//      view pitch from -89 to +89 degrees (orchestrator decision D25); `walkLookScale` takes the
//      stride and `walkDrop` away at steep looks for that.
// E and A/D for walkers were verified by a throwaway probe in PLAN-stride-and-surface-lean fix
// round 2: every suit and hand-held gun, speeds 2 mm/s above `k_walk_min_speed` and 3 times the
// leg-limited speed, 8 travel directions 45 degrees apart, phases in 1/16 steps, view pitches at
// 1-degree steps from -89 to +89. Worst right-hand margin 2.1 mm (the light suit's side-arm
// thumper at +71, where the walker's stride and drop are 0, as standing); within -45 to +45 it is
// 30.0 mm. No gun enters the body except at -88 degrees, where the medium suit's chaingun M enters
// it by 2.7 mm: the walker there has scale 0 and is the standing body, which has that clash
// already (promise A is not met at -88 by standing either; an open defect, not of this plan).
// The attached extension of A, B and D is why the body does not lean onto an attached face: a
// whole-degree lean of the body toward the face (root pitch and roll along the face's outward
// normal) was searched from 20 degrees down with a throwaway probe (8 face directions, pitches at
// 1-degree steps, every hand-held gun and suit, target motion) and already 1 degree breaks D (the
// light suit's right hand misses the grip of its side-arm thumper by 1.1 mm skiing at +45 with
// the face behind; 17 to 20 degrees miss the light pistol by up to 3.4 mm, 14 to 16 put the light
// pistol up to 27.6 mm into the body standing at -89 with the face ahead), so the largest value
// that keeps them is 0 and the lean was removed (PLAN-stride-and-surface-lean, D22).
// A to D were verified at 1-degree steps (24 barrel spins, the posed body of this header's
// constants and animation/body_motion.hpp's `k_waist_abdomen_share`) by a throwaway probe during
// PLAN-body-motion fix round 1.
namespace unbound {

/// \brief One degree in radians.
inline constexpr double k_body_motion_degree = std::numbers::pi / 180.0;

/// \brief The share of the look's pitch the head takes (the eyes do the rest). Engineering.
inline constexpr double k_head_look_share = 2.0 / 3.0;

/// \brief The largest world pitch of the head either way, in radians (50 degrees, a helmeted
///   neck's range). Engineering.
inline constexpr double k_head_look_limit = 50.0 * k_body_motion_degree;

/// \brief The torso's forward bend per radian of downward look: 15 degrees of bend at a
///   straight-down look. Set by intent, not by search (developer decision D15 1: the torso leans
///   toward the look both ways; orchestrator decision D18, fix round 1: the 30 degrees of D16
///   read as a hunch, 15 degrees at a -45 degree look reads as aiming). Promises A to D (file
///   comment) hold with it. A first value, to be judged in play.
inline constexpr double k_torso_look_down_share = 15.0 / 90.0;

/// \brief The torso's forward bend per radian of upward look (developer decision D15 1): 12
///   degrees of bend at a straight-up look, the smallest whole degree that keeps promises A to D
///   (file comment), found by search with the waist bend of `torsoSkeletonPose` (orchestrator
///   decisions D18 and D19): at 11 the right hand misses the grip of the light suit's thumper on
///   its side-arm carrier by 0.4 mm around a 71-degree look (promise D); at 12 it keeps 2.1 mm,
///   the thinnest right-hand margin of every suit and gun. A first value, to be judged in play.
inline constexpr double k_torso_look_up_share = 12.0 / 90.0;

/// \brief The largest lean of the whole body into its flight, in radians (15 degrees).
///   Engineering; bounded by promise C (file comment), which holds with it (so does D, the
///   right hand's reach, for every gun but the ball launcher; the light suit's ball launcher
///   misses at +45 with full sideways velocity). No lower value was needed.
inline constexpr double k_air_lean_max = 15.0 * k_body_motion_degree;

/// \brief The horizontal speed at which the flight lean reaches `k_air_lean_max` (20 m/s, 72
///   km/h, a moderate flight speed). Engineering.
inline constexpr Speed k_air_lean_full_speed = 20.0 * m / s;

/// \brief The time constant of the motion's approach to its target, ns (120 ms: settles in about
///   a third of a second). Engineering.
inline constexpr std::int64_t k_body_motion_time_constant_ns = 120'000'000;

/// \brief The longest presentation-time gap a motion is continued over, ns (1 s); a longer gap
///   snaps to the target. Engineering.
inline constexpr std::int64_t k_body_motion_snap_ns = 1'000'000'000;

/// \brief The largest ski crouch drop as a percentage of the suit height (developer, 2026-09-30:
///   "at most about 8 % of the suit height").
inline constexpr int k_crouch_drop_cap_percent = 8;

/// \brief The knee-bend drop of a skiing `suit`.
/// \pre `suit` valid.
/// \detail A multiple of 10 mm, greater than 0 and at most `describe(suit).height *
///   k_crouch_drop_cap_percent / 100`: the largest such value for which promises B and D (file
///   comment: skiing at view pitches -45 to +45 degrees every gun is clear of the posed body and
///   the right hand reaches the grip of every gun but the ball launcher; under the drop the ball
///   launcher's grip may be out of reach at upward looks on every suit) hold. Found by search from
///   the cap down in 10 mm steps and re-verified in PLAN-body-motion fix round 1: light 110 mm (its
///   cap is 144 mm; at 120 mm the right hand misses the grip of the thumper on the side-arm
///   carrier by 5.1 mm at +45 degrees; at 110 mm it keeps 1.0 mm), medium 160 mm (the cap), heavy
///   170 mm (its cap is 176 mm); no gun enters the body at any of them.
[[nodiscard]] constexpr Length crouchDrop(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return 110.0 * mm;
        case suit::SuitType::k_medium:
            return 160.0 * mm;
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return 170.0 * mm;
}

/// \brief The horizontal speed above which a grounded suit off its skis steps (0.3 m/s); below
///   it the legs rest. Engineering (PLAN-stride-and-surface-lean), a first value.
inline constexpr Speed k_walk_min_speed = 0.3 * m / s;

/// \brief The largest half step as a share of the suit's leg (hip to ankle at rest): a long
///   walking step. Engineering, a first value.
inline constexpr double k_step_half_leg_share = 7.0 / 20.0;

/// \brief The half step per unit of horizontal speed below the leg limit, ns (150 ms: about 1.7
///   step cycles per second at low speed). Engineering, a first value.
inline constexpr std::int64_t k_step_half_time_ns = 150'000'000;

/// \brief The largest foot lift as a share of the suit's leg. Engineering, a first value.
inline constexpr double k_step_lift_leg_share = 1.0 / 8.0;

/// \brief The steepest downward look, in radians, at which a walker takes its full stride and
///   `walkDrop` (`walkLookScale`; 83 degrees). Found with `k_walk_zero_look_down` by search (fix
///   round 2): the largest share of the full stride and drop that keeps promise A for every
///   walker is 1 down to -84 degrees, 0.88 at -85, 0.5 at -86 and 0.12 at -87 (the stride's legs
///   and the lowered body meet the heavy suit's chaingun M and the light's ball launcher); the
///   taper from 83 to 87 stays under that.
inline constexpr double k_walk_full_look_down = 83.0 * k_body_motion_degree;

/// \brief The steepest upward look, in radians, at which a walker takes its full stride and
///   `walkDrop` (`walkLookScale`; 50 degrees). Found with `k_walk_zero_look_up` by search (fix
///   round 2): `walkDrop` lowers the right shoulder, and the largest share of it that keeps
///   promise D (the light suit's right hand on the grip of its side-arm thumper) is 1 up to +52
///   degrees, 0.76 at +55, 0.38 at +60, 0.14 at +65 and 0.04 at +70 to +72; the taper from 50
///   to 62 stays under that.
inline constexpr double k_walk_full_look_up = 50.0 * k_body_motion_degree;

/// \brief The upward look, in radians, from which a walker's stride and drop are 0
///   (`walkLookScale`; 62 degrees). See `k_walk_full_look_up`.
inline constexpr double k_walk_zero_look_up = 62.0 * k_body_motion_degree;

/// \brief The downward look, in radians, from which a walker's stride and drop are 0
///   (`walkLookScale`; 87 degrees). See `k_walk_full_look_down`.
inline constexpr double k_walk_zero_look_down = 87.0 * k_body_motion_degree;

/// \brief The share of its full stride and drop a walker takes at the view pitch `theta`
///   (radians, positive up): 1 for `-k_walk_full_look_down <= theta <= k_walk_full_look_up`,
///   falling linearly to 0 at `k_walk_zero_look_up` above and at `-k_walk_zero_look_down` below,
///   0 beyond. Continuous, in [0, 1]. Pure.
[[nodiscard]] inline double walkLookScale(double theta) {
    if (theta > k_walk_full_look_up) {
        return std::clamp(
            (k_walk_zero_look_up - theta) / (k_walk_zero_look_up - k_walk_full_look_up), 0.0, 1.0);
    }
    if (theta < -k_walk_full_look_down) {
        return std::clamp(
            (theta + k_walk_zero_look_down) / (k_walk_zero_look_down - k_walk_full_look_down), 0.0,
            1.0);
    }
    return 1.0;
}

/// \brief The knee-bend drop of a walking `suit` (PLAN-stride-and-surface-lean fix round 1).
/// \pre `suit` valid.
/// \detail A multiple of 10 mm: the smallest such value for which every stance target of the
///   longest stride `bodyMotionTarget` produces (half step `restLegLength(suit) *
///   k_step_half_leg_share`, any travel direction) lies within the leg's reach of the hip lowered
///   by it, so that `torsoSkeletonPose` puts a stance foot exactly on its target. Found by search
///   in 1 mm steps over 16 travel directions and 100 stance positions: the smallest drops that do
///   it are light 53 mm, medium 58 mm, heavy 64 mm; rounded up to light 60 mm, medium 60 mm, heavy
///   70 mm. Without it a stance foot far from mid stance is out of reach and is pulled toward the
///   hip (up to about 50 mm on every suit). Its effect on the promises (file comment): it lowers
///   the body and so the right shoulder; B is not affected (a skier has `crouchDrop` instead); E
///   holds with it at -45 to +45; for A and D at steeper looks `bodyMotionTarget` scales it, with
///   the stride, by `walkLookScale`.
[[nodiscard]] constexpr Length walkDrop(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
        case suit::SuitType::k_medium:
            return 60.0 * mm;
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return 70.0 * mm;
}

/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre `aim.frame` unit; `state.suit_type` valid.
/// \detail With `theta = asin(clamp(aim.frame.z, -1, 1))`, `h =
///   detail::headingBasis(aim.frame)`, `v = state.body.velocity` (mm/s) and "airborne" meaning none
///   of `body.grounded`, `body.structure_supported`, `body.wall_supported` is set:
///   - `torso_pitch = |theta| * k_torso_look_down_share` for `theta < 0` and `theta *
///     k_torso_look_up_share` for `theta >= 0` (never negative: the torso bends forward toward the
///     look, zero at a level look, strictly growing with `|theta|` on each side).
///   - `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`
///     when airborne, else 0 (also when attached: the body does not lean onto a face); `root_roll`
///     the same with `h.right`. Vertical velocity has no effect.
///   - `drop = crouchDrop(state.suit_type)` when `body.skiing`, `walkDrop(state.suit_type) *
///     walkLookScale(theta)` when walking (below), else 0.
///   - `head_pitch = clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) +
///     torso_pitch + root_pitch`, so the head bone's `forward` of `torsoSkeletonPose(state,
///     aim.frame, result)` has the world pitch `clamp(theta * k_head_look_share, ...)` whenever
///     `root_roll == 0`.
///   - Walking (`body.grounded`, none of `body.skiing`, `body.structure_supported`,
///     `body.wall_supported`, horizontal speed `s = |(v.x, v.y)| > k_walk_min_speed` and `k =
///     walkLookScale(theta) > 0`; an attached rider never strides, orchestrator decision D25): with
///     `leg = restLegLength(state.suit_type)`, `d` the unit horizontal velocity, `c = dot(d,
///     h.right)` and `A = min(leg * k_step_half_leg_share, s * k_step_half_time_ns * 1e-9 s/ns) *
///     k / sqrt(1 + 3 c^2)`: `stride_forward = A * dot(d, h.horizontal)`, `stride_right = A * c`,
///     `stride_lift = min(leg * k_step_lift_leg_share * k, A / 2)`, `drop = walkDrop(suit) * k`.
///     Otherwise the three stride fields are 0. The factor `1 / sqrt(1 + 3 c^2)` keeps the side
///     step of `torsoSkeletonPose` (the leading foot out by up to `2 |stride_right|`) within the
///     disc of radius `leg * k_step_half_leg_share` the straight stride reaches, so every foot
///     target stays within that radius of its rest place.
///     Promise: with this result, and with any motion on the way to it from rest by
///     `approachBodyMotion` (drop and half step both at the same share of the target), every
///     stance target of `torsoSkeletonPose` is within the leg's reach, so a stance foot lies on its
///     target and moves back in the body's frame at `4 * (stride_forward, stride_right)` per unit
///     of phase; with `resolveBodyMotion`'s phase rate `s / (4 * A)` that is the ground speed `s`,
///     so at a steady walk a settled stance foot stays put in the world.
///   - `stride_phase` is always 0.
///   A level aim standing still on the ground without skis gives the zero motion. Depends on
///   `state` only through `suit_type`, `body.velocity` and the four body flags (not on
///   `body.attach_normal`). Pure.
[[nodiscard]] inline BodyMotion bodyMotionTarget(PlayerState const& state, WeaponAim const& aim) {
    double const theta = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const velocity{
        static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s))};
    bool const airborne =
        !state.body.grounded && !state.body.structure_supported && !state.body.wall_supported;
    auto const lean = [&](Vec3<double> const& axis) {
        if (!airborne) return 0.0;
        return k_air_lean_max *
               std::clamp(dot(velocity, axis) / k_air_lean_full_speed.numerical_value_in(mm / s),
                          -1.0, 1.0);
    };
    BodyMotion motion;
    motion.torso_pitch =
        theta < 0.0 ? -theta * k_torso_look_down_share : theta * k_torso_look_up_share;
    motion.root_pitch = lean(heading.horizontal);
    motion.root_roll = lean(heading.right);
    motion.drop = state.body.skiing ? crouchDrop(state.suit_type) : Length{};
    double const speed = std::hypot(velocity.x, velocity.y);
    double const look_scale = walkLookScale(theta);
    if (state.body.grounded && !state.body.skiing && !state.body.structure_supported &&
        !state.body.wall_supported && speed > k_walk_min_speed.numerical_value_in(mm / s) &&
        look_scale > 0.0) {
        Length const leg = restLegLength(state.suit_type);
        Vec3<double> const travel{velocity.x / speed, velocity.y / speed, 0.0};
        double const across = dot(travel, heading.right);
        double const side_step_share = 1.0 / std::sqrt(1.0 + 3.0 * across * across);
        double const k_ns_per_s = 1e9;
        Length const half_step =
            std::min(leg * k_step_half_leg_share,
                     Length{speed * (static_cast<double>(k_step_half_time_ns) / k_ns_per_s) * mm}) *
            side_step_share * look_scale;
        motion.stride_forward = half_step * dot(travel, heading.horizontal);
        motion.stride_right = half_step * across;
        motion.stride_lift = std::min(leg * k_step_lift_leg_share * look_scale, half_step / 2.0);
        motion.drop = walkDrop(state.suit_type) * look_scale;
    }
    motion.head_pitch =
        std::clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) +
        motion.torso_pitch + motion.root_pitch;
    return motion;
}

/// \brief `current` moved toward `target` over `elapsed_ns` of presentation time: every field `f`
///   becomes `f_current + (f_target - f_current) * (1 - exp(-elapsed_ns /
///   k_body_motion_time_constant_ns))`, except `stride_phase`, which stays `current`'s.
/// \detail `elapsed_ns <= 0` returns `current`. Every field stays between its current and its
///   target value; two steps of `a` and `b` equal one step of `a + b` (1e-9 relative). Pure.
[[nodiscard]] inline BodyMotion approachBodyMotion(BodyMotion const& current,
                                                   BodyMotion const& target,
                                                   std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return current;
    double const share = -std::expm1(-static_cast<double>(elapsed_ns) /
                                     static_cast<double>(k_body_motion_time_constant_ns));
    auto const toward = [share](auto from, auto to) { return from + (to - from) * share; };
    return BodyMotion{.root_pitch = toward(current.root_pitch, target.root_pitch),
                      .root_roll = toward(current.root_roll, target.root_roll),
                      .torso_pitch = toward(current.torso_pitch, target.torso_pitch),
                      .head_pitch = toward(current.head_pitch, target.head_pitch),
                      .drop = toward(current.drop, target.drop),
                      .stride_phase = current.stride_phase,
                      .stride_forward = toward(current.stride_forward, target.stride_forward),
                      .stride_right = toward(current.stride_right, target.stride_right),
                      .stride_lift = toward(current.stride_lift, target.stride_lift)};
}

/// \brief One agent's motion memory: its smoothed motion, the pose time it was last resolved at,
///   and whether it was resolved since the last prune.
struct BodyMotionHoldEntry {
    BodyMotion motion{};
    std::int64_t last_ns = 0;
    bool seen = false;
};

/// \brief The presentation-only motion memory of every drawn agent, keyed by `agent_id`. Lives
///   in a renderer, never in the simulation.
using BodyMotionHold = std::unordered_map<std::uint64_t, BodyMotionHoldEntry>;

/// \brief Advances `state.agent_id`'s entry of `hold` to `pose_ns` and returns its motion.
/// \pre as `bodyMotionTarget`.
/// \detail With `target = bodyMotionTarget(state, aim)`: when there is no entry, or `pose_ns <
///   entry.last_ns`, or `pose_ns - entry.last_ns > k_body_motion_snap_ns`, the entry's motion
///   becomes `target`; otherwise `approachBodyMotion(entry.motion, target, pose_ns -
///   entry.last_ns)`. Stride phase: on a snap it is 0 (the target's); otherwise, with `A_t =
///   sqrt(target.stride_forward^2 + target.stride_right^2)`, `s` the horizontal speed of
///   `state.body.velocity` and `elapsed = (pose_ns - entry.last_ns)` in seconds, it becomes
///   `frac(stride_phase + s * elapsed / (4 * A_t))` when `A_t > 0` and is unchanged when `A_t ==
///   0`; so one cycle covers `4 * A_t` of ground and the result is always in [0, 1). Then
///   `last_ns = pose_ns`, `seen = true`. A second call with the same `pose_ns` leaves the motion
///   unchanged. Entries of different agents are independent.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns) {
    BodyMotion const target = bodyMotionTarget(state, aim);
    auto const [it, inserted] = hold.try_emplace(state.agent_id);
    BodyMotionHoldEntry& entry = it->second;
    if (inserted || pose_ns < entry.last_ns || pose_ns - entry.last_ns > k_body_motion_snap_ns) {
        entry.motion = target;
    } else {
        std::int64_t const elapsed_ns = pose_ns - entry.last_ns;
        entry.motion = approachBodyMotion(entry.motion, target, elapsed_ns);
        double const half_step = std::hypot(target.stride_forward.numerical_value_in(mm),
                                            target.stride_right.numerical_value_in(mm));
        if (half_step > 0.0) {
            double const speed =
                std::hypot(static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)),
                           static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)));
            double phase = entry.motion.stride_phase +
                           speed * static_cast<double>(elapsed_ns) * 1e-9 / (4.0 * half_step);
            phase -= std::floor(phase);
            entry.motion.stride_phase = phase < 1.0 ? phase : 0.0;
        }
    }
    entry.last_ns = pose_ns;
    entry.seen = true;
    return entry.motion;
}

/// \brief `agent_id`'s motion in `hold`, or the zero motion when it has no entry. Changes nothing.
[[nodiscard]] inline BodyMotion heldBodyMotion(BodyMotionHold const& hold, std::uint64_t agent_id) {
    auto const it = hold.find(agent_id);
    if (it == hold.end()) return BodyMotion{};
    return it->second.motion;
}

/// \brief Drops every entry of `hold` not resolved since the previous call and clears the mark on
///   the rest. Call once per frame after the last suit is drawn.
inline void pruneBodyMotionHold(BodyMotionHold& hold) {
    std::erase_if(hold, [](auto const& item) { return !item.second.seen; });
    for (auto& [agent_id, entry] : hold) entry.seen = false;
}

}  // namespace unbound
