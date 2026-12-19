/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "src/unbound/render/seat_form.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/suit/female_bust.hpp"

// The female forms: the breasts on the chest, the glutes and the hip flares on the pelvis of the
// female body, as mirrored egg forms the female undersuit joins to its host parts. Drawn only.
// Pure; standard library and the suit tables only. Body frame `(right, forward, up)` at rest, mm.
// At rest every glute and flare surface point stays at least `k_seat_clear_mm` off every stow
// solid of `armLayoutStowsAt(suit, stow_floor_up)`, no orb ball of `suitThrusters(suit)` enters a
// glute or flare deeper than 2 mm, and no such point lies deeper than
// `k_female_seat_column_overlap_mm` inside a firable rest exhaust column.
namespace unbound::render3d {

using unbound::bustForm;
using unbound::bustSizeMm;
using unbound::EggForm;
using unbound::eggFormOutsideMm;
using unbound::k_bust_stature_share;

/// \brief The female hip radius as a share of the thigh's start radius: the glutes and the flare
///   size themselves from it.
inline constexpr double k_female_hip_share = 1.07;
/// \brief How far (mm) a glute's rearmost point lies in front of the pack's rear face.
inline constexpr double k_glute_pack_inset_mm = 5.0;
/// \brief How much (share) the hip flare widens the outer hip `hip_half_width + T`.
inline constexpr double k_flare_hip_share = 0.05;
/// \brief The smooth-union width (mm) joining the flare to the glute.
inline constexpr double k_flare_blend_mm = 30.0;
/// \brief The smooth-union width (mm) joining the female seat to the pelvis undersuit.
inline constexpr double k_female_seat_blend_mm = 40.0;
/// \brief The smooth-union width (mm) joining the right and the left glute across the midline in
///   `femaleSeatOutsideMm`: it closes the narrow midline gap between the cheeks.
inline constexpr double k_glute_midline_blend_mm = 12.0;
/// \brief The bust's smooth-union width with the chest as a share of the bust size `S`.
inline constexpr double k_bust_blend_share = 0.4;
/// \brief How deep (mm) a glute or flare surface point may lie inside a firable rest exhaust column
///   (`exhaustCarveMm` over `suitExhaustRays`): the accepted overlap.
inline constexpr double k_female_seat_column_overlap_mm = 27.0;

/// \brief `T = round(k_female_hip_share * thigh_radius.start)` of `suit`'s female proportions (mm).
/// \pre `suit` valid.
[[nodiscard]] double femaleHipRadiusMm(suit::SuitType suit);

/// \brief `k_bust_blend_share * S` of `bustForm(suit)` (mm).
/// \pre `suit` valid.
[[nodiscard]] double bustBlendMm(suit::SuitType suit);

/// \brief The right female glute: with `T = femaleHipRadiusMm(suit)`, `H` the centre of the right
///   `k_hip_joint` of `genderCoreBody(suit, k_female)` and `P` the rear face (`a.forward -
///   half_extents.forward`) of its `k_backpack`: centre `(0.5 (H.right + 0.9 * 0.95 T), P +
///   k_glute_pack_inset_mm + T, H.up - 0.1 T)`, radii `(0.95 T, T, T)`, `radius_down = 1.15 T`.
///   Pure.
/// \pre `suit` valid.
/// \detail Its rearmost point lies exactly `k_glute_pack_inset_mm` in front of the pack's rear
///   face; round on top, longer below (`radius_down > radii[2]`). The two cheeks nearly meet at
///   `right = 0`: they overlap on the heavy and leave a midline gap `2 (center[0] - radii[0])` of
///   at most 3 mm on the light and medium, which `femaleSeatOutsideMm` closes.
[[nodiscard]] EggForm femaleGluteForm(suit::SuitType suit);

/// \brief The right hip flare: with `T`, `H` as `femaleGluteForm` and `w = hip_half_width`: outer
///   edge `o = (1 + k_flare_hip_share)(w + T)`; centre `(o - 0.6 T, H.forward - 0.15 T, H.up -
///   0.3 T)`, radii `(0.6 T, 0.75 T, 1.4 T)`, `radius_down = 1.4 T`. Pure.
/// \pre `suit` valid.
/// \detail Its outermost point `o` lies `k_flare_hip_share` beyond `w + T`.
[[nodiscard]] EggForm hipFlareForm(suit::SuitType suit);

/// \brief Value (mm, negative inside) of the female seat: `smin(G, eggFormOutsideMm(flare, ·),
///   k_flare_blend_mm)` with `smin(f, g, k) = min(f, g) - max(k - |f - g|, 0)^2 / (4k)` and `G =
///   smin(g(right), g(-right), k_glute_midline_blend_mm)`, `g(x)` the right glute's egg value with
///   `x` in place of `|right|` (one cheek): the two cheeks joined smoothly across the midline.
///   `G` equals `eggFormOutsideMm(glute, ·)` where the two cheeks' values differ by at least
///   `k_glute_midline_blend_mm`. Even in `right`; never above either egg's value. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double femaleSeatOutsideMm(suit::SuitType suit, double right, double forward,
                                         double up);

/// \brief The female seat filled out toward the hip ball: `seatJoinOutsideMm`'s rule
///   (render/seat_form.hpp) with `S = femaleSeatOutsideMm(suit, ·)` and the hip ball of
///   `genderCoreBody(suit, k_female)` (`b = min(hip_joint_radius, thigh start radius)`). Never
///   above `femaleSeatOutsideMm`; equal to it where `|S - B| >= k_seat_hip_blend_mm`. Pure.
/// \pre `suit` valid; finite point.
[[nodiscard]] double femaleSeatJoinOutsideMm(suit::SuitType suit, double right, double forward,
                                             double up);

/// \brief The axis-aligned box holding every point where `femaleSeatJoinOutsideMm(suit, ·) <= 0`
///   or `smin` of it with any solid by `k_female_seat_blend_mm` can be negative outside that
///   solid: both glutes and both flares, each egg's centre plus and minus each semi-axis
///   (`radius_down` below) grown by `semi-axis * D / m`, `m` the egg's smallest semi-axis and `D
///   = (k_flare_blend_mm + k_glute_midline_blend_mm + k_seat_hip_blend_mm +
///   k_female_seat_blend_mm) / 4` the largest drop of those values below the egg's own; joined.
///   Symmetric in `right`. Pure.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds femaleSeatJoinBounds(suit::SuitType suit);

/// \brief The box holding every point where `smin(eggFormOutsideMm(bustForm(suit), ·), f,
///   bustBlendMm(suit))` can be negative outside a solid `f`: both breasts grown per axis as
///   `femaleSeatJoinBounds` with `D = bustBlendMm(suit) / 4`. Symmetric in `right`. Pure.
/// \pre `suit` valid.
[[nodiscard]] SeatBounds bustBounds(suit::SuitType suit);

}  // namespace unbound::render3d
