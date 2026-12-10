/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

/// \brief How long the wrist laser must be wanted before it is on (ten 10 ms ticks).
inline constexpr NanosecondI64 k_laser_warmup_ns = 100'000'000 * ns;

/// \brief Whether `slot` of `state` is a guided carrier: `carrierClass(state.spawn.suit_type,
///   state.spawn.loadout.weapons, slot) == k_large` (for an admitted loadout only a heavy's large
///   weapon slot), or `slot == InventorySlot::k_arm` with `state.live.arm.item ==
///   ArmItem::k_weapon` (the arm fires a weapon: the railgun or a small weapon). The melee slot,
///   every hand-held carrier's slot, an empty slot and the arm slot holding a grenade, turret,
///   grapple or flag give false. Pure.
/// \pre `slot < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool guidedCarrierSlot(PlayerState const& state, InventorySlot slot) {
    if (slot == InventorySlot::k_arm) return state.live.arm.item == ArmItem::k_weapon;
    return carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, slot) ==
           weapon::WeaponCategoryType::k_large;
}

/// \brief `guidedCarrierSlot(state, state.live.slots.current)`. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool guidedCarrierCurrent(PlayerState const& state) {
    return guidedCarrierSlot(state, static_cast<InventorySlot>(state.live.slots.current));
}

/// \brief Whether the slot `state` holds after a switch request `select_slot` is a guided carrier
///   (`guidedCarrierSlot`: the large carrier's slot, or the arm slot while the arm fires a weapon).
/// \detail The slot after the request is `*select_slot` when it is set, below
///   `k_inventory_slot_count` and occupied (the rule step() applies to a deciding agent's
///   `PlayerIntents::select_slot`), else `state.live.slots.current`; the result is
///   `guidedCarrierSlot` of that slot. With `select_slot` empty this is
///   `guidedCarrierCurrent(state)`. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool guidedCarrierAfterSelect(PlayerState const& state,
                                                   std::optional<std::uint8_t> select_slot) {
    bool const switches = select_slot.has_value() && *select_slot < k_inventory_slot_count &&
                          state.spawn.loadout.weapons[*select_slot] != weapon::WeaponType::k_none;
    auto const slot =
        static_cast<InventorySlot>(switches ? *select_slot : state.live.slots.current);
    return guidedCarrierSlot(state, slot);
}

/// \brief Whether `state` wants its wrist laser on at `now` (the tick `state` is for).
/// \detail False while `leftHandBusy(state, now)` (kinematics/left_hand.hpp: the speed lance out,
///   a melee swing out, the current slot's draw running, a side-arm reload), whatever the look
///   flags and whatever the carrier. Otherwise: with a guided carrier current
///   (`guidedCarrierCurrent(state)`) it is `state.live.look.guided` (`laser_on` is ignored
///   there); on every other current slot it is `state.live.look.laser_on` (the laser key held
///   this tick; `guided` is ignored there). Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool laserWanted(PlayerState const& state, TickPoint now) {
    if (leftHandBusy(state, now)) return false;
    if (guidedCarrierCurrent(state)) return state.live.look.guided;
    return state.live.look.laser_on;
}

/// \brief The warm-up `step()` stores for `stepped` (this tick's state with every other field
///   already final, its `look.laser_warmup_ns` still the previous tick's value):
///   `min(stepped.look.laser_warmup_ns + dt, k_laser_warmup_ns)` when `laserWanted(stepped,
///   now)`, else 0.
/// \detail So with the 10 ms tick the laser is on for the first time on the 10th consecutive
///   wanted tick (100 ms), and drops to 0 on the first tick it is not wanted. In particular it
///   drops to 0 on the first tick the left hand is busy, and after a busy stretch (a switch's
///   draw included, on every carrier) it counts again from the first free tick, that tick
///   included. Pure.
/// \pre as `laserWanted`; `dt > 0`; `stepped.look.laser_warmup_ns` in [0, k_laser_warmup_ns].
[[nodiscard]] inline NanosecondI64 nextLaserWarmup(PlayerState const& stepped, TickPoint now,
                                                   NanosecondI64 dt) {
    if (!laserWanted(stepped, now)) return 0 * ns;
    return std::min<NanosecondI64>(stepped.live.look.laser_warmup_ns + dt, k_laser_warmup_ns);
}

/// \brief Whether `state`'s wrist laser is on (beam drawn for every viewer, left arm pointing):
///   `state.live.look.laser_warmup_ns >= k_laser_warmup_ns` AND, with a guided carrier current
///   (`guidedCarrierCurrent(state)`), `state.live.look.guided` (whatever `laser_on` says: the
///   laser key toggles the latch there, it does not light the laser), else
///   `state.live.look.laser_on` (`guided` is ignored). Below the warm-up it is false whatever the
///   look flags say.
/// \detail It takes no time, so it does not read `leftHandBusy` itself. On every state `step()`
///   produced while the left hand was busy, the warm-up is 0 and `laserShown` is false. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool laserShown(PlayerState const& state) {
    if (state.live.look.laser_warmup_ns < k_laser_warmup_ns) return false;
    if (guidedCarrierCurrent(state)) return state.live.look.guided;
    return state.live.look.laser_on;
}

}  // namespace unbound
