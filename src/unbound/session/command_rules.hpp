#pragma once

// What both server-command executors (local play, GameHost sessions) share: the /mode rules,
// /bot spawn entries and cap, roster lookup and the slice-wars map fact.

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "src/unbound/server/bot_roster.hpp"
#include "src/unbound/server/server_command.hpp"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Whether `map` passes the slice-wars layout rule (what `/mode slice_wars` needs):
///   `!sliceWarsLayoutError(map)`.
[[nodiscard]] bool mapHostsSliceWars(GameMap const& map);

/// \brief The roster entries a `/bot spawn` adds, ids still unset: `command.count` entries on
///   `command.team`, each with `command.suit`, or rotatedBotSuit(i) for entry i when it named
///   none. Empty for a count of 0 or less.
[[nodiscard]] std::vector<BotEntry> newBotEntries(SpawnBotsCommand const& command);

/// \brief The rules `/mode` applies: rulesFor(kind) with the configured friendly_fire,
///   flag_return_s, flag_kill_holder, flag_kill_others and flag_hold_score kept, and overtime_min =
///   ctf_overtime_min (GameConfig) when kind is k_ctf.
[[nodiscard]] ModeRules rulesForCommandedMode(ModeKind kind, ModeRules const& configured,
                                              std::int32_t ctf_overtime_min);

/// \brief The cap refusal line runChatCommand also uses, for a spawn cut short on execution:
///   "bot limit is <k_max_bots> (<present> present)".
[[nodiscard]] std::string botLimitLine(std::size_t present);

/// \brief `entries` cut to what still fits under k_max_bots beside `present` bots (none when
///   `present >= k_max_bots`); `*truncated` is set to whether any were dropped.
/// \pre truncated is non-null.
[[nodiscard]] std::vector<BotEntry> withinBotCap(std::vector<BotEntry> entries, std::size_t present,
                                                 bool* truncated);

/// \brief The first roster entry whose agent_id is `agent_id`, or `roster->end()`.
/// \pre roster is non-null.
[[nodiscard]] std::vector<BotEntry>::iterator rosterEntry(std::vector<BotEntry>* roster,
                                                          std::uint64_t agent_id);

}  // namespace unbound
