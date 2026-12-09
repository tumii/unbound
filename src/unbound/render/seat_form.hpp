/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/suit/suit_type.hpp"

// The seat form: the two glutes every mesh suit carries behind its hips, so the thighs flow into
// the lower torso. Drawn only: the pelvis base is meshed as the smooth union of its solid with the
// form, and what lies on the lower back (main-thruster trunks, pelvis plates) is cast onto it. The
// box model of the suit does not hold it. Pure; standard library and the suit tables only.
namespace unbound::render3d {

/// \brief How far a glute's rearmost point stands behind the back plane the core pelvis's bottom
///   and the thigh share, in thigh radii (engineering).
inline constexpr double k_seat_bulge_share = 0.5;
/// \brief How far a glute's lower edge lies below the hip joint, in thigh radii (engineering).
inline constexpr double k_seat_fold_share = 0.6;
/// \brief How far a glute's upper edge lies above the stow floor, in thigh radii (engineering).
inline constexpr double k_seat_top_share = 0.5;
/// \brief A glute's half width in thigh radii: at 1 its outer edge lies on the thigh's outer side
///   (engineering).
inline constexpr double k_seat_width_share = 0.85;
/// \brief The width (mm) of the smooth union that joins the glutes to the pelvis (engineering).
inline constexpr double k_seat_blend_mm = 20.0;
/// \brief The least rest distance (mm) from a glute to an orb or a stowed gun (engineering).
inline constexpr double k_seat_clear_mm = 15.0;
/// \brief How deep (mm) a pelvis base or muscle vertex of the seat form may lie inside a firable
///   rest exhaust column (the checked rays of `buildSuitMeshes`, render/suit_mesh.hpp;
///   `exhaustCarveMm`, animation/thruster_housing.hpp): an accepted overlap, a margin above the
///   deepest measured: 9.5 mm on the light (every faction, in the column of the opposite inner
///   main) and 12.0 mm on the medium (in a cell column of the opposite upper main beside its
///   inward-down jet); the heavy stays outside every column.
/// \todo ISSUE 26-11-16-13 Thruster firing positions redone with the seat form and the final roots
inline constexpr double k_seat_column_overlap_mm = 13.0;

/// \brief The width (mm) of the fillet between a glute and the hip ball beside it (engineering):
///   wider than `k_seat_blend_mm`, the two meet at a shallow angle.
inline constexpr double k_seat_hip_blend_mm = 24.0;
/// \brief One glute of a suit: an ellipsoid fixed to the pelvis, body frame `(right, forward, up)`
///   at rest, mm; the right one. The left is its mirror in `right`.
struct SeatForm {
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
};

/// \brief The right glute of `suit`.
/// \pre `suit` valid.
/// \detail With `H` the centre of the right `k_hip_joint` part of `suitCoreBody(suit)`, `t =
///   thigh_radius.start` of the suit's body proportions and `F = stow_floor_up`: `fold = H.up -
///   k_seat_fold_share t`, `top = F + k_seat_top_share t`; `radii = (k_seat_width_share t, t,
///   (top - fold) / 2)`; `center = (H.right, H.forward - k_seat_bulge_share t, (top + fold) /
///   2)`. So its rearmost point lies `k_seat_bulge_share t` behind the back plane the core pelvis's
///   bottom and the thigh share, its outer side at most on the thigh's outer side, its lower edge
///   below the hip joint and its upper edge above the stow floor; every size grows from the light
///   to the heavy. At rest it stays clear of every orb of `suitThrusters(suit)` (centre distance
///   less radius) and of every stow solid of `armLayoutStowsAt(suit, F)` by at least
///   `k_seat_clear_mm`. Pure, deterministic.
[[nodiscard]] SeatForm seatForm(suit::SuitType suit);

/// \brief A lower bound of how far body-frame point `(right, forward, up)` lies outside both
///   glutes of `suit`: `(|q| - 1) min(radii)` with `q = ((|right| - c.right) / r.right, (forward -
///   c.forward) / r.forward, (up - c.up) / r.up)`. Negative inside, zero on the surface, never
///   above the Euclidean distance outside (so `surfaceHit` may take it), even in `right`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double seatFormOutsideMm(suit::SuitType suit, double right, double forward,
                                       double up);

/// \brief Signed value (mm, negative inside) of the glutes of `suit` filled out toward the hip
///   balls beside them, at body-frame point `(right, forward, up)`: `S - max(k_seat_hip_blend_mm -
///   |S - B|, 0)² / (4 k_seat_hip_blend_mm)`, `S = seatFormOutsideMm(suit, ·)`, `B = |p - H| - b`,
///   `p = (|right|, forward, up)`, `H` the centre of the right `k_hip_joint` part of
///   `suitCoreBody(suit)`, `b = min(its radius, the core right thigh's start radius)` (the hip ball
///   as the plated suits draw it).
/// \detail So the solid is the glutes filled out by a value drop of up to
///   `k_seat_hip_blend_mm / 4` where a glute's surface crosses the hip ball's: a fillet in the
///   crease between cheek and ball, deepest on the crossing line and fading out on both sides;
///   the ball itself is not part of the solid. The ball turns with the thigh about `H`
///   unchanged, so the fillet fits it in every pose. Never above `seatFormOutsideMm`, and equal
///   to it where `|S - B| >= k_seat_hip_blend_mm`; even in `right`. Not a distance bound: its
///   slope reaches 2, so a cast (`surfaceHit`) takes half of it. Pure.
/// \pre `suit` valid; finite point.
/// \todo ISSUE 26-11-16-15 Seat form leftovers
[[nodiscard]] double seatJoinOutsideMm(suit::SuitType suit, double right, double forward,
                                       double up);

/// \brief The axis-aligned box both glutes lie in: `low`, `high` as `(right, forward, up)`,
///   symmetric in `right`.
struct SeatBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The bounds of both glutes of `suit`: the right glute's centre plus and minus its radii,
///   joined with its mirror in `right`. Pure.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds seatFormBounds(suit::SuitType suit);

/// \brief The bounds of the solid of `seatJoinOutsideMm`: `seatFormBounds(suit)` grown on both
///   sides of each axis by `r k_seat_hip_blend_mm / (4 m)`, `r` the glute's radius on that axis
///   and `m` its smallest radius; symmetric in `right`. Pure.
/// \detail Holds the whole solid: `seatJoinOutsideMm` lies at most `k_seat_hip_blend_mm / 4`
///   below `seatFormOutsideMm`, so the solid lies where `seatFormOutsideMm <=
///   k_seat_hip_blend_mm / 4`, the glute scaled about its centre by `1 + k_seat_hip_blend_mm /
///   (4 m)`.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds seatJoinBounds(suit::SuitType suit);

}  // namespace unbound::render3d
