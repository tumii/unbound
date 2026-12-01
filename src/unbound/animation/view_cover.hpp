/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <optional>
#include <vector>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"

// How much of the first-person view the held set covers: the share of a 64 x 36 grid of view rays
// (horizontal field of view 90 degrees, 16:9, the game's defaults) whose first hit within 3 m is
// the held gun, a human arm or hand, or the robot arm that holds the gun. The hold search
// (`tools/arm_layout`) and the hold tests measure every suit, gun and pitch with it. Presentation
// and tooling only; no simulation code reads it. Pure, deterministic.
namespace unbound {

/// \brief Columns of the view-ray grid.
inline constexpr int k_view_cover_columns = 64;

/// \brief Rows of the view-ray grid.
inline constexpr int k_view_cover_rows = 36;

/// \brief The horizontal field of view of the ray grid, degrees (the game's default `fov`).
inline constexpr double k_view_cover_fov_deg = 90.0;

/// \brief How far each view ray reaches: beyond every held part (the longest gun plus arm is under
///   1.6 m).
inline constexpr MilliMeterF64 k_view_cover_range_mm = 3000.0 * mm;

/// \brief Shares of the first-person view rays that hit the held set: `cover` every ray whose first
///   hit is any held solid, `gun` every ray whose first hit is a part of the held gun. Both in [0,
///   1], `gun <= cover`.
struct ViewCover {
    double cover = 0.0;
    double gun = 0.0;
};

/// \brief A capsule of the held set: the segment `a`-`b` grown by `radius`.
struct ViewCapsule {
    Vec3<Length> a;
    Vec3<Length> b;
    Length radius;
};

/// \brief A sphere of the held set.
struct ViewSphere {
    Vec3<Length> center;
    Length radius;
};

/// \brief The solids a view ray can hit: the held gun's parts as oriented boxes (empty when nothing
///   is held), the limbs as capsules and the hands as spheres.
struct HeldViewSolids {
    std::vector<WeaponBoxPose> gun;
    std::vector<ViewCapsule> capsules;
    std::vector<ViewSphere> spheres;
};

/// \brief The view cover of `solids` seen from `eye` looking along yaw `yaw_rad` and pitch
///   `pitch_rad`.
/// \detail With `f = aimDirFromYawPitch(yaw_rad, pitch_rad)`, `r = (sin yaw, -cos yaw, 0)` and `u
///   = cross(r, f)`, the ray of column `i` (0 at the left) and row `j` (0 at the top) leaves `eye`
///   along `unit(f + r * x_i + u * y_j)` with `x_i = (2 (i + 0.5) / k_view_cover_columns - 1) *
///   tan(45 deg)` and `y_j = (1 - 2 (j + 0.5) / k_view_cover_rows) * tan(45 deg) * 9 / 16` (pixel
///   centres; 90 degrees across, 16:9). A ray hits a solid at the smallest distance `t` in `[0,
///   k_view_cover_range_mm]` at which it lies inside or on it (`t = 0` when `eye` is inside): a
///   gun part as its oriented box (`center`, axes, `half_extents`), a capsule as the points within
///   `radius` of its segment, a sphere as the points within `radius` of its centre. `cover` counts
///   the rays that hit any solid, `gun` the rays whose nearest hit is a gun part (ties go to the
///   gun), each divided by `k_view_cover_columns * k_view_cover_rows`. A box filling the view gives
///   `gun == cover == 1`; no solid gives 0 and 0. Pure, deterministic.
/// \pre `eye` finite; every capsule's and sphere's radius >= 0; every gun part's axes unit and
///   orthogonal.
[[nodiscard]] ViewCover viewCoverOf(Vec3<Length> const& eye, double yaw_rad, double pitch_rad,
                                    HeldViewSolids const& solids);

/// \brief The held set of a posed hold of `suit`: when `gun` is engaged (the held box of `weapon`
///   on `carrier`), the parts of `weaponPartPoses(*gun, weapon, 0, 0, 0, carrier)` (the trigger box
///   or the rail included), each as its oriented box, a cylinder's or frustum's two radial extents
///   both the larger of them (the drawn gun, not its envelope: an impaler's envelope bounds its
///   limbs at every roll); both arms of `arms` as their upper arm (shoulder to elbow) and forearm
///   (elbow to wrist) capsules, each grown by its core radius' larger end plus half the suit's
///   `inflation` (the drawn arm's widest), and their hands as spheres on `palmCenter` of radius
///   `suitHand(suit).palm_half.forward` (the palm's largest half extent); then, when `robot` is
///   engaged (the joints root, elbow, effector of the robot arm that holds the gun), its two
///   segments as capsules grown by `k_utility_arm_segment_radius`. Capsules in the order left
///   upper arm, left forearm, right upper arm, right forearm, robot segments; spheres left then
///   right. Pure.
/// \pre `suit` valid; `gun`'s axes unit and orthogonal.
[[nodiscard]] HeldViewSolids heldViewSolidsOf(
    suit::SuitType suit, std::optional<WeaponBoxPose> const& gun, weapon::WeaponType weapon,
    weapon::WeaponCategoryType carrier, HumanArmPoses const& arms,
    std::optional<std::array<Vec3<Length>, 3>> const& robot);

/// \brief The held set of `state` in a settled hold (no switch, reload or melee swing in flight),
///   at zero `BodyMotion`, aimed by `weaponAimOf(state)`, as `heldViewSolidsOf(suit, G, w, c, A,
///   R)` places it, with `w` the current slot's weapon and `c = carrierClass(...)` of that slot:
///   - `G`: `firingWeaponPose(state, aim, current)` when the current slot holds a gun: `c` has a
///     hold class (`holdClass(c)` engaged: side arm, small, medium, large or the arm) and the gun a
///     grip on it (`weaponTriggerBox(w, c)` or `weaponRail(w, c)` engaged); else none (an empty
///     slot, melee, a throwable in the arm slot);
///   - `A`: both human arms of `settledHoldArms(state, aim, G)` (a default box when no gun is
///     held);
///   - `R`: when the current slot holds a gun on `k_arm` or `k_large`, that robot arm at full
///     ready (`armReadyPose(state, aim, s, w, 1).joint`, `s` +1 for the arm, -1 for the large
///     carrier); else none.
///   Pure.
/// \pre `state.spawn.suit_type` valid; `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] HeldViewSolids heldViewSolids(PlayerState const& state);

/// \brief The view cover of `state` in first person: `viewCoverOf(eyePoint(state),
///   yawFromQuantum(state.live.look.view_yaw), pitchFromQuantum(state.live.look.view_pitch),
///   heldViewSolids(state))` (the posed head, FOV 90 degrees, 16:9, 64 x 36 rays through pixel
///   centres, 3 m), at zero `BodyMotion`.
/// \detail `cover` counts rays whose first hit is the held gun, either human arm or hand, or the
///   utility arm or large carrier when they hold the gun; `gun` counts rays whose first hit is
///   the held gun. A state holding nothing (empty slot, melee) has `gun == 0` and counts only arms
///   and hands. Pure; deterministic.
/// \pre as `heldViewSolids`.
[[nodiscard]] ViewCover viewCover(PlayerState const& state);

}  // namespace unbound
