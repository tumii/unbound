#include "src/unbound/server/spawn_select.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

#include "src/unbound/world/volume_sample.hpp"

namespace unbound {

SpawnPoint selectSpawn(GameMap const& map, std::uint8_t team_id, double requested_x_mm,
                       double requested_y_mm) {
    double const half_width_mm = map.width_m * 1000.0 / 2.0;
    double const half_depth_mm = map.depth_m * 1000.0 / 2.0;
    SpawnPoint const clamped{std::clamp(requested_x_mm, -half_width_mm, half_width_mm),
                             std::clamp(requested_y_mm, -half_depth_mm, half_depth_mm)};

    double best_distance_sq = std::numeric_limits<double>::infinity();
    SpawnPoint best = clamped;
    bool matched = false;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (!zoneServesTeam(zone, team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, clamped.x_mm, clamped.y_mm)) return clamped;
        RegionPoint const anchor = planShapeAnchorMm(zone.footprint, map.region_points);
        double const dx = anchor.x_mm - clamped.x_mm;
        double const dy = anchor.y_mm - clamped.y_mm;
        double const distance_sq = dx * dx + dy * dy;
        if (distance_sq < best_distance_sq) {
            best_distance_sq = distance_sq;
            best = SpawnPoint{anchor.x_mm, anchor.y_mm};
        }
    }
    return matched ? best : clamped;
}

bool spawnPickAllowed(GameMap const& map, std::uint8_t team_id, double x_mm, double y_mm) {
    bool matched = false;
    for (SpawnZone const& zone : map.spawn_zones) {
        if (!zoneServesTeam(zone, team_id)) continue;
        matched = true;
        if (pointInPlanShape(map, zone.footprint, x_mm, y_mm)) return true;
    }
    return !matched;
}

}  // namespace unbound
