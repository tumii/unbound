/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/slice_wars.hpp"

#include <cmath>

#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/protector.hpp"
#include "unbound/kinematics/deployable.hpp"

namespace unbound {

// ISSUE 26-09-13-09 Slice-wars map: featureless sight line, dark low-contrast grid, no play bounds
std::optional<std::string> sliceWarsLayoutError(GameMap const& map) {
    std::size_t const n = map.zones.size();
    if (n < 3 || n % 2 == 0) {
        return "slice wars needs an odd number of zones, at least 3";
    }
    for (MapZone const& zone : map.zones) {
        if (zone.kind != MapZoneKind::k_capture) {
            return "slice wars needs every zone to be a capture zone (\"" + zone.name +
                   "\" is not)";
        }
    }

    MapObjective const* team1_stand = nullptr;
    MapObjective const* team2_stand = nullptr;
    int team1_stand_count = 0;
    int team2_stand_count = 0;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind != ObjectiveKind::k_flag_stand) continue;
        if (objective.team_id == 1) {
            ++team1_stand_count;
            team1_stand = &objective;
        } else if (objective.team_id == 2) {
            ++team2_stand_count;
            team2_stand = &objective;
        }
    }
    if (team1_stand_count != 1 || team2_stand_count != 1) {
        return "slice wars needs exactly one team 1 and one team 2 flag stand";
    }

    if (!pointInPlanShape(map, map.zones.front().footprint, team1_stand->x_mm, team1_stand->y_mm)) {
        return "team 1's flag stand must lie inside zones[0]";
    }
    if (!pointInPlanShape(map, map.zones.back().footprint, team2_stand->x_mm, team2_stand->y_mm)) {
        return "team 2's flag stand must lie inside zones[n-1]";
    }

    for (std::size_t i = 0; i < n; ++i) {
        bool has_team1_spawn = false;
        bool has_team2_spawn = false;
        for (SpawnZone const& zone : map.spawn_zones) {
            if (zone.zone_index != static_cast<std::int32_t>(i)) continue;
            if (zone.team_id == 1) has_team1_spawn = true;
            if (zone.team_id == 2) has_team2_spawn = true;
        }
        if (!has_team1_spawn || !has_team2_spawn) {
            return "every slice needs a linked spawn zone for both team 1 and team 2";
        }
    }

    return std::nullopt;
}

std::vector<std::uint8_t> sliceWarsZoneOwners(std::size_t zone_count, std::uint8_t front) {
    std::vector<std::uint8_t> owners(zone_count, k_zone_closed);
    owners[front] = 0;
    return owners;
}

std::optional<std::uint8_t> sliceWarsFrontOf(std::span<std::uint8_t const> zone_owners) {
    for (std::size_t i = 0; i < zone_owners.size(); ++i) {
        if (zone_owners[i] != k_zone_closed) return static_cast<std::uint8_t>(i);
    }
    return std::nullopt;
}

std::optional<std::uint64_t> sliceWarsCapturer(GameMap const& map,
                                               std::span<std::uint8_t const> zone_owners,
                                               WorldState const& world) {
    for (FlagState const& flag : world.flags) {
        if (flag.live.phase != FlagPhase::k_carried) continue;
        PlayerState const* holder = nullptr;
        for (PlayerState const& agent : world.agents) {
            if (agent.spawn.agent_id == flag.live.holder) {
                holder = &agent;
                break;
            }
        }
        if (holder == nullptr) continue;
        if (holder->spawn.team_id == flag.spawn.team_id) continue;

        double const x_mm = static_cast<double>(toMillimeters(holder->live.body.position.x));
        double const y_mm = static_cast<double>(toMillimeters(holder->live.body.position.y));
        for (std::size_t s = 0; s < map.spawn_zones.size(); ++s) {
            if (effectiveSpawnZoneTeam(map, zone_owners, s) != holder->spawn.team_id) continue;
            if (pointInPlanShape(map, map.spawn_zones[s].footprint, x_mm, y_mm)) {
                return holder->spawn.agent_id;
            }
        }
    }
    return std::nullopt;
}

DeployableState sliceWarsProtector(GameMap const& map, std::uint8_t front) {
    std::uint8_t const defending_team = *sliceWarsDefendingTeam(front, map.zones.size());
    std::uint8_t const attacking_team = static_cast<std::uint8_t>(3 - defending_team);

    MapObjective const* stand = nullptr;
    for (MapObjective const& objective : map.objectives) {
        if (objective.kind == ObjectiveKind::k_flag_stand && objective.team_id == defending_team) {
            stand = &objective;
            break;
        }
    }

    RegionPoint anchor{};
    for (SpawnZone const& zone : map.spawn_zones) {
        if (zone.zone_index == static_cast<std::int32_t>(front) && zone.team_id == attacking_team) {
            anchor = planShapeAnchorMm(zone.footprint, map.region_points);
            break;
        }
    }

    double const dx = anchor.x_mm - stand->x_mm;
    double const dy = anchor.y_mm - stand->y_mm;
    double const len = std::hypot(dx, dy);
    double const unit_x = len > 0.0 ? dx / len : 0.0;
    double const unit_y = len > 0.0 ? dy / len : 0.0;

    Vec3<ExactLength> const half_extents =
        deployableHalfExtents(DeployableKind::k_protector_turret);
    double const centre_x_mm = stand->x_mm + k_slice_wars_turret_offset_mm * unit_x;
    double const centre_y_mm = stand->y_mm + k_slice_wars_turret_offset_mm * unit_y;
    double const centre_z_mm = stand->z_mm + static_cast<double>(toMillimeters(half_extents.z));

    DeployableState turret;
    turret.spawn.id = 0;
    turret.spawn.owner = 0;
    turret.spawn.team_id = defending_team;
    turret.live.center = Vec3Point<ExactLength>{
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(centre_x_mm))),
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(centre_y_mm))),
        exactLengthFromMm(static_cast<std::int64_t>(std::llround(centre_z_mm)))};
    turret.spawn.half_extents = half_extents;
    turret.spawn.yaw = 0;
    turret.live.hitpoints =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.spawn.hitpoints_max =
        extension<weapon::Protector>(weapon::WeaponType::k_protector)->hitpoints;
    turret.live.shield = extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
    turret.spawn.shield_max = extension<weapon::Protector>(weapon::WeaponType::k_protector)->shield;
    turret.spawn.kind = DeployableKind::k_protector_turret;
    turret.live.aim_yaw = 0;
    return turret;
}

}  // namespace unbound
