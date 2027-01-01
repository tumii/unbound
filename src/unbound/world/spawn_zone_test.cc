/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/spawn_zone.hpp"

#include <cstdint>
#include <string>
#include <utility>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

MapZone makeZone(std::uint8_t owner, std::string name = "z") {
    MapZone zone;
    zone.owner_team = owner;
    zone.name = std::move(name);
    return zone;
}

SpawnZone makeSpawn(std::uint8_t team_id, std::int32_t zone_index) {
    SpawnZone zone;
    zone.team_id = team_id;
    zone.zone_index = zone_index;
    return zone;
}

// --- effectiveSpawnZoneTeam ---------------------------------------------

TEST(EffectiveSpawnZoneTeam, UnlinkedReturnsItsOwnTeamId) {
    GameMap map;
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/3, k_spawn_zone_unlinked));
    EXPECT_EQ(effectiveSpawnZoneTeam(map, {}, 0), 3);
}

TEST(EffectiveSpawnZoneTeam, LinkedFollowsTheAuthoredOwnerWithEmptyOwners) {
    GameMap map;
    map.zones.push_back(makeZone(/*owner=*/2));
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/0, /*zone_index=*/0));
    EXPECT_EQ(effectiveSpawnZoneTeam(map, {}, 0), 2);
}

TEST(EffectiveSpawnZoneTeam, LinkedFollowsTheLiveOwnersOverTheAuthoredOne) {
    GameMap map;
    map.zones.push_back(makeZone(/*owner=*/2));  // authored owner ignored once owners is given
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/0, /*zone_index=*/0));
    std::uint8_t const owners[] = {3};
    EXPECT_EQ(effectiveSpawnZoneTeam(map, owners, 0), 3);
}

TEST(EffectiveSpawnZoneTeam, ANumberedTeamIdWinsOverTheZonesOwnerWhileOpen) {
    GameMap map;
    map.zones.push_back(makeZone(/*owner=*/0));
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/2, /*zone_index=*/0));
    std::uint8_t const owners[] = {1};
    EXPECT_EQ(effectiveSpawnZoneTeam(map, owners, 0), 2);
}

TEST(EffectiveSpawnZoneTeam, AClosedZoneOverridesANumberedTeamId) {
    GameMap map;
    map.zones.push_back(makeZone(/*owner=*/0));
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/2, /*zone_index=*/0));
    std::uint8_t const owners[] = {k_zone_closed};
    EXPECT_EQ(effectiveSpawnZoneTeam(map, owners, 0), k_zone_closed);
}

TEST(EffectiveSpawnZoneTeam, LinkedWithAuthoredOwnerZeroAndEmptyOwnersIsUnbound) {
    GameMap map;
    map.zones.push_back(makeZone(/*owner=*/0));
    map.spawn_zones.push_back(makeSpawn(/*team_id=*/0, /*zone_index=*/0));
    EXPECT_EQ(effectiveSpawnZoneTeam(map, {}, 0), 0);
}

// The documented result for a team-0 spawn zone linked to a zone of `kind` whose owner is `owner`.
std::uint8_t servedTeam(MapZoneKind kind, std::uint8_t owner) {
    if (kind == MapZoneKind::k_flag && owner == 0) return k_zone_neutral;
    return owner;  // k_zone_closed included
}

constexpr MapZoneKind k_all_kinds[] = {MapZoneKind::k_capture, MapZoneKind::k_course,
                                       MapZoneKind::k_flag};
constexpr std::uint8_t k_owner_cases[] = {0, 1, 2, k_zone_closed};

TEST(EffectiveSpawnZoneTeam, ATeamZeroSpawnZoneFollowsTheAuthoredOwnerOfEachKind) {
    for (MapZoneKind const kind : k_all_kinds) {
        for (std::uint8_t const owner : k_owner_cases) {
            GameMap map;
            map.zones.push_back(makeZone(owner));
            map.zones[0].kind = kind;
            map.spawn_zones.push_back(makeSpawn(/*team_id=*/0, /*zone_index=*/0));
            EXPECT_EQ(effectiveSpawnZoneTeam(map, {}, 0), servedTeam(kind, owner))
                << "kind " << static_cast<int>(kind) << " owner " << int{owner};
        }
    }
}

TEST(EffectiveSpawnZoneTeam, ATeamZeroSpawnZoneFollowsTheLiveOwnerOfEachKind) {
    for (MapZoneKind const kind : k_all_kinds) {
        for (std::uint8_t const owner : k_owner_cases) {
            GameMap map;
            map.zones.push_back(makeZone(/*owner=*/1, "other"));  // the link names the second zone
            map.zones.push_back(makeZone(/*owner=*/3));           // ignored beside a live owner
            map.zones[1].kind = kind;
            map.spawn_zones.push_back(makeSpawn(/*team_id=*/0, /*zone_index=*/1));
            std::uint8_t const owners[] = {4, owner};
            EXPECT_EQ(effectiveSpawnZoneTeam(map, owners, 0), servedTeam(kind, owner))
                << "kind " << static_cast<int>(kind) << " owner " << int{owner};
        }
    }
}

// --- mapZoneContains
// -------------------------------------------------

MapZone circleZone(double radius_mm) {
    MapZone zone = makeZone(0, "circle");
    zone.kind = MapZoneKind::k_course;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 1000.0;
    zone.footprint.center_y_mm = -2000.0;
    zone.footprint.radius_mm = radius_mm;
    return zone;
}

TEST(MapZoneContains, CircleInsideOutsideAndOnTheBoundary) {
    GameMap map;
    MapZone const zone = circleZone(500.0);
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, 0.0));
    EXPECT_TRUE(mapZoneContains(map, zone, 1500.0, -2000.0, 0.0));  // on the rim
    EXPECT_FALSE(mapZoneContains(map, zone, 1501.0, -2000.0, 0.0));
    EXPECT_FALSE(mapZoneContains(map, zone, 1000.0, 0.0, 0.0));
}

TEST(MapZoneContains, PolygonInsideOutsideAndOnTheBoundary) {
    GameMap map;
    map.region_points = {{.x_mm = 99.0, .y_mm = 99.0},  // an unrelated leading vertex
                         {.x_mm = 0.0, .y_mm = 0.0},
                         {.x_mm = 4000.0, .y_mm = 0.0},
                         {.x_mm = 4000.0, .y_mm = 2000.0},
                         {.x_mm = 0.0, .y_mm = 2000.0}};
    MapZone zone = makeZone(0, "poly");
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 1;
    zone.footprint.point_count = 4;
    map.zones.push_back(zone);

    EXPECT_TRUE(mapZoneContains(map, map.zones[0], 2000.0, 1000.0, 0.0));
    EXPECT_TRUE(mapZoneContains(map, map.zones[0], 4000.0, 1000.0, 0.0));  // on the east edge
    EXPECT_FALSE(mapZoneContains(map, map.zones[0], 4100.0, 1000.0, 0.0));
    EXPECT_FALSE(mapZoneContains(map, map.zones[0], 2000.0, -100.0, 0.0));
}

TEST(MapZoneContains, WallInsideOutsideAndOnTheBoundary) {
    GameMap map;
    MapZone zone = makeZone(0, "wall");
    zone.footprint.shape = RegionShape::k_wall;
    zone.footprint.ax_mm = 0.0;
    zone.footprint.ay_mm = 0.0;
    zone.footprint.bx_mm = 5000.0;
    zone.footprint.by_mm = 0.0;
    zone.footprint.half_width_mm = 300.0;

    EXPECT_TRUE(mapZoneContains(map, zone, 2500.0, 0.0, 0.0));
    EXPECT_TRUE(mapZoneContains(map, zone, 2500.0, 300.0, 0.0));  // on the side
    EXPECT_FALSE(mapZoneContains(map, zone, 2500.0, 400.0, 0.0));
    EXPECT_FALSE(mapZoneContains(map, zone, 6000.0, 0.0, 0.0));
}

TEST(MapZoneContains, ASpanBoundsZInclusivelyOnBothEnds) {
    GameMap map;
    MapZone zone = circleZone(500.0);
    zone.z_span = ZSpanMm{.min_mm = 1000.0, .max_mm = 3000.0};
    EXPECT_FALSE(mapZoneContains(map, zone, 1000.0, -2000.0, 999.0));
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, 1000.0));
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, 2000.0));
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, 3000.0));
    EXPECT_FALSE(mapZoneContains(map, zone, 1000.0, -2000.0, 3001.0));
}

TEST(MapZoneContains, ASpanDoesNotRescueAPointOutsideTheFootprint) {
    GameMap map;
    MapZone zone = circleZone(500.0);
    zone.z_span = ZSpanMm{.min_mm = 1000.0, .max_mm = 3000.0};
    EXPECT_FALSE(mapZoneContains(map, zone, 5000.0, -2000.0, 2000.0));
}

TEST(MapZoneContains, WithoutASpanExtremeZBothCount) {
    GameMap map;
    MapZone const zone = circleZone(500.0);
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, -1.0e9));
    EXPECT_TRUE(mapZoneContains(map, zone, 1000.0, -2000.0, 1.0e9));
}

// --- zoneTeamServes: the class matrix (zone_team x team_id) ----------------

// The numbered team boundaries [1, k_max_teams] each predicate row is checked at.
constexpr std::uint8_t k_numbered_teams[] = {1, k_max_teams};

// A numbered zone team other than `team`, still inside [1, k_max_teams].
constexpr std::uint8_t otherNumbered(std::uint8_t team) { return team == 1 ? k_max_teams : 1; }

TEST(ZoneTeamServes, UnboundZoneServesMercAndEveryNumberedTeam) {
    EXPECT_TRUE(zoneTeamServes(0, k_merc_team));
    for (std::uint8_t team : k_numbered_teams) {
        EXPECT_TRUE(zoneTeamServes(0, team)) << "team " << int{team};
    }
}

TEST(ZoneTeamServes, MercIsServedByEveryNumberedZone) {
    for (std::uint8_t zone = 1; zone <= k_max_teams; ++zone) {
        EXPECT_TRUE(zoneTeamServes(zone, k_merc_team)) << "zone " << int{zone};
    }
}

TEST(ZoneTeamServes, ANumberedZoneServesItsOwnTeam) {
    for (std::uint8_t team : k_numbered_teams) {
        EXPECT_TRUE(zoneTeamServes(team, team)) << "team " << int{team};
    }
}

TEST(ZoneTeamServes, ANumberedZoneDoesNotServeAnotherNumberedTeam) {
    for (std::uint8_t team : k_numbered_teams) {
        EXPECT_FALSE(zoneTeamServes(otherNumbered(team), team)) << "team " << int{team};
    }
}

TEST(ZoneTeamServes, AClosedZoneServesNobody) {
    EXPECT_FALSE(zoneTeamServes(k_zone_closed, k_merc_team));
    for (std::uint8_t team : k_numbered_teams) {
        EXPECT_FALSE(zoneTeamServes(k_zone_closed, team)) << "team " << int{team};
    }
}

TEST(ZoneTeamServes, ANeutralZoneServesMercAndNobodyElse) {
    EXPECT_TRUE(zoneTeamServes(k_zone_neutral, k_merc_team));
    for (std::uint8_t team = 1; team <= k_max_teams; ++team) {
        EXPECT_FALSE(zoneTeamServes(k_zone_neutral, team)) << "team " << int{team};
    }
    EXPECT_FALSE(zoneTeamServes(k_zone_neutral, k_spectator_team));
}

TEST(ZoneServesTeam, ForwardsTheZonesTeamToZoneTeamServes) {
    SpawnZone zone;
    for (std::uint8_t zone_team : {std::uint8_t{0}, std::uint8_t{1}, k_max_teams, k_zone_closed}) {
        zone.team_id = zone_team;
        for (std::uint8_t team : {k_merc_team, std::uint8_t{1}, k_max_teams}) {
            EXPECT_EQ(zoneServesTeam(zone, team), zoneTeamServes(zone_team, team))
                << "zone " << int{zone_team} << " team " << int{team};
        }
    }
}

}  // namespace
}  // namespace unbound
