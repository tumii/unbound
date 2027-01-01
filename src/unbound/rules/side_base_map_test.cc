/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubdev_side_base.map.ubd through the spawn rule the server and the picker share:
// the side base's spawn zone follows the owner of its flag zone and is closed to both teams while
// nobody owns it. Plus the relations the flag modes need from the map and the base of each box.
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/rules/spawn_select.hpp"
#include "src/unbound/world/map_catalog.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

GameMap const& sideBaseMap() {
    static GameMap const k_map = loadMap("maps/ubdev_side_base.map.ubd");
    return k_map;
}

// The index of the one spawn zone linked to a zone.
std::size_t linkedSpawnZone() {
    std::vector<SpawnZone> const& zones = sideBaseMap().spawn_zones;
    auto const linked = [](SpawnZone const& z) { return z.zone_index != k_spawn_zone_unlinked; };
    EXPECT_EQ(std::ranges::count_if(zones, linked), 1);
    return static_cast<std::size_t>(std::ranges::find_if(zones, linked) - zones.begin());
}

// The index of the one unlinked spawn zone of `team`.
std::size_t ownSpawnZone(std::uint8_t team) {
    std::vector<SpawnZone> const& zones = sideBaseMap().spawn_zones;
    auto const own = [team](SpawnZone const& z) {
        return z.zone_index == k_spawn_zone_unlinked && z.team_id == team;
    };
    EXPECT_EQ(std::ranges::count_if(zones, own), 1) << "team " << int{team};
    return static_cast<std::size_t>(std::ranges::find_if(zones, own) - zones.begin());
}

// Why `team` may not spawn on the anchor of spawn zone `index`, with nobody else spawning.
SpawnPickRefusal refusalAt(std::size_t index, std::uint8_t team,
                           std::span<std::uint8_t const> owners) {
    GameMap const& map = sideBaseMap();
    RegionPoint const anchor =
        planShapeAnchorMm(map.spawn_zones.at(index).footprint, map.region_points);
    return spawnPickRefusal(map, team, owners, anchor.x_mm, anchor.y_mm, {}, 0.0);
}

TEST(SideBaseMapTest, AnUnownedSideBaseServesMercAndNeitherTeam) {
    ASSERT_EQ(sideBaseMap().zones.size(), 1u);
    std::uint8_t const unowned[] = {0};
    std::size_t const side = linkedSpawnZone();
    EXPECT_EQ(refusalAt(side, 1, unowned), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(refusalAt(side, 2, unowned), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(refusalAt(side, k_merc_team, unowned), SpawnPickRefusal::k_none);
}

TEST(SideBaseMapTest, WithoutLiveOwnersTheSideBaseIsUnowned) {
    std::size_t const side = linkedSpawnZone();
    EXPECT_EQ(refusalAt(side, 1, {}), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(refusalAt(side, 2, {}), SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(refusalAt(side, k_merc_team, {}), SpawnPickRefusal::k_none);
}

TEST(SideBaseMapTest, AnOwnedSideBaseServesItsOwnerAndNotTheOtherTeam) {
    ASSERT_EQ(sideBaseMap().zones.size(), 1u);
    std::size_t const side = linkedSpawnZone();
    for (std::uint8_t const owner : {std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{owner});
        std::uint8_t const owners[] = {owner};
        std::uint8_t const other = owner == 1 ? 2 : 1;
        EXPECT_EQ(refusalAt(side, owner, owners), SpawnPickRefusal::k_none);
        EXPECT_EQ(refusalAt(side, other, owners), SpawnPickRefusal::k_outside_zone);
    }
}

TEST(SideBaseMapTest, EachTeamSpawnsAtItsOwnBaseWhileTheSideBaseIsUnowned) {
    ASSERT_EQ(sideBaseMap().zones.size(), 1u);
    std::uint8_t const unowned[] = {0};
    EXPECT_EQ(refusalAt(ownSpawnZone(1), 1, unowned), SpawnPickRefusal::k_none);
    EXPECT_EQ(refusalAt(ownSpawnZone(2), 2, unowned), SpawnPickRefusal::k_none);
}

TEST(SideBaseMapTest, TeamsZeroOneAndTwoHaveOneStandEachAndOnlyTeamZerosIsLinked) {
    GameMap const& map = sideBaseMap();
    std::vector<MapObjective> const stands = flagStandObjectives(map);
    ASSERT_EQ(stands.size(), 3u);
    for (std::uint8_t team = 0; team <= 2; ++team) {
        SCOPED_TRACE(int{team});
        auto const of_team = [team](MapObjective const& o) { return o.team_id == team; };
        ASSERT_EQ(std::ranges::count_if(stands, of_team), 1);
        std::int32_t const zone = std::ranges::find_if(stands, of_team)->zone_index;
        if (team != 0) {
            EXPECT_EQ(zone, k_objective_unlinked);
            continue;
        }
        ASSERT_GE(zone, 0);
        ASSERT_LT(static_cast<std::size_t>(zone), map.zones.size());
        EXPECT_EQ(map.zones[static_cast<std::size_t>(zone)].kind, MapZoneKind::k_flag);
        EXPECT_EQ(map.spawn_zones.at(linkedSpawnZone()).zone_index, zone);
    }
}

// Smoke for "outline_color": "team" from the shipped manifest through the bake to the loaded map:
// the southmost box is team 1's, the northmost team 2's and the eastmost the side base's.
TEST(SideBaseMapTest, EveryBoxTakesTheOutlineOfItsOwnBase) {
    GameMap const& map = sideBaseMap();
    ASSERT_EQ(map.structures.size(), 3u);
    auto const [south, north] =
        std::ranges::minmax_element(map.structures, {}, &StructurePrimitive::center_y_mm);
    auto const east =
        std::ranges::max_element(map.structures, {}, &StructurePrimitive::center_x_mm);

    auto const team_of = [&map](StructurePrimitive const& box,
                                std::span<std::uint8_t const> owners) {
        std::int32_t const zone = box.style.outline_spawn_zone;
        EXPECT_GE(zone, 0);
        EXPECT_LT(zone, static_cast<std::int32_t>(map.spawn_zones.size()));
        if (zone < 0 || zone >= static_cast<std::int32_t>(map.spawn_zones.size())) {
            return k_zone_closed;
        }
        return effectiveSpawnZoneTeam(map, owners, static_cast<std::size_t>(zone));
    };
    EXPECT_EQ(team_of(*south, {}), 1);
    EXPECT_EQ(team_of(*north, {}), 2);
    EXPECT_EQ(team_of(*east, {}), k_zone_neutral);

    ASSERT_EQ(map.zones.size(), 1u);
    std::uint8_t const owners[] = {2};
    EXPECT_EQ(team_of(*south, owners), 1);
    EXPECT_EQ(team_of(*east, owners), 2);
}

TEST(SideBaseMapTest, TheMapOffersTwoFlagAndNotOneFlag) {
    EXPECT_TRUE(sideBaseMap().flag_modes.two_flag);
    EXPECT_FALSE(sideBaseMap().flag_modes.one_flag);
}

TEST(SideBaseMapTest, TheCatalogueHasTheMapAsInternalNotListed) {
    MapCatalog const c = discoverMapCatalog("maps");
    std::string const stem = "ubdev_side_base";
    EXPECT_NE(std::ranges::find(c.all, stem), c.all.end());
    EXPECT_EQ(std::ranges::find(c.listed, stem), c.listed.end());
}

}  // namespace
}  // namespace unbound
