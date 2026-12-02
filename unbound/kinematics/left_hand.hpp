/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/state/agent.hpp"

// Whether an agent's left hand is busy (the speed lance, the buckler, a melee swing, a slot
// switch's draw, a side-arm reload), so it cannot point the wrist laser. Pure functions of the
// state and a tick.
namespace unbound {

/// \brief Whether `state`'s speed lance is held out: `state.live.melee.deployed` and the melee
///   slot's weapon is `k_speed_lance`. False for every other melee weapon (the buckler included),
///   whatever `deployed` says. Pure.
[[nodiscard]] inline bool speedLanceOut(PlayerState const& state) {
    return state.live.melee.deployed &&
           state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)] ==
               weapon::WeaponType::k_speed_lance;
}

/// \brief Whether the current slot's draw is still running at `now`: `state.live.slots.switched_at`
///   is set and `now - *switched_at < slotSwitchDuration(state.spawn.suit_type,
///   state.spawn.loadout.weapons, current)` with `current = state.live.slots.current`.
/// \detail False when `switched_at` is empty. True from the switch tick (`now == *switched_at`)
///   up to the last tick before `*switched_at + d`; false from `*switched_at + d` on, the tick the
///   switch part of the fire gate lifts (physics `step`) and `slotSwitchProgress`
///   (animation/weapon_progress.hpp) reaches 1. Every switch counts: hand-held, tube, side-arm,
///   arm-slot and large-carrier draws, and a switch to the melee slot or an empty slot. A `now`
///   before `*switched_at` counts as in progress. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool slotSwitchInProgress(PlayerState const& state, TickPoint now) {
    if (!state.live.slots.switched_at.has_value()) return false;
    NanosecondI64 const since_switch = now - *state.live.slots.switched_at;
    return since_switch < slotSwitchDuration(state.spawn.suit_type, state.spawn.loadout.weapons,
                                             static_cast<InventorySlot>(state.live.slots.current));
}

/// \brief Whether the left hand works a side-arm reload at `now`. True iff
///   `!speedLanceOut(state)`, `!slotSwitchInProgress(state, now)`, and, with `s =
///   state.live.slots.current` and `w = state.spawn.loadout.weapons[s]`, either `w` is `k_pistol`
///   or `k_revolver` with `magazineReload(w) > 0` and
///   `state.live.slots.magazine_reload_remaining[s] > 0` (the magazine change), or `w == k_shotgun`
///   with `weapon::describe(k_shotgun).cooldown > 0` and `state.live.slots.cooldown_remaining[s] >
///   0` (the break after every shot).
/// \detail False for every other weapon in the current slot (an empty slot included), whatever
///   its timers, and never true because of a timer on a slot other than the current one (passive
///   reloads do not count). A pistol or revolver firing with a full magazine (only its fire
///   cooldown running) is not reloading. Keyed on the weapon type; for an admitted loadout the
///   pistol, revolver and shotgun ride only the side-arm carrier. Exactly the states for which
///   `reloadMotion` (animation/weapon_progress.hpp) has a value. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool leftHandReloading(PlayerState const& state, TickPoint now) {
    if (speedLanceOut(state) || slotSwitchInProgress(state, now)) return false;
    std::size_t const slot = state.live.slots.current;
    weapon::WeaponType const held = state.spawn.loadout.weapons[slot];
    if (held == weapon::WeaponType::k_pistol || held == weapon::WeaponType::k_revolver) {
        return magazineReload(held) > 0 * ns &&
               state.live.slots.magazine_reload_remaining[slot] > 0 * ns;
    }
    if (held == weapon::WeaponType::k_shotgun) {
        return weapon::describe(held).cooldown > 0 * ns &&
               state.live.slots.cooldown_remaining[slot] > 0 * ns;
    }
    return false;
}

/// \brief Whether `state`'s left hand is busy at `now` and cannot point the wrist laser:
///   `speedLanceOut(state)` OR `bucklerUp(state)` (kinematics/buckler.hpp) OR
///   `state.live.melee.swing_remaining_ns > 0` (a melee swing out, any
///   melee weapon, also after the slot was switched away from melee) OR
///   `slotSwitchInProgress(state, now)` OR `leftHandReloading(state, now)`.
/// \detail Read by `laserWanted` (kinematics/wrist_laser.hpp), so a busy hand stops the laser's
///   warm-up, beam, pointing arm, laser mark and ballistic aim for every viewer. Independent of
///   the suit beyond the switch duration, and of the look flags. Pure.
/// \pre as `slotSwitchInProgress`.
[[nodiscard]] inline bool leftHandBusy(PlayerState const& state, TickPoint now) {
    return speedLanceOut(state) || bucklerUp(state) ||
           state.live.melee.swing_remaining_ns > 0 * ns || slotSwitchInProgress(state, now) ||
           leftHandReloading(state, now);
}

}  // namespace unbound
