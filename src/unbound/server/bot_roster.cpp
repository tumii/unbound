/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/server/bot_roster.hpp"

namespace unbound {

std::vector<BotEntry> seedBotRoster(int count, std::uint8_t team, std::uint64_t first_id) {
    std::vector<BotEntry> roster;
    for (int index = 0; index < count; ++index) {
        auto const offset = static_cast<std::size_t>(index);
        roster.push_back(BotEntry{first_id + offset, team, rotatedBotSuit(offset)});
    }
    return roster;
}

}  // namespace unbound
