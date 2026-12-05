/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// Which hand gun the hand carry keeps, raises or puts away while a robot-carried gun is or was
// selected. Pure functions of the state and the presentation record; presentation reads them, the
// sim does not.
namespace unbound {

namespace detail {

/// \brief Whether `slot` is one of the numbered slots `k_weapon_1..4`.
[[nodiscard]] inline bool numberedSlot(std::uint8_t slot) {
    return slot >= static_cast<std::uint8_t>(InventorySlot::k_weapon_1) &&
           slot <= static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
}

}  // namespace detail

/// \brief The slot whose gun the right hand keeps in the carry: engaged iff
///   `!speedLanceOut(state)`, `robotCarried(suit, weapons, current)` and `h = heldHandSlot(state,
///   presentation)` is a numbered slot (`k_weapon_1..4`); then `h`.
/// \detail `nullopt` while an in-hand slot is current, while the hands' slot is the melee slot
///   (nothing is carried; the melee weapon rests on its forearm as before), and while the lance is
///   out (every numbered slot at its rest). Independent of time: engaged from the switch tick into
///   a robot-carried slot on, through its draw and through a switch between robot-carried slots
///   (`hand_slot` is kept). With the presentation of an agent that never switched (`hand_slot`
///   empty) and a robot-carried slot current, the fallback hand slot (`fallbackHandSlot`) when it
///   is numbered; likewise when the recorded `hand_slot` is empty or robot-carried under the
///   loadout. Pure.
/// \pre as `heldHandSlot`.
[[nodiscard]] inline std::optional<InventorySlot> carriedHandSlot(
    PlayerState const& state, AgentPresentation const& presentation) {
    if (speedLanceOut(state)) return std::nullopt;
    if (!robotCarried(state.spawn.suit_type, state.spawn.loadout.weapons,
                      static_cast<InventorySlot>(state.live.slots.current))) {
        return std::nullopt;
    }
    std::uint8_t const held = heldHandSlot(state, presentation);
    if (!detail::numberedSlot(held)) return std::nullopt;
    return static_cast<InventorySlot>(held);
}

/// \brief Whether the current slot was raised out of the carry by its latest switch:
///   `!speedLanceOut(state)`, the current slot numbered and `isHandSlot`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)` and
///   `presentation.hand_slot == current`.
/// \detail True from the switch tick of a robot-carried -> in-hand switch back to the kept gun
///   until the next slot change (also once the draw is over; callers gate on `slotSwitchProgress
///   < 1`).
///   False for a switch from a robot-carried slot to another in-hand slot (`hand_slot !=
///   current`), for every switch between in-hand slots, for the melee slot, and for the
///   presentation of an agent that never switched (`previous_slot` 0, the melee slot). Pure.
/// \pre as `heldHandSlot`; `presentation.previous_slot < k_inventory_slot_count`.
[[nodiscard]] inline bool drawnFromCarry(PlayerState const& state,
                                         AgentPresentation const& presentation) {
    if (speedLanceOut(state)) return false;
    std::uint8_t const current = state.live.slots.current;
    auto const& weapons = state.spawn.loadout.weapons;
    suit::SuitType const suit = state.spawn.suit_type;
    return detail::numberedSlot(current) &&
           isHandSlot(suit, weapons, static_cast<InventorySlot>(current)) &&
           presentation.previous_slot != current &&
           robotCarried(suit, weapons, static_cast<InventorySlot>(presentation.previous_slot)) &&
           presentation.hand_slot == current;
}

/// \brief The kept hand gun being put away from the carry: engaged iff `!speedLanceOut(state)`,
///   `presentation.previous_slot != current`, `robotCarried(suit, weapons, previous_slot)`,
///   `!robotCarried(suit, weapons, current)`, `presentation.hand_slot` engaged, numbered
///   (`k_weapon_1..4`), `isHandSlot`, and
///   `*presentation.hand_slot != current`; then `*presentation.hand_slot`.
/// \detail Engaged from the switch tick of a robot-carried -> in-hand switch to a slot other than
///   the kept gun (the melee slot included) until the next slot change, whatever the time (callers
///   gate on `handPutAwayProgress < 1`). `nullopt` for a switch back to the kept gun
///   (`drawnFromCarry`), for a switch between robot-carried slots (the gun stays carried), for
///   every switch that starts from an in-hand slot, with the hand slot the melee slot, with the
///   lance out, with a recorded hand slot that is now robot-carried or empty under the loadout, and
///   for the presentation of an agent that never switched. Never equal to `carriedHandSlot` or to
///   the current slot. Pure.
/// \pre as `heldHandSlot`; `presentation.previous_slot < k_inventory_slot_count`.
[[nodiscard]] inline std::optional<InventorySlot> carryPutAwaySlot(
    PlayerState const& state, AgentPresentation const& presentation) {
    if (speedLanceOut(state)) return std::nullopt;
    std::uint8_t const current = state.live.slots.current;
    auto const& weapons = state.spawn.loadout.weapons;
    suit::SuitType const suit = state.spawn.suit_type;
    if (presentation.previous_slot == current ||
        robotCarried(suit, weapons, static_cast<InventorySlot>(current)) ||
        !robotCarried(suit, weapons, static_cast<InventorySlot>(presentation.previous_slot)) ||
        !presentation.hand_slot.has_value()) {
        return std::nullopt;
    }
    std::uint8_t const kept = *presentation.hand_slot;
    if (!detail::numberedSlot(kept) || kept == current ||
        !isHandSlot(suit, weapons, static_cast<InventorySlot>(kept))) {
        return std::nullopt;
    }
    return static_cast<InventorySlot>(kept);
}

}  // namespace unbound
