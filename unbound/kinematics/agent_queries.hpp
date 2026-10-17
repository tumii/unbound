#pragma once

#include "src/unbound/core/units.hpp"
#include "unbound/common/weapon/weapon_type.hpp"
#include "unbound/state/agent.hpp"

// Pure queries over one agent's datum that the sim and presentation both read.
namespace unbound {

/// \brief The weapon currently equipped by `s`: `s.weapons[s.live.slots.current]`.
/// \pre `s.live.slots.current < k_inventory_slot_count`.
[[nodiscard]] inline weapon::WeaponType currentWeapon(PlayerState const& s) {
    return s.spawn.loadout.weapons[s.live.slots.current];
}

/// \brief Whether either renderer draws `s`'s grapple cord this tick: attached
///   (`s.live.grapple.target != k_none`) or the post-miss line still showing
///   (`s.live.grapple.remaining_ns > 0`). The cord runs from the arm's hand to
///   `s.live.grapple.anchor` in both cases. Pure.
[[nodiscard]] inline bool grappleCordVisible(PlayerState const& s) {
    return s.live.grapple.target != GrappleTargetKind::k_none ||
           s.live.grapple.remaining_ns > 0 * ns;
}

/// \brief Whether `state` is overcharged: `state.live.vitals.overcharge_remaining_ns > 0`. Pure.
/// \detail What overcharge gates (no energy regen, an inert arm, a dropped flag) and on which
///   state each gate reads it is documented with `step()` (physics/physics_world.hpp).
/// \todo ISSUE 26-09-07-18 Developer decisions: sidearm slots, grenade refill, own mines, throw
[[nodiscard]] constexpr bool isOvercharged(PlayerState const& state) {
    return state.live.vitals.overcharge_remaining_ns > 0 * ns;
}

}  // namespace unbound
