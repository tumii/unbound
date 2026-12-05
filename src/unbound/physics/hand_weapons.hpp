/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The hand's weapon slots for one tick, in the order step() runs them: the slot switch, the
// slots' cooldown recovery and switch gate, the magazines and reloads, and the fire decision.

#include <array>
#include <cstdint>
#include <optional>

#include "src/unbound/physics/authored_actions.hpp"
#include "src/unbound/physics/physics_world.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/controls.hpp"

namespace unbound {

/// \brief The slots' running state within one tick.
struct SlotsTick {
    /// The equipped slot after this tick's switches.
    std::uint8_t current = 0;
    /// The tick of the latest switch performed this tick, else `prev.live.slots.switched_at`.
    std::optional<TickPoint> switched_at;
    /// A switch was performed this tick (also one away and back).
    bool switch_performed = false;
    /// `current != prev.live.slots.current`.
    bool switch_triggered = false;
    /// Every slot's cooldown: `prev`'s until `decaySlotCooldowns`, then decayed and gated.
    std::array<NanosecondI64, k_inventory_slot_count> cooldowns{};
    /// Every slot's magazine tick, set by `takeMagazines`.
    std::array<MagazineTick, k_inventory_slot_count> magazines{};
    /// A local reload press started the equipped slot's reload this tick.
    bool manual_reload_started = false;
};

/// \brief This tick's slot switches.
/// \detail A switch needs `slotSwitchGate` (an occupied slot other than the running current one)
///   and is applied on the tick it is requested, held body or not. Deciding step
///   (`!authored.applying()`): `input.intents.select_slot`, when set and gated against `prev`,
///   becomes `current` with `switched_at = now`. Applied step: `input.intents` is not read; every
///   late `k_slot_switch` in tick order, then the first in-time one, is admitted when
///   `slotSwitchGate` passes on the slot the previous admitted switch left (so switches chain),
///   and each admitted one sets `current` to its slot and `switched_at` to its own `tick` (a late
///   one is back-dated); an empty list switches nothing. `switch_performed` is true when any
///   switch was performed (also one away and back that leaves `current` unchanged);
///   `switch_triggered` is `current != prev.live.slots.current`. `cooldowns` are
///   `prev.live.slots.cooldown_remaining`; `magazines` and `manual_reload_started` are defaults.
///   Takes and admits on `authored`.
[[nodiscard]] SlotsTick takeSlotSwitch(PlayerState const& prev, PlayerInputState const& input,
                                       TickPoint now, AuthoredActions& authored);

/// \brief Every slot's cooldown after this tick's recovery (the equipped slot one tick, every
///   other half a tick) and, when a switch was performed, the equipped slot raised to the rest of
///   `slotSwitchDuration(suit, weapons, current)` since `switched_at`.
/// \pre `slots` from `takeSlotSwitch` of this tick. Pure apart from writing `*slots`.
/// \detail Recovery: slot `i` loses `static_cast<std::int64_t>(dt * 1e9 * r)` ns, `dt` the tick in
///   seconds and `r` 1.0 for `slots->current`, 0.5 otherwise, floored at 0; empty slots decay too.
///   Weapon switch gate: when `slots->switch_performed`, the current slot's cooldown is exactly
///   the larger of its cooldown after recovery and the remainder `max(0,
///   slotSwitchDuration(prev.spawn.suit_type, prev.spawn.loadout.weapons, current) - (now
///   - switched_at))`, as documented on `AgentSlots::cooldown_remaining`. With the equipped slot
///   recovering one tick per tick, a switch stamped at tick T admits no local or in-time authored
///   fire of that slot before the first tick at or after `T + slotSwitchDuration(...)` (the short
///   side-arm duration for the side-arm carrier's slot, `k_robot_arm_draw_duration` for the
///   occupied arm slot and the large carrier's slot, the suit's `slot_switch_duration`
///   otherwise), and does not block from that tick on. A melee swing and arm throws are not
///   delayed by a switch; no switch (e.g. right after spawn) means no delay. Late authored
///   `k_fire` actions are admitted without the cooldown check (`takeFire`), so they are not
///   switch-gated either.
void decaySlotCooldowns(PlayerState const& prev, TickPoint now, SlotsTick* slots);

/// \brief Every slot's magazine after `stepMagazine` from `prev`'s values, a local reload press
///   (deciding steps only) and the late and in-time `k_reload` actions.
/// \pre `slots` after `decaySlotCooldowns`. Takes and admits on `authored`.
/// \detail Every slot `i` gets `stepMagazine(weapon::describe(weapons[i]), prev rounds, prev
///   reload_remaining, i == current, i == current && i != prev.live.slots.current, reload_pressed,
///   tick)`, with `reload_pressed = !authored.applying() && input.intents.reload_pressed`. This is
///   computed BEFORE the fire decision, so a reload that starts this tick already blocks a fire
///   this tick (`can_fire` feeds the fire gate) and a fire that spends the last round starts that
///   slot's reload only on the FOLLOWING tick. A non-magazine weapon always ticks to `{0, 0,
///   true}`. `manual_reload_started` is true when `reload_pressed` changed the current slot's
///   `reload_remaining` against the same call without the press. `held` is not read on a
///   deciding step (a held body's `heldInput` carries no reload press). Applied step: a slot is
///   startable when its weapon has a magazine, no reload runs and it is not full (on the running
///   magazine). Each late `k_reload`, in tick order and of any slot, is admitted when `!held`
///   and its slot is startable; its reload remaining is `magazineReload(weapon) - lag` (`lag =
///   now - action.tick`), and at or below 0 the magazine is refilled to `magazineRounds(weapon)`
///   with no reload running; `can_fire` is recomputed. The first in-time `k_reload` is admitted
///   when `!held`, its slot is `current` and startable; it sets the full `magazineReload` and
///   `can_fire = false`.
void takeMagazines(PlayerState const& prev, PlayerInputState const& input, bool held,
                   AuthoredActions& authored, SlotsTick* slots);

/// \brief The fire decision's outcome.
struct FireTick {
    /// The equipped slot fires this tick (in time or decided).
    bool requested = false;
    /// The last weapon fired this tick (late or in time); `k_none` when none.
    weapon::WeaponType fired_weapon = weapon::WeaponType::k_none;
    /// Railgun rounds fired this tick, each spending one arm-pouch item.
    int railgun_rounds_spent = 0;
    /// The equipped weapon's spin after this tick.
    NanosecondI64 spin{};
    /// Every slot's rounds after this tick's fires.
    std::array<std::uint8_t, k_inventory_slot_count> magazine_rounds{};
    /// Every slot's reload remaining after this tick.
    std::array<NanosecondI64, k_inventory_slot_count> magazine_reload_remaining{};
};

/// \brief Late fires, then the in-time or decided fire of the equipped slot.
/// \pre `slots` after `takeMagazines`.
/// \detail Late fires (applied steps): each late `k_fire` in tick order, of any slot `s` with
///   weapon `w`, is admitted when `!held`, `w` fires a projectile (`weapon::projectile(w) !=
///   k_none`), it has a round (`magazineRounds(w) == 0` or the running magazine's `rounds > 0`;
///   a running reload does not refuse it), the railgun's pouch has an item left
///   (`prev.live.arm.items_ready` more than the railgun rounds already spent this tick) and
///   `prev.live.vitals.energy - *late_energy_spent >= weapon::fireEnergyCost(w)`. Late fires are
///   not checked against the melee lock, overcharge, the slot cooldown (so not switch-gated) or
///   the spin-up. An admitted one adds the cost to `*late_energy_spent`, pays it out of
///   `*energy` (re-clamped to `[0, suit energy]`), raises `slots->cooldowns[s]` to at least
///   `firingPropertiesForWeapon(w).fire_cooldown - lag` (kinematics/weapon.hpp), spends one
///   round of a magazine weapon (recomputing `can_fire`),
///   counts a railgun round and sets `fired_weapon`.
///   Spin-up: with `S = weaponSpinup(w)` of the current slot's weapon, `spin` is 0 when `S == 0`;
///   otherwise it starts from 0 on a tick with `slots->switch_triggered`, else from
///   `prev.live.slots.spin_ns`, and moves `+tick` capped at `S` while `input.controls.fire_held`
///   and `!held`, `-tick` floored at 0 otherwise (also on an applied step). From rest with fire
///   held the first round leaves on the `S / k_physics_tick_ns`-th held tick.
///   The fire gate (`fireGate`) reads: `melee_locks_weapons`; `overcharged` with the arm slot
///   current; the current slot's cooldown in `*slots`; the railgun's pouch (items left beyond
///   this tick's late railgun rounds); the current magazine's `can_fire`; `spin >= S`; and the
///   START-of-tick energy less `*late_energy_spent` covering `weapon::fireEnergyCost` (a fire of
///   the boom blaster, the weapon with a cost; overcharge does not block it otherwise); and
///   whether the current slot's weapon fires rounds (`weapon::projectile(w) != k_none`), so the
///   melee slot and an empty slot never fire on either step.
///   Deciding step: `requested` is (`input.controls.fire_held` for an automatic weapon, else
///   `input.intents.fire_pressed`) and the gate; `held` is read only by the spin (a held body's
///   `heldInput` carries no fire). Applied step: the first in-time `k_fire` is admitted when
///   `!held`, its slot is `current` and the gate passes; no press edge or automatic rule is
///   read. A requested fire sets the current slot's cooldown to
///   `firingPropertiesForWeapon(w).fire_cooldown`, sets
///   `fired_weapon`, counts a railgun round and pays `fireEnergyCost` once (not per pellet) out
///   of `*energy`, re-clamped to `[0, suit energy]`; `*late_energy_spent` is not changed by it.
///   `magazine_rounds`/`magazine_reload_remaining` are `slots->magazines` with one round less in
///   the current slot when it fired and has a magazine.
[[nodiscard]] FireTick takeFire(PlayerState const& prev, PlayerInputState const& input, bool held,
                                bool overcharged, bool melee_locks_weapons, SlotsTick* slots,
                                AuthoredActions& authored, std::int32_t* late_energy_spent,
                                std::int32_t* energy);

}  // namespace unbound
