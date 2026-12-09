/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <span>
#include <string_view>

#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/game/arm_item.hpp"

// The deployable choice rules of the utility arm, shared by the in-game loadout screen and the
// browser config panel's loadout cards.
namespace unbound {
inline namespace game {

/// \brief The deployables the utility arm can carry instead of grenades, in combo order;
///   `deployableArmItems()` views it and `isDeployableArmItem` tests membership.
inline constexpr std::array<ArmItem, 2> k_deployable_arm_items = {ArmItem::k_protector_turret,
                                                                  ArmItem::k_marker_turret};

/// \brief The deployables the utility arm can carry instead of grenades, in combo order:
///   `k_protector_turret`, `k_marker_turret`.
/// \todo ISSUE 26-09-30-17 Loadout screen and deployable-choice cleanup
[[nodiscard]] inline std::span<ArmItem const> deployableArmItems() {
    return k_deployable_arm_items;
}

/// \brief Whether `item` is one of `deployableArmItems()` (`k_protector_turret` or
///   `k_marker_turret`). Pure.
[[nodiscard]] constexpr bool isDeployableArmItem(ArmItem item) {
    for (ArmItem const deployable : k_deployable_arm_items) {
        if (item == deployable) return true;
    }
    return false;
}

/// \brief The deployable a switch to the "Deployable" chassis selects: `k_marker_turret` (every
///   suit carries at least one; `armCapacity(suit, k_marker_turret) >= 1` for every suit).
[[nodiscard]] constexpr ArmItem defaultDeployable() { return ArmItem::k_marker_turret; }

/// \brief Whether `suit` may select `item` as its deployable: `armCapacity(suit, item) >= 1`.
/// \pre `isDeployableArmItem(item)`; `suit` valid.
[[nodiscard]] constexpr bool deployableSelectable(suit::SuitType suit, ArmItem item) {
    return armCapacity(suit, item) >= 1;
}

/// \brief The deployable choice's label for `item` on `suit`: "Protector" for
///   `k_protector_turret`, "Marker" for `k_marker_turret`; the protector reads
///   "Protector (heavy)" instead when `!deployableSelectable(suit, item)`.
/// \pre `isDeployableArmItem(item)`; `suit` valid.
[[nodiscard]] constexpr std::string_view deployableLabel(suit::SuitType suit, ArmItem item) {
    if (item == ArmItem::k_protector_turret) {
        return deployableSelectable(suit, item) ? "Protector" : "Protector (heavy)";
    }
    return "Marker";
}

}  // namespace game
}  // namespace unbound
