/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/suit/suits.hpp"
#include "unbound/game/arm.hpp"
#include "unbound/state/agent.hpp"

// Agent factories shared by the simulation tests. Test-only (see BUILD).
namespace unbound {

/// \brief A default-constructed `PlayerState` at full strength: energy and armor at its suit's
///   `suit::describe` values and the arm pouch full (`items_ready = armCapacity(suit, arm item)`).
///   Every other field keeps its default (default suit and arm item, at the origin, at rest).
[[nodiscard]] inline PlayerState freshAgent() {
    PlayerState state;
    state.live.vitals.energy = suit::describe(state.spawn.suit_type).energy;
    state.live.vitals.armor = suit::describe(state.spawn.suit_type).armor;
    state.live.arm.items_ready = armCapacity(state.spawn.suit_type, state.live.arm.item);
    return state;
}

}  // namespace unbound
