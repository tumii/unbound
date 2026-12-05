/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <string_view>

#include "unbound/common/suit/suit_type.hpp"

namespace unbound {
inline namespace game {

/// \brief The display name of an agent nobody named: "bot_light", "bot_medium", "bot_heavy" for
///   the three suits, "bot" for any other value. The one source for server and clients.
[[nodiscard]] constexpr std::string_view botDisplayName(suit::SuitType suit) {
    switch (suit) {
        case suit::SuitType::k_light:
            return "bot_light";
        case suit::SuitType::k_medium:
            return "bot_medium";
        case suit::SuitType::k_heavy:
            return "bot_heavy";
        case suit::SuitType::k_count:
            break;
    }
    return "bot";
}

}  // namespace game
}  // namespace unbound
