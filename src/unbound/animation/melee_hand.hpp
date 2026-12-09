/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/state/agent.hpp"

// The left hand with the melee weapon: its arc point and direction, its grip box in the hand and
// the put-back shares. Presentation only; pure. The hold rules (`humanArmPoses`,
// `settledHoldArms`) live in human_arm_pose.hpp.
namespace unbound {

namespace detail {

/// \brief The direction of `state`'s latched melee swing at the arc's progress `arc_progress`
///   (`meleeArcProgress`): `meleeSwingDirection(yaw, pitch, h - 2*h*arc_progress)` with
///   `yaw`/`pitch` the latched swing angles (`state.live.melee.swing_yaw`,
///   `state.live.melee.swing_pitch`) and `h` the melee half angle (as `meleeBladePose`: `acos` of
///   `meleeOf(w).half_angle_cos`, clamped to [-1, 1], of the melee slot's occupant). Unit.
/// \pre `arc_progress` in [0, 1]; the melee slot's occupant is a melee weapon.
[[nodiscard]] Vec3<double> meleeHandDirection(PlayerState const& state, double arc_progress);

}  // namespace detail

/// \brief The left wrist at the arc's progress `arc_progress` (`meleeArcProgress`) of `state`'s
///   latched melee swing, in the swing's own frame (heading from `state.live.melee.swing_yaw`,
///   pitch 0).
/// \pre `arc_progress` in [0, 1]; `state.spawn.suit_type` valid; every field of `motion` finite.
/// \detail Target `pivot + detail::meleeHandDirection(state, arc_progress) * forearm_length` with
///   `pivot = eyePoint(state) - (0, 0, k_melee_pivot_below_eye_mm)` (the direction is
///   `meleeSwingDirection(yaw, pitch, h - 2*h*arc_progress)`, `h` the melee half angle as
///   `meleeBladePose`, `yaw`/`pitch` the latched swing angles); the result is the `solveTwoBone`
///   effector from the left shoulder joint centre of `T = torsoSkeletonPose(state, s, motion)`, `s
///   = aimDirFromYawPitch(swing_yaw, 0)` (its left upper-arm origin; with the zero motion `feet -
///   heading.right * shoulder_half_width + up * shoulder_up` at that heading), with
///   `upper_arm_length`, `forearm_length` and hint `-C.right - C.up` (`C` the chest bone of `T`;
///   `-right - up` of that heading with the zero motion). Its distance to that shoulder never
///   exceeds `upper_arm_length + forearm_length`; it equals the target whenever the target is
///   within reach.
///   `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, s, motion)` (chest, or pelvis for the hip keys), world-referenced
///   ones do not (the target is world-referenced). With the zero motion the result is the unmoved
///   pose; every reach and clearance statement above is for the zero motion.
[[nodiscard]] Vec3<Length> meleeHandPoint(PlayerState const& state, double arc_progress,
                                          BodyMotion const& motion = {});

/// \brief The melee grip of `w` closed in the left hand of `left_arm` (`f = hand_forward`, `u =
///   hand_up`): `forward = cross(f, u)` (the left hand's thumb side), `up = -f`, `right =
///   cross(forward, up)` (`== -u`), `center = palmCenter(suit, left_arm) - u *
///   (suitHand(suit).palm_half.up + h.x)`, half extents `h =
///   weaponFrameVec(weaponFoldedHalfExtents(w))`. Its face toward the palm lies on the palm's
///   inner face. Moves rigidly with the hand. Pure.
/// \pre `left_arm`'s hand axes unit and orthogonal; `suit` valid; `w` is a melee-category
///   weapon.
[[nodiscard]] WeaponBoxPose meleeGripInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                               HumanArmPose const& left_arm);

/// \brief The put-back's progress at which the closed left hand is back at the grab pose: 1/2.
inline constexpr double k_melee_stow_return_end = 1.0 / 2.0;

/// \brief The put-back's progress at which the left hand is open: 3/5.
inline constexpr double k_melee_stow_open_end = 3.0 / 5.0;

/// \brief The put-back's progress at which the grip is back on its rail: 9/10.
inline constexpr double k_melee_stow_slide_end = 9.0 / 10.0;

/// \brief The grip's hand share in the put-back at progress `p` (`ease = armReadyEase`): 1 for `p
///   <= 3/5` (`k_melee_stow_open_end`); `1 - ease((p - 3/5) / (9/10 - 3/5))` below 9/10
///   (`k_melee_stow_slide_end`); 0 from 9/10. Continuous, non-increasing. Pure.
[[nodiscard]] double meleeStowGripShare(double p);

/// \brief The left hand's open share in the put-back at `p` (`ease = armReadyEase`): 0 below 1/2
///   (`k_melee_stow_return_end`); `ease((p - 1/2) / (3/5 - 1/2))` below 3/5
///   (`k_melee_stow_open_end`); 1 below 9/10 (`k_melee_stow_slide_end`); `1 - ease((p - 9/10) / (1
///   - 9/10))` below 1; 0 from 1. In [0, 1], continuous, 0 at 0 and 1. Pure.
[[nodiscard]] double meleeStowOpenShare(double p);

}  // namespace unbound
