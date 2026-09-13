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

}  // namespace
}  // namespace unbound
