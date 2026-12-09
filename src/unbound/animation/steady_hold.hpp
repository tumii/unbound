/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <optional>

#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_target.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/state/agent.hpp"

// The left hand steadying a held gun: its reach, release bands and pitch weight, the steady box
// and edge, the steady point and margin; and the left hand supporting the right on a side arm:
// the support tilt, target and margin. Presentation only; pure. The hold rules cited here
// (`humanArmPoses`, `settledHoldArms`) live in human_arm_pose.hpp.

// ISSUE 26-11-09-02 Left fingers pass through the impaler's fin on the steady
namespace unbound {

/// \brief Fraction of the arm's reach inside which the left hand may steady a weapon.
inline constexpr double k_steady_reach_fraction = 19.0 / 20.0;

/// \brief The reach margin over which the left hand's steady eases out (engineering: about 5
///   degrees of pitch at a 0.6 m reach, so the release reads as a deliberate let-go, not a pop).
inline constexpr MilliMeterF64 k_steady_release_band = 50.0 * mm;

/// \brief The view-pitch band (degrees) over which the left hand's steady eases in from the ends of
///   its steady interval (`steadyPitchWeight`): about the pitch the reach band
///   `k_steady_release_band` spans at a 0.6 m reach. Engineering.
inline constexpr double k_steady_release_pitch_band = 5.0;

/// \brief The left hand's steady weight at view pitch `pitch_deg` (degrees) for the steady interval
///   `steady` (`steadyPitchInterval`): 0 when `steady` is empty; else `e(s)` with `e(s) = 3 s^2 - 2
///   s^3` and `s = clamp(min(pitch_deg - steady.min_deg, steady.max_deg - pitch_deg) /
///   k_steady_release_pitch_band, 0, 1)`. So 0 at and outside the interval's ends, 1 from
///   `k_steady_release_pitch_band` inside both ends on, continuous in `pitch_deg`, `C^1`. Pure.
[[nodiscard]] constexpr double steadyPitchWeight(SteadyPitchInterval steady, double pitch_deg) {
    if (steady.min_deg > steady.max_deg) return 0.0;
    double const inside = std::min(pitch_deg - static_cast<double>(steady.min_deg),
                                   static_cast<double>(steady.max_deg) - pitch_deg);
    double const s = std::clamp(inside / k_steady_release_pitch_band, 0.0, 1.0);
    return s * s * (3.0 - (2.0 * s));
}

/// \brief `state`'s view pitch in degrees (`pitchFromQuantum(state.live.look.view_pitch)`), the
///   pitch the steady interval is read at. Pure.
[[nodiscard]] double steadyViewPitchDeg(PlayerState const& state);

/// \brief How far the core forearm's wrist end stays below the held grip box's bottom face while
///   the left hand steadies (`detail::steadyWristDepth`). Engineering.
inline constexpr MilliMeterF64 k_steady_wrist_clearance = 2.0 * mm;

/// \brief The left hand's steady weight for the reach margin `margin` (`steadyMargin`): `e(s)` with
///   `s = clamp(margin / k_steady_release_band, 0, 1)` and `e(s) = 3 s^2 - 2 s^3`. So 0 for `margin
///   <= 0`, 1 for `margin >= k_steady_release_band`, 1/2 at half the band, strictly increasing in
///   between, with zero slope at both ends of the band (`C^1` in `margin`). Pure.
[[nodiscard]] constexpr double steadyWeight(MilliMeterF64 margin) {
    double const s = std::clamp(
        margin.numerical_value_in(mm) / k_steady_release_band.numerical_value_in(mm), 0.0, 1.0);
    return s * s * (3.0 - (2.0 * s));
}

/// \brief How far (mm, along the segment) beyond either end of the steadying edge a reachable
///   point still counts as that end (`leftSteadyPoint`), absorbing floating-point rounding.
/// \todo ISSUE 26-09-28-19 Human arm and hand pose test/doc nits
inline constexpr double k_steady_end_tolerance_mm = 1e-6;

/// \brief Where the left hand steadies `box` (`humanArmPoses` passes the held grip box moved down
///   by the palm's half thickness and back by `wrist_to_palm`, so the returned point is the
///   steadying wrist, the palm centre `wrist_to_palm` ahead of it under the edge): the most forward
///   point of the bottom-left edge segment from `A = box.center - forward*(2/3 z) - right*x - up*y`
///   to `F = box.center + forward*(2/3 z) - right*x - up*y` (x, y, z = `box.half_extents`) whose
///   distance to `left_shoulder` is at most `max_reach`; `nullopt` if no point of the segment is
///   that close.
/// \pre `box`'s axes unit and orthogonal; `max_reach > 0`.
/// \detail `F` itself when `|F - left_shoulder| <= max_reach`; otherwise the point of the
///   segment's reachable interval nearest `F` (exactly at distance `max_reach`, within 1e-6 mm);
///   `nullopt` when the interval is empty. The interval's ends are taken with a tolerance of 1e-6
///   mm along the segment: a reachable point up to that far beyond `A` (or `F`) counts as `A` (or
///   `F`), so `A` at exactly `max_reach` gives `A` despite rounding. A box of zero length (`A ==
///   F`) gives `F` when it is within reach, else `nullopt`.
[[nodiscard]] std::optional<Vec3<Length>> leftSteadyPoint(WeaponBoxPose const& box,
                                                          Vec3<Length> const& left_shoulder,
                                                          Length max_reach);

namespace detail {

/// \brief How deep below the held grip box's bottom face the steadying wrist sits (`humanArmPoses`'
///   `k_steady` row, `d`): `max(c, r_e + k_steady_wrist_clearance)` with `c =
///   suitHand(suit).palm_half.up` and `r_e` the suit's `forearm_radius.end` (the core forearm's
///   radius at the wrist), so the forearm's wrist end stays out of the gun. Pure.
/// \pre `suit` valid.
[[nodiscard]] Length steadyWristDepth(suit::SuitType suit);

/// \brief The angle (radians) the steadying hand is turned forward-up about its own side axis
///   (`humanArmPoses`' `k_steady` row, `theta`): with `x = wristToPalm(suit) +
///   handForwardReach(suit, k_cradle)` (the open hand's reach ahead of the wrist), `c =
///   palm_half.up` and `d = steadyWristDepth(suit)`, `max(0, asin(min(1, d / sqrt(x^2 + c^2))) -
///   atan2(c, x))`: the turn that lifts the hand's top face, a distance `x` ahead of the wrist,
///   from `d - c` below the bottom face plane onto it (`x sin(theta) + c cos(theta) == d`). 0 when
///   `d == c`. Pure.
/// \pre `suit` valid.
[[nodiscard]] double steadyTilt(suit::SuitType suit);

/// \brief The `k_steady` row's moved box `B'` of `humanArmPoses` for the grip box `grip_box` (`B`,
///   its half extents the grip envelope) of `weapon` on `carrier`: `B` with `center - B.up * d -
///   B.forward * (o + 2/3 z - m) + B.right * (a - t)` in that row's symbols (`d =
///   steadyWristDepth(suit)`). `leftSteadyPoint` searches its bottom-left edge for the steadying
///   wrist.
/// \pre `grip_box`'s axes unit and orthogonal; `suit` valid; `weaponTriggerBox(weapon, carrier)`
///   engaged.
[[nodiscard]] WeaponBoxPose steadyBox(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                      weapon::WeaponType weapon,
                                      weapon::WeaponCategoryType carrier);

/// \brief The distance from `point` to the steadying segment of `steady_box`: the segment from
///   `A = c - forward*(2/3 z) - right*x - up*y` to `F = c + forward*(2/3 z) - right*x - up*y` (`c`
///   its centre, `(x, y, z)` its half extents) that `leftSteadyPoint` searches; the distance to `A`
///   when `A == F`. Pure.
/// \pre `steady_box`'s axes unit and orthogonal.
[[nodiscard]] Length steadySegmentDistance(WeaponBoxPose const& steady_box,
                                           Vec3<Length> const& point);

}  // namespace detail

/// \brief The reach margin of the left hand on the held box `held` of `weapon` on `carrier`:
///   `R * k_steady_reach_fraction - d_min`, with `R = upper_arm_length + forearm_length` of `suit`
///   and `d_min` the distance from `left_shoulder` to the steadying
///   segment `[A, F]` of the `k_steady` row's moved box `B'` (`humanArmPoses`; `B` is `held` with
///   its half extents replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))`, so only `held`'s
///   centre and axes are read): the segment `leftSteadyPoint` searches. Non-negative exactly when
///   `leftSteadyPoint(B', left_shoulder, R * k_steady_reach_fraction)` is not `nullopt`, up to
///   rounding at 0 and that function's 1e-6 mm end tolerance; positive when a point of the segment
///   lies strictly within that reach. Continuous in `held` and `left_shoulder` (1-Lipschitz in
///   `left_shoulder`). Pure.
/// \pre `held`'s axes unit and orthogonal; `suit` valid; `carrier` is `k_side_arm`, `k_small` or
///   `k_medium` and carries `weapon` (`weaponTriggerBox(weapon, carrier)` engaged).
[[nodiscard]] MilliMeterF64 steadyMargin(suit::SuitType suit, WeaponBoxPose const& held,
                                         weapon::WeaponType weapon,
                                         weapon::WeaponCategoryType carrier,
                                         Vec3<Length> const& left_shoulder);

/// \brief How far the supporting left hand's fingers are turned up from the side arm's barrel
///   toward its `up`, degrees: the thumbs-forward grip puts the support wrist below and behind
///   the gripping wrist. Engineering.
inline constexpr double k_support_tilt_deg = 25.0;

/// \brief The gap between the right hand's fingers and the supporting left palm (mm): with the
///   fingers' thickness alone the heavy's two hands overlap. Engineering.
inline constexpr MilliMeterF64 k_support_hand_gap = 4.0 * mm;

/// \brief The left hand's support target on the side arm `weapon` whose grip box is `grip_box`
///   (`settledHoldTargets`' `targets.grip_box`): `forward = grip_box.forward cos(phi) +
///   grip_box.up sin(phi)` (`phi = k_support_tilt_deg` in radians), `up = -grip_box.right`, palm
///   `gripPalmPoint(grip_box, weapon, suit, k_left) - grip_box.right * (2 t + k_support_hand_gap)`
///   (`t = suitHand(suit).digits[index].half_thickness`, the right hand's fingers and the gap
///   lying between the trigger box's left face and the left palm), wrist `palm - forward *
///   wristToPalm(suit)`, grip `k_fist` (`handFromWrist`). Reads only `grip_box`'s centre and axes;
///   moves rigidly with it. Its palm lies on the gun's left (`dot(palm - right palm,
///   grip_box.right) < 0`, `right palm = gripPalmPoint(grip_box, weapon, suit, k_right)`), at `2
///   (k_weapon_trigger_half_extents.right
///   + palm_half.up) + 2 t + k_support_hand_gap` from the right palm along `-grip_box.right` and
///   level with it along
///   `grip_box.forward` and `grip_box.up`. Pure.
/// \pre `weapon::describe(weapon).category == k_side_arm`; `grip_box`'s axes unit and orthogonal;
///   `suit` valid.
[[nodiscard]] detail::HandTarget supportHandTarget(suit::SuitType suit,
                                                   WeaponBoxPose const& grip_box,
                                                   weapon::WeaponType weapon);

/// \brief The reach margin of the left hand's support: `reach * k_steady_reach_fraction - |W -
///   left_shoulder|` with `reach = upper_arm_length + forearm_length` of `suit` and `W` the wrist
///   of `supportHandTarget(suit, grip_box, weapon)`. Positive inside the reach share, 0 on it,
///   negative beyond. Pure.
/// \pre as `supportHandTarget`.
[[nodiscard]] MilliMeterF64 supportMargin(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                          weapon::WeaponType weapon,
                                          Vec3<Length> const& left_shoulder);

}  // namespace unbound
