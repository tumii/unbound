/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/session/command_rules.hpp"

#include <algorithm>
#include <optional>
#include <string>
#include <string_view>

#include "src/unbound/rules/slice_wars.hpp"
#include "src/unbound/server/flag_presence.hpp"
#include "src/unbound/world/team_palette.hpp"

namespace unbound {

std::string moveRefusedLine(std::uint8_t team) {
    return "could not move that player to " + teamDisplayName(team);
}

bool mapHostsSliceWars(GameMap const& map) { return !sliceWarsLayoutError(map).has_value(); }

std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command) {
    std::vector<BotEntry> entries;
    for (int index = 0; index < command.count; ++index) {
        entries.push_back(
            BotEntry{0, command.team,
                     command.suit.value_or(rotatedBotSuit(static_cast<std::size_t>(index)))});
    }
    return entries;
}

std::string ruleSettingStoredLine(std::string_view key, std::int64_t value) {
    return std::string(key) + " = " + ruleSettingText(*findRuleSetting(key), value) +
           " from the next map";
}

std::string botLimitLine(std::size_t present) {
    return "bot limit is " + std::to_string(k_max_bots) + " (" + std::to_string(present) +
           " present)";
}

std::vector<BotEntry> withinBotCap(std::vector<BotEntry> entries, std::size_t present,
                                   bool* truncated) {
    std::size_t const room = present >= k_max_bots ? 0 : k_max_bots - present;
    *truncated = entries.size() > room;
    if (*truncated) entries.resize(room);
    return entries;
}

std::vector<BotEntry>::iterator rosterEntry(std::vector<BotEntry>* roster, std::uint64_t agent_id) {
    return std::ranges::find(*roster, agent_id, &BotEntry::agent_id);
}

}  // namespace unbound
