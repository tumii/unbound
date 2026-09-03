#include "src/unbound/server/spawn_select.hpp"

#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/projectile.hpp"
#include "src/unbound/physics/projectile_kind.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/ui/join_prompt.hpp"
#include "src/unbound/world/game_mode.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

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

// The whole point of the feature: each duelist lands in its own team's zone,
// however far away it asked to spawn.
TEST(SpawnSelect, EachTeamLandsInsideItsOwnZone) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const one = selectSpawn(map, 1, 7000.0, 7000.0, {});  // deep in team 2's half
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint, one.x_mm, one.y_mm));
    EXPECT_FALSE(pointInPlanShape(map, map.spawn_zones[1].footprint, one.x_mm, one.y_mm));

    SpawnPoint const two = selectSpawn(map, 2, -7000.0, -7000.0, {});
    EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[1].footprint, two.x_mm, two.y_mm));
    EXPECT_FALSE(pointInPlanShape(map, map.spawn_zones[0].footprint, two.x_mm, two.y_mm));
}

// A legal pick inside the team's own zone is honoured exactly -- the zone
// constrains the choice, it does not replace it.
TEST(SpawnSelect, KeepsARequestAlreadyInsideAMatchingZone) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const point = selectSpawn(map, 1, -6800.0, 300.0, {});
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
        SpawnPoint const point = selectSpawn(map, team, 0.0, 0.0, {});
        EXPECT_TRUE(pointInPlanShape(map, any.footprint, point.x_mm, point.y_mm))
            << "team " << static_cast<int>(team);
    }
}

// A team with no zone of its own falls through to the map-extent clamp rather
// than being pulled into another team's zone.
TEST(SpawnSelect, TeamWithNoMatchingZoneFallsBackToTheRequest) {
    GameMap const map = twoTeamZoneMap();

    SpawnPoint const point = selectSpawn(map, 3, 2000.0, -1000.0, {});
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
        SpawnPoint const point = selectSpawn(map, 1, c.x_mm, c.y_mm, {});
        EXPECT_DOUBLE_EQ(point.x_mm, c.want_x_mm);
        EXPECT_DOUBLE_EQ(point.y_mm, c.want_y_mm);
    }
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

    SpawnPoint const on_wall = selectSpawn(map, 1, 0.0, -8000.0, {});
    EXPECT_TRUE(pointInPlanShape(map, wall.footprint, on_wall.x_mm, on_wall.y_mm));

    SpawnPoint const in_poly = selectSpawn(map, 2, 8000.0, 8000.0, {});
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

    SpawnPoint const point = selectSpawn(map, 1, 7500.0, 500.0, {});
    EXPECT_DOUBLE_EQ(point.x_mm, 5000.0);
    EXPECT_DOUBLE_EQ(point.y_mm, 0.0);
}

// --- minEnemyClearanceMm: derived off the weapon table --------------------

// Pinned against physics/projectile.hpp's OWN table (never a restated raw
// number): the largest explosion_radius_mm across every ProjectileKind is
// today the mortar's, and minEnemyClearanceMm() must equal exactly that --
// so a future weapon retune that grows (or shrinks) the largest blast moves
// this automatically, and a retune that silently regresses it below another
// kind's radius is what this test exists to catch.
TEST(MinEnemyClearanceMm, EqualsTheLargestExplosionRadiusInTheWeaponTable) {
    double max_radius_mm = 0.0;
    for (std::size_t i = 0; i < k_projectile_kind_count; ++i) {
        ProjectileYieldProperties const yield =
            yieldPropertiesForProjectile(static_cast<ProjectileKind>(i));
        max_radius_mm = std::max(max_radius_mm, yield.explosion_radius_mm.numerical_value_in(mm));
    }
    EXPECT_DOUBLE_EQ(minEnemyClearanceMm(), max_radius_mm);
    EXPECT_DOUBLE_EQ(minEnemyClearanceMm(), yieldPropertiesForProjectile(ProjectileKind::k_mortar)
                                                .explosion_radius_mm.numerical_value_in(mm))
        << "the mortar is the largest blast today -- if this fails because a bigger one shipped, "
           "update this expectation, not minEnemyClearanceMm() itself";
}

// --- selectSpawn: the overlap vs. enemy-clearance search -------------------

// Two bodies on the SAME team only ever owe each other body-overlap
// clearance -- standing near a teammate is not a threat, so the relocation
// stays far short of minEnemyClearanceMm().
TEST(SpawnSelect, TeammatesOnlyNeedBodyOverlapClearance) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const occupied_pts[] = {{0.0, 0.0, /*team_id=*/1}};

    SpawnPoint const point = selectSpawn(map, 1, 0.0, 0.0, occupied_pts);
    double const dx = point.x_mm - occupied_pts[0].x_mm;
    double const dy = point.y_mm - occupied_pts[0].y_mm;
    double const dist_sq = dx * dx + dy * dy;
    EXPECT_GE(dist_sq, k_min_body_overlap_mm * k_min_body_overlap_mm);
    EXPECT_LT(dist_sq, minEnemyClearanceMm() * minEnemyClearanceMm())
        << "a teammate charged the full enemy clearance";
}

// An ENEMY body (different team) must clear minEnemyClearanceMm(), not just
// k_min_body_overlap_mm -- the whole point of the split (docs/ISSUES.md's
// duel spawn/despawn loop: a camping enemy could otherwise blast a fresh
// spawn at any distance under the old, single, body-sized constant).
TEST(SpawnSelect, EnemiesNeedTheFullBlastClearance) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const occupied_pts[] = {{0.0, 0.0, /*team_id=*/2}};

    SpawnPoint const point = selectSpawn(map, 1, 0.0, 0.0, occupied_pts);
    double const dx = point.x_mm - occupied_pts[0].x_mm;
    double const dy = point.y_mm - occupied_pts[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, minEnemyClearanceMm() * minEnemyClearanceMm());
}

// A teamless mode (team_id 0, e.g. arena FFA) has no such thing as a
// teammate -- every occupied point, even one ALSO stamped team 0, is treated
// as an enemy and must clear the full blast radius.
TEST(SpawnSelect, TeamlessModeTreatsEveryOccupantAsAnEnemy) {
    GameMap const map = flatSlabWithShaft();
    SpawnPoint const occupied_pts[] = {{0.0, 0.0, /*team_id=*/0}};

    SpawnPoint const point = selectSpawn(map, /*team_id=*/0, 0.0, 0.0, occupied_pts);
    double const dx = point.x_mm - occupied_pts[0].x_mm;
    double const dy = point.y_mm - occupied_pts[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, minEnemyClearanceMm() * minEnemyClearanceMm());
}

// No zone applies (team 3 in twoTeamZoneMap), so the search's legal region is
// the bare map extent (flatSlabWithShaft's 16m square, +/-8000mm). An
// occupant (a different, enemy team) sits exactly on the requested point.
// Per ring, the FIRST cell tried is that ring's own corner (dy = dx = -ring,
// checked before any other cell of the ring), so the search wants the
// smallest ring whose corner distance (ring * k_min_body_overlap_mm * sqrt(2))
// reaches minEnemyClearanceMm() -- ring 4 here. But ring 4's entire bottom
// ROW (dy = -4, every dx) lands at y = -1000 - 8000 = -9000mm, outside the
// map's +/-8000mm extent, so the whole row is illegal and skipped; the
// search falls through to ring 4's west EDGE at dy = -3 instead (the next
// row up, where only dx = -4 qualifies), which is both inside the extent and
// clears minEnemyClearanceMm() (4^2 + 3^2 = 25 grid units^2 >= (step_mm /
// k_min_body_overlap_mm)^2), giving an asymmetric offset.
TEST(SpawnSelect, RelocatesAwayFromAnOccupiedPointWhenNoZoneApplies) {
    GameMap const map = twoTeamZoneMap();
    SpawnPoint const occupied_pts[] = {{2000.0, -1000.0, /*team_id=*/1}};

    SpawnPoint const point = selectSpawn(map, 3, 2000.0, -1000.0, occupied_pts);
    double const step_mm = minEnemyClearanceMm();
    EXPECT_DOUBLE_EQ(point.x_mm, 2000.0 - 4.0 * k_min_body_overlap_mm);
    EXPECT_DOUBLE_EQ(point.y_mm, -1000.0 - 3.0 * k_min_body_overlap_mm);

    double const dx = point.x_mm - occupied_pts[0].x_mm;
    double const dy = point.y_mm - occupied_pts[0].y_mm;
    EXPECT_GE(dx * dx + dy * dy, step_mm * step_mm);
}

// The zone (radius 20000) is roomy enough that the search's first-tried
// CORNER of the ring that reaches minEnemyClearanceMm() -- ring 4, whose
// corner sits ring * k_min_body_overlap_mm * sqrt(2) out (no map-extent
// clipping here, unlike RelocatesAwayFromAnOccupiedPointWhenNoZoneApplies
// above) -- still clears the zone: the relocation never leaves it.
TEST(SpawnSelect, SearchNeverLeavesTheMatchingZone) {
    GameMap map = flatSlabWithShaft();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 20000.0;
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    SpawnPoint const occupied_pts[] = {{0.0, 0.0, /*team_id=*/2}};

    SpawnPoint const point = selectSpawn(map, 1, 0.0, 0.0, occupied_pts);
    EXPECT_DOUBLE_EQ(point.x_mm, -4.0 * k_min_body_overlap_mm);
    EXPECT_DOUBLE_EQ(point.y_mm, -4.0 * k_min_body_overlap_mm);
    EXPECT_TRUE(pointInPlanShape(map, zone.footprint, point.x_mm, point.y_mm));
}

// The zone (radius 1000) is smaller than even k_min_body_overlap_mm's ring
// step, so EVERY ring point -- not just the ones that would satisfy the
// enemy clearance -- falls outside it: the exhaustion fallback has no legal
// point at all to prefer over the candidate, so (unlike
// ExhaustedSearchReturnsTheFurthestLegalPointFromTheEnemy below, where the
// zone is small but not THIS small) it genuinely has nothing better to
// return.
TEST(SpawnSelect, FallsBackToTheCandidateWhenTheZoneCannotSeparate) {
    GameMap map = flatSlabWithShaft();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 1000.0;
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    SpawnPoint const occupied_pts[] = {{0.0, 0.0, /*team_id=*/2}};

    SpawnPoint const point = selectSpawn(map, 1, 0.0, 0.0, occupied_pts);
    EXPECT_DOUBLE_EQ(point.x_mm, 0.0);
    EXPECT_DOUBLE_EQ(point.y_mm, 0.0);
}

// THE fix for "a killed duelist can enter a spawn/despawn loop" (docs/
// ISSUES.md): a zone whose diameter (5000mm) is smaller than
// minEnemyClearanceMm() (6000mm) can NEVER fully clear an enemy standing
// anywhere near it, for any point inside it -- exhaustion is guaranteed, not
// an edge case. The fallback must not be the original (fully crowded)
// candidate: it must be the legal point the search actually walked that
// sits farthest from the enemy -- here, on the far (west) side of the zone
// from the enemy sitting due east of it.
TEST(SpawnSelect, ExhaustedSearchReturnsTheFurthestLegalPointFromTheEnemy) {
    GameMap map = flatSlabWithShaft();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 2500.0;  // diameter 5000 < minEnemyClearanceMm() (6000)
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    // Close enough (3000mm) that the candidate (zone centre) itself fails to
    // clear -- forcing the search -- but the zone's own diameter (5000mm)
    // means even its farthest point (the opposite edge, 5500mm away) still
    // cannot reach the full 6000mm clearance: exhaustion is guaranteed.
    SpawnPoint const occupied_pts[] = {{3000.0, 0.0, /*team_id=*/2}};  // an enemy due east

    SpawnPoint const point = selectSpawn(map, 1, 0.0, 0.0, occupied_pts);
    EXPECT_TRUE(pointInPlanShape(map, zone.footprint, point.x_mm, point.y_mm))
        << "the fallback must still be a legal point inside the zone";
    EXPECT_FALSE(point.x_mm == 0.0 && point.y_mm == 0.0)
        << "exhaustion fell back to the crowded candidate instead of the furthest legal point";
    double const candidate_dist_sq = 3000.0 * 3000.0;  // candidate (0,0) to the enemy
    double const dx = point.x_mm - 3000.0;
    double const dy = point.y_mm - 0.0;
    EXPECT_GT(dx * dx + dy * dy, candidate_dist_sq)
        << "the fallback point is no farther from the enemy than the original candidate was";
    EXPECT_LT(point.x_mm, 0.0) << "the furthest point from a due-east enemy lies west of centre";
}

// A batch of picks feeds each earlier placement back in as occupancy (the
// caller's job, not selectSpawn's, which is also why the caller has to stamp
// the earlier placement's team itself -- selectSpawn's own return value
// never carries one) -- two SAME-team agents requesting the same spot never
// land inside each other.
TEST(SpawnSelect, ABatchOfPicksNeverPlacesTwoBodiesTooClose) {
    GameMap const map = flatSlabWithShaft();
    std::vector<SpawnPoint> occupied;

    SpawnPoint const first = selectSpawn(map, 1, 0.0, 0.0, occupied);
    SpawnPoint first_occupied = first;
    first_occupied.team_id = 1;
    occupied.push_back(first_occupied);
    SpawnPoint const second = selectSpawn(map, 1, 0.0, 0.0, occupied);

    double const dx = second.x_mm - first.x_mm;
    double const dy = second.y_mm - first.y_mm;
    EXPECT_GE(dx * dx + dy * dy, k_min_body_overlap_mm * k_min_body_overlap_mm);
}

// --- spawnPickAllowed: the picker's refusal rule -------------------------

// A point inside the team's own zone is a legal pick; the other team's is not,
// and neither is empty ground between them.
TEST(SpawnPickAllowed, OnlyInsideAZoneThisTeamMayUse) {
    GameMap const map = twoTeamZoneMap();

    EXPECT_TRUE(spawnPickAllowed(map, 1, -6000.0, 0.0));
    EXPECT_FALSE(spawnPickAllowed(map, 1, 6000.0, 0.0));  // team 2's zone
    EXPECT_FALSE(spawnPickAllowed(map, 1, 0.0, 0.0));     // no zone at all
    EXPECT_TRUE(spawnPickAllowed(map, 2, 6000.0, 0.0));
    EXPECT_FALSE(spawnPickAllowed(map, 2, -6000.0, 0.0));
}

// No zones declared for this team (the map has none at all, or none bound to
// it): picking anywhere stays legal, exactly as before the feature.
TEST(SpawnPickAllowed, AnywhereIsLegalWithoutAMatchingZone) {
    GameMap const bare = flatSlabWithShaft();
    EXPECT_TRUE(spawnPickAllowed(bare, 0, 0.0, 0.0));
    EXPECT_TRUE(spawnPickAllowed(bare, 1, 7000.0, -7000.0));

    GameMap const zoned = twoTeamZoneMap();
    EXPECT_TRUE(spawnPickAllowed(zoned, 3, 0.0, 0.0));  // no zone bound to team 3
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
        EXPECT_TRUE(spawnPickAllowed(map, team, 4000.0, -4000.0)) << "team " << int{team};
        EXPECT_FALSE(spawnPickAllowed(map, team, 0.0, 0.0)) << "team " << int{team};
    }
}

// The two halves agree: a point the picker accepts is a point selectSpawn
// leaves exactly where it is, and a refused one is what the server would have
// silently relocated (the safety net that stays).
TEST(SpawnPickAllowed, AgreesWithSelectSpawnPointForPoint) {
    GameMap const map = twoTeamZoneMap();
    double const points[][2] = {{-6000.0, 0.0}, {6000.0, 0.0}, {0.0, 0.0}, {-6800.0, 300.0}};
    for (auto const& p : points) {
        SpawnPoint const placed = selectSpawn(map, 1, p[0], p[1], {});
        bool const unmoved = placed.x_mm == p[0] && placed.y_mm == p[1];
        EXPECT_EQ(spawnPickAllowed(map, 1, p[0], p[1]), unmoved) << p[0] << "," << p[1];
    }
}

// The one case the two halves DO disagree on, per the updated header
// contract: a legal pick (spawnPickAllowed says yes) with an enemy already
// standing on it still gets relocated by selectSpawn's clearance search.
// A dedicated, roomier zone (not twoTeamZoneMap's 1500mm-radius one, which
// minEnemyClearanceMm() alone now exceeds) so the relocation this test is
// actually about has room to happen at all.
TEST(SpawnPickAllowed, SelectSpawnMayStillRelocateALegalPickWhenCrowded) {
    GameMap map = flatSlabWithShaft();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = -6000.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 15000.0;
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    EXPECT_TRUE(spawnPickAllowed(map, 1, -6800.0, 300.0));

    SpawnPoint const occupied_pts[] = {
        {-6800.0, 300.0, /*team_id=*/2}};  // an enemy, not a teammate
    SpawnPoint const point = selectSpawn(map, 1, -6800.0, 300.0, occupied_pts);
    // The zone's 15000mm radius comfortably contains the ring-4 corner (the first cell tried
    // whose distance, ring * k_min_body_overlap_mm * sqrt(2), reaches minEnemyClearanceMm()) --
    // see SearchNeverLeavesTheMatchingZone's own comment for the general shape of this.
    EXPECT_DOUBLE_EQ(point.x_mm, -6800.0 - 4.0 * k_min_body_overlap_mm);
    EXPECT_DOUBLE_EQ(point.y_mm, 300.0 - 4.0 * k_min_body_overlap_mm);
    EXPECT_TRUE(pointInPlanShape(map, zone.footprint, point.x_mm, point.y_mm));
}

// The refusal a player actually sees: exactly the invalid pick raises the
// out-of-zone prompt; a valid one leaves the funnel's own step prompt standing.
TEST(SpawnPickAllowed, RefusedPickRaisesTheOutOfZonePrompt) {
    GameMap const map = twoTeamZoneMap();

    ui::JoinPrompt const refused = ui::spawnPickPromptFor(
        ui::JoinStage::k_pick_spawn, /*has_teams=*/true, !spawnPickAllowed(map, 1, 6000.0, 0.0));
    EXPECT_TRUE(refused.show);
    EXPECT_STREQ(refused.action, ui::k_spawn_zone_refusal_text);

    ui::JoinPrompt const accepted = ui::spawnPickPromptFor(
        ui::JoinStage::k_pick_spawn, /*has_teams=*/true, !spawnPickAllowed(map, 1, -6000.0, 0.0));
    EXPECT_STRNE(accepted.action, ui::k_spawn_zone_refusal_text);
    EXPECT_STREQ(accepted.title, "CHOOSE YOUR SPAWN POINT");
}

}  // namespace
}  // namespace unbound
