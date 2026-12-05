/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>

namespace unbound {
inline namespace game {

/// \brief How one damage instance divides between a shield and the armor behind it.
struct ArmorHit {
    std::int32_t shield_absorbed = 0;  ///< hitpoints the shield takes
    std::int32_t armor_demand = 0;     ///< hitpoints demanded from armor, after the reduction
};

/// \brief What `damage` demands from armor on a path with no shield in it (a melee swing):
///   `max(0, damage - reduction)`; 0 for `damage <= 0`.
/// \pre `reduction >= 0`.
/// \detail Pure, constexpr.
[[nodiscard]] constexpr std::int32_t reducedArmorDamage(std::int32_t damage,
                                                        std::int32_t reduction) {
    return std::max(0, damage - reduction);
}

/// \brief Divides `damage` over `shield`, then reduces what overflows onto armor.
/// \pre `shield >= 0`, `reduction >= 0`.
/// \detail `shield_absorbed = min(shield, max(0, damage))`; `armor_demand = max(0, overflow -
///   reduction)`, `overflow` being `damage - shield_absorbed`. The shield takes its part unreduced,
///   and a hit the shield fully absorbs is not reduced at all. `{0, 0}` for `damage <= 0`.
///   `armor_demand` is not clamped to any armor left. Pure, constexpr.
[[nodiscard]] constexpr ArmorHit splitArmorHit(std::int32_t shield, std::int32_t damage,
                                               std::int32_t reduction) {
    if (damage <= 0) return {};
    std::int32_t const shield_absorbed = std::min(shield, damage);
    std::int32_t const overflow = damage - shield_absorbed;
    return {shield_absorbed, overflow > 0 ? reducedArmorDamage(overflow, reduction) : 0};
}

}  // namespace game
}  // namespace unbound
