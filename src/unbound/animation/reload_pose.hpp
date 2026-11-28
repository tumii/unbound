#pragma once

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

// The side arm's reload pose: during a pistol or revolver magazine reload the drawn gun and the
// arms holding it take the settled side-arm hold of a reload pitch the left hand can work at.
// Presentation only; pure.
namespace unbound {

/// \brief A side arm's reload band: the view elevations (degrees) at which its settled hold lets
///   the left hand do the whole reload. `lo_deg <= 0 <= hi_deg`.
struct ReloadPitchBand {
    double lo_deg;
    double hi_deg;
};

/// \brief The reload progress by which the reload pose is fully in; equal to the left hand's
///   reload window `k_reload_hand_in` (static_asserted in reload_hand.hpp).
inline constexpr double k_reload_pose_in = 0.2;

/// \brief The reload progress from which the reload pose eases out; equal to the left hand's
///   reload window `k_reload_hand_out` (static_asserted in reload_hand.hpp).
inline constexpr double k_reload_pose_out = 0.8;

/// \todo ISSUE 26-11-29-01 Decide: side-arm reload hold covers the first-person view looking far
/// down
/// \brief The reload band of `weapon` held by `suit`: per suit (light, medium, heavy) the pistol's
///   {-31, 31}, {-39, 29}, {-7, 82} and the revolver's {-43, 54}, {-32, 77}, {-64, 67} (measured:
///   the bands over which the left hand's reload path keeps reach, clearance and the joint limits
///   on the settled hold). Every band contains 0. Pure.
/// \pre `weapon` is `k_pistol` or `k_revolver`; `suit` valid.
[[nodiscard]] ReloadPitchBand reloadPitchBand(suit::SuitType suit, weapon::WeaponType weapon);

/// \brief How far the reload pose is in at magazine reload progress `progress`: with `p =
///   clamp(progress, 0, 1)` and `h(x) = x * x * (3 - 2 * x)`, `h(p / k_reload_pose_in)` for `p <
///   k_reload_pose_in`, 1 for `k_reload_pose_in <= p <= k_reload_pose_out`, `h((1 - p) / (1 -
///   k_reload_pose_out))` for `p > k_reload_pose_out`. In [0, 1]; 0 exactly at `p <= 0` and `p >=
///   1`; non-decreasing on [0, 0.2], non-increasing on [0.8, 1]; `share(p) == share(1 - p)`.
///   Continuous with continuous slope. Pure.
[[nodiscard]] double reloadPoseShare(double progress);

/// \brief The aim the current side arm is held and drawn at during its magazine reload at `now`.
///   Engaged when `reloadMotion(state, now)` (weapon_progress.hpp) is engaged, the current slot's
///   weapon `w` is `k_pistol` or `k_revolver`, and `carrierClass(suit, weapons, current)` is
///   `k_side_arm`. Otherwise it returns `aim` unchanged: no reload; a shotgun or another weapon;
///   another carrier; a switch in progress, during which `reloadMotion` is never engaged.
///   When engaged, with `e = detail::aimElevationDeg(aim.frame)`, `b = reloadPitchBand(suit, w)`,
///   `r = clamp(e, b.lo_deg, b.hi_deg)` and `s = reloadPoseShare(progress)`: `aim` unchanged
///   (every member equal) when `s == 0` or `r == e`; otherwise `aim` with `frame = H cos(q) +
///   (0, 0, 1) sin(q)`, where `q = e + (r - e) s` in degrees and `H =
///   detail::headingBasis(aim.frame).horizontal`. `target` and `large_frame` are unchanged. So the
///   frame is unit, has `aim.frame`'s heading and the elevation `q`; at `s == 1` the elevation is
///   `r`. Pure.
/// \pre `aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; `now >= *state.live.slots.switched_at` when set.
/// \detail `heldWeaponPose`, `firingWeaponPose` and `holdElbowPole` read the side arm's aim only
///   through its frame, and `torsoSkeletonPose` only through its heading. So the result poses
///   the gun and the right arm as the settled hold at elevation `q`, on an unmoved body.
[[nodiscard]] WeaponAim reloadHoldAim(PlayerState const& state, WeaponAim const& aim,
                                      TickPoint now);

}  // namespace unbound
