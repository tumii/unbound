/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/agent_queries.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/state/agent.hpp"

// Which weapon the crosshair follows: the gun in hand, except while melee is active (a swing, the
// speed lance out, the melee slot selected), when it is the melee weapon, so the crosshair file's
// melee groups apply and the shipped file draws nothing. Pure.
namespace unbound::render {

/// \brief The weapon whose crosshair group `s` shows (feed it to resolveCrosshairGroup).
/// \pre `s.live.slots.current < k_inventory_slot_count`.
/// \detail In this order: (1) `bucklerUp(s)`: `currentWeapon(s)`, or `weapon::WeaponType::k_none`
///   when that is a melee-category weapon (`weapon::isMeleeWeapon`); (2) otherwise, when
///   `s.live.melee.swing_remaining_ns > 0` or `speedLanceOut(s)`: the melee slot's weapon
///   `s.spawn.loadout.weapons[InventorySlot::k_melee]`, whatever slot is current; (3) otherwise
///   `currentWeapon(s)`. So a raised buckler always shows a gun's or the default crosshair, a swing
///   or a deployed lance always shows the melee weapon's, and the melee slot selected with nothing
///   out shows its weapon's (the buckler held down included). Pure.
// ISSUE 26-11-14-09 Melee slot selected: nothing in hand in first person
[[nodiscard]] inline weapon::WeaponType crosshairWeapon(PlayerState const& s) {
    weapon::WeaponType const current = currentWeapon(s);
    if (bucklerUp(s)) {
        return weapon::isMeleeWeapon(current) ? weapon::WeaponType::k_none : current;
    }
    if (s.live.melee.swing_remaining_ns > 0 * ns || speedLanceOut(s)) {
        return s.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    }
    return current;
}

}  // namespace unbound::render
