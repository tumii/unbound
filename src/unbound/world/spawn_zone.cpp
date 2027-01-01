/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/spawn_zone.hpp"

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"

namespace unbound {

std::uint8_t effectiveSpawnZoneTeam(GameMap const& map, std::span<std::uint8_t const> zone_owners,
                                    std::size_t spawn_zone_index) {
    SpawnZone const& spawn_zone = map.spawn_zones[spawn_zone_index];
    if (spawn_zone.zone_index == k_spawn_zone_unlinked) return spawn_zone.team_id;

    std::size_t const zone_index = static_cast<std::size_t>(spawn_zone.zone_index);
    MapZone const& zone = map.zones[zone_index];
    std::uint8_t const owner = zone_owners.empty() ? zone.owner_team : zone_owners[zone_index];
    if (owner == k_zone_closed) return k_zone_closed;
    if (spawn_zone.team_id != 0) return spawn_zone.team_id;
    if (zone.kind == MapZoneKind::k_flag && owner == 0) return k_zone_neutral;
    return owner;
}

bool mapZoneContains(GameMap const& map, MapZone const& zone, double x_mm, double y_mm,
                     double z_mm) {
    if (!pointInOrOnPlanShape(map, zone.footprint, x_mm, y_mm)) return false;
    if (!zone.z_span.has_value()) return true;
    return zone.z_span->min_mm <= z_mm && z_mm <= zone.z_span->max_mm;
}

std::vector<MapObjective> flagStandObjectives(GameMap const& map) {
    std::vector<MapObjective> stands;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind == ObjectiveKind::k_flag_stand) stands.push_back(objective);
    }
    return stands;
}

}  // namespace unbound
