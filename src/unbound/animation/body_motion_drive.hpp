/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <unordered_map>
#include <utility>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/gait.hpp"
#include "src/unbound/animation/leg_swing.hpp"
#include "src/unbound/animation/steer_lean.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// What drives a suit's `BodyMotion`: the target motion an agent's state calls
// for (head and torso following the look, the lean into the flight or the run, the ski crouch),
// its smoothing over presentation time, and the per-agent memory a renderer keeps of it.
// Presentation only; no simulation code reads it. Header-only.
//
// The promises the constants below are bounded by (the body posed by `posedBodyPartPoses(state,
// aim, now, bodyMotionTarget(state, aim))` of animation/body_pose.hpp, a settled hold, the target
// on the view ray 10 m and 1 km out, `state.live.look.view_yaw` the view's yaw; "a gun" is every
// side arm, small and medium gun on every side-arm, small or medium carrier the suit has whose
// class is at least the gun's (never on the large carrier), held by `firingWeaponPose`; "clear": no
// point of a weapon part but the trigger box strictly inside a body part other than the arm parts
// that hold it; "reaches" means the right wrist target `humanArmPoses` derives for the gun's grip
// lies within `upper_arm_length + forearm_length` of the posed right shoulder):
//   A. Standing (grounded, not skiing), view pitches -89 to +89 degrees: every gun is clear,
//      except at exactly -88 degrees (below).
//   B. Skiing, view pitches -45 to +45 degrees: every gun is clear.
//   A and B hold as well with `presentation.structure_supported` set and any horizontal
//   `body.ski_normal`, and so does D for them. A ski lock leans the
//   body `k_ski_lock_body_lean` away from its face and rolls the feet `k_ski_lock_foot_lean` so
//   their soles face it. The held gun stays on the shot line, so while
//   `body.ski_locked` promises B and D are not made: a hand may leave its grip and a gun may enter
//   the body. A suit riding a face is skiing (the ski field), so it takes no flight lean (it is
//   grounded within the layer) and does not stride; with no key held B covers it, with a key J.
//   A suit standing on
//   a walkable structure top strides as on terrain (`walksOnFoot`); A, D and E cover such a
//   walker exactly as on terrain (its motion is the terrain walker's).
//   C. Airborne at any horizontal velocity and any held keys (the flight lean of `flightLean`,
//      length at most k_air_lean_max), view pitches -45 to +45 degrees: every gun is clear on the
//      light; on the medium and the heavy a gun may enter the body by at most 2.5 mm on diagonal
//      leans (measured 2.26 mm, medium impaler M into the right thigh at -45; 1.95 mm, heavy
//      chaingun M into the head at +45; ISSUE 26-10-01-11). C also holds with the legs swung by
//      any `legSwingOf` swing; a sideways swing puts each thigh with its hip ball into the other
//      side's, up to the bound of `leg_swing_test` (accepted).
//   D. In A, B and C the
//   right hand reaches the grip of every gun. D (and the reach half of E) is measured, not
//      promised, on every suit. Measured at the promises' pitches (5-degree grid and the ends,
//      view yaws 0 and 125) on the shipped hold rows the right hand reaches the grip everywhere,
//      with at least 171 mm to spare (standing, A, also attached and for walkers at every pitch,
//      the light's pistol at -89), 242 mm skiing (B), 223 mm airborne (C) and 230 mm walking (E).
//      ISSUE 26-12-10-02 The airborne reach margin in body_motion_drive's file comment is stale
//   E. Walking (the walking state of `bodyMotionTarget`) at any speed and travel direction, at
//      every phase of the steady gait (`bodyMotionTarget`'s `stride_phase`), view pitches -45 to
//      +45 degrees: every gun is clear and the right hand reaches the grip of every gun. A walker
//      is also standing, so A and D cover it at every view pitch from -89 to +89 degrees;
//      `walkLookScale` takes the stride and `walkDrop` away at steep looks for that.
//   F. The drawn body stays at the hit capsule: under the lock target
//      (`bodyMotionTarget` of a `body.ski_locked` state), for every suit, view yaw, view pitch
//      -45 to +45 degrees and any horizontal `body.ski_normal`, both `bodySoleFrame(...).origin`
//      and the head bone's origin of `torsoSkeletonPose` lie within the suit's capsule radius of
//      the capsule axis: their horizontal distance from `body.position` is below
//      `describe(suit).radius`.
//   G. The lock's board does not reach a plane face: for every suit, `shoulder_up *
//      sin(k_ski_lock_body_lean) + radius * cos(k_ski_lock_foot_lean) + height / 2 *
//      sin(k_ski_lock_foot_lean) <= radius + k_ski_layer` (`shoulder_up` of
//      `suitGeometry(suit).body_proportions`, `radius` of `describe(suit)`, `height` the drawn
//      lens's whole thickness, `k_ski_layer - k_ski_disc_surface_gap_mm`). The right side is how
//      far the capsule rides the feet off a plumb face. The left side counts the sole origin, which
//      the body leaning away moves toward the face; the board's wall-side half width (the short
//      radius, one capsule radius, `render/ski_dish_tuning.hpp`); and the rim's plane, half the
//      lens below the sole along the leaned up. The rim is the lens's deepest part toward the face.
//      `skiLockBoardUp` turns the level board within the face, about the wall normal, so the sum
//      holds at every tilt: the long axis runs along the lock line parallel to the face and only
//      the short half width leans toward it, tip to tip. G holds for a plane face; a concave face
//      may cut the rim, because a flat lens's tips do not follow the bore.
//      ISSUE 26-07-19-03 Fix ski dish geometry and terrain lift
//   H. The view ray clears the drawn body: standing, every hand-held gun,
//      view yaws 0, 37 and 200 degrees, every whole view pitch and both quarter turns, the target
//      10 m and 1 km out, the ray from `eyePoint(state)` along the view sampled every 5 mm to 3 m
//      lies outside every part of `posedBodyPartPoses` but `k_head` (the helmet the eye sits in):
//      since the eye rests in the helmet's front it is outside the neck
//      and the jaw on every suit, and the backpack and feet stay out of the view. The arms
//      (shoulder joints included) are measured, not promised. Measured standing with the pistol
//      and the first small and medium class gun, view yaws 0, 37 and 200, every whole view pitch
//      from -90 to +90, on the shipped hold rows: the holding right arm never enters the ray. The
//      left (steadying) arm does at steep downward looks: medium chaingun S, the forearm at
//      -86..-80 (42.3 mm deep) and the hand at -86 (15.3 mm); medium chaingun M, the forearm at
//      -86..-81 (42.0 mm) and the hand at -86 (22.1 mm); heavy chaingun S, the hand at -72
//      (35.2 mm); heavy chaingun M, the forearm (2.8 mm) and the hand (46.6 mm) at -77; the light's
//      arms never. The same ray samples lie outside the held gun's box (`firingWeaponPose` of the
//      view's aim, on every hand-held carrier class at least the gun's) for every hand-held gun
//      but six: the impaler S, M and XS and the imploder S, M and XS, whose box the ray may cross
//      (measured, not promised).
//   I. Leaning on foot (`leansOnFoot`), view pitches -45 to +45: with the lean of `groundLean` at
//      its largest forward, left and right (8 degrees), backward (1 degree) and along the four
//      diagonals (8 degrees long, the backward part clamped to 1 degree as `groundLean` clamps
//      it), every gun is clear on every suit, both feet stand on their targets and the right hand
//      reaches the grip of every gun with at least 20 mm to spare (measured: at least 176 mm, the
//      light leaning right 8 degrees; on the diagonals at least 186 mm).
//   J. Ski key lean (`skiLeans`; the lean of `skiSteerLean` for each of the eight key
//      directions; the drop of `bodyMotionTarget`), every suit and hand-held gun, view yaw 0,
//      view pitches -45 to +45 (5-degree grid and ends): every gun is clear, both feet stand on
//      their targets within 1 mm, the right hand reaches the grip with at least 20 mm to spare
//      (measured at least 30 mm, the medium), and no torso part (head, jaw, neck, yoke, chest,
//      abdomen, pelvis, backpack) lies further from the capsule axis, horizontally, than the
//      larger of the capsule radius and its unleaned ski reach at the same aim by more than the
//      on-foot lean of length k_ground_lean_max (forward, left, right, both forward diagonals,
//      standing still, same grid) moves it, and never further at all on a suit whose on-foot
//      lean keeps the torso inside (medium and heavy). Measured (torso excess beyond the larger
//      of radius and unleaned reach, ski lean against on-foot lean): light 6.67 mm against
//      10.34 mm, medium -99.48 against -95.82 mm, heavy -247.09 against -242.73 mm. The feet may
//      leave the capsule; they stay on the board, whose long axis is the held direction.
// E and A/D for walkers, measured (weapon_clearance_test's walking sweeps: speeds 2 mm/s above
// `k_walk_min_speed` and `k_run_top_speed`, view yaw 0; E forward, backward, both sideways and
// diagonally at gait phases in 1/16 steps and view pitches -45 to +45 in 15-degree steps, A/D
// forward and sideways at gait phases in 1/4 steps and the 5-degree grid plus the ends and every
// whole degree of both tapers, -88 left out): on the shipped hold rows no gun enters the body,
// and the right hand reaches the grip with at least
// 230 mm to spare in E and 171 mm in A/D (the light's pistol at -89).
// The attached extension of A, B and D is why the body does not lean onto a face it stands
// against with `presentation.structure_supported` (a ski lock is exempt from B and D and leans,
// above): a whole-degree lean of the body toward the face (root pitch and roll along the face's
// outward normal) was searched from 20 degrees down with a throwaway probe (8 face directions,
// pitches at 1-degree steps, every hand-held gun and suit, target motion) and already 1 degree
// breaks D (the light suit's right hand misses the grip of its side-arm thumper by 1.1 mm skiing at
// +45 with the face behind; 17 to 20 degrees miss the light pistol by up to 3.4 mm, 14 to 16 put
// the light pistol up to 27.6 mm into the body standing at -89 with the face ahead), so the largest
// value that keeps them is 0. A to D hold at 1-degree steps (24 barrel spins, the posed body of
// this header's constants and animation/body_motion.hpp's `k_waist_abdomen_share`) but one: A
// fails standing at exactly -88 degrees (medium suit, chaingun M, view yaw 0: the gun 2.67 mm
// into the body), so the 1-degree walking sweeps leave -88 out.
// ISSUE 26-10-01-11 Body motion promises fail in specific cases
namespace unbound {

/// \brief One degree in radians.
inline constexpr double k_body_motion_degree = std::numbers::pi / 180.0;

/// \brief The largest lean of the whole body into its flight, in radians (15 degrees).
///   Engineering; bounded by promise C (file comment), which holds with it (so does D, the
///   right hand's reach). No lower value was needed.
/// \todo ISSUE 26-10-01-12 Body motion and stride taste
inline constexpr double k_air_lean_max = 15.0 * k_body_motion_degree;

/// \brief The horizontal speed at which the flight lean reaches `k_air_lean_max` (20 m/s, 72
///   km/h, a moderate flight speed). Engineering.
inline constexpr Speed k_air_lean_full_speed = 20.0 * m / s;

/// \brief How many radians the hips bend forward per radian of forward flight lean (engineering:
///   the smallest of 2, 2.5, 3 at which every main thruster fires straight down at every lean up
///   to `k_air_lean_max`).
inline constexpr double k_flight_tuck_gain = 2.5;
/// \brief The largest flight tuck, radians (40 degrees).
inline constexpr double k_flight_tuck_max = 40.0 * k_body_motion_degree;

/// \brief How far the thighs turn forward about the hips in flight at root pitch `root_pitch`
///   (radians): `min(k_flight_tuck_gain * max(root_pitch, 0), k_flight_tuck_max)`. 0 for a level
///   or backward-leaning body. Pure.
/// \pre `root_pitch` finite.
[[nodiscard]] constexpr double flightTuck(double root_pitch) {
    return std::min(k_flight_tuck_gain * std::max(root_pitch, 0.0), k_flight_tuck_max);
}

namespace detail {

/// \brief The forward (`first`) and up (`second`) components, mm, of `suit`'s rest knee relative
///   to its rest hip: `joint[k_right_shin] - joint[k_right_thigh]`.
/// \pre `suit` valid.
[[nodiscard]] inline std::pair<double, double> restKneeFromHip(suit::SuitType suit) {
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const hip = skeleton.joint[toUnderlying(Bone::k_right_thigh)];
    FrameOffsetMm const knee = skeleton.joint[toUnderlying(Bone::k_right_shin)];
    return {static_cast<double>((knee.forward - hip.forward).numerical_value_in(mm)),
            static_cast<double>((knee.up - hip.up).numerical_value_in(mm))};
}

}  // namespace detail

/// \brief The foot step that seats a leg of `suit` at tuck `phi`: the rest knee's displacement
///   when the thigh turns forward by `phi` about the rest hip.
/// \pre `suit` valid; `0 <= phi <= k_flight_tuck_max`.
/// \detail With `(k_f, k_u)` the forward and up components (mm) of `skeleton.joint[k_right_shin]
///   - skeleton.joint[k_right_thigh]` of `suitGeometry(suit)` (`k_u < 0`): `right = 0`, `forward =
///   k_f cos(phi) - k_u sin(phi) - k_f`, `lift = k_f sin(phi) + k_u cos(phi) - k_u`, `pitch = 0`.
///   `phi == 0` gives the zero step; `forward` and `lift` rise strictly with `phi` on the range.
///   On a motion with no root lean, no drop, `feet_level == 0` and this step on both feet,
///   `torsoSkeletonPose` turns each thigh by `phi` about its hip and keeps each shin's and
///   foot's rest orientation (the ankle moves by the same displacement as the knee). Pure.
[[nodiscard]] inline FootStep flightTuckStep(suit::SuitType suit, double phi) {
    auto const [k_f, k_u] = detail::restKneeFromHip(suit);
    double const c = std::cos(phi);
    double const s = std::sin(phi);
    return FootStep{.right = Length{},
                    .forward = (k_f * c - k_u * s - k_f) * mm,
                    .lift = (k_f * s + k_u * c - k_u) * mm,
                    .pitch = 0.0};
}

/// \brief The tuck (radians) the feet of `motion` show: the `phi` in `[0, k_flight_tuck_max]`
///   whose `flightTuckStep(suit, phi).forward` equals `min(motion.left_foot.forward,
///   motion.right_foot.forward)` clamped to the range's step forwards; 0 when `motion.feet_level
///   != 0` or that minimum is not positive.
/// \pre `suit` valid; every field of `motion` finite.
/// \detail With `a = -k_u`, `R = sqrt(k_f^2 + a^2)`, `d = atan2(a, k_f)` and `F` the clamped
///   minimum: `phi = d - acos(clamp((F + k_f) / R, -1, 1))`. So `flightTuckOf(suit, m)` with both
///   feet `flightTuckStep(suit, phi)` and `feet_level == 0` returns `phi` (1e-9); a walking
///   stride, where one foot is behind, gives 0; only the forward steps are read. Pure.
[[nodiscard]] inline double flightTuckOf(suit::SuitType suit, BodyMotion const& motion) {
    if (motion.feet_level != 0.0) return 0.0;
    double const forward =
        std::min(motion.left_foot.forward, motion.right_foot.forward).numerical_value_in(mm);
    if (!(forward > 0.0)) return 0.0;
    auto const [k_f, k_u] = detail::restKneeFromHip(suit);
    double const top = flightTuckStep(suit, k_flight_tuck_max).forward.numerical_value_in(mm);
    double const a = -k_u;
    double const phi =
        std::atan2(a, k_f) -
        std::acos(std::clamp((std::min(forward, top) + k_f) / std::hypot(k_f, a), -1.0, 1.0));
    return std::clamp(phi, 0.0, k_flight_tuck_max);
}

/// \brief The largest on-foot lean, radians (8 degrees). Probed: forward and sideways leans keep
///   every gun clear on every suit.
inline constexpr double k_ground_lean_max = 8.0 * k_body_motion_degree;

/// \brief The largest backward on-foot lean, radians (1 degree): the largest whole degree that
///   keeps promise E (file comment). Its walking sweep (16 stride phases) runs backward at
///   `k_run_top_speed`, where the steady lean is held at this bound: at 2 degrees the medium's
///   impaler M enters the right shin by 1.30 mm, at 3 degrees the right thigh by 12.40 mm (view
///   pitch -45, phase 7 of 16). Promise I holds at it as well.
/// \todo ISSUE 26-11-14-19 Backward ground lean is capped by a gun clash
inline constexpr double k_ground_lean_back_max = 1.0 * k_body_motion_degree;

/// \brief Below this `feet_level` (and above 1 minus it) `resolveBodyMotion` snaps the smoothed
///   share to 0 (1): 1e-4, reached about 1.1 s after the share starts to decay. Engineering: the
///   snap moves an ankle target by a 1e-4 share of the distance between its two rules' targets
///   (well below 0.1 mm), and ends the level-stance drop's evaluation after leaving the ground.
inline constexpr double k_feet_level_snap = 1e-4;

/// \brief The steady lean at `k_run_top_speed`, radians (4 degrees). Engineering.
inline constexpr double k_ground_lean_run = 4.0 * k_body_motion_degree;

/// \brief How strongly a change of velocity adds to the lean (3). Engineering: the simulation
///   brings a standing start to its running speed with a time constant of about 110 ms, shorter
///   than `k_ground_lean_lag_ns`, so `v - w` peaks at about half the running speed while `v` is
///   still rising; with 3 the start's lean peaks at about twice the steady lean (measured through
///   `stepWorld`, medium, after `resolveBodyMotion`'s smoothing: 6.9 degrees at 350 ms, 3.8 at
///   1 s, 3.4 steady at 8.33 m/s) where a gain of 1 gave 4.3 against 3.4 (a ramp with no
///   visible peak).
inline constexpr double k_ground_lean_push_gain = 3.0;

/// \brief The time constant of the lagged velocity the push is taken against, ns (250 ms).
///   Engineering.
inline constexpr std::int64_t k_ground_lean_lag_ns = 250'000'000;

/// \brief Up to this view pitch (either way) the on-foot lean is whole, radians (45 degrees).
inline constexpr double k_ground_lean_full_look = 45.0 * k_body_motion_degree;

/// \brief From this view pitch (either way) the on-foot lean is 0, radians (60 degrees).
inline constexpr double k_ground_lean_zero_look = 60.0 * k_body_motion_degree;

/// \brief The share of the on-foot lean at view pitch `theta` (radians): 1 for `|theta| <=
///   k_ground_lean_full_look`, falling linearly to 0 at `k_ground_lean_zero_look`, 0 beyond.
///   Continuous, even in `theta`, in [0, 1]. Pure.
[[nodiscard]] inline double groundLeanLookScale(double theta) {
    double const pitch = std::abs(theta);
    if (pitch <= k_ground_lean_full_look) return 1.0;
    return std::clamp(
        (k_ground_lean_zero_look - pitch) / (k_ground_lean_zero_look - k_ground_lean_full_look),
        0.0, 1.0);
}

/// \brief Whether `state` leans on foot: `(body.grounded || presentation.structure_supported) &&
///   !body.skiing && !body.ski_locked && !presentation.ski_preparing`. Speed plays no part. Pure.
[[nodiscard]] inline bool leansOnFoot(PlayerState const& state,
                                      AgentPresentation const& presentation) {
    return (state.live.body.grounded || presentation.structure_supported) &&
           !state.live.body.skiing && !state.live.body.ski_locked && !presentation.ski_preparing;
}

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
                                           double theta) {
    Vec3<double> const v{velocity_mm_s.x, velocity_mm_s.y, 0.0};
    Vec3<double> const w{lagged_velocity_mm_s.x, lagged_velocity_mm_s.y, 0.0};
    Vec3<double> const push = v + (v - w) * k_ground_lean_push_gain;
    double const per_speed = k_ground_lean_run / k_run_top_speed.numerical_value_in(mm / s);
    double pitch = dot(push, forward) * per_speed;
    double roll = dot(push, right) * per_speed;
    double const length = std::hypot(pitch, roll);
    if (length > k_ground_lean_max) {
        double const shrink = k_ground_lean_max / length;
        pitch *= shrink;
        roll *= shrink;
    }
    pitch = std::max(pitch, -k_ground_lean_back_max);
    double const look = groundLeanLookScale(theta);
    return GroundLean{.pitch = pitch * look, .roll = roll * look};
}

/// \brief The time constant of the motion's approach to its target, ns (120 ms: settles in about
///   a third of a second). Engineering.
inline constexpr std::int64_t k_body_motion_time_constant_ns = 120'000'000;

/// \brief The longest presentation-time gap a motion is continued over, ns (1 s); a longer gap
///   snaps to the target. Engineering.
inline constexpr std::int64_t k_body_motion_snap_ns = 1'000'000'000;

/// \brief The largest ski crouch drop as a percentage of the suit height (at most about 8 %
///   of the suit height).
/// \todo ISSUE 26-10-03-05 Ski knees vs guns and deep dip
inline constexpr int k_crouch_drop_cap_percent = 8;

/// \brief The knee-bend drop of a skiing `suit`.
/// \pre `suit` valid.
/// \detail Greater than 0, strictly increasing light < medium < heavy, and at most
///   `describe(suit).height * k_crouch_drop_cap_percent / 100`: light 55 mm, medium 80 mm, heavy
///   85 mm. Each is half of 110, 160 and 170 mm: the largest drops on the grid of 10 mm multiples
///   up to the cap that keep promises B and D (file comment: skiing at view pitches -45 to +45
///   degrees every gun is clear of the posed body and the right hand reaches the grip of every
///   gun), sampled by weapon_clearance_test's skiing promise sweep (every hand-held gun on every
///   hand-held carrier, view yaws 0 and 125 degrees, the 5-degree pitch grid and its ends). The
///   light's is bounded by D (at 120 mm the right hand misses the side-arm thumper's grip at +45
///   degrees), the medium's and heavy's by the cap. The ski field already holds the skier
///   `k_ski_layer` above the surface. B and D hold at these drops.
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

/// \brief How far a ski lock leans the body away from its face, radians (6 degrees: the board
///   is at the wall, not the body). The largest whole degree that
///   keeps promise G (file comment) for every suit; the drawn sole stays within the capsule
///   radius of its axis (promise F). The lock is exempt from promises B and D (file comment).
inline constexpr double k_ski_lock_body_lean = 6.0 * k_body_motion_degree;

/// \brief How far a ski lock rolls the feet and the board from world up, radians, so the sole faces
///   the face it is locked onto
///   (45 degrees, more foot lean than body lean). It is
///   kinematics/tuning.hpp's `k_ski_lock_board_lean`, the lean the sim's lock minimum height is
///   derived from.
inline constexpr double k_ski_lock_foot_lean = k_ski_lock_board_lean;

/// \brief World up tipped `lean` away from the face `state` is locked onto, or empty when not
///   locked.
/// \pre `0 <= lean < pi / 2`.
/// \detail With `n = state.live.body.ski_normal` and `n_h = (n.x, n.y, 0)`: when `body.ski_locked`
///   and `|n_h| > 1e-6`, returns `cos(lean) * (0, 0, 1) + sin(lean) * o` with `o = n_h / |n_h|`
///   (unit; its horizontal part points out of the face, away from the wall; angle to world up
///   exactly `lean`; `lean = 0` gives (0, 0, 1)). Otherwise (not locked, or a locked state whose
///   normal has no horizontal part -- the sim never produces that, a lock face is steeper than 60
///   degrees) empty. So the body (`k_ski_lock_body_lean`) leans out from the wall and the board
///   (`k_ski_lock_foot_lean`) turns its sole toward it. Pure.
[[nodiscard]] inline std::optional<Vec3<double>> skiLockLeanUp(PlayerState const& state,
                                                               double lean) {
    if (!state.live.body.ski_locked) return std::nullopt;
    Vec3<double> const normal = state.live.body.ski_normal;
    double const horizontal = std::hypot(normal.x, normal.y);
    if (horizontal <= 1e-6) return std::nullopt;
    Vec3<double> const out_of_face{normal.x / horizontal, normal.y / horizontal, 0.0};
    return Vec3<double>{0.0, 0.0, 1.0} * std::cos(lean) + out_of_face * std::sin(lean);
}

/// \brief Which way the sole of a locked board faces: the level board `skiLockLeanUp(state,
///   k_ski_lock_foot_lean)` turned within the face, about the wall normal, by the tilt of
///   `body.ski_heading`. Empty exactly when `skiLockLeanUp` is.
/// \detail With `n` the normalized `body.ski_normal`, `b` the level board, `m` the in-face up
///   direction (world up minus its `n` part, normalized), `h` `body.ski_heading` minus its `n`
///   part and `m'` the normalized `cross(n, h)` signed so `dot(m', m) >= 0`, the result is
///   `n * dot(b, n) + m' * dot(b, m)`, normalized. So:
///   - the result is unit and perpendicular to `h`, so a long axis along the lock line lies in
///     the board plane and stays parallel to the face;
///   - its angle to `n` equals `b`'s, so each flank keeps its level gap to the face, at every tilt
///     and on every lock face;
///   - a level heading gives `b` (within the stored heading's quantization), and the two signs of
///     a heading give the same result, so a reversed line does not move the board;
///   - `h` shorter than 1e-6 (no stored heading) gives `b`. Pure.
[[nodiscard]] inline std::optional<Vec3<double>> skiLockBoardUp(PlayerState const& state) {
    std::optional<Vec3<double>> const level = skiLockLeanUp(state, k_ski_lock_foot_lean);
    if (!level) return std::nullopt;
    Vec3<double> const stored = state.live.body.ski_normal;
    Vec3<double> const n = stored * (1.0 / std::sqrt(dot(stored, stored)));
    Vec3<double> const heading =
        state.live.body.ski_heading - n * dot(state.live.body.ski_heading, n);
    double const heading_length = std::sqrt(dot(heading, heading));
    if (heading_length <= 1e-6) return level;
    Vec3<double> const world_up{0.0, 0.0, 1.0};
    Vec3<double> const face_up_raw = world_up - n * dot(world_up, n);
    Vec3<double> const face_up = face_up_raw * (1.0 / std::sqrt(dot(face_up_raw, face_up_raw)));
    Vec3<double> across = cross(n, heading) * (1.0 / heading_length);
    if (dot(across, face_up) < 0.0) across = across * -1.0;
    Vec3<double> const turned = n * dot(*level, n) + across * dot(*level, face_up);
    return turned * (1.0 / std::sqrt(dot(turned, turned)));
}

/// \brief The largest foot lift (`BodyMotion::foot_lift`) a skier's knees absorb, as a share of
///   the suit's leg (`restLegLength`): engineering. On top of
///   `crouchDrop` it leaves the hip-to-ankle distance above half the leg, a deep crouch that still
///   reads as standing.
inline constexpr double k_ski_foot_lift_leg_share = 0.25;

/// \brief The largest ski board lift `suit`'s knees absorb: `restLegLength(suit) *
///   k_ski_foot_lift_leg_share`.
/// \pre `suit` valid. Positive. Pure.
[[nodiscard]] inline Length maxSkiFootLift(suit::SuitType suit) {
    return restLegLength(suit) * k_ski_foot_lift_leg_share;
}

/// \brief The steepest downward look, in radians, at which a walker takes its full stride and
///   `walkDrop` (`walkLookScale`; 83 degrees). Chosen with `k_walk_zero_look_down`: at steeper
///   looks the full stride's legs and the lowered body meet the heavy suit's chaingun M, and the
///   taper from 83 to 87 keeps promise A for every walker.
inline constexpr double k_walk_full_look_down = 83.0 * k_body_motion_degree;

/// \brief The steepest upward look, in radians, at which a walker takes its full stride and
///   `walkDrop` (`walkLookScale`; 50 degrees). Found with `k_walk_zero_look_up` by search:
///   `walkDrop` lowers the right shoulder, and the largest share of it that keeps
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

/// \brief The knee-bend drop of a walking `suit`.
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
///   structure top (roof, platform, crate, deployable; the sim sets `grounded` there) walks exactly
///   as on terrain; a suit riding a steeper face is skiing and does
///   not. `body.ski_normal` plays no part. Pure.
[[nodiscard]] inline bool walksOnFoot(PlayerState const& state) {
    if (!state.live.body.grounded || state.live.body.skiing) return false;
    double const speed =
        std::hypot(static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
                   static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)));
    return speed > k_walk_min_speed.numerical_value_in(mm / s);
}

/// \brief The half step a walker of `state` aiming along `aim` takes before the look taper.
/// \pre as `bodyMotionTarget`.
/// \detail With `s` the horizontal speed of `body.velocity`, `d` its unit direction, `h =
///   detail::headingBasis(aim.frame)` and `c = dot(d, h.right)`:
///   `gaitHalfSweep(suit, s) / sqrt(1 + 3 c^2)` when `walksOnFoot(state)`, else 0. Depends
///   on `aim` only through its horizontal heading, not on the view pitch. Pure.
[[nodiscard]] inline Length untaperedHalfStep(PlayerState const& state, WeaponAim const& aim) {
    if (!walksOnFoot(state)) return Length{};
    double const vx = static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s));
    double const vy = static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s));
    double const speed = std::hypot(vx, vy);
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    double const across = dot(Vec3<double>{vx / speed, vy / speed, 0.0}, heading.right);
    return gaitHalfSweep(state.spawn.suit_type, speed * mm / s) /
           std::sqrt(1.0 + 3.0 * across * across);
}

/// \brief `motion` with its look fields set for elevation `view_pitch`: with `P =
///   lookPose(view_pitch)` (kinematics/look_rig.hpp), `torso_pitch = P.torso_pitch`, `head_pitch
///   = clamp(clamp(view_pitch, -C, C) + P.torso_pitch + motion.root_pitch, -D, U)` (`C =
///   k_aim_frame_max_elevation`, `D = k_look_neck_down_limit`, `U = k_look_neck_up_limit`),
///   `neck_pitch = lookNeckPitch(that head_pitch)` and `hip_back = P.hip_back`; every other field
///   unchanged, bit for bit.
/// \pre every field of `motion` finite; `view_pitch` finite.
/// \detail With `motion.root_pitch == 0` the four look fields are exactly `lookPose`'s. A
///   positive `root_pitch` (a forward lean) raises `head_pitch` by that much until the clamp, so
///   the head keeps its world pitch under the lean; `-D <= head_pitch <= U` always. With
///   `root_roll == 0` and the clamp inactive, the head bone's `forward` of `torsoSkeletonPose` has
///   world pitch `clamp(view_pitch, -C, C)`; with `root_pitch == root_roll == 0` that holds for
///   every `view_pitch <= F` (`F` as `lookPose` defines it), and the head carries the eye onto
///   `lookEyeOffset`'s point for every `view_pitch`. Pure.
[[nodiscard]] inline BodyMotion applyLookPose(BodyMotion motion, double view_pitch) {
    LookPose const pose = lookPose(view_pitch);
    double const theta =
        std::clamp(view_pitch, -k_aim_frame_max_elevation, k_aim_frame_max_elevation);
    motion.torso_pitch = pose.torso_pitch;
    motion.head_pitch = std::clamp(theta + pose.torso_pitch + motion.root_pitch,
                                   -k_look_neck_down_limit, k_look_neck_up_limit);
    motion.neck_pitch = lookNeckPitch(motion.head_pitch);
    motion.hip_back = pose.hip_back;
    return motion;
}

/// \brief The body motion `state` calls for when it aims along `aim`, before smoothing.
/// \pre `aim.frame` unit; `state.spawn.suit_type` valid; `0 <= stride_phase < 1`;
///   `lagged_velocity`, when given, finite; `leg_swing.steer` finite.
/// \detail With `theta = asin(clamp(aim.frame.z, -1, 1))`, `h =
///   detail::headingBasis(aim.frame)`, `v = state.live.body.velocity` (mm/s) and "airborne" meaning
///   neither `body.grounded` nor `presentation.structure_supported` is set:
///   - Flight rule (none of the cases below applies): with `V = {k_air_lean_max * clamp(dot(v,
///     h.horizontal) / k_air_lean_full_speed, -1, 1), the same with h.right}` when airborne, else
///     zero, and `K = steerShareOf(leg_swing.steer, h.horizontal, h.right)` when airborne, else
///     `SteerShare{}`: `(root_pitch, root_roll) = flightLean(V, K, k_air_lean_max)`. So the body
///     leans toward the held keys (`k_air_steer_lean` hovering) on top of the speed lean, never
///     longer than `k_air_lean_max` in any direction. Vertical velocity has no effect; against a
///     structure (not airborne) the body does not lean onto a face. Then `foot_pitch = foot_roll =
///     board_roll = 0`, and with that `root_pitch` both feet are
///     `flightTuckStep(suit, flightTuck(root_pitch))`: the legs come forward into a seated pose
///     with a forward lean; a backward or sideways lean leaves them straight -- unless
///     `!body.skiing` and `S = legSwingOf(leg_swing, T)` has a value, `T` the root axes (the
///     heading basis `(h.right, h.horizontal, (0, 0, 1))` pitched by `root_pitch` about its right,
///     then rolled by `root_roll` about the pitched forward: `torsoSkeletonPose`'s root). Then both
///     feet are `legSwingStep(suit, *S)` and `foot_roll = legSwingFootRoll(*S)`: the straight legs
///     swing into the plume, replacing the tuck.
///   - Locked (`u = skiLockLeanUp(state, k_ski_lock_body_lean)`, `l = skiLockLeanUp(state,
///     k_ski_lock_foot_lean)` and `b = skiLockBoardUp(state)` have values): `root_roll =
///     asin(clamp(dot(u, h.right), -1, 1))`, `root_pitch = atan2(dot(u, h.horizontal), u.z)`; with
///     `T` the root axes these give (the heading basis `(h.right, h.horizontal, (0, 0, 1))` pitched
///     by `root_pitch` about its right, then rolled by `root_roll` about the pitched forward),
///     `foot_roll = asin(clamp(dot(b, T.right), -1, 1))`, `foot_pitch = atan2(dot(b, T.forward),
///     dot(b, T.up))`; `board_roll = asin(clamp(dot(l, h.right), -1, 1))`; no flight lean.
///     `h.right` is `cross(h.horizontal, (0, 0, 1))` (forward x up: the viewer's right when facing
///     the heading), so a positive `root_roll` or `board_roll` leans toward the view's right: a
///     face on the right gives negative values (leaning away from it), a face on the left positive
///     ones.
///     Consequences, for every heading and pitch of `aim`, with `F = bodySoleFrame(state,
///     aim.frame, result)`: the pelvis `up` of `torsoSkeletonPose(state, aim.frame, result)`
///     equals `u` within 1e-9, `F.up` equals `b` within 1e-9, and `board_roll` is `l`'s roll in
///     the heading basis (a steer tilts the board, not the first-person view). Looking along the
///     face gives a pure roll, looking at it a pure pitch.
///   - Ski stance (`skiLeans(state, presentation)`, after the lock and on-foot cases): with
///     `L = skiSteerLean(steerShareOf(leg_swing.steer, h.horizontal, h.right))`: `root_pitch =
///     L.pitch`, `root_roll = L.roll`, `feet_level = 1`, both feet the zero step, `foot_pitch =
///     foot_roll = board_roll = 0`; `drop = skiLeanDrop(state, aim.frame, m, crouchDrop(suit))`
///     (`m` the motion so far), then raised to `levelStanceDrop` like every `feet_level` state.
///     This replaces the old preparing case and the grounded skier's zero lean: with no
///     horizontal steer the ski motion is the old one except `feet_level == 1`.
///   - On foot (`leansOnFoot(state, presentation)`): with `G = groundLean(v, w, h.horizontal,
///     h.right, theta)`, `w = lagged_velocity` or `v` when it is empty: `root_pitch = G.pitch`,
///     `root_roll = G.roll`, `feet_level = 1`; after the feet and the walking drop are set,
///     `drop = max(drop, levelStanceDrop(state, aim.frame, m))` with `m` the motion so far. This
///     replaces the zero lean of the flight rule for a body on foot (also one standing on a
///     structure top). In every case but this and the ski stance `feet_level = 0`;
///     `lagged_velocity` has no effect outside this case.
///   - `drop` outside the ski stance: `crouchDrop(state.spawn.suit_type)` when `body.skiing` or
///     `presentation.ski_preparing`,
///     `walkDrop(state.spawn.suit_type) *
///     walkLookScale(theta)` when walking (below), else 0.
///   - `torso_pitch`, `head_pitch`, `neck_pitch` and `hip_back`: `applyLookPose(m, theta)` applied
///     last, `m` the motion of the other rules (so `head_pitch` sees the lean's `root_pitch`): the
///     torso bends, the head and the neck pitch and the hips move back as
///     kinematics/look_rig.hpp's `lookPose` schedules, the head's world pitch being
///     `theta` on the follow range (`applyLookPose`).
///   - Walking (`walksOnFoot(state)` and `k = walkLookScale(theta) > 0`: on foot on terrain or on
///     a walkable structure top, never riding a steep structure face or a shaft wall): with `d`
///     the unit horizontal velocity, `s` its speed and `t = (dot(d, h.right), dot(d,
///     h.horizontal))`: `drop = walkDrop(suit) * k` and each foot is
///     `scaledFootStep(steadyFootStep(suit, foot, t, s, stride_phase, theta), k)`. This rule comes
///     after the ski stance and wins over it: a walker in the ski stance (preparing to ski while
///     walking) takes these feet and this drop instead of the zero steps and `skiLeanDrop`, and
///     keeps the ski stance's lean and `feet_level == 1` (so the drop is then raised to
///     `levelStanceDrop`). Otherwise both feet are the flight rule's (zero without a forward flight
///     lean or a swing). `stride_phase` has no other effect. The feet stay within
///     `legSweepRadius(suit)` of their rest places, the disc `walkDrop` is searched against.
///   `leg_swing` has no effect in the on-foot and lock cases; `LegSwingInput{}` gives the old
///   motion bit for bit except `feet_level` in the ski stance and a speed lean longer than
///   `k_air_lean_max` (a diagonal), which is now shortened to it.
///   `foot_lift` is always 0 and `utility_arm` unset (the renderer sets both). A level aim standing
///   still on the ground without skis still gives the zero motion but for `feet_level == 1`.
///   Depends on `state` only through `suit_type`, `body.velocity`, the body flags `grounded`,
///   `skiing`, `ski_locked`, `body.ski_normal` and `body.ski_heading`, on `lagged_velocity` as
///   stated, and on `presentation` (the agent's, kinematics/presentation_fold.hpp) only through
///   `structure_supported` and `ski_preparing`; the default presentation has both false; and on
///   `leg_swing` as stated. Pure.
[[nodiscard]] inline BodyMotion bodyMotionTarget(
    PlayerState const& state, WeaponAim const& aim, AgentPresentation const& presentation = {},
    double stride_phase = 0.0, std::optional<Vec3<double>> const& lagged_velocity = std::nullopt,
    LegSwingInput const& leg_swing = {}) {
    double const theta = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    Vec3<double> const velocity{
        static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(state.live.body.velocity.z.numerical_value_in(mm / s))};
    bool const airborne = !state.live.body.grounded && !presentation.structure_supported;
    auto const lean = [&](Vec3<double> const& axis) {
        return k_air_lean_max *
               std::clamp(dot(velocity, axis) / k_air_lean_full_speed.numerical_value_in(mm / s),
                          -1.0, 1.0);
    };
    BodyMotion motion;
    std::optional<Vec3<double>> const body_up = skiLockLeanUp(state, k_ski_lock_body_lean);
    std::optional<Vec3<double>> const level_board_up = skiLockLeanUp(state, k_ski_lock_foot_lean);
    std::optional<Vec3<double>> const board_up = skiLockBoardUp(state);
    if (body_up && board_up && level_board_up) {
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
        motion.board_roll = std::asin(std::clamp(dot(*level_board_up, heading.right), -1.0, 1.0));
    } else if (leansOnFoot(state, presentation)) {
        GroundLean const ground = groundLean(velocity, lagged_velocity.value_or(velocity),
                                             heading.horizontal, heading.right, theta);
        motion.root_pitch = ground.pitch;
        motion.root_roll = ground.roll;
        motion.feet_level = 1.0;
    } else if (skiLeans(state, presentation)) {
        SteerLean const ski =
            skiSteerLean(steerShareOf(leg_swing.steer, heading.horizontal, heading.right));
        motion.root_pitch = ski.pitch;
        motion.root_roll = ski.roll;
        motion.feet_level = 1.0;
        motion.drop = skiLeanDrop(state, aim.frame, motion, crouchDrop(state.spawn.suit_type));
    } else {
        SteerLean flight;
        if (airborne) {
            flight = flightLean(
                SteerLean{.pitch = lean(heading.horizontal), .roll = lean(heading.right)},
                steerShareOf(leg_swing.steer, heading.horizontal, heading.right), k_air_lean_max);
        }
        motion.root_pitch = flight.pitch;
        motion.root_roll = flight.roll;
        FootStep feet = flightTuckStep(state.spawn.suit_type, flightTuck(motion.root_pitch));
        if (!state.live.body.skiing) {
            BoneFrame const root = detail::rolledFrame(
                detail::pitchedFrame(BoneFrame{.origin = {},
                                               .right = heading.right,
                                               .forward = heading.horizontal,
                                               .up = Vec3<double>{0.0, 0.0, 1.0}},
                                     motion.root_pitch),
                motion.root_roll);
            if (std::optional<LegSwing> const swing = legSwingOf(leg_swing, root)) {
                feet = legSwingStep(state.spawn.suit_type, *swing);
                motion.foot_roll = legSwingFootRoll(*swing);
            }
        }
        motion.left_foot = feet;
        motion.right_foot = feet;
    }
    if (!skiLeans(state, presentation) && (state.live.body.skiing || presentation.ski_preparing)) {
        motion.drop = crouchDrop(state.spawn.suit_type);
    }
    double const speed = std::hypot(velocity.x, velocity.y);
    double const look_scale = walkLookScale(theta);
    if (walksOnFoot(state) && look_scale > 0.0) {
        suit::SuitType const suit = state.spawn.suit_type;
        Vec3<double> const direction{velocity.x / speed, velocity.y / speed, 0.0};
        GaitTravel const travel{.right = dot(direction, heading.right),
                                .forward = dot(direction, heading.horizontal)};
        auto const step = [&](GaitFoot foot) {
            return scaledFootStep(
                steadyFootStep(suit, foot, travel, speed * mm / s, stride_phase, theta),
                look_scale);
        };
        motion.left_foot = step(GaitFoot::k_left);
        motion.right_foot = step(GaitFoot::k_right);
        motion.drop = walkDrop(state.spawn.suit_type) * look_scale;
    }
    if (motion.feet_level != 0.0) {
        motion.drop = std::max(motion.drop, levelStanceDrop(state, aim.frame, motion));
    }
    return applyLookPose(motion, theta);
}

/// \brief `current` moved toward `target` over `elapsed_ns` of presentation time: every field `f`
///   becomes `f_current + (f_target - f_current) * (1 - exp(-elapsed_ns /
///   k_body_motion_time_constant_ns))`.
/// \detail The blended fields are `root_pitch`, `root_roll`, `torso_pitch`, `head_pitch`,
///   `hip_back`, `drop`, every field of `left_foot` and `right_foot`, `foot_pitch`, `foot_roll`,
///   `board_roll`, `foot_lift` and `feet_level`, all with the same share. `neck_pitch` is not
///   blended: with `elapsed_ns > 0` the result's `neck_pitch` is `lookNeckPitch(result.head_pitch)`
///   (the neck follows the blended head by the one rule, whatever `current.neck_pitch` and
///   `target.neck_pitch` hold), and the result's `utility_arm` is unset. `elapsed_ns <= 0`
///   returns `current` unchanged, its `neck_pitch` included.
///   Every blended field stays between its current and its target value; two steps of `a` and
///   `b` equal one step of `a + b` (1e-9 relative). Pure.
[[nodiscard]] inline BodyMotion approachBodyMotion(BodyMotion const& current,
                                                   BodyMotion const& target,
                                                   std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return current;
    double const share = -std::expm1(-static_cast<double>(elapsed_ns) /
                                     static_cast<double>(k_body_motion_time_constant_ns));
    auto const toward = [share](auto from, auto to) { return from + (to - from) * share; };
    auto const foot_toward = [&](FootStep const& from, FootStep const& to) {
        return FootStep{.right = toward(from.right, to.right),
                        .forward = toward(from.forward, to.forward),
                        .lift = toward(from.lift, to.lift),
                        .pitch = toward(from.pitch, to.pitch)};
    };
    double const head_pitch = toward(current.head_pitch, target.head_pitch);
    return BodyMotion{.root_pitch = toward(current.root_pitch, target.root_pitch),
                      .root_roll = toward(current.root_roll, target.root_roll),
                      .torso_pitch = toward(current.torso_pitch, target.torso_pitch),
                      .head_pitch = head_pitch,
                      .neck_pitch = lookNeckPitch(head_pitch),
                      .hip_back = toward(current.hip_back, target.hip_back),
                      .drop = toward(current.drop, target.drop),
                      .left_foot = foot_toward(current.left_foot, target.left_foot),
                      .right_foot = foot_toward(current.right_foot, target.right_foot),
                      .foot_pitch = toward(current.foot_pitch, target.foot_pitch),
                      .foot_roll = toward(current.foot_roll, target.foot_roll),
                      .board_roll = toward(current.board_roll, target.board_roll),
                      .foot_lift = toward(current.foot_lift, target.foot_lift),
                      .feet_level = toward(current.feet_level, target.feet_level),
                      .utility_arm = std::nullopt};
}

/// \brief One agent's motion memory: its smoothed motion, its gait, how much of the gait is
///   applied (`gait_share`, in [0, 1]), the smoothed flight foot step, the lagged velocity, the
///   pose time it was last resolved at, and whether it was resolved since the last prune.
struct BodyMotionHoldEntry {
    BodyMotion motion{};
    GaitState gait{};
    double gait_share = 0.0;
    /// The flight rule's seated foot step (`flightTuckStep`), smoothed like the motion; zero on
    /// foot, locked and in the ski stance.
    FootStep flight_feet{};
    /// The horizontal velocity (mm/s, z 0) lagged by `k_ground_lean_lag_ns`, the on-foot lean's
    /// push reference.
    Vec3<double> lagged_velocity_mm_s{};
    std::int64_t last_ns = 0;
    bool seen = false;
};

/// \brief The presentation-only motion memory of every drawn agent, keyed by `agent_id`. Lives
///   in a renderer, never in the simulation.
using BodyMotionHold = std::unordered_map<std::uint64_t, BodyMotionHoldEntry>;

/// \brief Advances `state.spawn.agent_id`'s entry of `hold` to `pose_ns` and returns its motion.
/// \pre as `bodyMotionTarget`.
/// \detail With `S` the agent's `GaitSample` (`on_foot` = grounded and not skiing, the heading of
///   `aim.frame`, `view_elevation = theta`), `k = walkLookScale(theta)`:
///   - no entry, `pose_ns < last_ns` or a gap above `k_body_motion_snap_ns`: `gait =
///     settledGait(suit, S, 0)`, `lagged_velocity_mm_s = v` (the horizontal velocity of
///     `body.velocity`, z 0), the motion is `bodyMotionTarget(state, aim, presentation, 0,
///     lagged_velocity_mm_s, leg_swing)`, `gait_share` is `k` when `walksOnFoot(state)` else 0,
///     and `flight_feet` is `F(target)` of that motion (below), so its feet are the target's.
///   - otherwise: `gait = advanceGait(gait, suit, S, elapsed)`; first `lagged_velocity_mm_s`
///     moves toward `v` by `1 - exp(-elapsed / k_ground_lean_lag_ns)`; with `w` = on foot and the
///     gait's lagged speed above `k_walk_min_speed`, `target = bodyMotionTarget(state, aim,
///     presentation, gait.phase, lagged_velocity_mm_s, leg_swing)` with its `drop` set to
///     `walkDrop(suit) * k` when `w` and the suit is not preparing to ski; `motion =
///     approachBodyMotion(motion, target, elapsed)`; `gait_share` moves toward `w ? k : 0` by the
///     same share as `approachBodyMotion`; `flight_feet` moves toward `F(target)` by that share
///     too, `F(t)` being the zero step when `walksOnFoot(state)` and `k > 0` (the target's feet are
///     then the stride) and `t.right_foot` otherwise (the flight rule's feet, `flightTuckStep` or
///     `legSwingStep`, equal on both feet, zero without a forward flight lean or a swing); then
///     each foot of the motion is `flight_feet` plus `scaledFootStep(gaitFootStep(gait, foot, suit,
///     S), gait_share)`, field by field. So the seated legs come and go with the lean's smoothing,
///     the stride fades in and out on top of them, and neither a snap nor the hand-over between
///     walking and flight jumps: on foot `F` is zero and in flight `gait_share` falls to 0, each
///     continuously. After the approach, `feet_level` below `k_feet_level_snap` becomes 0 and above
///     `1 - k_feet_level_snap` becomes 1.
///   - Last, in both cases, after the feet are set: when `motion.feet_level > 0`, `motion.drop =
///     max(motion.drop, levelStanceDrop(state, aim.frame, motion))`, so every frame with
///     `feet_level > 0` (on foot, and the take-off and landing blends) puts the drawn feet on their
///     ankle targets whenever the drop stays below `levelStanceDrop`'s cap. The raise is gated on
///     the smoothed `feet_level`, not on `leansOnFoot`; `levelStanceDrop` is continuous in
///     `feet_level` (the ankle targets are linear in it, and at 0 they are the swung targets,
///     which need no drop without a step), so at take-off and landing `drop` changes between two
///     frames only as far as the smoothed fields do, and the snap of `feet_level` moves each
///     ankle target by at most `k_feet_level_snap` of the distance between its swung and its
///     levelled target.
///   The swing's `foot_roll` blends in `approachBodyMotion` like every other field, so tuck and
///   swing cross-fade with the motion's time constant.
///   Then `last_ns = pose_ns`, `seen = true`. The returned motion has `utility_arm` unset. A
///   second call with the same `pose_ns` leaves the
///   motion unchanged. Entries of different agents are independent. The gait reaches the upper body
///   only through `drop`, whose walking value follows the lagged speed's gate and which the
///   level-stance drop may raise; no other field reads it and the feet alone carry its lag.
[[nodiscard]] inline BodyMotion resolveBodyMotion(BodyMotionHold& hold, PlayerState const& state,
                                                  WeaponAim const& aim, std::int64_t pose_ns,
                                                  AgentPresentation const& presentation = {},
                                                  LegSwingInput const& leg_swing = {}) {
    double const theta = std::asin(std::clamp(aim.frame.z, -1.0, 1.0));
    double const look_scale = walkLookScale(theta);
    suit::SuitType const suit = state.spawn.suit_type;
    detail::HeadingBasis const heading = detail::headingBasis(aim.frame);
    GaitSample const sample{
        .velocity_mm_s =
            {static_cast<double>(state.live.body.velocity.x.numerical_value_in(mm / s)),
             static_cast<double>(state.live.body.velocity.y.numerical_value_in(mm / s)), 0.0},
        .heading_right = heading.right,
        .heading_forward = heading.horizontal,
        .on_foot = state.live.body.grounded && !state.live.body.skiing,
        .view_elevation = theta};
    auto const [it, inserted] = hold.try_emplace(state.spawn.agent_id);
    BodyMotionHoldEntry& entry = it->second;
    if (inserted || pose_ns < entry.last_ns || pose_ns - entry.last_ns > k_body_motion_snap_ns) {
        entry.gait = settledGait(suit, sample, 0.0);
        entry.lagged_velocity_mm_s = sample.velocity_mm_s;
        entry.motion =
            bodyMotionTarget(state, aim, presentation, 0.0, entry.lagged_velocity_mm_s, leg_swing);
        entry.gait_share = walksOnFoot(state) ? look_scale : 0.0;
        entry.flight_feet =
            walksOnFoot(state) && look_scale > 0.0 ? FootStep{} : entry.motion.right_foot;
    } else {
        std::int64_t const elapsed_ns = pose_ns - entry.last_ns;
        entry.gait = advanceGait(entry.gait, suit, sample, elapsed_ns);
        if (elapsed_ns > 0) {
            double const lag_share = -std::expm1(-static_cast<double>(elapsed_ns) /
                                                 static_cast<double>(k_ground_lean_lag_ns));
            entry.lagged_velocity_mm_s =
                entry.lagged_velocity_mm_s +
                (sample.velocity_mm_s - entry.lagged_velocity_mm_s) * lag_share;
        }
        bool const stepping =
            sample.on_foot && entry.gait.speed_mm_s > k_walk_min_speed.numerical_value_in(mm / s);
        BodyMotion target = bodyMotionTarget(state, aim, presentation, entry.gait.phase,
                                             entry.lagged_velocity_mm_s, leg_swing);
        if (stepping && !presentation.ski_preparing) target.drop = walkDrop(suit) * look_scale;
        entry.motion = approachBodyMotion(entry.motion, target, elapsed_ns);
        if (entry.motion.feet_level < k_feet_level_snap) entry.motion.feet_level = 0.0;
        if (entry.motion.feet_level > 1.0 - k_feet_level_snap) entry.motion.feet_level = 1.0;
        if (elapsed_ns > 0) {
            double const share = -std::expm1(-static_cast<double>(elapsed_ns) /
                                             static_cast<double>(k_body_motion_time_constant_ns));
            entry.gait_share += ((stepping ? look_scale : 0.0) - entry.gait_share) * share;
        }
        FootStep const flight_target =
            walksOnFoot(state) && look_scale > 0.0 ? FootStep{} : target.right_foot;
        entry.flight_feet = approachBodyMotion(BodyMotion{.right_foot = entry.flight_feet},
                                               BodyMotion{.right_foot = flight_target}, elapsed_ns)
                                .right_foot;
        auto const with_flight = [&](FootStep const& stride) {
            return FootStep{.right = entry.flight_feet.right + stride.right,
                            .forward = entry.flight_feet.forward + stride.forward,
                            .lift = entry.flight_feet.lift + stride.lift,
                            .pitch = entry.flight_feet.pitch + stride.pitch};
        };
        entry.motion.left_foot = with_flight(scaledFootStep(
            gaitFootStep(entry.gait, GaitFoot::k_left, suit, sample), entry.gait_share));
        entry.motion.right_foot = with_flight(scaledFootStep(
            gaitFootStep(entry.gait, GaitFoot::k_right, suit, sample), entry.gait_share));
    }
    if (entry.motion.feet_level > 0.0) {
        entry.motion.drop =
            std::max(entry.motion.drop, levelStanceDrop(state, aim.frame, entry.motion));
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
