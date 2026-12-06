/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// What both server-command executors (local play, GameHost sessions) share: the /mode rules
// (presets and stored rule settings included), the rule-setting announcement, /bot spawn
// entries and cap, roster lookup, the slice-wars map fact and the flag-mode refusal.

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/map_flag_modes.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/rule_settings.hpp"

namespace unbound {

/// \brief Whether `map` passes the slice-wars layout rule (what `/mode slice_wars` needs):
///   `!sliceWarsLayoutError(map)`.
[[nodiscard]] bool mapHostsSliceWars(GameMap const& map);

/// \brief Why a match under `rules` cannot run on a map offering `offered`, as the line the
///   sender (or the start-up console) reads; nullopt when it can.
/// \detail flagModeNeed(rules) == k_two_flag and !offered.two_flag: "<mode_name> needs a
///   two-flag map; <map_stem> is not one". k_one_flag and !offered.one_flag: "<mode_name> needs
///   a one-flag map; <map_stem> is not one". k_none, or the needed flag set offered: nullopt.
///   The other flag set being offered or not never matters. `mode_name` and `map_stem` are
///   copied unchanged. THE predicate both command executors and both start paths use. Pure.
[[nodiscard]] std::optional<std::string> flagModeRefusal(ModeRules const& rules,
                                                         std::string_view mode_name,
                                                         MapFlagModes offered,
                                                         std::string_view map_stem);

/// \brief The roster entries a `/bot spawn` adds, ids still unset: `command.count` entries on
///   `command.team`, each with `command.suit`, or rotatedBotSuit(i) for entry i when it named
///   none. Empty for a count of 0 or less.
[[nodiscard]] std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command);

/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire,
///   flag_return_s, flag_kill_holder, flag_kill_others and flag_hold_score kept, and overtime_min =
///   ctf_overtime_min (GameConfig) when kind is k_ctf.
[[nodiscard]] ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                              std::int32_t ctf_overtime_min);

/// \brief The rules a mode change starts: rulesForCommandedMode(kind, configured,
///   ctf_overtime_min), then withModePreset with the preset named `preset` when it is non-empty
///   and names one, then withRuleOverlay(…, overlay). Pure.
/// \pre `preset` is empty or names a k_mode_presets row whose kind is `kind`.
[[nodiscard]] ModeRules rulesForModeChange(ModeKind kind, std::string_view preset,
                                           ModeRules const& configured,
                                           std::int32_t ctf_overtime_min,
                                           RuleOverlay const& overlay);

/// \brief The announcement of a stored rule setting: "<key> = <ruleSettingText> from the next
///   map". Pure.
/// \pre findRuleSetting(key) is non-null.
[[nodiscard]] std::string ruleSettingStoredLine(std::string_view key, std::int64_t value);

/// \brief The cap refusal line runChatCommand also uses, for a spawn cut short on execution:
///   "bot limit is <k_max_bots> (<present> present)".
[[nodiscard]] std::string botLimitLine(std::size_t present);

/// \brief `entries` cut to what still fits under k_max_bots beside `present` bots (none when
///   `present >= k_max_bots`); `*truncated` is set to whether any were dropped.
/// \pre truncated is non-null.
[[nodiscard]] std::vector<BotEntry> withinBotCap(std::vector<BotEntry> entries, std::size_t present,
                                                 bool* truncated);

/// \brief The line a kick's sender gets when the target is gone at execution (the host's
///   kickAgent returned false; in local play, an id that is neither the ego nor a roster bot).
inline constexpr std::string_view k_kick_gone_line = "kick failed: that player has left";

/// \brief "could not move that player to <teamDisplayName(team)>": the line a `/team` sender
///   gets when the move fails at execution (the host's forceTeam returned false; in local play, an
///   id that is neither a roster bot nor an ego move assignTeam accepted). Pure.
[[nodiscard]] std::string moveRefusedLine(std::uint8_t team);

/// \brief The first roster entry whose agent_id is `agent_id`, or `roster->end()`.
/// \pre roster is non-null.
[[nodiscard]] std::vector<BotEntry>::iterator rosterEntry(std::vector<BotEntry>* roster,
                                                          std::uint64_t agent_id);

}  // namespace unbound
