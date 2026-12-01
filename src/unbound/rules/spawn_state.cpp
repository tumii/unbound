/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_state.hpp"

#include <cassert>
#include <cmath>
#include <cstddef>

#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/arm.hpp"

namespace unbound {

PlayerState makeSpawnStateOnSurface(double spawn_x, double spawn_y, double surface_z,
                                    Loadout const& loadout, NanosecondI64 spawn_hold) {
    assert(spawn_hold >= 0 * ns);
    PlayerState state;
    state.live.body.position = Vec3Point<ExactLength>{
        exactLengthFromMm(std::llround(spawn_x)), exactLengthFromMm(std::llround(spawn_y)),
        exactLengthFromMm(std::llround(surface_z + k_spawn_height_above_ground_mm))};
    state.spawn.suit_type = loadout.suit;
    state.live.vitals.energy = suit::describe(loadout.suit).energy;
    state.live.vitals.armor = suit::describe(loadout.suit).armor;
    // The arm slot's weapon becomes the arm's weapon and item; the slot itself stays occupied only
    // while the arm fires that weapon (ArmItem::k_weapon).
    state.spawn.arm_weapon = armWeapon(loadout);
    state.live.arm.item = armItemForWeapon(state.spawn.arm_weapon);
    state.spawn.loadout.weapons = loadout.weapons;
    if (state.live.arm.item != ArmItem::k_weapon) {
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_arm)] =
            weapon::WeaponType::k_none;
    }
    state.live.slots.current = defaultSpawnSlot(state.spawn.loadout.weapons);
    state.live.slots.cooldown_remaining.fill(0 * ns);
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        state.live.slots.magazine_rounds[i] = magazineRounds(state.spawn.loadout.weapons[i]);
    }
    state.live.slots.magazine_reload_remaining.fill(0 * ns);
    state.live.arm.items_ready = armCapacity(loadout.suit, state.live.arm.item);
    state.live.arm.refill_remaining_ns = 0 * ns;
    state.live.vitals.spawn_hold_remaining_ns = spawn_hold;
    return state;
}

PlayerState makeSpawnState(GameMap const& map, double spawn_x, double spawn_y,
                           Loadout const& loadout, NanosecondI64 spawn_hold) {
    // Structure-aware: a spawn over a ramp/roof/pipe lands on top of it, not on
    // the terrain beneath.
    MilliMeterF64 const surface = spawnSurfaceHeight(map, spawn_x * mm, spawn_y * mm);
    return makeSpawnStateOnSurface(spawn_x, spawn_y, surface.numerical_value_in(mm), loadout,
                                   spawn_hold);
}

}  // namespace unbound
