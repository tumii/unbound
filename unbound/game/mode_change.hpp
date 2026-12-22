/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/game_mode.hpp"
#include "unbound/game/round_roster.hpp"
#include "unbound/game/team_playable.hpp"

// What survives a change of game mode: the one rule the server's mode reset and the client's
// funnel share.
namespace unbound {
inline namespace game {

/// \brief Whether a player on `team` keeps it when the mode changes to one of kind `kind`, life
///   `life` and `team_count` teams: the mode does not run the ladder (`!usesLadder(kind, life)`)
///   and `teamPlayable(team, team_count)`, so never for `k_spectator_team`.
/// \detail A ladder mode (duel, slice wars) queues every entrant as a spectator until it is
///   promoted, so no team is kept there. Examples: ctf -> tdm (2 teams), team 2: kept; tdm ->
///   ffa (0 teams), team 1: not kept; ffa -> roam, team 0: kept; any -> duel: not kept. Pure,
///   constexpr.
[[nodiscard]] constexpr bool teamKeptAcrossModeChange(ModeKind kind, LifeKind life,
                                                      std::uint8_t team_count, std::uint8_t team) {
    return !usesLadder(kind, life) && teamPlayable(team, team_count);
}

}  // namespace game
}  // namespace unbound
