#pragma once

#include <string_view>

#include "src/unbound/physics/suit.hpp"

namespace unbound {

/// \brief The display name of an agent nobody named: "bot_light", "bot_medium", "bot_heavy" for
///   the three suits, "bot" for any other value. The one source for server and clients.
[[nodiscard]] constexpr std::string_view botDisplayName(SuitType suit) {
    switch (suit) {
        case SuitType::k_light:
            return "bot_light";
        case SuitType::k_medium:
            return "bot_medium";
        case SuitType::k_heavy:
            return "bot_heavy";
        case SuitType::k_count:
            break;
    }
    return "bot";
}

}  // namespace unbound
