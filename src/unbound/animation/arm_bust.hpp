/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suit_type.hpp"

// A core arm against the female breast form: how deep it lies inside, and the elbow swivel about
// the shoulder-to-wrist axis that brings it back within the allowance.
namespace unbound {

/// \brief How deep (mm) the female core arm may lie inside the breasts in a held pose.
inline constexpr double k_held_bust_overlap_mm = 10.0;

/// \brief The furthest (degrees, negative) `bustClearSwivelDeg` turns an elbow.
inline constexpr double k_bust_swivel_max_deg = -30.0;

/// \brief How deep (mm; negative when clear) the female core arm `arm` lies inside the female
///   breasts placed on `pose`'s chest bone: with `p = genderProportions(suit, Gender::k_female)`,
///   `K = pose.bones[k_chest]`, `J = suitSkeleton(suit).joint[k_chest]`, a world point `w` maps
///   to the body-frame point `b = (dot(w - K.origin, K.right), dot(w - K.origin, K.forward),
///   dot(w - K.origin, K.up)) + J` (mm). The result is the largest `r - eggFormOutsideMm(
///   bustForm(suit), b)` over:
///   - the upper arm: `ceil(|elbow - shoulder| / 5 mm - 1e-6) + 1` evenly spaced points from
///     `arm.shoulder` to `arm.elbow`, `r` linear from `p.upper_arm_radius.start` to `.end`;
///   - the elbow: `arm.elbow`, `r = p.elbow_joint_radius`;
///   - the forearm: the same spacing from `arm.elbow` to `arm.wrist`, `r` linear from
///     `p.forearm_radius.start` to `.end`.
///   A segment length within `5e-6` mm above a multiple of 5 mm counts as that multiple, so the
///   depth is invariant, up to rounding, under translating `pose` and `arm` together or turning
///   both about a vertical axis. `eggFormOutsideMm` takes `|right|`, so either arm is measured
///   against both breasts. Pure.
/// \pre `suit` valid; `pose`'s chest axes orthonormal; `arm` posed on `pose`.
[[nodiscard]] double heldArmBustDepthMm(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);

/// \brief `arm` with its elbow turned `deg` degrees about the unit axis `a` from `arm.shoulder`
///   to `arm.wrist`, right-handed: with `c` the elbow's foot on that axis, `u` the unit of
///   `elbow - c` and `r = |elbow - c|`, the elbow becomes `c + r (cos t u + sin t (a x u))`.
///   Computed in mm relative to `arm.shoulder`, so translating `arm` translates the result.
///   Every other member is copied, and `shoulder` and `wrist` are unchanged, so the upper-arm and
///   forearm lengths are kept. `deg == 0` or `r < 1e-9 mm` returns `arm` unchanged. Pure.
/// \pre `arm.shoulder != arm.wrist`.
[[nodiscard]] HumanArmPose swivelledElbow(HumanArmPose arm, double deg);

/// \brief The elbow swivel (degrees, in [k_bust_swivel_max_deg, 0]) that keeps `arm` within
///   `k_held_bust_overlap_mm` of the breasts on `pose`:
///   - 0 when `heldArmBustDepthMm(suit, arm, pose) <= k_held_bust_overlap_mm`;
///   - `k_bust_swivel_max_deg` when even `swivelledElbow(arm, k_bust_swivel_max_deg)` is deeper;
///   - otherwise an angle `t` in (k_bust_swivel_max_deg, 0) with `heldArmBustDepthMm(suit,
///     swivelledElbow(arm, t), pose) <= k_held_bust_overlap_mm`, found by 24 bisection steps on
///     [k_bust_swivel_max_deg, 0] keeping the clearing end, so `t` lies within 30 / 2^24 degrees
///     of the deeper end of the last bracket.
///   Pure.
/// \pre as `heldArmBustDepthMm`; `arm.shoulder != arm.wrist`.
[[nodiscard]] double bustClearSwivelDeg(suit::SuitType suit, HumanArmPose const& arm,
                                        SkeletonPose const& pose);

}  // namespace unbound
