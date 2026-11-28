#pragma once

#include <optional>

#include "src/unbound/animation/hand_target.hpp"
#include "src/unbound/animation/reload_pose.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"

// The left hand's reload props: the pistol magazine's path, the revolver's drum swap and the
// shotgun's breech break.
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

/// \brief How far below the right fist the pistol's magazine slides before it turns back: its top
///   face this far below the fist's lowest point. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_clearance = 10.0 * mm;

/// \brief The reload progress at which the pistol's magazine is fully out and turns back in.
inline constexpr double k_pistol_magazine_turn = 0.4;

/// \brief How far below the seated magazine's position the left palm stops: the last this much
///   of the insertion the magazine slides in alone. Engineering (clear of the right arm on every
///   suit).
inline constexpr MilliMeterF64 k_pistol_magazine_hand_gap = 20.0 * mm;

/// \brief How far the revolver's drum stands clear of the frame's side face when out:
///   the drum's travel is `k_revolver_frame_half_width + k_revolver_drum_radius + this` (71 mm).
inline constexpr MilliMeterF64 k_revolver_drum_clearance = 10.0 * mm;

/// \brief How far further left of the drum's approach point the left hand fetches the new drum.
inline constexpr MilliMeterF64 k_revolver_drum_fetch = 60.0 * mm;

/// \brief How far (world `-z`) the ejected drum drops over its flight.
inline constexpr MilliMeterF64 k_revolver_drum_fall = 150.0 * mm;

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

/// \brief The pistol magazine's travel out of the grip for `suit`: `grip_span + palm_half.right`
///   of `suitHand(suit)` (the right fist's lowest point below the gun's bottom face) plus
///   `k_pistol_magazine_clearance`.
/// \pre `suit` valid.
[[nodiscard]] Length pistolMagazineTravel(suit::SuitType suit);

/// \brief The loose pistol magazine's centre on the reload gun `box` at magazine reload progress
///   `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on (seated, part of the gun).
///   With `S = triggerGripPoint(box, k_pistol) - box.up * k_pistol_magazine_seat_drop` (the seated
///   magazine's centre) and `T = pistolMagazineTravel(suit)`: `S - box.up * T * q / 0.4` for `q <
///   0.4` and `S - box.up * T * (0.8 - q) / 0.4` for `0.4 <= q < 0.8`, `q = max(p, 0)`. So it is
///   `S` at `p = 0`, `S - box.up * T` at 0.4, and tends to `S` as `p -> 0.8`.
/// \pre `box` a pose of the pistol's envelope with unit orthogonal axes; `suit` valid.
[[nodiscard]] std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                               suit::SuitType suit, double p);

/// \brief The left hand's reload target on the pistol `box` at progress `p` (every `p`): with
///   `S`, `T` as `pistolMagazineCenter`, `d` the magazine's depth (`T * q / 0.4`, `T * (0.8 - q) /
///   0.4`, or 0 from 0.8) and `c = suitHand(suit).palm_half.up`: palm `S - box.up * (max(d,
///   k_pistol_magazine_hand_gap) + k_pistol_magazine_half_extents.up + c)`, `forward =
///   box.forward`, `up = -box.up` (palm up), grip `k_open`. So, where `d >= 20 mm`, the palm's
///   inner face (`palm + box.up * c`) lies on the magazine's bottom face; below that depth (also
///   from 0.8 on) the palm stays at the 20 mm position.
/// \pre as `pistolMagazineCenter`.
[[nodiscard]] HandTarget pistolMagazineHand(WeaponBoxPose const& box, suit::SuitType suit,
                                            double p);

/// \brief The seated drum's centre on the revolver `box`: part 5 of `weaponPartPoses(box,
///   k_revolver, 0, 0, 0, k_side_arm)` (weapon_motion.hpp), computed here from
///   `weaponParts(k_revolver)[5]` (its offset rolled by its own roll about its spin axis, placed
///   in `box`'s frame).
/// \pre `box` a pose of the revolver's envelope with unit orthogonal axes.
[[nodiscard]] Vec3<Length> revolverDrumSeat(WeaponBoxPose const& box);

/// \brief The ejected drum's centre at progress `p`, `nullopt` from 0.4: with `S =
///   revolverDrumSeat(box)`, `T = k_revolver_frame_half_width + k_revolver_drum_radius +
///   k_revolver_drum_clearance` and `q = max(p, 0)`: `S + box.right * T * q / 0.2` for `q < 0.2`;
///   `S + box.right * T * (1 + s) - (0, 0, k_revolver_drum_fall) * s * s` with `s = (q - 0.2) /
///   0.2` for `0.2 <= q < 0.4`. Continuous on [0, 0.4); `S` at 0.
/// \pre as `revolverDrumSeat`.
[[nodiscard]] std::optional<Vec3<Length>> revolverOldDrumCenter(WeaponBoxPose const& box, double p);

/// \brief The new drum's centre at progress `p`, engaged exactly for `0.4 <= p < 0.8`: with `S`,
///   `T` as above, `A = S - box.right * T`, `D = A - box.right * k_revolver_drum_fetch`: `D + (A -
///   D) (p - 0.4) / 0.2` on [0.4, 0.6), `A + (S - A) (p - 0.6) / 0.2` on [0.6, 0.8). Tends to `S`
///   as `p -> 0.8`.
/// \pre as `revolverDrumSeat`.
[[nodiscard]] std::optional<Vec3<Length>> revolverNewDrumCenter(WeaponBoxPose const& box, double p);

/// \brief The left hand's reload target on the revolver `box` at progress `p` (every `p`): with
///   `C` the carry point (`A` for `q < 0.2`, `A -> D` linear on [0.2, 0.4), `D -> A` on [0.4,
///   0.6), `A -> S` on [0.6, 0.8), `S` from 0.8; `q = max(p, 0)`; `C ==
///   *revolverNewDrumCenter(box, p)` wherever that is engaged) and `c =
///   suitHand(suit).palm_half.up`: palm `C - box.right * (k_revolver_drum_radius + c)`, `forward =
///   box.forward`, `up = -box.right`, grip `k_open`. So the palm's inner face touches the drum's
///   left side.
/// \pre as `revolverDrumSeat`; `suit` valid.
[[nodiscard]] HandTarget revolverDrumHand(WeaponBoxPose const& box, suit::SuitType suit, double p);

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
