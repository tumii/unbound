#pragma once

#include <algorithm>
#include <cstddef>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/game/loadout.hpp"

// How far the slot swap and the melee swing have run, for the drawn weapon and the posed arms
// (PLAN-held-weapon-poses split them out of weapon_motion.hpp so the arm pose reads them without
// the weapon motion). Pure, a function of state (plus a caller-supplied time) alone.
namespace unbound {

/// \brief Fraction of the swap elapsed at `now`: 1 when `state.slots.switched_at` is empty;
///   otherwise `clamp((now - switched_at) / suit::describe(state.suit_type).slot_switch_duration,
///   0, 1)`. It reaches 1 on the first tick the switch gate admits a fire of the new slot, so the
///   weapon arrives at its firing position exactly when it is ready.
/// \pre `now >= *state.slots.switched_at` when set.
[[nodiscard]] inline double slotSwitchProgress(PlayerState const& state, TickPoint now) {
    if (!state.slots.switched_at.has_value()) return 1.0;
    double const elapsed_ns = static_cast<double>(toNanos(now - *state.slots.switched_at));
    double const duration_ns =
        static_cast<double>(toNanos(suit::describe(state.suit_type).slot_switch_duration));
    return std::clamp(elapsed_ns / duration_ns, 0.0, 1.0);
}

/// \brief Progress of the melee swing in flight or fading, per the "Melee swing" section:
///   `nullopt` when `state.melee.cooldown_remaining <= 0`, else `clamp((cooldown - remaining) /
///   swing, 0, 1)` with `cooldown`/`swing` from `meleeOf` of the weapon in the melee slot.
[[nodiscard]] inline std::optional<double> meleeSwingProgress(PlayerState const& state) {
    if (state.melee.cooldown_remaining <= 0 * ns) return std::nullopt;
    weapon::WeaponType const melee_weapon =
        state.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    if (spec.swing <= 0 * ns) return std::nullopt;
    NanosecondI64 const elapsed = meleeCooldown(melee_weapon) - state.melee.cooldown_remaining;
    double const progress =
        static_cast<double>(toNanos(elapsed)) / static_cast<double>(toNanos(spec.swing));
    return std::clamp(progress, 0.0, 1.0);
}

}  // namespace unbound
