#pragma once

#include <cstddef>

#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

// Whether an agent's buckler is up: the one definition the sim, the left-hand rule and the
// drawing share. Pure functions of the state.
namespace unbound {

/// \brief Whether `state`'s buckler is up: `state.live.melee.deployed` and the melee slot's
///   weapon is `k_buckler`. Setup included (the buckler is up from its deploy commit on). False
///   for every other melee weapon, whatever `deployed` says. Pure.
[[nodiscard]] inline bool bucklerUp(PlayerState const& state) {
    return state.live.melee.deployed &&
           state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] ==
               weapon::WeaponType::k_buckler;
}

}  // namespace unbound
