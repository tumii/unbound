/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Whether a player may be played on `team` under a mode with `team_count` teams.
/// \detail The spectator sentinel (k_spectator_team) never; with team_count == 0 (a mode without
///   teams) team 0 only; otherwise exactly 1..team_count (team 0, MERC, is not a choice in a mode
///   with teams). `team` is 32-bit so a parsed command number above 255 is refused rather than
///   wrapped: teamPlayable(257, 2) is false. Pure.
[[nodiscard]] constexpr bool teamPlayable(std::uint32_t team, std::uint8_t team_count) {
    if (team == k_spectator_team) return false;
    if (team_count == 0) return team == 0;
    return team >= 1 && team <= team_count;
}

}  // namespace unbound
