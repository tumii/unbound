/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/suit/suit_type.hpp"

// The female body's breast form: a mirrored egg on the chest, body frame `(right, forward, up)` at
// rest, mm. Presentation only: render draws it, and the held-arm model keeps the support arm out
// of it; no sim rule reads it.
namespace unbound {
inline namespace modelling {

/// \brief One mirrored egg form, the right one, body frame at rest (mm): an ellipsoid with
///   semi-axes `radii` (right, forward, up) whose vertical semi-axis below the centre is
///   `radius_down` instead of `radii[2]`. The left form is its mirror in `right`.
struct EggForm {
    std::array<double, 3> center{};
    std::array<double, 3> radii{};
    double radius_down = 0.0;
};

/// \brief The breast size of a suit as a share of its stature (light, medium, heavy).
inline constexpr std::array<double, 3> k_bust_stature_share = {0.0475, 0.055, 0.0625};

/// \brief How far body-frame point `(right, forward, up)` lies outside both mirrored eggs of
///   `form`: `(|q| - 1) m`, `q = ((|right| - c[0]) / radii[0], (forward - c[1]) / radii[1], (up -
///   c[2]) / (up >= c[2] ? radii[2] : radius_down))`, `m` the smallest of the four semi-axes.
///   Negative inside, zero on the surface of the union of both mirrored eggs (the smaller of the
///   two eggs' values), even in `right`, never above the Euclidean distance to
///   the surface from outside. Pure.
/// \pre every semi-axis > 0; `center[0] >= 0`; finite point.
[[nodiscard]] double eggFormOutsideMm(EggForm const& form, double right, double forward, double up);

/// \brief The bust size `S = k_bust_stature_share[suit] * stature` of
///   `genderProportions(suit, Gender::k_female)` (mm). Pure.
/// \pre `suit` valid.
[[nodiscard]] double bustSizeMm(suit::SuitType suit);

/// \brief The right breast of `suit`'s female body: with `p = genderProportions(suit, k_female)`,
///   `S = bustSizeMm(suit)`, `U = round(chest_joint_up + 0.35 (shoulder_up -
///   chest_joint_up))`, `F = torsoHalfForwardAt(p, U)`: centre `(0.42 chest.top_half_right, F -
///   0.2 S, U)`, radii `(0.8 S, 0.75 S, 0.85 S)`, `radius_down = 0.85 S`. Pure.
/// \pre `suit` valid.
/// \detail Its apex `F + 0.55 S` lies in front of the chest; size and apex grow from light to
/// heavy.
[[nodiscard]] EggForm bustForm(suit::SuitType suit);

}  // namespace modelling
}  // namespace unbound
