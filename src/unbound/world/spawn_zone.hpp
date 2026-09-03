#pragma once

#include <cstdint>

#include "src/unbound/world/region.hpp"

namespace unbound {

// DATA, not algorithm: the map-authored, mode-facing placements -- where a
// team may spawn and where a mode's objectives stand -- apart from the
// server-side functions that select over them (server/spawn_select.hpp).
//
// A `team_id` of 0 is UNBOUND: no team owns it, so every team may use it.
// Otherwise it is a real team id in [1, k_max_teams] (world/game_mode.hpp),
// which the bake validates -- k_spectator_team is never a valid binding.

/// \brief One authored spawn area: a plan-view footprint in the map's own
/// footprint vocabulary, plus the team it belongs to.
/// \detail A map that declares none leaves spawn placement to the player's
/// picked point alone.
struct SpawnZone {
    PlanShape footprint;
    std::uint8_t team_id = 0;
};

/// \brief Whether `team_id` may spawn in a zone bound to `zone_team`.
/// \detail An unbound zone (`zone_team == 0`) serves everyone, a bound one
/// only its own team. THE rule -- the server's selectSpawn and the picker's
/// zone overlay must never disagree about which zones are yours. The team-id
/// form is what a renderer holding a zone's colour (but not its footprint)
/// asks.
[[nodiscard]] constexpr bool zoneTeamServes(std::uint8_t zone_team, std::uint8_t team_id) {
    return zone_team == 0 || zone_team == team_id;
}

/// \brief Whether `team_id` may spawn in `zone`.
[[nodiscard]] constexpr bool zoneServesTeam(SpawnZone const& zone, std::uint8_t team_id) {
    return zoneTeamServes(zone.team_id, team_id);
}

/// \brief What an objective placement is for.
/// \detail Declared so the map format is ready for the capture modes; nothing
/// reads it yet.
enum class ObjectiveKind : std::uint8_t {
    k_flag_stand = 0,
};

/// \brief One authored objective: a point placement (world millimetres, map
/// center at (0, 0)) owned by a team.
/// \detail Every map in the game declares an empty list.
struct MapObjective {
    ObjectiveKind kind = ObjectiveKind::k_flag_stand;
    std::uint8_t team_id = 0;
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
};

}  // namespace unbound
