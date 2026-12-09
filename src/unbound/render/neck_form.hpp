/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/suit/suit_type.hpp"

// The neck form: one fillet per side at the neck's base, fixed to the chest, so the neck widens
// into the shoulders. Drawn only: the yoke's base is meshed as the smooth union of its solid with
// the form. The form is cut by the space the helmet sweeps through over the look rig's head
// range. The box model of the suit does not hold it. Pure.
namespace unbound::render3d {

/// \brief The fillet's radius at the neck, in neck radii (engineering).
inline constexpr double k_neck_fillet_radius_share = 0.5;
/// \brief The fillet's radius toward the shoulder, in neck radii (engineering).
inline constexpr double k_neck_fillet_end_radius_share = 0.3;
/// \brief How far `right` of the mirror plane the fillet's neck end lies, in neck radii
///   (engineering).
inline constexpr double k_neck_fillet_out_share = 1.15;
/// \brief How far behind the neck's axis the fillet's neck end lies, in neck radii (engineering).
inline constexpr double k_neck_fillet_back_share = 0.6;
/// \brief How far below the yoke's top the fillet's neck end lies, in neck radii (engineering).
inline constexpr double k_neck_fillet_sink_share = 0.3;
/// \brief The `right` of the fillet's shoulder end as a share of `shoulder_half_width`
///   (engineering).
inline constexpr double k_neck_fillet_reach_share = 0.8;
/// \brief The distance (mm) the form keeps from the helmet's sweep (engineering).
inline constexpr double k_neck_fillet_gap_mm = 8.0;
/// \brief The width (mm) of the smooth maximum that cuts the form by the helmet's sweep
///   (engineering).
inline constexpr double k_neck_fillet_cut_round_mm = 10.0;
/// \brief The width (mm) of the smooth union that joins the form to the yoke (engineering).
/// \detail The union is the polynomial smooth minimum `min(a, b) - max(k - |a - b|, 0)^2 / (4 k)`
///   with `a` the yoke's outside value, `b` the form's (`neckFormOutsideMm`) and `k` this width:
///   it equals `min(a, b)` where the two differ by `k` or more and lies at most `k / 4` below it.
/// \todo ISSUE 26-11-18-06 Neck fillet: double ridge from behind, start-up cost
inline constexpr double k_neck_fillet_blend_mm = 20.0;
/// \brief The head pitch step (degrees) of the helmet's sweep.
inline constexpr double k_neck_sweep_step_deg = 1.0;
/// \brief The least distance (mm) a yoke base vertex of the form keeps from the drawn helmet
///   shell at every head pitch of the look rig's range (engineering).
inline constexpr double k_neck_fillet_clear_mm = 2.0;

/// \brief The right fillet of a suit: a round cone from `a` (radius `radius_a`) to `b` (radius
///   `radius_b`), body frame `(right, forward, up)` at rest, mm. The left is its mirror in `right`.
struct NeckFillet {
    std::array<double, 3> a{};
    std::array<double, 3> b{};
    double radius_a = 0.0;
    double radius_b = 0.0;
};

/// \brief The right fillet of `suit`.
/// \pre `suit` valid.
/// \detail With `p` the suit's body proportions, `r = p.neck_radius`, `T = p.yoke_bottom_up + 2 *
///   p.yoke_half.up`: `a = (k_neck_fillet_out_share r, -k_neck_fillet_back_share r, T -
///   k_neck_fillet_sink_share r)`, `radius_a = k_neck_fillet_radius_share r`; `b =
///   (k_neck_fillet_reach_share p.shoulder_half_width, p.yoke_forward, p.shoulder_up)`, `radius_b
///   = k_neck_fillet_end_radius_share r`. Both `a` and `b` lie inside the core yoke
///   (`bodyPartOutsideMm` of the `k_yoke` part of `suitCoreBody(suit)` negative); `radius_a >
///   radius_b`; every size grows from the light to the heavy. Pure, deterministic.
[[nodiscard]] NeckFillet neckFillet(suit::SuitType suit);

/// \brief The rest-frame point of the head bone that lies at body point `(right, forward, up)`
///   (mm, body frame at rest, chest unmoved) when the head is pitched by `head_pitch` (radians,
///   positive up, relative to the chest) and the neck by `lookNeckPitch(head_pitch)`.
/// \pre `suit` valid; finite input.
/// \detail With `N`, `H` the rest joints of `k_neck` and `k_head`, `L = H.up - N.up`, `n =
///   lookNeckPitch(head_pitch)`, `O = N + (0, -sin(n) L, cos(n) L)` (the posed head joint), `d =
///   point - O`: the result is `H + (d.right, d . (0, cos θ, sin θ), d . (0, -sin θ, cos θ))`,
///   `θ = head_pitch`. The inverse of how `torsoSkeletonPose` carries a head point for a motion
///   with that head pitch and neck pitch and nothing else. At `head_pitch == 0` the point itself.
///   Distances between two points are preserved. Pure.
[[nodiscard]] std::array<double, 3> neckHeadRestPoint(suit::SuitType suit, double right,
                                                      double forward, double up, double head_pitch);

/// \brief How far body-frame point `(right, forward, up)` lies outside the drawn helmet shell at
///   the head pitch that brings the shell nearest: the least `helmetShellOutsideMm(suit,
///   neckHeadRestPoint(suit, ·, θ))` over `θ = k_look_neck_up_limit_deg - i *
///   k_neck_sweep_step_deg` degrees, `i = 0, 1, ...` while `θ >= -k_look_neck_down_limit_deg`,
///   and `θ = -k_look_neck_down_limit_deg` itself. Negative where the helmet passes. Never above
///   `helmetShellOutsideMm(suit, ·)` at the point itself (the level look is one of the pitches).
///   Even in `right`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double helmetSweepOutsideMm(suit::SuitType suit, double right, double forward,
                                          double up);

/// \brief Signed value (mm, negative inside) of both fillets of `suit` cut by the helmet's sweep,
///   at body-frame point `(right, forward, up)`.
/// \pre `suit` valid; finite point.
/// \detail With `C` the exact distance to the round cone `neckFillet(suit)` at `(|right|,
///   forward, up)`: when `C >= 2 k_neck_fillet_blend_mm` the value is `C` (the sweep is not
///   evaluated); otherwise `smax(C, k_neck_fillet_gap_mm - helmetSweepOutsideMm(suit, ·),
///   k_neck_fillet_cut_round_mm)`, `smax(f, g, k) = max(f, g) + max(k - |f - g|, 0)² / (4 k)`.
///   So: never below `C` (the solid lies inside the cones); every point with a value `<= 0` has
///   `helmetSweepOutsideMm >= k_neck_fillet_gap_mm`; even in `right`. Pure.
[[nodiscard]] double neckFormOutsideMm(suit::SuitType suit, double right, double forward,
                                       double up);

/// \brief The axis-aligned box both fillets lie in: `low`, `high` as `(right, forward, up)`,
///   symmetric in `right`: the two cone ends plus and minus their radii, joined with the mirror.
struct NeckFormBounds {
    std::array<double, 3> low{};
    std::array<double, 3> high{};
};

/// \brief The bounds of both fillets of `suit`. Every point with `neckFormOutsideMm <= 0` lies in
///   them. Pure.
/// \pre `suit` valid.
[[nodiscard]] NeckFormBounds neckFormBounds(suit::SuitType suit);

}  // namespace unbound::render3d
