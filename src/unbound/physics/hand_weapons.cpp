/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/hand_weapons.hpp"

#include <algorithm>
#include <cstddef>

#include "src/unbound/physics/action_gate.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/shockwave.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/kinematics/weapon.hpp"

namespace unbound {

SlotsTick takeSlotSwitch(PlayerState const& prev, PlayerInputState const& input, TickPoint now,
                         AuthoredActions& authored) {
    SlotsTick slots;
    slots.current = prev.live.slots.current;
    slots.switched_at = prev.live.slots.switched_at;
    slots.switch_performed = false;
    if (authored.applying()) {
        PlayerState switching = prev;
        auto const perform_switch = [&](AgentAction const& action) {
            slots.switch_performed = true;
            switching.live.slots.current = action.slot;
            slots.switched_at = action.tick;
        };
        authored.forKind(
            ActionKind::k_slot_switch,
            [&](AgentAction const& late_switch) {
                return slotSwitchGate(switching, late_switch.slot);
            },
            perform_switch,
            [&](AgentAction const& in_time_switch) {
                return slotSwitchGate(switching, in_time_switch.slot);
            },
            perform_switch);
        slots.current = switching.live.slots.current;
    } else if (input.intents.select_slot.has_value() &&
               slotSwitchGate(prev, *input.intents.select_slot)) {
        slots.current = *input.intents.select_slot;
        slots.switched_at = now;
        slots.switch_performed = true;
    }
    slots.switch_triggered = slots.current != prev.live.slots.current;
    slots.cooldowns = prev.live.slots.cooldown_remaining;
    return slots;
}

void decaySlotCooldowns(PlayerState const& prev, TickPoint now, SlotsTick* slots) {
    double const dt_seconds = k_physics_tick.numerical_value_in(s);
    std::array<NanosecondI64, k_inventory_slot_count>& new_cooldowns = slots->cooldowns;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        double const reload_rate = i == slots->current ? 1.0 : 0.5;
        NanosecondI64 const recovered =
            static_cast<std::int64_t>(dt_seconds * 1e9 * reload_rate) * ns;
        new_cooldowns[i] = std::max<NanosecondI64>(0 * ns, new_cooldowns[i] - recovered);
    }
    if (slots->switch_performed) {
        NanosecondI64 const switch_elapsed = now - *slots->switched_at;
        NanosecondI64 const switch_remaining = std::max<NanosecondI64>(
            0 * ns, slotSwitchDuration(prev.spawn.suit_type, prev.spawn.loadout.weapons,
                                       static_cast<InventorySlot>(slots->current)) -
                        switch_elapsed);
        new_cooldowns[slots->current] =
            std::max<NanosecondI64>(new_cooldowns[slots->current], switch_remaining);
    }
}

void takeMagazines(PlayerState const& prev, PlayerInputState const& input, bool held,
                   AuthoredActions& authored, SlotsTick* slots) {
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    std::uint8_t const new_current_slot = slots->current;
    bool const reload_pressed = !authored.applying() && input.intents.reload_pressed;
    std::array<MagazineTick, k_inventory_slot_count>& magazine_ticks = slots->magazines;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        magazine_ticks[i] = stepMagazine(
            weapon::describe(prev.spawn.loadout.weapons[i]), prev.live.slots.magazine_rounds[i],
            prev.live.slots.magazine_reload_remaining[i], i == new_current_slot,
            i == new_current_slot && i != prev.live.slots.current, reload_pressed, tick_dt);
    }
    slots->manual_reload_started =
        reload_pressed &&
        magazine_ticks[new_current_slot].reload_remaining !=
            stepMagazine(weapon::describe(prev.spawn.loadout.weapons[new_current_slot]),
                         prev.live.slots.magazine_rounds[new_current_slot],
                         prev.live.slots.magazine_reload_remaining[new_current_slot], true,
                         new_current_slot != prev.live.slots.current, false, tick_dt)
                .reload_remaining;
    if (authored.applying()) {
        auto const reload_startable = [&](std::uint8_t slot) {
            weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
            MagazineTick const& magazine = magazine_ticks[slot];
            return magazineRounds(weapon) > 0 && magazine.reload_remaining == 0 * ns &&
                   magazine.rounds < magazineRounds(weapon);
        };
        authored.forKind(
            ActionKind::k_reload,
            [&](AgentAction const& late_reload) {
                return !held && reload_startable(late_reload.slot);
            },
            [&](AgentAction const& late_reload) {
                std::uint8_t const slot = late_reload.slot;
                weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
                MagazineTick& reloading = magazine_ticks[slot];
                NanosecondI64 const remaining =
                    magazineReload(weapon) - authored.lagOf(&late_reload);
                if (remaining <= 0 * ns) {
                    reloading.rounds = magazineRounds(weapon);
                    reloading.reload_remaining = 0 * ns;
                } else {
                    reloading.reload_remaining = remaining;
                }
                reloading.can_fire = reloading.rounds > 0 && reloading.reload_remaining == 0 * ns;
            },
            [&](AgentAction const& in_time_reload) {
                return !held && in_time_reload.slot == new_current_slot &&
                       reload_startable(new_current_slot);
            },
            [&](AgentAction const&) {
                MagazineTick& reloading = magazine_ticks[new_current_slot];
                reloading.reload_remaining =
                    magazineReload(prev.spawn.loadout.weapons[new_current_slot]);
                reloading.can_fire = false;
            });
    }
}

FireTick takeFire(PlayerState const& prev, PlayerInputState const& input, bool held,
                  bool overcharged, bool melee_locks_weapons, SlotsTick* slots,
                  AuthoredActions& authored, std::int32_t* late_energy_spent,
                  std::int32_t* energy) {
    suit::SuitDescription const& suit_row = suit::describe(prev.spawn.suit_type);
    NanosecondI64 const tick_dt = k_physics_tick_ns * ns;
    std::uint8_t const new_current_slot = slots->current;
    std::array<NanosecondI64, k_inventory_slot_count>& new_cooldowns = slots->cooldowns;
    std::array<MagazineTick, k_inventory_slot_count>& magazine_ticks = slots->magazines;
    weapon::WeaponType const new_current_weapon = prev.spawn.loadout.weapons[new_current_slot];
    int railgun_rounds_spent = 0;
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    authored.forLate(
        ActionKind::k_fire,
        [&](AgentAction const& late_fire) {
            std::uint8_t const slot = late_fire.slot;
            weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
            bool const has_round = magazineRounds(weapon) == 0 || magazine_ticks[slot].rounds > 0;
            bool const has_ammo = weapon != weapon::WeaponType::k_railgun ||
                                  prev.live.arm.items_ready > railgun_rounds_spent;
            bool const fires_rounds = weapon::projectile(weapon) != weapon::ProjectileType::k_none;
            bool const has_energy =
                prev.live.vitals.energy - *late_energy_spent >= weapon::fireEnergyCost(weapon);
            return !held && fires_rounds && has_round && has_ammo && has_energy;
        },
        [&](AgentAction const& late_fire) {
            std::uint8_t const slot = late_fire.slot;
            weapon::WeaponType const weapon = prev.spawn.loadout.weapons[slot];
            std::int32_t const energy_cost = weapon::fireEnergyCost(weapon);
            *late_energy_spent += energy_cost;
            *energy = std::clamp(*energy - energy_cost, 0, suit_row.energy);
            new_cooldowns[slot] = std::max<NanosecondI64>(
                new_cooldowns[slot],
                firingPropertiesForWeapon(weapon).fire_cooldown - authored.lagOf(&late_fire));
            if (magazineRounds(weapon) > 0) {
                MagazineTick& magazine = magazine_ticks[slot];
                --magazine.rounds;
                magazine.can_fire = magazine.rounds > 0 && magazine.reload_remaining == 0 * ns;
            }
            if (weapon == weapon::WeaponType::k_railgun) ++railgun_rounds_spent;
            fired_weapon = weapon;
        });
    bool const fire_rising_edge = input.intents.fire_pressed;
    bool const is_automatic_weapon = weapon::describe(new_current_weapon).firing.automatic;
    bool const railgun_has_ammo = new_current_weapon != weapon::WeaponType::k_railgun ||
                                  prev.live.arm.items_ready > railgun_rounds_spent;
    bool const arm_slot_overcharge_blocked =
        overcharged && new_current_slot == static_cast<std::uint8_t>(InventorySlot::k_arm);
    FireGateInputs fire_gate;
    fire_gate.melee_locks_weapons = melee_locks_weapons;
    fire_gate.arm_slot_overcharge_blocked = arm_slot_overcharge_blocked;
    fire_gate.slot_cooldown = new_cooldowns[new_current_slot];
    fire_gate.railgun_has_ammo = railgun_has_ammo;
    fire_gate.magazine_can_fire = magazine_ticks[new_current_slot].can_fire;
    NanosecondI64 const spinup = weaponSpinup(new_current_weapon);
    NanosecondI64 new_spin = 0 * ns;
    bool new_spin_rising = false;
    if (spinup > 0 * ns) {
        NanosecondI64 const spin_base =
            slots->switch_triggered ? NanosecondI64{0 * ns} : prev.live.slots.spin_ns;
        new_spin_rising = input.controls.fire_held && !held;
        new_spin = new_spin_rising ? std::min<NanosecondI64>(spin_base + tick_dt, spinup)
                                   : std::max<NanosecondI64>(spin_base - tick_dt, 0 * ns);
    }
    fire_gate.spun_up = new_spin >= spinup;
    fire_gate.energy_covers =
        prev.live.vitals.energy - *late_energy_spent >= weapon::fireEnergyCost(new_current_weapon);
    fire_gate.fires_rounds =
        weapon::projectile(new_current_weapon) != weapon::ProjectileType::k_none;
    bool const fire_requested =
        authored.applying()
            ? authored.forInTime(
                  ActionKind::k_fire,
                  [&](AgentAction const& in_time_fire) {
                      return !held && in_time_fire.slot == new_current_slot && fireGate(fire_gate);
                  },
                  [](AgentAction const&) {})
            : (is_automatic_weapon ? input.controls.fire_held : fire_rising_edge) &&
                  fireGate(fire_gate);
    if (fire_requested) {
        new_cooldowns[new_current_slot] =
            firingPropertiesForWeapon(new_current_weapon).fire_cooldown;
        fired_weapon = new_current_weapon;
        if (new_current_weapon == weapon::WeaponType::k_railgun) ++railgun_rounds_spent;
        *energy =
            std::clamp(*energy - weapon::fireEnergyCost(new_current_weapon), 0, suit_row.energy);
    }
    FireTick fire;
    fire.requested = fire_requested;
    fire.fired_weapon = fired_weapon;
    fire.railgun_rounds_spent = railgun_rounds_spent;
    fire.spin = new_spin;
    for (std::size_t i = 0; i < k_inventory_slot_count; ++i) {
        fire.magazine_rounds[i] = magazine_ticks[i].rounds;
        fire.magazine_reload_remaining[i] = magazine_ticks[i].reload_remaining;
    }
    if (fire_requested && magazineRounds(new_current_weapon) > 0) {
        --fire.magazine_rounds[new_current_slot];
    }
    return fire;
}

}  // namespace unbound
