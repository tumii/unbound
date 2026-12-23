/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Who watches the match, as pure data.
namespace unbound {

/// \brief Who watches the match: how many people, and the names of the first of them.
/// \detail `total` counts everyone watching, 255 standing for 255 or more; `names` holds at most
///   the first k_max_listed_spectators (net/spectator_message.hpp) of them, so it may be shorter
///   than `total`. A default list is empty: nobody watches, or the session does not say.
///   Nothing here cleans names. Those of a decoded list are untrusted bytes: they may be cut
///   inside a character and may hold NUL, control bytes or invalid UTF-8. The list in SessionView
///   holds cleaned names (SessionViewBuilder::setSpectators).
struct SpectatorList {
    std::uint8_t total = 0;
    std::vector<std::string> names;
    bool operator==(SpectatorList const&) const = default;
};

}  // namespace unbound
