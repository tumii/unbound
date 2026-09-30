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
//   C. Airborne at any horizontal velocity, view pitches -45 to +45 degrees: every gun is clear.
//   D. In A, B and C the right hand reaches the grip of every gun but the ball launcher (a
//      development tool that never blocks, developer decision D9, outside `firingWeaponPose`'s
//      reach contract too).
// All four were verified at 1-degree steps (24 barrel spins, the posed body of this header's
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

/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre `aim.frame` unit; `state.suit_type` valid.
/// \detail With `theta = asin(clamp(aim.frame.z, -1, 1))`, `h =
///   detail::headingBasis(aim.frame)`, `v = state.body.velocity` (mm/s) and "airborne" meaning none
///   of `body.grounded`, `body.structure_supported`, `body.wall_supported` is set:
///   - `torso_pitch = |theta| * k_torso_look_down_share` for `theta < 0` and `theta *
///     k_torso_look_up_share` for `theta >= 0` (never negative: the torso bends forward toward the
///     look, zero at a level look, strictly growing with `|theta|` on each side).
///   - `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`
///     when airborne, else 0; `root_roll` the same with `h.right`. Vertical velocity has no
///     effect.
///   - `drop = crouchDrop(state.suit_type)` when `body.skiing`, else 0.
///   - `head_pitch = clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) +
///     torso_pitch + root_pitch`, so the head bone's `forward` of `torsoSkeletonPose(state,
///     aim.frame, result)` has the world pitch `clamp(theta * k_head_look_share, ...)` whenever
///     `root_roll == 0`.
///   A level aim on the ground without skis gives the zero motion. Depends on `state` only through
///   `suit_type`, `body.velocity` and the four body flags. Pure.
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
    motion.head_pitch =
        std::clamp(theta * k_head_look_share, -k_head_look_limit, k_head_look_limit) +
        motion.torso_pitch + motion.root_pitch;
    return motion;
}

/// \brief `current` moved toward `target` over `elapsed_ns` of presentation time: every field `f`
///   becomes `f_current + (f_target - f_current) * (1 - exp(-elapsed_ns /
///   k_body_motion_time_constant_ns))`.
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
                      .drop = toward(current.drop, target.drop)};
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
///   entry.last_ns)`. Then `last_ns = pose_ns`, `seen = true`. A second call with the same
///   `pose_ns` leaves the motion unchanged.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns) {
    BodyMotion const target = bodyMotionTarget(state, aim);
    auto const [it, inserted] = hold.try_emplace(state.agent_id);
    BodyMotionHoldEntry& entry = it->second;
    if (inserted || pose_ns < entry.last_ns || pose_ns - entry.last_ns > k_body_motion_snap_ns) {
        entry.motion = target;
    } else {
        entry.motion = approachBodyMotion(entry.motion, target, pose_ns - entry.last_ns);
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
