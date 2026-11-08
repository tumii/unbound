#include "src/unbound/animation/hand_carry.hpp"

#include <cstdint>
#include <optional>

#include "unbound/common/suit/suit_type.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/hand_slot.hpp"
#include "unbound/kinematics/left_hand.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

namespace unbound {

namespace {

/// \brief Whether `slot` is one of the numbered slots `k_weapon_1..4`.
bool numberedSlot(std::uint8_t slot) {
    return slot >= static_cast<std::uint8_t>(InventorySlot::k_weapon_1) &&
           slot <= static_cast<std::uint8_t>(InventorySlot::k_weapon_4);
}

}  // namespace

std::optional<InventorySlot> carriedHandSlot(PlayerState const& state,
                                             AgentPresentation const& presentation) {
    if (speedLanceOut(state)) return std::nullopt;
    if (!robotCarried(state.spawn.suit_type, state.spawn.loadout.weapons,
                      static_cast<InventorySlot>(state.live.slots.current))) {
        return std::nullopt;
    }
    std::uint8_t const held = heldHandSlot(state, presentation);
    if (!numberedSlot(held)) return std::nullopt;
    return static_cast<InventorySlot>(held);
}

bool drawnFromCarry(PlayerState const& state, AgentPresentation const& presentation) {
    if (speedLanceOut(state)) return false;
    std::uint8_t const current = state.live.slots.current;
    auto const& weapons = state.spawn.loadout.weapons;
    suit::SuitType const suit = state.spawn.suit_type;
    return numberedSlot(current) &&
           isHandSlot(suit, weapons, static_cast<InventorySlot>(current)) &&
           presentation.previous_slot != current &&
           robotCarried(suit, weapons, static_cast<InventorySlot>(presentation.previous_slot)) &&
           presentation.hand_slot == current;
}

}  // namespace unbound
