/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <span>

#include "src/unbound/net/messages.hpp"

namespace unbound {

/// \brief Whether a joined client may use the whole reliable payload `payload` before the payloads
///   sent ahead of it have arrived.
/// \detail True iff its first byte is k_game_events, k_hit_confirm or k_damage_taken. False for an
///   empty payload and for every other first byte, unknown ones included. Never throws. Pure.
[[nodiscard]] inline bool deliversOnArrival(std::span<std::byte const> payload) {
    if (payload.empty()) return false;
    switch (static_cast<MessageType>(payload.front())) {
        case MessageType::k_game_events:
        case MessageType::k_hit_confirm:
        case MessageType::k_damage_taken:
            return true;
        default:
            return false;
    }
}

}  // namespace unbound
