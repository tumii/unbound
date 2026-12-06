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

std::optional<std::string> flagModeRefusal(ModeRules const& rules, std::string_view mode_name,
                                           MapFlagModes offered, std::string_view map_stem) {
    std::string_view kind;
    switch (flagModeNeed(rules)) {
        case FlagModeNeed::k_two_flag:
            if (offered.two_flag) return std::nullopt;
            kind = "two-flag";
            break;
        case FlagModeNeed::k_one_flag:
            if (offered.one_flag) return std::nullopt;
            kind = "one-flag";
            break;
        case FlagModeNeed::k_none:
            return std::nullopt;
    }
    return std::string(mode_name) + " needs a " + std::string(kind) + " map; " +
           std::string(map_stem) + " is not one";
}

std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command) {
    std::vector<BotEntry> entries;
    for (int index = 0; index < command.count; ++index) {
        entries.push_back(
            BotEntry{0, command.team,
                     command.suit.value_or(rotatedBotSuit(static_cast<std::size_t>(index)))});
    }
    return entries;
}

ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                std::int32_t ctf_overtime_min) {
    ModeRules rules = rulesFor(kind);
    rules.friendly_fire = configured.friendly_fire;
    rules.flag_return_s = configured.flag_return_s;
    rules.flag_kill_holder = configured.flag_kill_holder;
    rules.flag_kill_others = configured.flag_kill_others;
    rules.flag_hold_score = configured.flag_hold_score;
    if (kind == ModeKind::k_ctf) rules.overtime_min = ctf_overtime_min;
    return rules;
}

ModeRules rulesForModeChange(ModeKind kind, std::string_view preset, ModeRules const& configured,
                             std::int32_t ctf_overtime_min, RuleOverlay const& overlay) {
    ModeRules rules = rulesForCommandedMode(kind, configured, ctf_overtime_min);
    if (ModePreset const* const named = findModePreset(preset))
        rules = withModePreset(rules, *named);
    return withRuleOverlay(rules, overlay);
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
