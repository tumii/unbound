/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/world/region.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {

// DATA, not algorithm: the map-authored, mode-facing placements -- where a
// team may spawn and where a mode's objectives stand -- apart from the
// server-side functions that select over them (rules/spawn_select.hpp).
//
// A `team_id` of 0 is UNBOUND: no team owns it, so every team may use it.
// Otherwise it is a real team id in [1, k_max_teams] (game/game_mode.hpp),
// which the bake validates -- k_spectator_team is never a valid binding.

/// \brief What a zone is for: `k_capture` is an area a mode can hand to a team (JSON "capture");
///   `k_course` is a named place the tutorial reacts to (JSON "course") and no mode reads; `k_flag`
///   is an area owned by the team that brought its flag home (JSON "flag").
/// \detail A `k_flag` zone is authored without an owner. Its flag is the one flag stand linked to
///   it (`MapObjective::zone_index`).
enum class MapZoneKind : std::uint8_t { k_capture = 0, k_course = 1, k_flag = 2 };
inline constexpr std::size_t k_map_zone_kind_count = 3;

/// \brief What effectiveSpawnZoneTeam returns for a spawn zone whose `k_flag` zone nobody owns.
/// \detail Never authored, never an entry of a zone-owner vector, never on the wire. No agent has
///   this team id, so zoneTeamServes(k_zone_neutral, t) is true for t == k_merc_team only.
inline constexpr std::uint8_t k_zone_neutral = 254;

/// \brief A vertical extent in world millimetres, inclusive on both ends (JSON "z_span_mm":
///   [min, max]).
/// \pre min_mm < max_mm (the bake rejects anything else).
struct ZSpanMm {
    double min_mm = 0.0;
    double max_mm = 0.0;
};

/// \brief `SpawnZone::zone_index` for a spawn zone that belongs to the play field (no zone).
inline constexpr std::int32_t k_spawn_zone_unlinked = -1;

/// \brief One authored zone: a plan-view footprint, its kind, the team that owns it at map load
///   (0 = neutral), a name unique within the map (what a mode and the editor call it) and an
///   optional vertical span.
/// \detail `k_course` zones are read by the tutorial alone; no mode reads them (the slice-wars
///   contract rejects a map carrying a zone of any kind but `k_capture`). `z_span` absent =
///   unbounded in z.
struct MapZone {
    PlanShape footprint;
    MapZoneKind kind = MapZoneKind::k_capture;
    std::uint8_t owner_team = 0;
    std::string name;
    std::optional<ZSpanMm> z_span;
};

/// \brief One authored spawn area: a plan-view footprint in the map's own
/// footprint vocabulary, plus the team it belongs to.
/// \detail A map that declares none leaves spawn placement to the player's
/// picked point alone. `zone_index >= 0` links it to `GameMap::zones[zone_index]`: the zone gates
///   it (a closed zone serves nobody) and, when `team_id == 0`, the zone's owner is the team it
///   serves; a numbered `team_id` serves that team while the zone is open (effectiveSpawnZoneTeam).
///   Linked to a `k_flag` zone, its `team_id` is 0 (the bake guarantees it) and it serves no
///   numbered team while nobody owns that zone.
///   MERC (team 0) may use every zone that is not closed (zoneTeamServes).
///   `k_spawn_zone_unlinked` keeps today's meaning of `team_id` alone. `z_span` present: a spawn
///   standing anywhere in this footprint stands on the highest spawnSurfaceHeight candidate (the
///   climbed layer-0 ground or a structure top) that lies in the span. Absent: the highest
///   candidate. Neither reaches an upper layer over open layer-0 ground (a cave floor stays the
///   spawn surface under its ceiling).
struct SpawnZone {
    PlanShape footprint;
    std::uint8_t team_id = 0;
    std::int32_t zone_index = k_spawn_zone_unlinked;
    std::optional<ZSpanMm> z_span;
};

/// \brief Whether an agent of `team_id` may spawn in a zone currently serving `zone_team`.
/// \detail THE rule; the server's selectSpawn, the picker and the zone overlays must never
///   disagree about which zones are yours. A closed zone (`zone_team == k_zone_closed`) serves
///   nobody. An unbound zone (`zone_team == 0`) serves every team. MERC (`team_id ==
///   k_merc_team`, every agent of a teamless mode: ffa, roam) is served by every zone that is not
///   closed. Otherwise a zone serves only its own team. An unowned flag zone (`zone_team ==
///   k_zone_neutral`) therefore serves MERC and no numbered team. The team-id form is what a
///   renderer holding a zone's colour (but not its footprint) asks.
[[nodiscard]] constexpr bool zoneTeamServes(std::uint8_t zone_team, std::uint8_t team_id) {
    if (zone_team == k_zone_closed) return false;
    return zone_team == 0 || team_id == k_merc_team || zone_team == team_id;
}

/// \brief Whether `team_id` may spawn in `zone`: zoneTeamServes(zone.team_id, team_id).
[[nodiscard]] constexpr bool zoneServesTeam(SpawnZone const& zone, std::uint8_t team_id) {
    return zoneTeamServes(zone.team_id, team_id);
}

struct GameMap;

/// \brief The team a spawn zone serves right now.
/// \detail Unlinked (`zone_index == k_spawn_zone_unlinked`): `spawn_zone.team_id`. Linked: let
///   `owner` be `zone_owners[zone_index]` when `zone_owners` is non-empty (a mode's live
///   ownership, one byte per zone in map order), else the zone's authored `owner_team`. Then:
///   `owner == k_zone_closed` -> `k_zone_closed` (serves nobody: zoneTeamServes is false for
///   every team); else `spawn_zone.team_id != 0` -> `spawn_zone.team_id`; else the zone's kind is
///   `k_flag` and `owner == 0` -> `k_zone_neutral` (serves MERC and no numbered team); else
///   `owner`. 0 means "serves every team" as for zoneTeamServes.
/// \pre spawn_zone_index < map.spawn_zones.size(); a linked zone_index < map.zones.size() (the
///   bake guarantees it); zone_owners is empty or has exactly map.zones.size() entries.
[[nodiscard]] std::uint8_t effectiveSpawnZoneTeam(GameMap const& map,
                                                  std::span<std::uint8_t const> zone_owners,
                                                  std::size_t spawn_zone_index);

/// \brief Whether world point (x, y, z) lies inside `zone`: inside its footprint
///   (pointInOrOnPlanShape: boundary included for every shape) and, when `zone.z_span` is set,
///   min_mm <= z <= max_mm.
/// \detail No span: any z inside the footprint counts. Pure.
/// \pre `zone` is one of `map.zones` (a polygon footprint indexes `map.region_points`).
[[nodiscard]] bool mapZoneContains(GameMap const& map, MapZone const& zone, double x_mm,
                                   double y_mm, double z_mm);

/// \brief Why a spawn-screen pick was refused, for the spawn panel's text.
/// \detail Lives here (not rules/spawn_select.hpp, which computes it, or ui/funnel_panels.hpp,
///   which reads it to word the panel) because both of those already depend on `world` and
///   neither may depend on the other -- rules/spawn_select.hpp's `spawnPickRefusal` returns this,
///   ui/funnel_panels.hpp's `spawnPanelText` takes it, and putting it in the one package both
///   already reach avoids inventing a dependency edge just to move one enum value.
enum class SpawnPickRefusal : std::uint8_t {
    k_none,
    k_outside_zone,
    k_reserved_nearby,
    k_outside_bounds
};

/// \brief What an objective placement is for.
/// \detail `k_flag_stand` is where a flag stands at home: the flag modes seed their flags from
///   these.
enum class ObjectiveKind : std::uint8_t {
    k_flag_stand = 0,
};

/// \brief `MapObjective::zone_index` for an objective that belongs to no zone.
inline constexpr std::int32_t k_objective_unlinked = -1;

/// \brief One authored objective: a point placement (world millimetres, map center at (0, 0))
///   owned by a team.
/// \detail `zone_index >= 0` links a team-0 flag stand to the `k_flag` zone
///   `GameMap::zones[zone_index]`: its flag is the one that captures the zone (the bake guarantees
///   the index, the kind and the team).
struct MapObjective {
    ObjectiveKind kind = ObjectiveKind::k_flag_stand;
    std::uint8_t team_id = 0;
    double x_mm = 0.0;
    double y_mm = 0.0;
    double z_mm = 0.0;
    std::int32_t zone_index = k_objective_unlinked;
};

/// \brief The flag-stand objectives of `map.objectives`, in their authored order; empty when the
///   map authors none.
[[nodiscard]] std::vector<MapObjective> flagStandObjectives(GameMap const& map);

}  // namespace unbound
