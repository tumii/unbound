/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/animation/weapon_motion.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/kinematics/weapon_pose.hpp"

// How the shock baton is drawn during its swing: a rod with a thicker head at the front, in place
// of the flat box every melee weapon shares. Presentation only; nothing the simulation reads.
namespace unbound {

/// \brief The shock baton's rod radius during the swing (presentation only).
inline constexpr MilliMeterI32 k_shock_baton_rod_radius = 20 * mm;
/// \brief The shock baton's head radius; larger than the rod's.
inline constexpr MilliMeterI32 k_shock_baton_head_radius = 40 * mm;
/// \brief The length of the head at the baton's front once fully extended.
inline constexpr MilliMeterI32 k_shock_baton_head_length = 300 * mm;
static_assert(k_shock_baton_head_radius > k_shock_baton_rod_radius);

/// \brief The drawn parts of a slot's weapon `type` in its slot box `box`: exactly
///   `weaponPartPoses(box, type, spin_rad, fold, break_rad, carrier)`, except for the shock baton
///   swung out past its grip, which draws as a rod with a thick head.
/// \pre as `weaponPartPoses`: `box`'s axes unit and mutually orthogonal; `box.half_extents.z >= 0`.
/// \detail With `L = 2 * box.half_extents.z`: when `type == weapon::WeaponType::k_shock_baton` and
///   `L > k_melee_folded_length + 1 mm` (the swing's `meleeBladePose`; the rested grip, the grip in
///   hand and their blends are exactly `k_melee_folded_length` long and fall through), the result
///   is two `WeaponPartShape::k_cylinder` parts (count 2, no trigger box or rail), both with
///   `box.forward`, `box.right`, `box.up` and corner radius 0. With `rear = box.center -
///   box.forward * box.half_extents.z` (the hand end) and `h = min(k_shock_baton_head_length, L -
///   k_melee_folded_length)`:
///   - parts[0], the rod: centre `rear + forward * (L - h) / 2`, half extents
///     `(k_shock_baton_rod_radius, k_shock_baton_rod_radius, (L - h) / 2)`;
///   - parts[1], the head: centre `rear + forward * (L - h / 2)`, half extents
///     `(k_shock_baton_head_radius, k_shock_baton_head_radius, h / 2)`.
///   So the rod starts at `rear`, the head ends at `rear + forward * L` (the box's front face, the
///   swing's tip), the rod's front face is the head's rear face, `h > 0`, and `h ==
///   k_shock_baton_head_length` whenever `L >= k_melee_folded_length + k_shock_baton_head_length`.
///   `carrier`, `spin_rad`, `fold` and `break_rad` are not read in this case. Every other `type`,
///   and the baton at `L <= k_melee_folded_length + 1 mm`, returns `weaponPartPoses(...)`
///   unchanged. Pure.
[[nodiscard]] WeaponPartPoses drawnWeaponParts(WeaponBoxPose const& box, weapon::WeaponType type,
                                               double spin_rad, double fold, double break_rad,
                                               weapon::WeaponCategoryType carrier);

}  // namespace unbound
