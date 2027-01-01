/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/rules/spawn_select.hpp"

#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "unbound/common/types.hpp"
#include "unbound/game/game_mode.hpp"

namespace unbound {
namespace {

constexpr double k_separation_mm = 3000.0;

// flatSlabWithShaft's 16 m square, plus one circular spawn zone per duelist
// team on opposite sides of the map.
GameMap twoTeamZoneMap() {
    GameMap map = flatSlabWithShaft();

    SpawnZone west;
    west.footprint.shape = RegionShape::k_circle;
    west.footprint.center_x_mm = -6000.0;
    west.footprint.center_y_mm = 0.0;
    west.footprint.radius_mm = 1500.0;
    west.team_id = 1;
    map.spawn_zones.push_back(west);

    SpawnZone east = west;
    east.footprint.center_x_mm = 6000.0;
    east.team_id = 2;
    map.spawn_zones.push_back(east);
    return map;
}

// --- sameSide ---------------------------------------------------------

TEST(SameSide, EqualNumberedTeamsAreTheSameSide) { EXPECT_TRUE(sameSide(1, 1)); }
TEST(SameSide, DifferentNumberedTeamsAreNotTheSameSide) { EXPECT_FALSE(sameSide(1, 2)); }
TEST(SameSide, TeamlessOnEitherSideIsAlwaysTheSameSide) {
    EXPECT_TRUE(sameSide(0, 3));
    EXPECT_TRUE(sameSide(3, 0));
    EXPECT_TRUE(sameSide(0, 0));
}

// --- reservationBlocks --------------------------------------------------

TEST(ReservationBlocks, EmptySpanNeverBlocks) {
    EXPECT_FALSE(reservationBlocks(1, 0.0, 0.0, {}, k_separation_mm));
}

TEST(ReservationBlocks, SameTeamJustInsideTheDistanceBlocks) {
    SpawnPoint const reservations[] = {{k_separation_mm - 1.0, 0.0, /*team_id=*/1}};
    EXPECT_TRUE(reservationBlocks(1, 0.0, 0.0, reservations, k_separation_mm));
}

TEST(ReservationBlocks, ExactlyAtTheDistanceDoesNotBlock) {
    SpawnPoint const reservations[] = {{k_separation_mm, 0.0, /*team_id=*/1}};
    EXPECT_FALSE(reservationBlocks(1, 0.0, 0.0, reservations, k_separation_mm));
}

TEST(ReservationBlocks, AnEnemyReservationOnTopNeverBlocks) {
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/2}};
    EXPECT_FALSE(reservationBlocks(1, 0.0, 0.0, reservations, k_separation_mm));
}

TEST(ReservationBlocks, TeamlessTreatsEveryReservationAsSameSide) {
    SpawnPoint const reservations[] = {{k_separation_mm / 2.0, 0.0, /*team_id=*/2}};
    EXPECT_TRUE(reservationBlocks(0, 0.0, 0.0, reservations, k_separation_mm));
}

TEST(ReservationBlocks, ZeroDistanceNeverBlocks) {
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};
    EXPECT_FALSE(reservationBlocks(1, 0.0, 0.0, reservations, 0.0));
}

// --- selectSpawn: zones (empty reservation span) -------------------------

// The whole point of the feature: each duelist lands in its own team's zone,
// however far away it asked to spawn.
TEST(SpawnSelect, EachTeamLandsInsideItsOwnZone) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const one =
        selectSpawn(map, 1, {}, 7000.0, 7000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, one.x_mm, one.y_mm));
    EXPECT_FALSE(pointInPlanShape(map, map.spawn_zones[1].footprint, one.x_mm, one.y_mm));

    SpawnPoint const two =
        selectSpawn(map, 2, {}, -7000.0, -7000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[1].footprint, two.x_mm, two.y_mm));
    EXPECT_FALSE(pointInPlanShape(map, map.spawn_zones[0].footprint, two.x_mm, two.y_mm));
}

// A legal pick inside the team's own zone is honoured exactly -- the zone
// constrains the choice, it does not replace it.
TEST(SpawnSelect, KeepsARequestAlreadyInsideAMatchingZone) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const point =
        selectSpawn(map, 1, {}, -6800.0, 300.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, -6800.0);
    EXPECT_DOUBLE_EQ(point.y_mm, 300.0);
}

// An unbound (team 0) zone serves every team, including a no-team agent.
TEST(SpawnSelect, UnboundZoneServesEveryTeam) {
    GameMap map = flatSlabWithShaft();
    SpawnZone any;
    any.footprint.shape = RegionShape::k_circle;
    any.footprint.center_x_mm = 4000.0;
    any.footprint.center_y_mm = -4000.0;
    any.footprint.radius_mm = 1000.0;
    any.team_id = 0;
    map.spawn_zones.push_back(any);

    for (std::uint8_t team : {std::uint8_t{0}, std::uint8_t{1}, k_max_teams}) {
        SpawnPoint const point =
            selectSpawn(map, team, {}, 0.0, 0.0, {}, k_separation_mm, std::nullopt);
        EXPECT_TRUE(pointInPlanShape(map, any.footprint, point.x_mm, point.y_mm))
            << "team " << static_cast<int>(team);
    }
}

// A team with no zone of its own falls through to the map-extent clamp rather
// than being pulled into another team's zone.
TEST(SpawnSelect, TeamWithNoMatchingZoneFallsBackToTheRequest) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const point =
        selectSpawn(map, 3, {}, 2000.0, -1000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, 2000.0);
    EXPECT_DOUBLE_EQ(point.y_mm, -1000.0);
}

// Every map in the game declares no zones: those must place exactly as before
// -- the request itself, clamped to the map extent, bit for bit.
TEST(SpawnSelect, NoZonesReproducesTheClampedRequestExactly) {
    GameMap const map = flatSlabWithShaft();
    double const half_w = map.width_m * 1000.0 / 2.0;
    double const half_d = map.depth_m * 1000.0 / 2.0;

    struct Case {
        double x_mm, y_mm, want_x_mm, want_y_mm;
    };
    Case const cases[] = {
        {0.0, 0.0, 0.0, 0.0},
        {1234.5, -987.5, 1234.5, -987.5},
        {half_w + 1.0, 0.0, half_w, 0.0},
        {-1e9, 1e9, -half_w, half_d},
    };
    for (Case const& c : cases) {
        SpawnPoint const point =
            selectSpawn(map, 1, {}, c.x_mm, c.y_mm, {}, k_separation_mm, std::nullopt);
        EXPECT_DOUBLE_EQ(point.x_mm, c.want_x_mm);
        EXPECT_DOUBLE_EQ(point.y_mm, c.want_y_mm);
    }
}

// A map-authored play_bounds narrower than the map extent takes over the clamp entirely -- no
// zones, so the legal region is effectivePlayBounds(map), not width_m/depth_m.
TEST(SpawnSelect, NoZonesClampsToPlayBoundsInsteadOfTheMapExtent) {
    GameMap map = flatSlabWithShaft();  // 16m square, extent +-8000mm
    map.play_bounds = PlayBoundsMm{-3000.0, 3000.0, -3000.0, 3000.0};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 7000.0, 0.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, 3000.0);
}

// A wall-shaped zone resolves to its segment midpoint, a polygon to its vertex
// average -- both inside their own footprint, which is what the bake enforces.
TEST(SpawnSelect, WallAndPolygonZonesResolveInsideTheirFootprint) {
    GameMap map = flatSlabWithShaft();

    SpawnZone wall;
    wall.footprint.shape = RegionShape::k_wall;
    wall.footprint.ax_mm = -6000.0;
    wall.footprint.ay_mm = 5000.0;
    wall.footprint.bx_mm = 6000.0;
    wall.footprint.by_mm = 5000.0;
    wall.footprint.half_width_mm = 800.0;
    wall.team_id = 1;
    map.spawn_zones.push_back(wall);

    SpawnZone poly;
    poly.footprint.shape = RegionShape::k_polygon;
    poly.footprint.first_point = static_cast<std::uint32_t>(map.region_points.size());
    poly.footprint.point_count = 4;
    map.region_points.push_back({-7000.0, -7000.0});
    map.region_points.push_back({-3000.0, -7000.0});
    map.region_points.push_back({-3000.0, -3000.0});
    map.region_points.push_back({-7000.0, -3000.0});
    poly.team_id = 2;
    map.spawn_zones.push_back(poly);

    SpawnPoint const on_wall =
        selectSpawn(map, 1, {}, 0.0, -8000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, wall.footprint, on_wall.x_mm, on_wall.y_mm));

    SpawnPoint const in_poly =
        selectSpawn(map, 2, {}, 8000.0, 8000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, poly.footprint, in_poly.x_mm, in_poly.y_mm));
}

// With several zones for one team, the nearest to the request wins -- a
// picked spot is honoured as far as the zones allow.
TEST(SpawnSelect, PicksTheMatchingZoneNearestTheRequest) {
    GameMap map = flatSlabWithShaft();
    SpawnZone near_zone;
    near_zone.footprint.shape = RegionShape::k_circle;
    near_zone.footprint.center_x_mm = 5000.0;
    near_zone.footprint.center_y_mm = 0.0;
    near_zone.footprint.radius_mm = 1000.0;
    near_zone.team_id = 1;
    SpawnZone far_zone = near_zone;
    far_zone.footprint.center_x_mm = -5000.0;
    map.spawn_zones.push_back(far_zone);
    map.spawn_zones.push_back(near_zone);

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 7500.0, 500.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, 5000.0);
    EXPECT_DOUBLE_EQ(point.y_mm, 0.0);
}

// --- zone_owners: a linked spawn zone's team follows a mode's live ownership --

// A map with one MapZone (authored owner 1) and one linked spawn zone (team_id 0, so it follows
// the zone's live owner) centred on the same footprint.
GameMap oneLinkedZoneMap() {
    GameMap map = flatSlabWithShaft();

    MapZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 5000.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 3000.0;
    zone.owner_team = 1;
    zone.name = "z";
    map.zones.push_back(zone);

    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 5000.0;
    linked.footprint.center_y_mm = 0.0;
    linked.footprint.radius_mm = 1000.0;
    linked.team_id = 0;
    linked.zone_index = 0;
    map.spawn_zones.push_back(linked);
    return map;
}

// twoTeamZoneMap already gates both duelist teams unconditionally (each has its own unlinked zone,
// so spawnPickAllowed's "when the map declares any [zone this team may use]" clause stays true for
// both throughout) -- a third, LINKED zone added far from either lets the tests below isolate the
// linked zone's own dynamic behaviour without also exercising the "no zone at all for this team"
// fallback (SpawnPickAllowed.AnywhereIsLegalWithoutAMatchingZone).
GameMap twoTeamZoneMapPlusLinkedZone() {
    GameMap map = twoTeamZoneMap();

    MapZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 6000.0;
    zone.footprint.radius_mm = 1000.0;
    zone.owner_team = 1;
    zone.name = "contested";
    map.zones.push_back(zone);

    SpawnZone linked;
    linked.footprint.shape = RegionShape::k_circle;
    linked.footprint.center_x_mm = 0.0;
    linked.footprint.center_y_mm = 6000.0;
    linked.footprint.radius_mm = 500.0;
    linked.team_id = 0;
    linked.zone_index = 0;
    map.spawn_zones.push_back(linked);
    return map;
}

// --- defaultSpawnRequest -----------------------------------------------------

TEST(DefaultSpawnRequest, LandsInTheTeamsOwnZoneOnceSelected) {
    GameMap const map = twoTeamZoneMap();
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SpawnPoint const request = defaultSpawnRequest(map, team, {});
        SpawnPoint const point = selectSpawn(map, team, {}, request.x_mm, request.y_mm, {},
                                             k_separation_mm, std::nullopt);
        EXPECT_TRUE(
            pointInPlanShape(map, map.spawn_zones[team - 1u].footprint, point.x_mm, point.y_mm))
            << static_cast<int>(team);
        EXPECT_TRUE(
            spawnPickAllowed(map, team, {}, request.x_mm, request.y_mm, {}, k_separation_mm))
            << "the request itself is a legal pick";
    }
}

TEST(DefaultSpawnRequest, FollowsTheLiveZoneOwners) {
    GameMap const map = oneLinkedZoneMap();
    SpawnZone const& linked = map.spawn_zones[0];
    SpawnPoint const authored = defaultSpawnRequest(map, 1, {});
    EXPECT_TRUE(pointInPlanShape(map, linked.footprint, authored.x_mm, authored.y_mm));
    std::uint8_t const owners[] = {2};
    SpawnPoint const flipped = defaultSpawnRequest(map, 1, owners);
    EXPECT_FALSE(pointInPlanShape(map, linked.footprint, flipped.x_mm, flipped.y_mm))
        << "the zone serves team 2 now";
    EXPECT_TRUE(pointInPlanShape(map, linked.footprint, defaultSpawnRequest(map, 2, owners).x_mm,
                                 defaultSpawnRequest(map, 2, owners).y_mm));
}

TEST(DefaultSpawnRequest, WithoutAServingZoneIsInsideThePlayBounds) {
    GameMap map = flatSlabWithShaft();
    map.play_bounds = PlayBoundsMm{1000.0, 3000.0, -5000.0, -1000.0};
    SpawnPoint const request = defaultSpawnRequest(map, 1, {});
    EXPECT_EQ(spawnPickRefusal(map, 1, {}, request.x_mm, request.y_mm, {}, k_separation_mm),
              SpawnPickRefusal::k_none);
}

TEST(SpawnPickAllowed, LinkedZoneFollowsTheAuthoredOwnerWithEmptyOwners) {
    GameMap const map = twoTeamZoneMapPlusLinkedZone();
    EXPECT_TRUE(spawnPickAllowed(map, 1, {}, 0.0, 6000.0, {}, k_separation_mm));
    EXPECT_EQ(spawnPickRefusal(map, 2, {}, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

TEST(SpawnPickAllowed, LinkedZoneOwnerFlipsWithTheLiveOwnersSpan) {
    GameMap const map = twoTeamZoneMapPlusLinkedZone();
    std::uint8_t const owners[] = {2};
    EXPECT_TRUE(spawnPickAllowed(map, 2, owners, 0.0, 6000.0, {}, k_separation_mm));
    EXPECT_EQ(spawnPickRefusal(map, 1, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

TEST(SpawnPickAllowed, AClosedLinkedZoneRefusesEveryTeam) {
    GameMap const map = twoTeamZoneMapPlusLinkedZone();
    std::uint8_t const owners[] = {k_zone_closed};
    EXPECT_EQ(spawnPickRefusal(map, 1, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(spawnPickRefusal(map, 2, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

// A linked spawn zone with its own numbered team_id serves that team while the zone is open
// regardless of the zone's live owner, but is gated shut exactly like an unbound one once closed.
// Same construction as twoTeamZoneMapPlusLinkedZone, keeping both teams unconditionally gated.
GameMap twoTeamZoneMapPlusNumberedLinkedZone() {
    GameMap map = twoTeamZoneMap();

    MapZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 6000.0;
    zone.footprint.radius_mm = 1000.0;
    zone.owner_team = 1;  // irrelevant once a live owners span is passed
    zone.name = "contested2";
    map.zones.push_back(zone);

    SpawnZone numbered;
    numbered.footprint.shape = RegionShape::k_circle;
    numbered.footprint.center_x_mm = 0.0;
    numbered.footprint.center_y_mm = 6000.0;
    numbered.footprint.radius_mm = 500.0;
    numbered.team_id = 2;
    numbered.zone_index = 0;
    map.spawn_zones.push_back(numbered);
    return map;
}

TEST(SpawnPickAllowed, LinkedSpawnZoneWithItsOwnTeamIdIgnoresTheOpenOwner) {
    GameMap const map = twoTeamZoneMapPlusNumberedLinkedZone();
    std::uint8_t const owners[] = {0};  // zone open, neutral -- the spawn zone still serves team 2
    EXPECT_TRUE(spawnPickAllowed(map, 2, owners, 0.0, 6000.0, {}, k_separation_mm));
    EXPECT_EQ(spawnPickRefusal(map, 1, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

TEST(SpawnPickAllowed, LinkedSpawnZoneWithItsOwnTeamIdIsStillGatedShutWhenClosed) {
    GameMap const map = twoTeamZoneMapPlusNumberedLinkedZone();
    std::uint8_t const owners[] = {k_zone_closed};
    EXPECT_EQ(spawnPickRefusal(map, 1, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
    EXPECT_EQ(spawnPickRefusal(map, 2, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

// selectSpawn's own half of the same behaviour: flipping the live owners span moves which team a
// linked zone actually serves, matching spawnPickAllowed/spawnPickRefusal exactly.
TEST(SpawnSelect, LinkedZoneSwitchesWhichTeamItServesWhenTheOwnersSpanChanges) {
    GameMap const map = oneLinkedZoneMap();
    std::uint8_t const owners[] = {2};

    SpawnPoint const two =
        selectSpawn(map, 2, owners, 5000.0, 0.0, {}, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, two.x_mm, two.y_mm));

    // Team 1 no longer matches the zone once live ownership flips to team 2: it falls back to the
    // clamped request, exactly as a team with no matching zone always has.
    SpawnPoint const one =
        selectSpawn(map, 1, owners, 2000.0, -3000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(one.x_mm, 2000.0);
    EXPECT_DOUBLE_EQ(one.y_mm, -3000.0);
}

// --- selectSpawn: reservations -------------------------------------------

// A same-team reservation relocates the pick at least k_separation_mm away.
TEST(SpawnSelect, TeammateReservationRelocatesThePick) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};

    SpawnPoint const first =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);
    double const dx = first.x_mm - reservations[0].x_mm;
    double const dy = first.y_mm - reservations[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, k_separation_mm * k_separation_mm);
}

// An enemy reservation at the exact same point never moves the pick -- only
// same-side reservations matter now.
TEST(SpawnSelect, EnemyReservationAtTheSamePointLeavesThePickUnchanged) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/2}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, 0.0);
    EXPECT_DOUBLE_EQ(point.y_mm, 0.0);
}

// A zone smaller than the configured separation can never fully clear a
// teammate reservation at its centre: the exhaustion fallback returns the
// farthest legal point, still inside the zone.
TEST(SpawnSelect, ZoneSmallerThanSeparationFallsBackInsideTheZone) {
    GameMap map = flatSlabWithShaft();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 1000.0;  // diameter 2000 < k_separation_mm (3000)
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);
    EXPECT_TRUE(pointInPlanShape(map, zone.footprint, point.x_mm, point.y_mm));
}

// No zones at all, plus a reservation: the relocated point still lands inside
// the map extent.
TEST(SpawnSelect, NoZonesPlusReservationStaysInsideTheMapExtent) {
    GameMap const map = flatSlabWithShaft();
    double const half_w = map.width_m * 1000.0 / 2.0;
    double const half_d = map.depth_m * 1000.0 / 2.0;
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);
    EXPECT_GE(point.x_mm, -half_w);
    EXPECT_LE(point.x_mm, half_w);
    EXPECT_GE(point.y_mm, -half_d);
    EXPECT_LE(point.y_mm, half_d);
}

// Relocation with a narrowed play_bounds and a reservation exactly at the clamped point still
// keeps the resolved pick inside the authored rectangle -- the legality lambda searchOutward
// walks against is effectivePlayBounds(map), not the map's own extent.
TEST(SpawnSelect, RelocationWithAReservationStaysInsidePlayBounds) {
    GameMap map = flatSlabWithShaft();
    map.play_bounds = PlayBoundsMm{-3000.0, 3000.0, -3000.0, 3000.0};
    std::vector<SpawnPoint> const reservations = {{3000.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 7000.0, 0.0, reservations, k_separation_mm, std::nullopt);
    EXPECT_TRUE(boundsContain(*map.play_bounds, point.x_mm, point.y_mm));
}

// A batch of picks feeds each earlier placement back in as a reservation (the
// caller's job, not selectSpawn's, which is also why the caller has to stamp
// the earlier placement's team itself -- selectSpawn's own return value
// never carries one) -- two SAME-team agents requesting the same spot never
// land inside each other.
TEST(SpawnSelect, ABatchOfPicksNeverPlacesTwoBodiesTooClose) {
    GameMap const map = flatSlabWithShaft();
    std::vector<SpawnPoint> reservations;

    SpawnPoint const first =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);
    SpawnPoint first_reserved = first;
    first_reserved.team_id = 1;
    reservations.push_back(first_reserved);
    SpawnPoint const second =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, std::nullopt);

    double const dx = second.x_mm - first.x_mm;
    double const dy = second.y_mm - first.y_mm;
    EXPECT_GE(dx * dx + dy * dy, k_separation_mm * k_separation_mm);
}

// --- selectSpawn: clamp_plane (a clamped session's relocation) -----------

// A same-side reservation sitting exactly on the blocked request: with a
// clamp plane along +x, the walk may only move along that direction, so the
// perpendicular coordinate must come back unchanged while the separation is
// still cleared.
TEST(SpawnSelect, ClampedRelocationMovesOnlyAlongTheSliceAndClearsSeparation) {
    GameMap const map = flatSlabWithShaft();
    Slice const clamp{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, clamp);

    EXPECT_DOUBLE_EQ(point.y_mm, 0.0) << "a clamped relocation must never leave the slice";
    EXPECT_NE(point.x_mm, 0.0) << "the blocked request must actually move";
    double const dx = point.x_mm - reservations[0].x_mm;
    double const dy = point.y_mm - reservations[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, k_separation_mm * k_separation_mm);
}

// A reservation that sits OFF the slice (but still within min_separation_mm,
// plan-view Euclidean, of the request) still blocks -- and the walk that
// clears it still may only move along the slice, never perpendicular to it.
TEST(SpawnSelect, ClampedRelocationClearsAnOffSliceReservationAlongTheSliceOnly) {
    GameMap const map = flatSlabWithShaft();
    Slice const clamp{Vec3d{0.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    SpawnPoint const reservations[] = {{0.0, 500.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, 0.0, 0.0, reservations, k_separation_mm, clamp);

    EXPECT_DOUBLE_EQ(point.y_mm, 0.0) << "a clamped relocation must never leave the slice";
    double const dx = point.x_mm - reservations[0].x_mm;
    double const dy = point.y_mm - reservations[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, k_separation_mm * k_separation_mm);
}

// A zone too small to clear the configured separation (as in
// ZoneSmallerThanSeparationFallsBackInsideTheZone above) plus a clamp plane
// through it: the exhaustion fallback still returns a point inside the zone,
// and still exactly on the slice.
TEST(SpawnSelect, ClampedRelocationStaysInsideTheZone) {
    GameMap const map = twoTeamZoneMap();
    Slice const clamp{Vec3d{-6000.0, 0.0, 0.0}, Vec3d{1.0, 0.0, 0.0}};
    SpawnPoint const reservations[] = {{-6000.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point =
        selectSpawn(map, 1, {}, -6000.0, 0.0, reservations, k_separation_mm, clamp);

    EXPECT_DOUBLE_EQ(point.y_mm, 0.0) << "a clamped relocation must never leave the slice";
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, point.x_mm, point.y_mm));
}

// --- spawnPickAllowed / spawnPickRefusal ----------------------------------

// A point inside the team's own zone is a legal pick; the other team's is not,
// and neither is empty ground between them.
TEST(SpawnPickAllowed, OnlyInsideAZoneThisTeamMayUse) {
    GameMap const map = twoTeamZoneMap();

    EXPECT_TRUE(spawnPickAllowed(map, 1, {}, -6000.0, 0.0, {}, k_separation_mm));
    EXPECT_FALSE(spawnPickAllowed(map, 1, {}, 6000.0, 0.0, {}, k_separation_mm));  // team 2's zone
    EXPECT_FALSE(spawnPickAllowed(map, 1, {}, 0.0, 0.0, {}, k_separation_mm));     // no zone at all
    EXPECT_TRUE(spawnPickAllowed(map, 2, {}, 6000.0, 0.0, {}, k_separation_mm));
    EXPECT_FALSE(spawnPickAllowed(map, 2, {}, -6000.0, 0.0, {}, k_separation_mm));
}

// No zones declared for this team (the map has none at all, or none bound to
// it): picking anywhere stays legal, exactly as before the feature.
TEST(SpawnPickAllowed, AnywhereIsLegalWithoutAMatchingZone) {
    GameMap const bare = flatSlabWithShaft();
    EXPECT_TRUE(spawnPickAllowed(bare, 0, {}, 0.0, 0.0, {}, k_separation_mm));
    EXPECT_TRUE(spawnPickAllowed(bare, 1, {}, 7000.0, -7000.0, {}, k_separation_mm));

    GameMap const zoned = twoTeamZoneMap();
    EXPECT_TRUE(
        spawnPickAllowed(zoned, 3, {}, 0.0, 0.0, {}, k_separation_mm));  // no zone for team 3
}

// An unbound zone serves everyone, so every team is refused OUTSIDE it and
// allowed inside -- the one case where a team with no zone of its own is still
// constrained.
TEST(SpawnPickAllowed, UnboundZoneConstrainsEveryTeam) {
    GameMap map = flatSlabWithShaft();
    SpawnZone any;
    any.footprint.shape = RegionShape::k_circle;
    any.footprint.center_x_mm = 4000.0;
    any.footprint.center_y_mm = -4000.0;
    any.footprint.radius_mm = 1000.0;
    any.team_id = 0;
    map.spawn_zones.push_back(any);

    for (std::uint8_t team : {std::uint8_t{0}, std::uint8_t{1}, k_max_teams}) {
        EXPECT_TRUE(spawnPickAllowed(map, team, {}, 4000.0, -4000.0, {}, k_separation_mm))
            << "team " << int{team};
        EXPECT_FALSE(spawnPickAllowed(map, team, {}, 0.0, 0.0, {}, k_separation_mm))
            << "team " << int{team};
    }
}

// A reservation within the configured distance refuses an otherwise-legal
// pick; outside it, the pick stands.
TEST(SpawnPickAllowed, RefusesAPickTooCloseToATeammateReservation) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const reservations[] = {{0.0, 0.0, /*team_id=*/1}};

    EXPECT_FALSE(
        spawnPickAllowed(map, 1, {}, k_separation_mm - 1.0, 0.0, reservations, k_separation_mm));
    EXPECT_TRUE(
        spawnPickAllowed(map, 1, {}, k_separation_mm + 1.0, 0.0, reservations, k_separation_mm));
    EXPECT_TRUE(spawnPickAllowed(map, 2, {}, 0.0, 0.0, reservations, k_separation_mm))
        << "an enemy reservation never blocks";
}

// The two halves agree: a point the picker accepts is a point selectSpawn
// leaves exactly where it is (up to the extent clamp), with the same
// reservation span.
TEST(SpawnPickAllowed, AgreesWithSelectSpawnPointForPoint) {
    GameMap const map = twoTeamZoneMap();
    double const points[][2] = {{-6000.0, 0.0}, {6000.0, 0.0}, {0.0, 0.0}, {-6800.0, 300.0}};
    for (auto const& p : points) {
        SpawnPoint const placed =
            selectSpawn(map, 1, {}, p[0], p[1], {}, k_separation_mm, std::nullopt);
        bool const unmoved = placed.x_mm == p[0] && placed.y_mm == p[1];
        EXPECT_EQ(spawnPickAllowed(map, 1, {}, p[0], p[1], {}, k_separation_mm), unmoved)
            << p[0] << "," << p[1];
    }
}

// The refusal reason: zone outranks reservation (a point outside the zone AND
// reserved still reads as outside-zone), a reserved-but-in-zone point reads
// as reserved, and a free in-zone point reads as none; spawnPickAllowed
// agrees with (refusal == k_none) throughout.
TEST(SpawnPickRefusalTest, ZoneOutranksReservation) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const reservations[] = {{6000.0, 0.0, /*team_id=*/1}};

    EXPECT_EQ(spawnPickRefusal(map, 1, {}, 6000.0, 0.0, reservations, k_separation_mm),
              SpawnPickRefusal::k_outside_zone)
        << "outside team 1's own zone AND reserved -- zone wins";
}

TEST(SpawnPickRefusalTest, InsideZoneAndReservedReadsAsReserved) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const reservations[] = {{-6000.0, 0.0, /*team_id=*/1}};

    EXPECT_EQ(spawnPickRefusal(map, 1, {}, -6000.0, 0.0, reservations, k_separation_mm),
              SpawnPickRefusal::k_reserved_nearby);
    EXPECT_FALSE(spawnPickAllowed(map, 1, {}, -6000.0, 0.0, reservations, k_separation_mm));
}

TEST(SpawnPickRefusalTest, InsideZoneAndFreeReadsAsNone) {
    GameMap const map = twoTeamZoneMap();
    EXPECT_EQ(spawnPickRefusal(map, 1, {}, -6000.0, 0.0, {}, k_separation_mm),
              SpawnPickRefusal::k_none);
    EXPECT_TRUE(spawnPickAllowed(map, 1, {}, -6000.0, 0.0, {}, k_separation_mm));
}

// Bounds outrank everything: a point outside effectivePlayBounds(map) that still lies inside a
// team zone whose own anchor (the zone's center) is inside the bounds reads as k_outside_bounds,
// not k_none/k_outside_zone.
TEST(SpawnPickRefusalTest, OutsideBoundsButInsideAZoneReadsAsOutsideBounds) {
    GameMap map = twoTeamZoneMap();  // west zone: center (-6000, 0), radius 1500
    map.play_bounds = PlayBoundsMm{-6500.0, 6500.0, -8000.0, 8000.0};  // the zone's anchor is in

    EXPECT_EQ(spawnPickRefusal(map, 1, {}, -7000.0, 0.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_bounds);
    EXPECT_FALSE(spawnPickAllowed(map, 1, {}, -7000.0, 0.0, {}, k_separation_mm));
}

// Inside the bounds but outside every zone this team may use still reads as k_outside_zone -- the
// bounds check does not shadow the zone check for a point that is legally inside the rectangle.
TEST(SpawnPickRefusalTest, InsideBoundsButOutsideEveryZoneReadsAsOutsideZone) {
    GameMap map = twoTeamZoneMap();
    map.play_bounds = PlayBoundsMm{-6500.0, 6500.0, -8000.0, 8000.0};

    EXPECT_EQ(spawnPickRefusal(map, 1, {}, 0.0, 0.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
    EXPECT_FALSE(spawnPickAllowed(map, 1, {}, 0.0, 0.0, {}, k_separation_mm));
}

// --- spawnSpotLost ------------------------------------------------------------

// twoTeamZoneMap plus one MapZone of `kind` at (0, 6000) mm, unowned, whose linked team-0 spawn
// zone (zone index 0, spawn zone index 2) is a circle about the same point.
GameMap twoTeamZoneMapPlusZoneOfKind(MapZoneKind kind) {
    GameMap map = twoTeamZoneMapPlusLinkedZone();
    map.zones[0].kind = kind;
    map.zones[0].owner_team = 0;
    return map;
}

constexpr double k_linked_y_mm = 6000.0;

TEST(SpawnSpotLostTest, AnUnownedFlagZoneIsLostForBothTeamsAndNotForMerc) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    std::uint8_t const unowned[] = {0};
    for (bool const live : {true, false}) {
        SCOPED_TRACE(live ? "live owners" : "authored owners");
        std::span<std::uint8_t const> const owners =
            live ? std::span<std::uint8_t const>(unowned) : std::span<std::uint8_t const>();
        EXPECT_TRUE(spawnSpotLost(map, 1, owners, 0.0, k_linked_y_mm));
        EXPECT_TRUE(spawnSpotLost(map, 2, owners, 0.0, k_linked_y_mm));
        EXPECT_FALSE(spawnSpotLost(map, k_merc_team, owners, 0.0, k_linked_y_mm));
    }
}

TEST(SpawnSpotLostTest, AnOwnedFlagZoneIsLostForTheOtherTeamOnly) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    for (std::uint8_t const owner : {std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{owner});
        std::uint8_t const owners[] = {owner};
        std::uint8_t const other = owner == 1 ? 2 : 1;
        EXPECT_FALSE(spawnSpotLost(map, owner, owners, 0.0, k_linked_y_mm));
        EXPECT_TRUE(spawnSpotLost(map, other, owners, 0.0, k_linked_y_mm));
        EXPECT_FALSE(spawnSpotLost(map, k_merc_team, owners, 0.0, k_linked_y_mm));
    }
}

TEST(SpawnSpotLostTest, AClosedFlagZoneIsLostForEveryTeamAndMerc) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    std::uint8_t const closed[] = {k_zone_closed};
    for (std::uint8_t const team : {k_merc_team, std::uint8_t{1}, std::uint8_t{2}}) {
        EXPECT_TRUE(spawnSpotLost(map, team, closed, 0.0, k_linked_y_mm)) << int{team};
    }
}

TEST(SpawnSpotLostTest, ASpectatorNeverLosesASpot) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    for (std::uint8_t const owner : {std::uint8_t{0}, std::uint8_t{1}, k_zone_closed}) {
        std::uint8_t const owners[] = {owner};
        EXPECT_FALSE(spawnSpotLost(map, k_spectator_team, owners, 0.0, k_linked_y_mm))
            << int{owner};
    }
}

TEST(SpawnSpotLostTest, APointInNoFlagZoneIsNeverLost) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    std::uint8_t const closed[] = {k_zone_closed};
    for (std::uint8_t const team : {k_merc_team, std::uint8_t{1}, std::uint8_t{2}}) {
        SCOPED_TRACE(int{team});
        EXPECT_FALSE(spawnSpotLost(map, team, closed, -6000.0, 0.0)) << "team 1's own zone";
        EXPECT_FALSE(spawnSpotLost(map, team, closed, 6000.0, 0.0)) << "team 2's own zone";
        EXPECT_FALSE(spawnSpotLost(map, team, closed, 0.0, 0.0)) << "no zone";
    }
}

TEST(SpawnSpotLostTest, AMapWithoutAFlagZoneHasNoLostSpot) {
    for (GameMap const& map : {flatSlabWithShaft(), twoTeamZoneMap()}) {
        EXPECT_FALSE(spawnSpotLost(map, 1, {}, 6000.0, 0.0));
        EXPECT_FALSE(spawnSpotLost(map, 2, {}, -6000.0, 0.0));
    }
}

TEST(SpawnSpotLostTest, ACaptureZoneIsNeverLostWhoeverOwnsIt) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_capture);
    for (std::uint8_t const owner :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, k_zone_closed}) {
        std::uint8_t const owners[] = {owner};
        for (std::uint8_t const team : {k_merc_team, std::uint8_t{1}, std::uint8_t{2}}) {
            EXPECT_FALSE(spawnSpotLost(map, team, owners, 0.0, k_linked_y_mm))
                << "owner " << int{owner} << ", team " << int{team};
        }
    }
}

TEST(SpawnSpotLostTest, AServingZoneOverTheFlagZoneKeepsTheOverlapOnly) {
    GameMap map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    PlanShape const& flag_area = map.spawn_zones[2].footprint;
    SpawnZone overlapping = map.spawn_zones[0];  // team 1, unlinked
    overlapping.footprint.radius_mm = flag_area.radius_mm;
    overlapping.footprint.center_x_mm = flag_area.center_x_mm - flag_area.radius_mm;
    overlapping.footprint.center_y_mm = flag_area.center_y_mm;
    double const in_both_x_mm = flag_area.center_x_mm - flag_area.radius_mm / 2.0;
    double const beside_x_mm = flag_area.center_x_mm + flag_area.radius_mm / 2.0;
    map.spawn_zones.push_back(overlapping);

    std::uint8_t const owners[] = {2};
    EXPECT_FALSE(spawnSpotLost(map, 1, owners, in_both_x_mm, k_linked_y_mm));
    EXPECT_TRUE(spawnSpotLost(map, 1, owners, beside_x_mm, k_linked_y_mm));
}

TEST(SpawnSpotLostTest, TheEdgeOfTheSpawnAreaIsTheEdgeOfTheLoss) {
    GameMap const map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    PlanShape const& area = map.spawn_zones[2].footprint;
    std::uint8_t const owners[] = {2};
    for (double const side : {-1.0, 1.0}) {
        EXPECT_TRUE(spawnSpotLost(map, 1, owners, side * (area.radius_mm - 1.0), k_linked_y_mm));
        EXPECT_FALSE(spawnSpotLost(map, 1, owners, side * (area.radius_mm + 1.0), k_linked_y_mm))
            << "inside the flag zone itself, outside its spawn area";
    }
}

TEST(SpawnSpotLostTest, WhereverItIsTrueThePickerRefusesTheZoneOrTheBounds) {
    GameMap map = twoTeamZoneMapPlusZoneOfKind(MapZoneKind::k_flag);
    map.play_bounds = PlayBoundsMm{-8000.0, 8000.0, -8000.0, k_linked_y_mm};  // cuts the flag zone
    int lost = 0;
    for (std::uint8_t const owner :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{2}, k_zone_closed}) {
        std::uint8_t const owners[] = {owner};
        for (std::uint8_t const team : {k_merc_team, std::uint8_t{1}, std::uint8_t{2}}) {
            for (double x = -8000.0; x <= 8000.0; x += 200.0) {
                for (double y = -8000.0; y <= 8000.0; y += 200.0) {
                    if (!spawnSpotLost(map, team, owners, x, y)) continue;
                    ++lost;
                    SpawnPickRefusal const why =
                        spawnPickRefusal(map, team, owners, x, y, {}, k_separation_mm);
                    EXPECT_TRUE(why == SpawnPickRefusal::k_outside_zone ||
                                why == SpawnPickRefusal::k_outside_bounds)
                        << "owner " << int{owner} << ", team " << int{team} << " at " << x << ", "
                        << y;
                }
            }
        }
    }
    EXPECT_GT(lost, 0);
}

// --- circle play area ---------------------------------------------------

GameMap circleMap() {
    GameMap map = flatSlabWithShaft();  // extent +-8000 mm
    map.play_bounds = circleBounds(1000.0, -500.0, 6000.0);
    return map;
}

TEST(SpawnSelectCircle, AnyRequestLandsWithinAMillimetreOfTheDisc) {
    GameMap const map = circleMap();
    PlayBoundsMm const c = *map.play_bounds;
    for (int i = 0; i < 16; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 16.0 + 0.05;
        for (double dist : {0.0, 3000.0, 5999.0, 6000.5, 7000.0, 1e6}) {
            double const x = c.center_x_mm + dist * std::cos(a);
            double const y = c.center_y_mm + dist * std::sin(a);
            SpawnPoint const p = selectSpawn(map, 1, {}, x, y, {}, k_separation_mm, std::nullopt);
            if (boundsContain(c, static_cast<double>(std::llround(x)),
                              static_cast<double>(std::llround(y)))) {
                // Documented: otherwise the request goes through clampToBounds.
                EXPECT_EQ(p.x_mm, clampToBounds(c, x, y).x_mm) << i << " " << dist;
                EXPECT_EQ(p.y_mm, clampToBounds(c, x, y).y_mm) << i << " " << dist;
            } else {
                // Documented: any request whose whole-mm rounding is outside becomes
                // clampToBoundsWholeMm (no zones, nobody else to relocate for).
                EXPECT_EQ(p.x_mm, clampToBoundsWholeMm(c, x, y).x_mm) << i << " " << dist;
                EXPECT_EQ(p.y_mm, clampToBoundsWholeMm(c, x, y).y_mm) << i << " " << dist;
                EXPECT_TRUE(boundsContain(c, p.x_mm, p.y_mm)) << i << " " << dist;
            }
            if (dist < c.radius_mm) {
                EXPECT_DOUBLE_EQ(p.x_mm, x);  // inside, no zones, nobody else: unchanged
                EXPECT_DOUBLE_EQ(p.y_mm, y);
            }
        }
    }
}

// Documented: a request just outside the circle whose per-axis llround lies inside goes through
// clampToBounds, onto the circle along its ray ((6000.3, 0) becomes (6000, 0)); a contained
// fractional request is kept as given.
TEST(SpawnSelectCircle, ARequestWhoseRoundingIsInsideGoesThroughClampToBounds) {
    GameMap map = flatSlabWithShaft();
    map.play_bounds = circleBounds(0.0, 0.0, 6000.0);
    PlayBoundsMm const c = *map.play_bounds;
    ASSERT_FALSE(boundsContain(c, 6000.3, 0.0));
    ASSERT_TRUE(boundsContain(c, 6000.0, 0.0));
    SpawnPoint const out = selectSpawn(map, 1, {}, 6000.3, 0.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(out.x_mm, 6000.0);
    EXPECT_DOUBLE_EQ(out.y_mm, 0.0);
    SpawnPoint const in = selectSpawn(map, 1, {}, 5999.6, -0.4, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(in.x_mm, 5999.6);
    EXPECT_DOUBLE_EQ(in.y_mm, -0.4);
}

TEST(SpawnPickRefusalTest, CircleJustOutsideIsOutsideBoundsAndJustInsideIsNot) {
    GameMap const map = circleMap();
    PlayBoundsMm const c = *map.play_bounds;
    for (int i = 0; i < 8; ++i) {
        double const a = 2.0 * std::numbers::pi * i / 8.0 + 0.3;
        double const ux = std::cos(a);
        double const uy = std::sin(a);
        EXPECT_EQ(spawnPickRefusal(map, 1, {}, c.center_x_mm + (c.radius_mm + 1.0) * ux,
                                   c.center_y_mm + (c.radius_mm + 1.0) * uy, {}, k_separation_mm),
                  SpawnPickRefusal::k_outside_bounds)
            << i;
        EXPECT_NE(spawnPickRefusal(map, 1, {}, c.center_x_mm + (c.radius_mm - 1.0) * ux,
                                   c.center_y_mm + (c.radius_mm - 1.0) * uy, {}, k_separation_mm),
                  SpawnPickRefusal::k_outside_bounds)
            << i;
    }
    // Inside the bounding square but outside the circle.
    EXPECT_EQ(spawnPickRefusal(map, 1, {}, c.center_x_mm + 5000.0, c.center_y_mm + 5000.0, {},
                               k_separation_mm),
              SpawnPickRefusal::k_outside_bounds);
}

// --- MERC (team 0) on a map with only numbered zones ------------------------

TEST(SpawnSelectMerc, KeepsARequestInsideAnotherTeamsZone) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const point =
        selectSpawn(map, k_merc_team, {}, 6300.0, -200.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, 6300.0);
    EXPECT_DOUBLE_EQ(point.y_mm, -200.0);
}

TEST(SpawnSelectMerc, ARequestOutsideEveryZoneLandsInsideOne) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const point =
        selectSpawn(map, k_merc_team, {}, 500.0, 4000.0, {}, k_separation_mm, std::nullopt);
    bool const inside =
        pointInPlanShape(map, map.spawn_zones[0].footprint, point.x_mm, point.y_mm) ||
        pointInPlanShape(map, map.spawn_zones[1].footprint, point.x_mm, point.y_mm);
    EXPECT_TRUE(inside) << point.x_mm << ", " << point.y_mm;
}

TEST(SpawnPickRefusalMerc, OutsideEveryZoneIsRefusedAsOutsideZone) {
    GameMap const map = twoTeamZoneMap();
    EXPECT_EQ(spawnPickRefusal(map, k_merc_team, {}, 500.0, 4000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

TEST(SpawnPickRefusalMerc, InsideEitherNumberedZoneIsNotRefusedForTheZone) {
    GameMap const map = twoTeamZoneMap();
    EXPECT_NE(spawnPickRefusal(map, k_merc_team, {}, -6000.0, 0.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
    EXPECT_NE(spawnPickRefusal(map, k_merc_team, {}, 6000.0, 0.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
}

TEST(SpawnSelectMerc, AClosedLinkedZoneDoesNotServeMercWhileOthersAreOpen) {
    GameMap const map = twoTeamZoneMapPlusLinkedZone();
    std::uint8_t const owners[] = {k_zone_closed};
    EXPECT_EQ(spawnPickRefusal(map, k_merc_team, owners, 0.0, 6000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_outside_zone);
    SpawnPoint const point =
        selectSpawn(map, k_merc_team, owners, 0.0, 6000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_FALSE(pointInPlanShape(map, map.spawn_zones[2].footprint, point.x_mm, point.y_mm));
    bool const in_open =
        pointInPlanShape(map, map.spawn_zones[0].footprint, point.x_mm, point.y_mm) ||
        pointInPlanShape(map, map.spawn_zones[1].footprint, point.x_mm, point.y_mm);
    EXPECT_TRUE(in_open) << point.x_mm << ", " << point.y_mm;
}

TEST(SpawnSelectMerc, AClosedOnlyZoneLeavesMercThePlayBounds) {
    GameMap const map = oneLinkedZoneMap();
    std::uint8_t const owners[] = {k_zone_closed};
    // A request away from the closed zone is not pulled into it: no zone serves MERC.
    SpawnPoint const point =
        selectSpawn(map, k_merc_team, owners, -4000.0, -3000.0, {}, k_separation_mm, std::nullopt);
    EXPECT_DOUBLE_EQ(point.x_mm, -4000.0);
    EXPECT_DOUBLE_EQ(point.y_mm, -3000.0);
    // And the picker accepts it rather than refusing it as outside a zone.
    EXPECT_EQ(spawnPickRefusal(map, k_merc_team, owners, -4000.0, -3000.0, {}, k_separation_mm),
              SpawnPickRefusal::k_none);
}

// Smoke: the FFA spawn path below the server -- a default request from a MERC agent on a map
// that authors only team strips lands inside one of them.
TEST(SpawnSelectMerc, SmokeDefaultFfaRequestLandsInAZone) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const point =
        selectSpawn(map, k_merc_team, {}, 0, 0, {}, k_separation_mm, std::nullopt);
    bool const inside =
        pointInPlanShape(map, map.spawn_zones[0].footprint, point.x_mm, point.y_mm) ||
        pointInPlanShape(map, map.spawn_zones[1].footprint, point.x_mm, point.y_mm);
    EXPECT_TRUE(inside) << point.x_mm << ", " << point.y_mm;
}

}  // namespace
}  // namespace unbound
