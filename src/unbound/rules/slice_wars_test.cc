/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/slice_wars.hpp"

#include <cmath>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/deployable.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/world.hpp"

// The mode's map contract, front/owner arithmetic, the capture test and the protector
// placement -- all pure functions over map data + WorldState (rules/slice_wars.hpp), plus the
// baked maps/ubd_slice_valley.ubdmap accepted at the end.
namespace unbound {
namespace {

// A minimal 3-slice slice-wars-legal map, built on flatFloor() (9x9 cells, 2000mm apart, so x/y
// each span [-8000, 8000] mm): zones[0]/[1]/[2] are 2500mm-radius circles centered at
// y = -6000/0/6000 mm (x = 0) -- team 1's end, the front, team 2's end -- team 1's flag stand sits
// at zones[0]'s center and team 2's at zones[2]'s, and every zone has one linked spawn zone per
// team: 400mm-radius circles at x = -1500 (team 1) / +1500 (team 2) mm, same y as their own zone.
// Satisfies every rule sliceWarsLayoutError checks.
GameMap sliceWarsValidMap() {
    GameMap map = flatFloor();
    double const rows_mm[3] = {-6000.0, 0.0, 6000.0};
    for (std::size_t i = 0; i < 3; ++i) {
        MapZone zone;
        zone.kind = MapZoneKind::k_capture;
        zone.footprint.shape = RegionShape::k_circle;
        zone.footprint.center_x_mm = 0.0;
        zone.footprint.center_y_mm = rows_mm[i];
        zone.footprint.radius_mm = 2500.0;
        zone.name = "zone" + std::to_string(i);
        map.zones.push_back(zone);

        SpawnZone team1;
        team1.footprint.shape = RegionShape::k_circle;
        team1.footprint.center_x_mm = -1500.0;
        team1.footprint.center_y_mm = rows_mm[i];
        team1.footprint.radius_mm = 400.0;
        team1.team_id = 1;
        team1.zone_index = static_cast<std::int32_t>(i);
        map.spawn_zones.push_back(team1);

        SpawnZone team2 = team1;
        team2.footprint.center_x_mm = 1500.0;
        team2.team_id = 2;
        map.spawn_zones.push_back(team2);
    }

    MapObjective stand1;
    stand1.kind = ObjectiveKind::k_flag_stand;
    stand1.team_id = 1;
    stand1.x_mm = 0.0;
    stand1.y_mm = rows_mm[0];
    stand1.z_mm = 0.0;
    map.objectives.push_back(stand1);

    MapObjective stand2 = stand1;
    stand2.team_id = 2;
    stand2.y_mm = rows_mm[2];
    map.objectives.push_back(stand2);

    return map;
}

// -- sliceWarsInitialFront ---------------------------------------------------

TEST(SliceWarsTest, InitialFrontIsTheMiddleZone) {
    EXPECT_EQ(sliceWarsInitialFront(3), 1);
    EXPECT_EQ(sliceWarsInitialFront(5), 2);
    EXPECT_EQ(sliceWarsInitialFront(7), 3);
}

// -- sliceWarsFrontAfterRound -------------------------------------------------

TEST(SliceWarsTest, FrontAfterRoundStepsTowardTheWinnersEnemyAndClampsAtTheEdges) {
    EXPECT_EQ(sliceWarsFrontAfterRound(2, 5, 1), 3) << "team 1 wins: +1 toward team 2's end";
    EXPECT_EQ(sliceWarsFrontAfterRound(2, 5, 2), 1) << "team 2 wins: -1 toward team 1's end";
    EXPECT_EQ(sliceWarsFrontAfterRound(2, 5, 0), 2) << "a draw leaves it";
    EXPECT_EQ(sliceWarsFrontAfterRound(4, 5, 1), 4) << "clamped at the last slice";
    EXPECT_EQ(sliceWarsFrontAfterRound(0, 5, 2), 0) << "clamped at the first slice";
}

// -- sliceWarsDefendingTeam ---------------------------------------------------

TEST(SliceWarsTest, DefendingTeamIsTeamOneAtTheStartTeamTwoAtTheEndAndNeitherBetween) {
    ASSERT_TRUE(sliceWarsDefendingTeam(0, 5).has_value());
    EXPECT_EQ(*sliceWarsDefendingTeam(0, 5), 1);
    ASSERT_TRUE(sliceWarsDefendingTeam(4, 5).has_value());
    EXPECT_EQ(*sliceWarsDefendingTeam(4, 5), 2);
    EXPECT_FALSE(sliceWarsDefendingTeam(2, 5).has_value());
    ASSERT_TRUE(sliceWarsDefendingTeam(0, 3).has_value());
    EXPECT_EQ(*sliceWarsDefendingTeam(0, 3), 1);
}

// -- sliceWarsZoneOwners -------------------------------------------------------

TEST(SliceWarsTest, ZoneOwnersOpenOnlyTheFrontAndCloseEveryOtherSlice) {
    EXPECT_EQ(sliceWarsZoneOwners(5, 2), (std::vector<std::uint8_t>{255, 255, 0, 255, 255}));
    EXPECT_EQ(sliceWarsZoneOwners(3, 0), (std::vector<std::uint8_t>{0, 255, 255}));
}

// -- sliceWarsFrontOf -----------------------------------------------------------

TEST(SliceWarsTest, FrontOfIsTheFirstOpenEntryOrNulloptWhenNoneIs) {
    std::vector<std::uint8_t> const one_open{255, 0, 255};
    EXPECT_EQ(sliceWarsFrontOf(one_open), 1);
    std::vector<std::uint8_t> const all_closed{255, 255};
    EXPECT_FALSE(sliceWarsFrontOf(all_closed).has_value());
    EXPECT_FALSE(sliceWarsFrontOf(std::span<std::uint8_t const>{}).has_value());
    std::vector<std::uint8_t> const both_open_at_zero{0, 0};
    EXPECT_EQ(sliceWarsFrontOf(both_open_at_zero), 0);
}

// -- sliceWarsLayoutError -------------------------------------------------------

TEST(SliceWarsTest, LayoutErrorAcceptsTheValidThreeZoneFixture) {
    EXPECT_FALSE(sliceWarsLayoutError(sliceWarsValidMap()).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsAnEvenZoneCount) {
    GameMap two_zones = sliceWarsValidMap();
    two_zones.zones.resize(2);
    EXPECT_TRUE(sliceWarsLayoutError(two_zones).has_value());

    GameMap four_zones = sliceWarsValidMap();
    four_zones.zones.push_back(four_zones.zones.back());
    EXPECT_TRUE(sliceWarsLayoutError(four_zones).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsAnOtherwiseValidMapCarryingACourseZone) {
    GameMap map = sliceWarsValidMap();
    map.zones[1].kind = MapZoneKind::k_course;
    EXPECT_TRUE(sliceWarsLayoutError(map).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsAMissingTeamTwoStand) {
    GameMap map = sliceWarsValidMap();
    map.objectives.resize(1);  // only team 1's stand survives
    EXPECT_TRUE(sliceWarsLayoutError(map).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsTeamOnesStandOutsideZoneZero) {
    GameMap map = sliceWarsValidMap();
    map.objectives[0].y_mm = map.objectives[1].y_mm;  // moved to zones[2], team 2's end
    EXPECT_TRUE(sliceWarsLayoutError(map).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsAZoneMissingOneTeamsLinkedSpawnZone) {
    GameMap map = sliceWarsValidMap();
    // Drops zones[1]'s team-2 entry (pushed as spawn_zones[3]), leaving that zone linked to
    // team 1 only.
    map.spawn_zones.erase(map.spawn_zones.begin() + 3);
    EXPECT_TRUE(sliceWarsLayoutError(map).has_value());
}

TEST(SliceWarsTest, LayoutErrorRejectsAZoneLinkWithTeamIdZero) {
    GameMap map = sliceWarsValidMap();
    // zones[1]'s team-1 entry (spawn_zones[2]) is retargeted to the unbound team 0 -- an unbound
    // link does not satisfy "a linked spawn zone with team_id == 1".
    map.spawn_zones[2].team_id = 0;
    EXPECT_TRUE(sliceWarsLayoutError(map).has_value());
}

// -- sliceWarsCapturer ------------------------------------------------------

// The team-1 flag (flags[0], home at zones[0]) carried by a team-2 agent, standing inside the
// team-2 spawn zone of zones[0] (spawn_zones[1]), with the live owners open at the front (0).
TEST(SliceWarsTest, CapturerFindsAHolderStandingInsideItsOwnOpenSpawnZone) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 2;
    holder.live.body.position =
        Vec3Point<ExactLength>{1500 * mm, -6000 * mm, 0 * mm};  // spawn_zones[1]
    world.agents = {holder};
    std::vector<std::uint8_t> const owners = sliceWarsZoneOwners(3, 0);

    std::optional<std::uint64_t> const capturer = sliceWarsCapturer(map, owners, world);
    ASSERT_TRUE(capturer.has_value());
    EXPECT_EQ(*capturer, 42u);
}

TEST(SliceWarsTest, CapturerIsNulloptStandingInTheWrongTeamsZone) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 2;
    holder.live.body.position =
        Vec3Point<ExactLength>{-1500 * mm, -6000 * mm, 0 * mm};  // team 1's own zone
    world.agents = {holder};
    std::vector<std::uint8_t> const owners = sliceWarsZoneOwners(3, 0);

    EXPECT_FALSE(sliceWarsCapturer(map, owners, world).has_value());
}

TEST(SliceWarsTest, CapturerIsNulloptWhileTheFlagIsDropped) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_dropped;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 2;
    holder.live.body.position = Vec3Point<ExactLength>{1500 * mm, -6000 * mm, 0 * mm};
    world.agents = {holder};
    std::vector<std::uint8_t> const owners = sliceWarsZoneOwners(3, 0);

    EXPECT_FALSE(sliceWarsCapturer(map, owners, world).has_value());
}

TEST(SliceWarsTest, CapturerIsNulloptWhenTheHolderHasNoBody) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;  // no matching entry in world.agents
    std::vector<std::uint8_t> const owners = sliceWarsZoneOwners(3, 0);

    EXPECT_FALSE(sliceWarsCapturer(map, owners, world).has_value());
}

TEST(SliceWarsTest, CapturerIsNulloptWhenTheHolderIsOnTheFlagsOwnTeam) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 1;  // same team as the flag it "carries"
    holder.live.body.position = Vec3Point<ExactLength>{1500 * mm, -6000 * mm, 0 * mm};
    world.agents = {holder};
    std::vector<std::uint8_t> const owners = sliceWarsZoneOwners(3, 0);

    EXPECT_FALSE(sliceWarsCapturer(map, owners, world).has_value());
}

TEST(SliceWarsTest, CapturerIsNulloptWhenTheOwnersCloseTheHoldersZone) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 2;
    holder.live.body.position = Vec3Point<ExactLength>{1500 * mm, -6000 * mm, 0 * mm};
    world.agents = {holder};
    std::vector<std::uint8_t> const owners_open_elsewhere = sliceWarsZoneOwners(3, 1);  // not 0

    EXPECT_FALSE(sliceWarsCapturer(map, owners_open_elsewhere, world).has_value());
}

// Empty owners fall back to the AUTHORED owner_team (0 = neutral/open for every team) on every
// zone of this fixture, so the same holder/position captures regardless of the "front".
TEST(SliceWarsTest, CapturerUsesTheAuthoredOwnerWhenLiveOwnersAreEmpty) {
    GameMap const map = sliceWarsValidMap();
    WorldState world;
    world.flags = initialFlags(map);
    world.flags[0].live.phase = FlagPhase::k_carried;
    world.flags[0].live.holder = 42;
    PlayerState holder;
    holder.spawn.agent_id = 42;
    holder.spawn.team_id = 2;
    holder.live.body.position = Vec3Point<ExactLength>{1500 * mm, -6000 * mm, 0 * mm};
    world.agents = {holder};

    std::optional<std::uint64_t> const capturer =
        sliceWarsCapturer(map, std::span<std::uint8_t const>{}, world);
    ASSERT_TRUE(capturer.has_value());
    EXPECT_EQ(*capturer, 42u);
}

// -- sliceWarsProtector -------------------------------------------------------

TEST(SliceWarsTest, ProtectorAtTheFirstSliceDefendsTeamOneAndFacesTheAttackersAnchor) {
    GameMap const map = sliceWarsValidMap();
    DeployableState const turret = sliceWarsProtector(map, 0);

    EXPECT_EQ(turret.spawn.team_id, 1);
    EXPECT_EQ(turret.spawn.owner, 0u);
    EXPECT_EQ(turret.spawn.kind, DeployableKind::k_protector_turret);
    EXPECT_EQ(turret.spawn.id, 0u);

    // team 1's stand sits at (0, -6000, 0); the attacking team 2's spawn-zone anchor of
    // zones[0] (spawn_zones[1]) sits at (1500, -6000) -- straight +x from the stand.
    double const dx_mm =
        static_cast<double>(toMillimeters(turret.live.center.x)) - map.objectives[0].x_mm;
    double const dy_mm =
        static_cast<double>(toMillimeters(turret.live.center.y)) - map.objectives[0].y_mm;
    EXPECT_NEAR(std::sqrt(dx_mm * dx_mm + dy_mm * dy_mm), k_slice_wars_turret_offset_mm, 1.0);
    EXPECT_GT(dx_mm, 0.0) << "must point toward the attacker's anchor, +x here";
    EXPECT_EQ(toMillimeters(turret.live.center.z),
              static_cast<std::int64_t>(map.objectives[0].z_mm) +
                  toMillimeters(turret.spawn.half_extents.z));
}

TEST(SliceWarsTest, ProtectorAtTheLastSliceDefendsTeamTwo) {
    GameMap const map = sliceWarsValidMap();
    DeployableState const turret = sliceWarsProtector(map, 2);
    EXPECT_EQ(turret.spawn.team_id, 2);
}

// -- The baked map -------------------------------------------------------------

TEST(SliceWarsTest, TheBakedSliceValleyMapPassesTheLayoutCheck) {
    GameMap const map = loadMap("maps/ubd_slice_valley.ubdmap");
    EXPECT_FALSE(sliceWarsLayoutError(map).has_value());
}

}  // namespace
}  // namespace unbound
