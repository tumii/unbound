#include "src/unbound/world/spawn_zone.hpp"

#include <cstdint>
#include <string>
#include <utility>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"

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

// --- mapZoneContains (PLAN-tutorial-course-zones)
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

}  // namespace
}  // namespace unbound
