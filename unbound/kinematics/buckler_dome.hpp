/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/suit.hpp"

// The raised buckler's dome as the simulation and the drawing share it: a half ball in front of
// its wielder, centred on the capsule centre (`bucklerCentreMm`), facing the committed look.
namespace unbound {

/// \brief The dome's radius over half the suit capsule's height: 1.1.
inline constexpr double k_buckler_dome_margin_scale = 1.1;

/// \brief The dome's radius for `suit`: `suitCapsule(suit).heightMm() / 2 *
///   k_buckler_dome_margin_scale`. Larger than half the capsule's height, so every point of the
///   capsule lies within it of the capsule's centre (`bucklerCentreMm`). Pure.
/// \pre `suit` valid.
[[nodiscard]] inline Length bucklerDomeRadius(suit::SuitType suit) {
    return suitCapsule(suit).heightMm() / 2.0 * k_buckler_dome_margin_scale;
}

}  // namespace unbound
