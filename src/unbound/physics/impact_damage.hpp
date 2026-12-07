/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <cstdint>
#include <limits>

#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/contact.hpp"

// ISSUE 26-12-07-03 A body killed by a wall impact rebounds metres back out
// Impact damage. Every agent surface contact (a landing, a wall hit) and every agent-agent crash
// follows the contact rule of unbound/game/contact.hpp: its unrounded `contactHitpoints` demand
// becomes whole armor hitpoints through contactArmorHitpoints, and surfaceLethalClosingSpeed is
// the head-on closing speed that empties a fresh suit's armor.

namespace unbound {

/// \brief The whole armor hitpoints of an unrounded contact demand: 0 for `demand <= 0`, else
///   `llround(demand)`, saturated at `std::numeric_limits<std::int32_t>::max()`.
/// \detail Rounds half away from zero (as the direct-hit rule). The single rounding of a tick's
///   surface contacts and of a crash. Pure.
[[nodiscard]] inline std::int32_t contactArmorHitpoints(double demand) {
    if (!(demand > 0.0)) return 0;
    constexpr double k_max = static_cast<double>(std::numeric_limits<std::int32_t>::max());
    if (demand >= k_max) return std::numeric_limits<std::int32_t>::max();
    return static_cast<std::int32_t>(std::llround(demand));
}

/// \brief The closing speed at which one contact of a fresh `suit` with a fixed surface demands
///   exactly its armor: `k_contact_safe_speed + armor / (k_hitpoints_per_newton_second · mass ·
///   (1 + restitution))`, with armor and mass from `suit::describe(suit)`.
/// \pre `suit` valid; `0 <= restitution <= 1`.
/// \detail With every suit at 5 armor hp per kg this is the same speed for every suit (91.19 m/s
///   at restitution 0.05). A head-on contact closing faster empties a fresh armor; one at or
///   below `k_contact_safe_speed` costs nothing. Pure.
[[nodiscard]] inline Speed surfaceLethalClosingSpeed(suit::SuitType suit, double restitution) {
    auto const& row = suit::describe(suit);
    double const mass_kg = row.mass.numerical_value_in(kg);
    double const above_m_s = static_cast<double>(row.armor) /
                             (k_hitpoints_per_newton_second * mass_kg * (1.0 + restitution));
    return k_contact_safe_speed + above_m_s * (m / s);
}

}  // namespace unbound
