/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Who watches the match, as pure data.
namespace unbound {

/// \brief Who watches the match: how many people, and the names of the first of them.
/// \detail `total` counts everyone watching; `names` holds at most the first
///   k_max_listed_spectators (net/spectator_message.hpp) of them, so it may be shorter than
///   `total`. A default list is empty: nobody watches, or the session does not say.
struct SpectatorList {
    std::uint8_t total = 0;
    std::vector<std::string> names;
    bool operator==(SpectatorList const&) const = default;
};

}  // namespace unbound
