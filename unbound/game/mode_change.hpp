/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/round_roster.hpp"

// What survives a change of game mode: the one rule the server's mode reset and the client's
// funnel share.
namespace unbound {
inline namespace game {

/// \brief Whether a player on `team` keeps it when the mode changes to one of kind `kind`, life
///   `life` and `team_count` teams: the mode does not run the ladder (`!usesLadder(kind, life)`)
///   and `team` is playable under `team_count` (team_count 0: only `k_merc_team`; otherwise
///   1..team_count). Never for `k_spectator_team`.
/// \detail A ladder mode (duel, slice wars) queues every entrant as a spectator until it is
///   promoted, so no team is kept there. Examples: ctf -> tdm (2 teams), team 2: kept; tdm ->
///   ffa (0 teams), team 1: not kept; ffa -> roam, team 0: kept; any -> duel: not kept. Pure,
///   constexpr.
[[nodiscard]] constexpr bool teamKeptAcrossModeChange(ModeKind kind, LifeKind life,
                                                      std::uint8_t team_count, std::uint8_t team) {
    if (usesLadder(kind, life) || team == k_spectator_team) return false;
    if (team_count == 0) return team == k_merc_team;
    return team >= 1 && team <= team_count;
}

}  // namespace game
}  // namespace unbound
