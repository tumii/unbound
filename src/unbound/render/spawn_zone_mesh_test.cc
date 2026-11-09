#include "src/unbound/render/spawn_zone_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {
namespace {

constexpr double k_pi = 3.14159265358979323846;
constexpr std::uint32_t k_grid = 9;
constexpr double k_cell_mm = 2000.0;

// A single-layer map on a tilted plane: the drape has real relief to follow,
// and layer 0's height at any (x, y) is trivially predictable.
double planeHeightMm(double x_mm, double y_mm) { return 0.05 * x_mm + 0.02 * y_mm; }

GameMap slopedMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_grid, k_grid, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildLayer(k_grid, k_grid, k_cell_mm, planeHeightMm));
    buildRegionIndex(&map);
    return map;
}

SpawnZone circleZone(double cx_mm, double cy_mm, double radius_mm, std::uint8_t team) {
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = cx_mm;
    zone.footprint.center_y_mm = cy_mm;
    zone.footprint.radius_mm = radius_mm;
    zone.team_id = team;
    return zone;
}

// Total plan-view (x/y) area of a fill's triangles, signed by winding: positive
// means every triangle is wound CCW seen from +z.
double signedPlanArea(SpawnZoneFill const& fill) {
    double area = 0.0;
    for (std::size_t i = 0; i + 2 < fill.indices.size(); i += 3) {
        auto const& a = fill.vertices[fill.indices[i]].position;
        auto const& b = fill.vertices[fill.indices[i + 1]].position;
        auto const& c = fill.vertices[fill.indices[i + 2]].position;
        area += 0.5 * ((static_cast<double>(b[0]) - a[0]) * (static_cast<double>(c[1]) - a[1]) -
                       (static_cast<double>(c[0]) - a[0]) * (static_cast<double>(b[1]) - a[1]));
    }
    return area;
}

TEST(SpawnZoneMesh, NoZonesNoFills) { EXPECT_TRUE(buildSpawnZoneFills(slopedMap()).empty()); }

TEST(SpawnZoneMesh, OneFillPerZoneCarryingItsTeam) {
    GameMap map = slopedMap();
    map.spawn_zones.push_back(circleZone(-4000.0, 0.0, 2000.0, /*team=*/1));
    map.spawn_zones.push_back(circleZone(4000.0, 0.0, 2000.0, /*team=*/2));
    map.spawn_zones.push_back(circleZone(0.0, 4000.0, 1500.0, /*team=*/0));  // unbound

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_EQ(fills.size(), 3u);
    EXPECT_EQ(fills[0].team_id, 1);
    EXPECT_EQ(fills[1].team_id, 2);
    EXPECT_EQ(fills[2].team_id, 0);
    for (SpawnZoneFill const& fill : fills) {
        EXPECT_FALSE(fill.vertices.empty());
        EXPECT_EQ(fill.indices.size() % 3, 0u);
    }
}

TEST(SpawnZoneMesh, DegenerateFootprintDrawsNothing) {
    GameMap map = slopedMap();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 0.0, /*team=*/1));  // zero radius
    // The tessellator still emits a (collapsed) loop for a zero-radius circle,
    // so the property that matters is that it covers no ground at all.
    for (SpawnZoneFill const& fill : buildSpawnZoneFills(map)) {
        EXPECT_NEAR(signedPlanArea(fill), 0.0, 1e-6);
    }
}

TEST(SpawnZoneMesh, CircleFillCoversTheFootprintArea) {
    GameMap map = slopedMap();
    constexpr double k_radius_mm = 3000.0;
    map.spawn_zones.push_back(circleZone(0.0, 1000.0, k_radius_mm, /*team=*/1));

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, /*arc_length_mm=*/200.0);
    ASSERT_EQ(fills.size(), 1u);
    // A fine tessellation of a disc is inscribed in it, so the filled area
    // approaches pi*r^2 from below; 1% is well inside that at this spacing.
    double const expected = k_pi * k_radius_mm * k_radius_mm;
    EXPECT_NEAR(signedPlanArea(fills[0]), expected, expected * 0.01);
}

TEST(SpawnZoneMesh, WindingIsCounterClockwiseSeenFromAbove) {
    GameMap map = slopedMap();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 2500.0, /*team=*/1));
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_EQ(fills.size(), 1u);
    // Every single triangle, not just the sum: one flipped triangle in a fan
    // would cancel out of a total but punch a hole through back-face culling.
    for (std::size_t i = 0; i + 2 < fills[0].indices.size(); i += 3) {
        SpawnZoneFill one;
        one.vertices = fills[0].vertices;
        one.indices = {fills[0].indices[i], fills[0].indices[i + 1], fills[0].indices[i + 2]};
        EXPECT_GT(signedPlanArea(one), 0.0);
    }
}

TEST(SpawnZoneMesh, EveryVertexSitsOnTheGroundPlusTheLift) {
    GameMap map = slopedMap();
    map.spawn_zones.push_back(circleZone(1000.0, -1000.0, 2500.0, /*team=*/2));
    constexpr double k_lift_mm = 150.0;

    std::vector<SpawnZoneFill> const fills =
        buildSpawnZoneFills(map, /*arc_length_mm=*/400.0, /*radial_rings=*/4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    for (TerrainVertex const& v : fills[0].vertices) {
        double const ground = toMillimetersF64(
            sampleGround(map, milliMetersF64(v.position[0]), milliMetersF64(v.position[1]))
                .height_mm);
        EXPECT_NEAR(static_cast<double>(v.position[2]), ground + k_lift_mm, 1.0);
    }
}

TEST(SpawnZoneMesh, InteriorVerticesFollowTheSlopeRatherThanOneFlatChord) {
    GameMap map = slopedMap();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 4000.0, /*team=*/1));
    std::vector<SpawnZoneFill> const fills =
        buildSpawnZoneFills(map, /*arc_length_mm=*/400.0, /*radial_rings=*/4, /*lift_mm=*/0.0);
    ASSERT_EQ(fills.size(), 1u);
    // Radial rings exist so the fill bends with the ground: on this plane the
    // ring between the centroid and the rim must sit strictly between them.
    float min_z = fills[0].vertices[0].position[2];
    float max_z = min_z;
    for (TerrainVertex const& v : fills[0].vertices) {
        min_z = std::min(min_z, v.position[2]);
        max_z = std::max(max_z, v.position[2]);
    }
    EXPECT_LT(min_z, fills[0].vertices[0].position[2]);  // centroid is not the lowest
    EXPECT_GT(max_z, fills[0].vertices[0].position[2]);  // nor the highest
    EXPECT_GT(fills[0].vertices.size(), fills[0].boundary_xy_mm.size());  // interior rings exist
}

TEST(SpawnZoneMesh, BoundaryIsTheFootprintsOwnClosedCurve) {
    GameMap map = slopedMap();
    constexpr double k_radius_mm = 3000.0;
    constexpr double k_cx_mm = -2000.0;
    constexpr double k_cy_mm = 1000.0;
    map.spawn_zones.push_back(circleZone(k_cx_mm, k_cy_mm, k_radius_mm, /*team=*/1));

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, /*arc_length_mm=*/200.0);
    ASSERT_EQ(fills.size(), 1u);
    std::vector<std::array<double, 2>> const& loop = fills[0].boundary_xy_mm;
    ASSERT_GE(loop.size(), 4u);
    EXPECT_EQ(loop.front(), loop.back());  // closed
    for (std::array<double, 2> const& p : loop) {
        EXPECT_NEAR(std::hypot(p[0] - k_cx_mm, p[1] - k_cy_mm), k_radius_mm, 1e-6);
        // The drawn edge is the curve the sim tests a spawn against, not a
        // second approximation of it.
        EXPECT_TRUE(pointInPlanShape(map, map.spawn_zones[0].footprint,
                                     k_cx_mm + (p[0] - k_cx_mm) * 0.99,
                                     k_cy_mm + (p[1] - k_cy_mm) * 0.99));
    }
}

TEST(SpawnZoneMesh, PolygonZoneKeepsItsAuthoredVertices) {
    GameMap map = slopedMap();
    map.region_points.push_back(RegionPoint{-2000.0, -2000.0});
    map.region_points.push_back(RegionPoint{2000.0, -2000.0});
    map.region_points.push_back(RegionPoint{2000.0, 2000.0});
    map.region_points.push_back(RegionPoint{-2000.0, 2000.0});
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 0;
    zone.footprint.point_count = 4;
    zone.team_id = 3;
    map.spawn_zones.push_back(zone);

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_EQ(fills.size(), 1u);
    // A polygon is emitted verbatim (no resampling of straight edges), so the
    // outline is exactly the four authored corners plus the closing repeat.
    ASSERT_EQ(fills[0].boundary_xy_mm.size(), 5u);
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_DOUBLE_EQ(fills[0].boundary_xy_mm[i][0], map.region_points[i].x_mm);
        EXPECT_DOUBLE_EQ(fills[0].boundary_xy_mm[i][1], map.region_points[i].y_mm);
    }
    EXPECT_NEAR(signedPlanArea(fills[0]), 4000.0 * 4000.0, 1.0);
}

// Undulating layer 0: every cell has its own slope and diagonal, so a resampled outline would gain
// vertices at lattice and diagonal crossings.
GameMap undulatingMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_grid, k_grid, k_cell_mm);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_grid, k_grid, k_cell_mm, [](double x, double y) {
            return 400.0 * std::sin(x / 2300.0) + 300.0 * std::cos(y / 1700.0);
        }));
    buildRegionIndex(&map);
    return map;
}

TEST(SpawnZoneMesh, PolygonZoneOnUndulatingTerrainKeepsItsAuthoredVertices) {
    GameMap map = undulatingMap();
    std::vector<RegionPoint> const pts = {
        {-5300.0, -4700.0}, {5100.0, -3900.0}, {4700.0, 5200.0}, {-4100.0, 4300.0}};
    map.region_points = pts;
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 0;
    zone.footprint.point_count = static_cast<std::uint32_t>(pts.size());
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_EQ(fills.size(), 1u);
    std::vector<std::array<double, 2>> const& loop = fills[0].boundary_xy_mm;
    ASSERT_EQ(loop.size(), pts.size() + 1);
    EXPECT_EQ(loop.front(), loop.back());
    for (std::size_t i = 0; i < pts.size(); ++i) {
        EXPECT_DOUBLE_EQ(loop[i][0], pts[i].x_mm) << i;
        EXPECT_DOUBLE_EQ(loop[i][1], pts[i].y_mm) << i;
    }
}

TEST(SpawnZoneMesh, CircleZoneOnUndulatingTerrainHasEveryBoundaryPointOnTheCircle) {
    GameMap map = undulatingMap();
    constexpr double k_radius_mm = 4100.0;
    constexpr double k_cx_mm = 700.0;
    constexpr double k_cy_mm = -300.0;
    map.spawn_zones.push_back(circleZone(k_cx_mm, k_cy_mm, k_radius_mm, /*team=*/2));

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, /*arc_length_mm=*/300.0);
    ASSERT_EQ(fills.size(), 1u);
    std::vector<std::array<double, 2>> const& loop = fills[0].boundary_xy_mm;
    ASSERT_GE(loop.size(), 4u);
    for (std::array<double, 2> const& p : loop) {
        EXPECT_NEAR(std::hypot(p[0] - k_cx_mm, p[1] - k_cy_mm), k_radius_mm, 1e-6)
            << p[0] << "," << p[1];
    }
}

TEST(SpawnZoneMesh, WallZoneFillsItsCapsuleFootprint) {
    GameMap map = slopedMap();
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_wall;
    zone.footprint.ax_mm = -3000.0;
    zone.footprint.ay_mm = 0.0;
    zone.footprint.bx_mm = 3000.0;
    zone.footprint.by_mm = 0.0;
    zone.footprint.half_width_mm = 1000.0;
    zone.team_id = 4;
    map.spawn_zones.push_back(zone);

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, /*arc_length_mm=*/100.0);
    ASSERT_EQ(fills.size(), 1u);
    // A 2D capsule: the straight body plus the two half-circle caps.
    double const expected = 6000.0 * 2000.0 + k_pi * 1000.0 * 1000.0;
    EXPECT_NEAR(signedPlanArea(fills[0]), expected, expected * 0.01);
}

// A spawn zone linked to a GameMap::zone colours by that zone's (effective) owner rather than its
// own team_id when the latter is 0.
TEST(SpawnZoneMesh, LinkedFillColoursByItsZonesOwner) {
    GameMap map = slopedMap();

    MapZone zone;
    zone.footprint.shape = RegionShape::k_circle;
    zone.footprint.center_x_mm = 0.0;
    zone.footprint.center_y_mm = 0.0;
    zone.footprint.radius_mm = 5000.0;
    zone.owner_team = 3;
    zone.name = "z";
    map.zones.push_back(zone);

    SpawnZone linked = circleZone(0.0, 0.0, 2000.0, /*team=*/0);
    linked.zone_index = 0;
    map.spawn_zones.push_back(linked);

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_EQ(fills.size(), 1u);
    EXPECT_EQ(fills[0].team_id, map.zones[0].owner_team);
}

}  // namespace
}  // namespace unbound::render3d
