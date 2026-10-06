#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <unordered_map>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/constants.hpp"
#include "src/unbound/physics/look_rig.hpp"
#include "src/unbound/physics/sim_constants.hpp"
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
//   A and B hold as well with `body.structure_supported` set and any horizontal
//   `body.ski_normal` (orchestrator decision D22), and so does D for them. A ski lock leans the
//   body `k_ski_lock_body_lean` away from its face and rolls the feet `k_ski_lock_foot_lean` so
//   their soles face it (P1, developer 2026-10-01; mirrored 2026-10-03,
//   PLAN-ski-lock-lean-and-laser-range). The held gun stays on the shot line, so while
//   `body.ski_locked` promises B and D are not made: a hand may leave its grip and a gun may enter
//   the body. A suit riding a face is skiing (the ski field), so it neither leans (it is grounded
//   within the layer) nor strides, and B covers it (orchestrator decision D25). A suit standing on
//   a walkable structure top strides as on terrain (`walksOnFoot`, D31); A, D and E cover such a
//   walker exactly as on terrain (its motion is the terrain walker's). C. Airborne at any
//   horizontal velocity, view pitches -45 to +45 degrees: every gun is clear. D. In A, B and C the
//   right hand reaches the grip of every gun but the ball launcher (a
//      development tool that never blocks, developer decision D9, outside `firingWeaponPose`'s
//      reach contract too). D (and the reach half of E) is measured, not promised, on every suit
//      (PLAN-mannequin-skeleton D2; on every suit since PLAN-look-pitch, run log O17: the torso no
//      longer bends forward looking up and the hand-held guns stand further out at steep downward
//      looks, `lookSteepStandoff`; to be re-solved by PLAN-held-arm-reach). Measured at the
//      promises' pitches (5-degree grid and the ends, view yaws 0 and 125): standing (A, also
//      attached and for walkers at every pitch) the right hand falls short by up to 113.7 mm
//      (light), 110.4 mm (medium), both the side-arm thumper at +85, and 129.0 mm (heavy, the
//      chaingun M at +85); skiing (B, also attached) by up to 31.9, 22.9 and 12.7 mm, airborne (C)
//      by 26.5, 12.7 and 4.3 mm, walking (E) by 34.6, 12.7 and 5.4 mm, each the side-arm thumper
//      at +45. A, B, C and E's clearance still hold on every suit.
//   E. Walking (the walking state of `bodyMotionTarget`) at any speed and travel direction, at
//      every `stride_phase` of the motion, view pitches -45 to +45 degrees: every gun is clear and
//      the right hand reaches the grip of every gun but the ball launcher
//      (PLAN-stride-and-surface-lean). A walker is also standing, so A and D cover it at every
//      view pitch from -89 to +89 degrees (orchestrator decision D25); `walkLookScale` takes the
//      stride and `walkDrop` away at steep looks for that.
//   F. The drawn body stays at the hit capsule (PLAN-ski-board-visuals): under the lock target
//      (`bodyMotionTarget` of a `body.ski_locked` state), for every suit, view yaw, view pitch
//      -45 to +45 degrees and any horizontal `body.ski_normal`, both `bodySoleFrame(...).origin`
//      and the head bone's origin of `torsoSkeletonPose` lie within the suit's capsule radius of
//      the capsule axis: their horizontal distance from `body.position` is below
//      `describe(suit).radius`.
//   G. The lock's board does not reach the face (PLAN-ski-lock-lean-and-laser-range): for every
//      suit, `shoulder_up * sin(k_ski_lock_body_lean) + radius * cos(k_ski_lock_foot_lean) <=
//      radius + k_ski_layer` (`shoulder_up` of `suitGeometry(suit).body_proportions`, `radius` of
//      `describe(suit)`): the sole origin, which the body leaning away moves toward the face by
//      the first term, plus the board's wall-side half width stay within the ski layer distance
//      the capsule rides at.
//   H. The view ray clears the drawn body (PLAN-look-pitch A4): standing, every hand-held gun,
//      view yaws 0, 37 and 200 degrees, every whole view pitch and both quarter turns, the target
//      10 m and 1 km out, the ray from `eyePoint(state)` along the view sampled every 5 mm to 3 m
//      lies outside every part of `posedBodyPartPoses` but `k_head` (the helmet the eye sits in):
//      since the eye rests in the helmet's front (developer decision O18) it is outside the neck
//      and the jaw on every suit, and the backpack and feet stay out of the view. Measured, not
//      promised (O18, to be solved by PLAN-held-arm-reach and segment 4, PLAN-high-base-short-arm):
//      the holding right arm crosses the ray at steep downward looks, the forearm at -90..-52
//      (light, up to 4.7 mm deep), -90..-48 (medium, 4.8 mm) and -90..-48 degrees (heavy, 4.8
//      mm), the elbow at -90..-81 (medium, 2.9 mm) and between -90 and -66 (heavy, 3.3 mm), the
//      upper arm at -90 (light, 3.2 mm), -90..-86 (medium, 2.5 mm) and -90..-70 (heavy, 3.6 mm).
//      The shoulder joints count as arm parts here too (measured, not promised, with the rest of
//      the arm); the ray did not enter them in the measurement.
//      The left (steadying) arm likewise (developer O18, "arm in view: demote, fix later"): the
//      left forearm and the left-hand item cover the crosshair at looks of -60 degrees and below
//      on the light and the medium (already so on main, worse with the eye forward), and on the
//      heavy too. Measured standing with the first small and medium class gun, view yaws 0, 37 and
//      200: light chaingun S at -90 only, 14.4 mm deep (elbow); medium chaingun S -89..-65, 29.2 mm
//      (forearm); medium chaingun M -88..-79, 5.4 mm; heavy chaingun S -89..-59, 62.7 mm (forearm),
//      73.7 mm (elbow) at -89; heavy chaingun M -88..-64, 36.9 mm (forearm), 47.7 mm (elbow) at
//      -89. To be solved by PLAN-held-arm-reach and segment 4 (PLAN-high-base-short-arm).
// E and A/D for walkers were verified by a throwaway probe in PLAN-stride-and-surface-lean fix
// round 2: every suit and hand-held gun, speeds 2 mm/s above `k_walk_min_speed` and 3 times the
// leg-limited speed, 8 travel directions 45 degrees apart, phases in 1/16 steps, view pitches at
// 1-degree steps from -89 to +89. Worst right-hand margin 2.1 mm (the light suit's side-arm
// thumper at +71, where the walker's stride and drop are 0, as standing); within -45 to +45 it is
// 30.0 mm. No gun enters the body except at -88 degrees, where the medium suit's chaingun M enters
// it by 2.7 mm: the walker there has scale 0 and is the standing body, which has that clash
// already (promise A is not met at -88 by standing either; an open defect, not of this plan).
// The attached extension of A, B and D is why the body does not lean onto a face it stands
// against with `body.structure_supported` (a ski lock is exempt from B and D and leans, above): a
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
/// \detail Greater than 0, strictly increasing light < medium < heavy, and at most
///   `describe(suit).height * k_crouch_drop_cap_percent / 100`: light 55 mm, medium 80 mm, heavy
///   85 mm, half the drops PLAN-body-motion found as the largest 10 mm multiples that keep
///   promises B and D (developer, 2026-10-01, PLAN-ski-and-attach-remodel: the ski field already
///   holds the skier `k_ski_layer` above the surface). Promises B and D (file comment: skiing at
///   view pitches -45 to +45 degrees every gun is clear of the posed body and the right hand
///   reaches the grip of every gun but the ball launcher; under the drop the ball launcher's grip
///   may be out of reach at upward looks on every suit) hold at these drops.
[[nodiscard]] constexpr Length crouchDrop(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return 55.0 * mm;
        case suit::SuitType::k_medium:
            return 80.0 * mm;
        case suit::SuitType::k_heavy:
        case suit::SuitType::k_count:
            break;
    }
    return 85.0 * mm;
}

/// \brief How far a ski lock leans the body away from its face, radians (7 degrees; developer
///   2026-10-03: "the board shall be at the wall, not the body"). The largest whole degree that
///   keeps promise G (file comment) for every suit; the drawn sole stays within the capsule
///   radius of its axis (promise F). The lock is exempt from promises B and D (file comment).
inline constexpr double k_ski_lock_body_lean = 7.0 * k_body_motion_degree;

/// \brief How far a ski lock rolls the feet and the board from world up, radians, so the sole faces
///   the face it is locked onto
///   (45 degrees; developer 2026-10-01, P1: "more foot lean than body lean"). It is
///   physics/constants.hpp's `k_ski_lock_board_lean`, the lean the sim's lock minimum height is
///   derived from.
inline constexpr double k_ski_lock_foot_lean = k_ski_lock_board_lean;

/// \brief World up tipped `lean` away from the face `state` is locked onto, or empty when not
///   locked.
/// \pre `0 <= lean < pi / 2`.
/// \detail With `n = state.body.ski_normal` and `n_h = (n.x, n.y, 0)`: when `body.ski_locked` and
///   `|n_h| > 1e-6`, returns `cos(lean) * (0, 0, 1) + sin(lean) * o` with `o = n_h / |n_h|`
///   (unit; its horizontal part points out of the face, away from the wall; angle to world up
///   exactly `lean`; `lean = 0` gives (0, 0, 1)). Otherwise (not locked, or a locked state whose
///   normal has no horizontal part -- the sim never produces that, a lock face is steeper than 60
///   degrees) empty. So the body (`k_ski_lock_body_lean`) leans out from the wall and the board
///   (`k_ski_lock_foot_lean`) turns its sole toward it. Pure.
[[nodiscard]] inline std::optional<Vec3<double>> skiLockLeanUp(PlayerState const& state,
                                                               double lean) {
    if (!state.body.ski_locked) return std::nullopt;
    Vec3<double> const normal = state.body.ski_normal;
    double const horizontal = std::hypot(normal.x, normal.y);
    if (horizontal <= 1e-6) return std::nullopt;
    Vec3<double> const out_of_face{normal.x / horizontal, normal.y / horizontal, 0.0};
    return Vec3<double>{0.0, 0.0, 1.0} * std::cos(lean) + out_of_face * std::sin(lean);
}

/// \brief The largest foot lift (`BodyMotion::foot_lift`) a skier's knees absorb, as a share of
///   the suit's leg (`restLegLength`): engineering, PLAN-ski-board-visuals round 3. On top of
///   `crouchDrop` it leaves the hip-to-ankle distance above half the leg, a deep crouch that still
///   reads as standing.
inline constexpr double k_ski_foot_lift_leg_share = 0.25;

/// \brief The largest ski board lift `suit`'s knees absorb: `restLegLength(suit) *
///   k_ski_foot_lift_leg_share`.
/// \pre `suit` valid. Positive. Pure.
[[nodiscard]] inline Length maxSkiFootLift(suit::SuitType suit) {
    return restLegLength(suit) * k_ski_foot_lift_leg_share;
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

/// \brief Whether `state` is on foot and walking: the gate of `bodyMotionTarget`'s stride before
///   the look taper.
/// \detail True exactly when `body.grounded` is set, `body.skiing` is not, and the horizontal
///   speed `|(v.x, v.y)|` of `body.velocity` exceeds `k_walk_min_speed`. A suit on a walkable
///   structure top (`body.structure_supported`: roof, platform, crate, deployable) walks exactly
///   as on terrain (orchestrator decision D31); a suit riding a steeper face is skiing and does
///   not (D25). `body.ski_normal` plays no part. Pure.
[[nodiscard]] inline bool walksOnFoot(PlayerState const& state) {
    if (!state.body.grounded || state.body.skiing) return false;
    double const speed =
        std::hypot(static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)),
                   static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)));
    return speed > k_walk_min_speed.numerical_value_in(mm / s);
}

/// \brief The half step a walker of `state` aiming along `aim` takes before the look taper.
/// \pre as `bodyMotionTarget`.
/// \detail With `s` the horizontal speed of `body.velocity`, `d` its unit direction, `h =
///   detail::headingBasis(aim.frame)`, `c = dot(d, h.right)` and `leg =
///   restLegLength(state.suit_type)`: `min(leg * k_step_half_leg_share, s * k_step_half_time_ns *
///   1e-9 s/ns) / sqrt(1 + 3 c^2)` when `walksOnFoot(state)`, else 0. Depends on `aim` only through
///   its horizontal heading, not on the view pitch. Pure.
[[nodiscard]] inline Length untaperedHalfStep(PlayerState const& state, WeaponAim const& aim) {
    if (!walksOnFoot(state)) return Length{};
    double const vx = static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s));
    double const speed = std::hypot(vx, vy);
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    double const across = dot(Vec3<double>{vx / speed, vy / speed, 0.0}, heading.right);
    double const k_ns_per_s = 1e9;
    return std::min(restLegLength(state.suit_type) * k_step_half_leg_share,
                    Length{speed * (static_cast<double>(k_step_half_time_ns) / k_ns_per_s) * mm}) /
           std::sqrt(1.0 + 3.0 * across * across);
}

/// \brief `motion` with its look fields set for elevation `view_pitch`: with `P =
///   lookPose(view_pitch)` (physics/look_rig.hpp), `torso_pitch = P.torso_pitch` and `head_pitch
///   = clamp(clamp(view_pitch, -C, C) + P.torso_pitch + motion.root_pitch, -D, U)` (`C =
///   k_aim_frame_max_elevation`, `D = k_look_neck_down_limit`, `U = k_look_neck_up_limit`); every
///   other field unchanged, bit for bit.
/// \pre every field of `motion` finite; `view_pitch` finite.
/// \detail With `motion.root_pitch == 0` the result's look fields are exactly `lookPose`'s. A
///   positive `root_pitch` (a forward lean) raises `head_pitch` by that much until the clamp, so
///   the head keeps its world pitch under the lean; `-D <= head_pitch <= U` always. With
///   `root_roll == 0` and the clamp inactive, the head bone's `forward` of `torsoSkeletonPose` has
///   world pitch `clamp(view_pitch, -C, C)`; with `root_pitch == root_roll == 0` that holds on
///   `lookPose`'s follow range `[-(D + B), F]` (`B = k_look_bend_down_max`, `F` as `lookPose`
///   defines it; currently [-74, 65.4] degrees), and for every `view_pitch` the head carries
///   the eye onto `lookEyeOffset`'s point. Pure.
[[nodiscard]] inline BodyMotion applyLookPose(BodyMotion motion, double view_pitch) {
    LookPose const pose = lookPose(view_pitch);
    double const theta =
        std::clamp(view_pitch, -k_aim_frame_max_elevation, k_aim_frame_max_elevation);
    motion.torso_pitch = pose.torso_pitch;
    motion.head_pitch = std::clamp(theta + pose.torso_pitch + motion.root_pitch,
                                   -k_look_neck_down_limit, k_look_neck_up_limit);
    return motion;
}

/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre `aim.frame` unit; `state.suit_type` valid.
/// \detail With `theta = asin(clamp(aim.frame.z, -1, 1))`, `h =
///   detail::headingBasis(aim.frame)`, `v = state.body.velocity` (mm/s) and "airborne" meaning none
///   of `body.grounded`, `body.structure_supported` is set:
///   - `root_pitch = k_air_lean_max * clamp(dot(v, h.horizontal) / k_air_lean_full_speed, -1, 1)`
///     when airborne, else 0 (also when standing on a structure: the body does not lean onto a
///     face); `root_roll` the same with `h.right`. Vertical velocity has no effect. This is the
///     rule when neither of the two cases below applies; then `foot_pitch = foot_roll =
///     board_roll = 0`.
///   - Locked (`u = skiLockLeanUp(state, k_ski_lock_body_lean)` and `b = skiLockLeanUp(state,
///     k_ski_lock_foot_lean)` have values): `root_roll = asin(clamp(dot(u, h.right), -1, 1))`,
///     `root_pitch = atan2(dot(u, h.horizontal), u.z)`; with `T` the root axes these give (the
///     heading basis `(h.right, h.horizontal, (0, 0, 1))` pitched by `root_pitch` about its
///     right, then rolled by `root_roll` about the pitched forward), `foot_roll =
///     asin(clamp(dot(b, T.right), -1, 1))`, `foot_pitch = atan2(dot(b, T.forward), dot(b,
///     T.up))`; `board_roll = asin(clamp(dot(b, h.right), -1, 1))`; no flight lean. `h.right` is
///     `cross(h.horizontal, (0, 0, 1))` (forward x up: the viewer's right when facing the
///     heading), so a positive `root_roll` or `board_roll` leans toward the view's right: a face
///     on the right gives negative values (leaning away from it), a face on the left positive
///     ones.
///     Consequences, for every heading and pitch of `aim`, with `F = bodySoleFrame(state,
///     aim.frame, result)`: the pelvis `up` of `torsoSkeletonPose(state, aim.frame, result)`
///     equals `u` within 1e-9, `F.up` equals `b` within 1e-9, and `board_roll` is `b`'s roll in
///     the heading basis. Looking along the face gives a pure roll, looking at it a pure pitch.
///   - Preparing (`body.ski_preparing` and not locked): `root_pitch = root_roll = 0`, also when
///     airborne (no flight lean); `foot_pitch = foot_roll = board_roll = 0`.
///   - `drop = crouchDrop(state.suit_type)` when `body.skiing` or `body.ski_preparing`,
///     `walkDrop(state.suit_type) *
///     walkLookScale(theta)` when walking (below), else 0.
///   - `torso_pitch` and `head_pitch`: `applyLookPose(m, theta)` applied last, `m` the motion of
///     the other rules (so `head_pitch` sees the lean's `root_pitch`): the torso bends and the
///     head pitches as physics/look_rig.hpp's `lookPose` schedules, the head's world pitch being
///     `theta` on the follow range (`applyLookPose`).
///   - Walking (`walksOnFoot(state)` and `k = walkLookScale(theta) > 0`: on foot on terrain or on
///     a walkable structure top, never riding a steep structure face or a shaft wall, orchestrator
///     decisions D25 and D31): with `leg = restLegLength(state.suit_type)`, `s = |(v.x, v.y)|`, `d`
///     the unit horizontal velocity, `c = dot(d, h.right)` and `A = untaperedHalfStep(state, aim) *
///     k` (that is `min(leg * k_step_half_leg_share, s * k_step_half_time_ns * 1e-9 s/ns) * k /
///     sqrt(1 + 3 c^2)`): `stride_forward = A * dot(d, h.horizontal)`, `stride_right = A * c`,
///     `stride_lift = min(leg * k_step_lift_leg_share * k, A / 2)`, `drop = walkDrop(suit) * k`.
///     Otherwise the three stride fields are 0. The factor `1 / sqrt(1 + 3 c^2)` keeps the side
///     step of `torsoSkeletonPose` (the leading foot out by up to `2 |stride_right|`) within the
///     disc of radius `leg * k_step_half_leg_share` the straight stride reaches, so every foot
///     target stays within that radius of its rest place.
///     Promise: with this result, and with any motion on the way to it from rest by
///     `approachBodyMotion` (drop and half step both at the same share of the target), every
///     stance target of `torsoSkeletonPose` is within the leg's reach, so a stance foot lies on its
///     target and moves back in the body's frame at `4 * (stride_forward, stride_right)` per unit
///     of phase. `resolveBodyMotion` advances the phase at `s / (4 * untaperedHalfStep(state,
///     aim))`, so at a steady walk with `k == 1` that is the ground speed `s` and a settled stance
///     foot stays put in the world; inside the look taper (`0 < k < 1`) the steps are shorter at
///     the same cadence, so a settled stance foot moves back in the body's frame at `k * s` only
///     and in the world moves with the body: its world velocity is `(1 - k) * s` along the travel
///     direction `d` (forward along the travel, never against it).
///   - `stride_phase` is always 0.
///   `foot_lift` is always 0 (the renderer sets it). A level aim standing still on the ground
///   without skis gives the zero motion. Depends on `state` only through `suit_type`,
///   `body.velocity`, the body flags `grounded`, `structure_supported`, `skiing`, `ski_locked`,
///   `ski_preparing`, and `body.ski_normal`. Pure.
[[nodiscard]] inline BodyMotion bodyMotionTarget(PlayerState const& state, WeaponAim const& aim) {
    double const theta = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const velocity{
        static_cast<double>(state.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(state.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(state.body.velocity.z.numerical_value_in(mm / s))};
    bool const airborne = !state.body.grounded && !state.body.structure_supported;
    auto const lean = [&](Vec3<double> const& axis) {
        if (!airborne) return 0.0;
        return k_air_lean_max *
               std::clamp(dot(velocity, axis) / k_air_lean_full_speed.numerical_value_in(mm / s),
                          -1.0, 1.0);
    };
    BodyMotion motion;
    std::optional<Vec3<double>> const body_up = skiLockLeanUp(state, k_ski_lock_body_lean);
    std::optional<Vec3<double>> const board_up = skiLockLeanUp(state, k_ski_lock_foot_lean);
    if (body_up && board_up) {
        Vec3<double> const u = *body_up;
        Vec3<double> const b = *board_up;
        motion.root_roll = std::asin(std::clamp(dot(u, heading.right), -1.0, 1.0));
        motion.root_pitch = std::atan2(dot(u, heading.horizontal), u.z);
        BoneFrame const root =
            detail::rolledFrame(detail::pitchedFrame(BoneFrame{.origin = {},
                                                               .right = heading.right,
                                                               .forward = heading.horizontal,
                                                               .up = Vec3<double>{0.0, 0.0, 1.0}},
                                                     motion.root_pitch),
                                motion.root_roll);
        motion.foot_roll = std::asin(std::clamp(dot(b, root.right), -1.0, 1.0));
        motion.foot_pitch = std::atan2(dot(b, root.forward), dot(b, root.up));
        motion.board_roll = std::asin(std::clamp(dot(b, heading.right), -1.0, 1.0));
    } else if (!state.body.ski_preparing) {
        motion.root_pitch = lean(heading.horizontal);
        motion.root_roll = lean(heading.right);
    }
    motion.drop =
        state.body.skiing || state.body.ski_preparing ? crouchDrop(state.suit_type) : Length{};
    double const speed = std::hypot(velocity.x, velocity.y);
    double const look_scale = walkLookScale(theta);
    if (walksOnFoot(state) && look_scale > 0.0) {
        Length const leg = restLegLength(state.suit_type);
        Vec3<double> const travel{velocity.x / speed, velocity.y / speed, 0.0};
        double const across = dot(travel, heading.right);
        Length const half_step = untaperedHalfStep(state, aim) * look_scale;
        motion.stride_forward = half_step * dot(travel, heading.horizontal);
        motion.stride_right = half_step * across;
        motion.stride_lift = std::min(leg * k_step_lift_leg_share * look_scale, half_step / 2.0);
        motion.drop = walkDrop(state.suit_type) * look_scale;
    }
    return applyLookPose(motion, theta);
}

/// \brief `current` moved toward `target` over `elapsed_ns` of presentation time: every field `f`
///   becomes `f_current + (f_target - f_current) * (1 - exp(-elapsed_ns /
///   k_body_motion_time_constant_ns))`, except `stride_phase`, which stays `current`'s.
/// \detail The blended fields are `root_pitch`, `root_roll`, `torso_pitch`, `head_pitch`, `drop`,
///   `stride_forward`, `stride_right`, `stride_lift`, `foot_pitch`, `foot_roll`, `board_roll` and
///   `foot_lift`, all with the same share. `elapsed_ns <= 0` returns `current`. Every field stays
///   between its current and its target value; two steps of `a` and `b` equal one step of `a + b`
///   (1e-9 relative). Pure.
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
                      .stride_lift = toward(current.stride_lift, target.stride_lift),
                      .foot_pitch = toward(current.foot_pitch, target.foot_pitch),
                      .foot_roll = toward(current.foot_roll, target.foot_roll),
                      .board_roll = toward(current.board_roll, target.board_roll),
                      .foot_lift = toward(current.foot_lift, target.foot_lift)};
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
///   sqrt(target.stride_forward^2 + target.stride_right^2)` (the tapered half step), `A_u =
///   untaperedHalfStep(state, aim)`, `s` the horizontal speed of `state.body.velocity` and
///   `elapsed = (pose_ns - entry.last_ns)` in seconds, it becomes `frac(stride_phase + s * elapsed
///   / (4 * A_u))` when `A_t > 0` and is unchanged when `A_t == 0`; the result is always in [0,
///   1). The cadence `s / (4 * A_u)` cycles per second does not depend on the view pitch: the look
///   taper shortens the steps but never quickens them, so the cadence is exactly that of the
///   untapered stride at the same speed and travel direction, never more. At `walkLookScale(theta)
///   == 1` (`A_t == A_u`) one cycle covers `4 * A_t` of ground. Then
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
        double const tapered_half_step = std::hypot(target.stride_forward.numerical_value_in(mm),
                                                    target.stride_right.numerical_value_in(mm));
        if (tapered_half_step > 0.0) {
            double const half_step = untaperedHalfStep(state, aim).numerical_value_in(mm);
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
