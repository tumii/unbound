/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// Which slot the hands hold while the utility arm's or the large arm's gun is selected. Pure
// functions of the loadout tables, the slots datum and the presentation record; presentation
// reads them, the sim does not.
namespace unbound {

/// \brief Whether `slot` is carried by a robot arm: `carrierClass(suit, weapons, slot)` is
///   `k_arm` (the occupied arm slot) or `k_large` (the heavy's large carrier, also when it
///   carries a medium).
/// \detail False for an empty slot (`k_none`), the melee slot and every side-arm, small or medium
///   carrier's position. Pure, constexpr.
/// \pre `suit` valid; `slot < k_inventory_slot_count`; every entry of `weapons` a valid
///   `weapon::WeaponType`.
[[nodiscard]] constexpr bool robotCarried(suit::SuitType suit, SlotWeapons const& weapons,
                                          InventorySlot slot) {
    weapon::WeaponCategoryType const carrier = carrierClass(suit, weapons, slot);
    return carrier == weapon::WeaponCategoryType::k_arm ||
           carrier == weapon::WeaponCategoryType::k_large;
}

/// \brief Whether `slot` is an in-hand slot: `weapons[slot] != k_none` and
///   `!robotCarried(suit, weapons, slot)`.
/// \detail True for an occupied melee slot and every occupied side-arm, small or medium
///   carrier's position; never for `InventorySlot::k_arm`. Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr bool isHandSlot(suit::SuitType suit, SlotWeapons const& weapons,
                                        InventorySlot slot) {
    return weapons[static_cast<std::size_t>(slot)] != weapon::WeaponType::k_none &&
           !robotCarried(suit, weapons, slot);
}

/// \brief The hands' slot when none is recorded: `defaultSpawnSlot(masked)`, `masked` being
///   `weapons` with every numbered position (`k_weapon_1..4`) that `robotCarried(suit, weapons,
///   .)` reports replaced by `k_none` (robot-carried judged on `weapons` as given).
/// \detail The best-ranked in-hand numbered position by `defaultSpawnSlot`'s ranking; the melee
///   slot's index when no numbered position is in-hand. Equals `defaultSpawnSlot(weapons)`
///   whenever that slot is in-hand, so on every light and medium loadout. Pure, constexpr.
/// \pre as `robotCarried`.
[[nodiscard]] constexpr std::uint8_t fallbackHandSlot(suit::SuitType suit,
                                                      SlotWeapons const& weapons) {
    SlotWeapons masked = weapons;
    for (std::size_t i = static_cast<std::size_t>(InventorySlot::k_weapon_1);
         i <= static_cast<std::size_t>(InventorySlot::k_weapon_4); ++i) {
        if (robotCarried(suit, weapons, static_cast<InventorySlot>(i))) {
            masked[i] = weapon::WeaponType::k_none;
        }
    }
    return defaultSpawnSlot(masked);
}

/// \brief The slot the hands hold: `current` when `isHandSlot(current)`; else `*recorded` when
///   engaged and `isHandSlot(*recorded)`; else `fallbackHandSlot(suit, weapons)`.
/// \detail Never a robot-carried slot. A recorded slot that is empty or robot-carried under
///   `weapons` is ignored. Pure, constexpr.
/// \pre as `robotCarried`; `current < k_inventory_slot_count`; `*recorded <
///   k_inventory_slot_count` when engaged.
[[nodiscard]] constexpr std::uint8_t handSlotOf(suit::SuitType suit, SlotWeapons const& weapons,
                                                std::uint8_t current,
                                                std::optional<std::uint8_t> recorded) {
    if (isHandSlot(suit, weapons, static_cast<InventorySlot>(current))) return current;
    if (recorded.has_value() && isHandSlot(suit, weapons, static_cast<InventorySlot>(*recorded))) {
        return *recorded;
    }
    return fallbackHandSlot(suit, weapons);
}

/// \brief The slot the hands of `state` hold now: `handSlotOf(state.spawn.suit_type,
///   state.spawn.loadout.weapons, state.live.slots.current, presentation.hand_slot)`.
/// \detail `current` while an in-hand slot is selected; while a robot-carried slot is selected,
///   the in-hand slot selected before it (or the fallback). Pure.
/// \pre as `handSlotOf` for those fields.
[[nodiscard]] inline std::uint8_t heldHandSlot(PlayerState const& state,
                                               AgentPresentation const& presentation) {
    return handSlotOf(state.spawn.suit_type, state.spawn.loadout.weapons, state.live.slots.current,
                      presentation.hand_slot);
}

}  // namespace unbound
