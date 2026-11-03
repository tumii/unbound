#pragma once

#include <algorithm>

#include "unbound/common/units.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/state/agent.hpp"

namespace unbound {

/// \brief How long the wrist laser must be wanted before it is on (ten 10 ms ticks).
inline constexpr NanosecondI64 k_laser_warmup_ns = 100'000'000 * ns;

/// \brief Whether `state`'s current slot is occupied and carried by the large carrier:
///   `carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, current) == k_large` (for an
///   admitted loadout only a heavy's large weapon slot). Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool largeCarrierCurrent(PlayerState const& state) {
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    return carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, current) ==
           weapon::WeaponCategoryType::k_large;
}

/// \brief Whether `state` wants its wrist laser on at `now` (the tick `state` is for).
/// \detail Large carrier current (`largeCarrierCurrent(state)`): `!state.live.look.large_laser_off`
///   AND the draw is finished: `state.live.slots.switched_at` is empty, or `now - *switched_at >=
///   slotSwitchDuration(state.spawn.suit_type, state.spawn.loadout.weapons, current)`; `laser_on`
///   is ignored there. Every other current slot: `state.live.look.laser_on` (the laser key held
///   this tick); `large_laser_off` and `switched_at` are ignored there. Pure.
/// \pre `state.live.slots.current < k_inventory_slot_count`; `state.spawn.suit_type` valid.
[[nodiscard]] inline bool laserWanted(PlayerState const& state, TickPoint now) {
    if (!largeCarrierCurrent(state)) return state.live.look.laser_on;
    if (state.live.look.large_laser_off) return false;
    if (!state.live.slots.switched_at.has_value()) return true;
    NanosecondI64 const since_switch = now - *state.live.slots.switched_at;
    return since_switch >= slotSwitchDuration(state.spawn.suit_type, state.spawn.loadout.weapons,
                                              static_cast<InventorySlot>(state.live.slots.current));
}

/// \brief The warm-up `step()` stores for `stepped` (this tick's state with every other field
///   already final, its `look.laser_warmup_ns` still the previous tick's value):
///   `min(stepped.look.laser_warmup_ns + dt, k_laser_warmup_ns)` when `laserWanted(stepped,
///   now)`, else 0.
/// \detail So with the 10 ms tick the laser is on for the first time on the 10th consecutive
///   wanted tick (100 ms), drops to 0 on the first tick it is not wanted, and a switch to the
///   large carrier counts only from the tick its draw is finished (that tick included). Pure.
/// \pre as `laserWanted`; `dt > 0`; `stepped.look.laser_warmup_ns` in [0, k_laser_warmup_ns].
[[nodiscard]] inline NanosecondI64 nextLaserWarmup(PlayerState const& stepped, TickPoint now,
                                                   NanosecondI64 dt) {
    if (!laserWanted(stepped, now)) return 0 * ns;
    return std::min<NanosecondI64>(stepped.live.look.laser_warmup_ns + dt, k_laser_warmup_ns);
}

/// \brief Whether `state`'s wrist laser is on (beam drawn for every viewer, left arm pointing):
///   `state.live.look.laser_warmup_ns >= k_laser_warmup_ns` AND, when the current slot is carried
///   by the large carrier (`largeCarrierCurrent(state)`), `!state.live.look.large_laser_off`
///   (whatever `laser_on` says: the laser key toggles the latch there, it does not light the
///   laser), else `state.live.look.laser_on` (`large_laser_off` is ignored). Below the warm-up it
///   is false whatever the look flags say. Pure.
/// \todo ISSUE 26-11-03-10 The wrist laser stays on while the left hand is busy
/// \pre `state.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline bool laserShown(PlayerState const& state) {
    if (state.live.look.laser_warmup_ns < k_laser_warmup_ns) return false;
    if (largeCarrierCurrent(state)) return !state.live.look.large_laser_off;
    return state.live.look.laser_on;
}

}  // namespace unbound
