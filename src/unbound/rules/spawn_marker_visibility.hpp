#pragma once

#include <cstdint>

#include "src/unbound/rules/spawn_select.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

/// \brief Whether a viewer on `viewer_team` may see a spawn marker held on `marker_team`: true
///   when `viewer_team == k_spectator_team`, else exactly `sameSide(marker_team, viewer_team)`
///   (equal teams, or either is 0). The one rule the host's per-peer marker list and the
///   client's map overlay share. Pure, constexpr.
/// \detail So: a spectator sees every marker; a viewer on team 0 (teamless mode, or no team
///   picked yet) sees every marker; a marker on team 0 is seen by everyone; a viewer on team t
///   >= 1 sees markers on t and on 0 only. A marker held by a spectator (marker_team ==
///   k_spectator_team) is seen only by spectators and by team-0 viewers.
[[nodiscard]] constexpr bool spawnMarkerVisibleTo(std::uint8_t marker_team,
                                                  std::uint8_t viewer_team) {
    return viewer_team == k_spectator_team || sameSide(marker_team, viewer_team);
}

}  // namespace unbound
