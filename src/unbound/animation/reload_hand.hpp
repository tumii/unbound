#pragma once

#include <optional>

#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/reload_pose.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The left hand's reload props: the pistol magazine's path and the shotgun's breech break.
// Presentation only; pure.
namespace unbound {

/// \brief How far the pistol's magazine slides out of the grip, along the pistol's `-up`: twice
///   the magazine's `k_pistol_magazine_half_extents.up` plus 20 mm, so the out magazine is wholly
///   below the grip. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_out_mm =
    (2.0 * MilliMeterF64{k_pistol_magazine_half_extents.up}) + (20.0 * mm);

/// \brief How far the left hand drops (world `-z`) with the old magazine and brings the new one up
///   from. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_drop_mm = 150.0 * mm;

/// \brief The reload progress by which the left hand has reached its reload target (both
///   reloads), and the length of each fifth of the pistol's magazine schedule.
inline constexpr double k_reload_hand_in = 0.2;

/// \brief The reload progress from which the left hand returns to its normal hold (both reloads).
inline constexpr double k_reload_hand_out = 0.8;

static_assert(k_reload_pose_in == k_reload_hand_in,
              "the side arm's reload pose is fully in where the left hand reaches its target");
static_assert(k_reload_pose_out == k_reload_hand_out,
              "the side arm's reload pose eases out where the left hand returns");

/// \brief The magazine reload progress from which the magazine is seated again (not drawn
///   separately): `k_reload_hand_out`.
inline constexpr double k_pistol_magazine_seated_from = k_reload_hand_out;

/// \brief The shotgun break progress by which the barrels are fully open.
inline constexpr double k_shotgun_break_open_at = 0.25;

/// \brief The shotgun break progress from which the barrels close again.
inline constexpr double k_shotgun_break_close_from = 0.75;

namespace detail {

/// \brief The shotgun break's open share at progress `p`, with `a =
///   k_shotgun_break_open_at` (0.25) and `c = k_shotgun_break_close_from` (0.75): `p / a` on
///   `[0, a)`, `1` on `[a, c)`, `(1 - p) / (1 - c)` on `[c, 1]`; `p` is clamped to `[0, 1]`
///   first. In `[0, 1]`.
[[nodiscard]] double shotgunBreakShare(double p);

/// \brief `k_shotgun_break_deg` in radians.
[[nodiscard]] double shotgunBreakMaxRad();

/// \brief The centre of the loose magazine on the held magazine side arm `weapon` posed as `box`
///   at magazine reload progress `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on
///   (seated, part of the gun). With `S = triggerGripPoint(box, weapon) - box.up *
///   k_pistol_magazine_seat_drop` (seated: for the light pistol the centre of its seated magazine
///   part, `weaponMagazineBox`), `O = S - box.up * k_pistol_magazine_out_mm` (out) and `D = O - (0,
///   0, k_pistol_magazine_drop_mm)` (dropped, world `-z`), linear within each fifth: `[0, 0.2)` S
///   to O; `[0.2, 0.4)` O to D (the old magazine, gone at 0.4); `[0.4, 0.6)` D to O (the new one);
///   `[0.6, 0.8)` O to S. `p` below 0 counts as 0.
/// \pre `weapon` is `k_pistol` or `k_revolver`; `box` a pose of `weapon`'s envelope with unit
///   orthogonal axes.
[[nodiscard]] std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                               weapon::WeaponType weapon, double p);

/// \brief The shotgun's breech on the held shotgun `box` broken by `break_rad`: the mean of the
///   centres of the rear faces (`centre - forward * half_extents.forward`) of the `breaks` parts
///   of `weaponPartPoses(box, k_shotgun, 0, 0, break_rad)`, computed here from the modelling data
///   (the envelope half extents `(x, y, z) = box.half_extents`, hinge `(0, -y, -z)`) as `box.center
///   + box.up * (-y + y cos b) + box.forward * (-z + y sin b)` with `b = break_rad` (the barrels
///   fill the envelope's height and length, centred on its `up`/`forward` axes).
/// \pre `box` a pose of the shotgun's envelope (`half_extents` the envelope's) with unit
///   orthogonal axes.
[[nodiscard]] Vec3<Length> shotgunBreechPoint(WeaponBoxPose const& box, double break_rad);

}  // namespace detail

}  // namespace unbound
