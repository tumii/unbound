/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spawn_zone_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_terrain.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/structure/structure_primitive.hpp"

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

// --- the spawn surface -------------------------------------------------------

constexpr double k_lift_mm = 1000.0;

double spawnSurfaceAt(GameMap const& map, TerrainVertex const& v) {
    return toMillimetersF64(
        spawnSurfaceHeight(map, milliMetersF64(v.position[0]), milliMetersF64(v.position[1])));
}

GroundSample groundAt(GameMap const& map, TerrainVertex const& v) {
    return sampleGround(map, milliMetersF64(v.position[0]), milliMetersF64(v.position[1]));
}

// Whether the vertex height is the spawn surface plus `lift_mm` at its plan point. Vertex
// coordinates are the exact double plan point rounded to float, and the header warns that a
// re-query at the stored float point can differ near a zone rim or a structure edge. So a vertex
// also passes when the relation holds within 0.05 mm (a few float ulps at 270 m) of it.
bool onSpawnSurface(GameMap const& map, TerrainVertex const& v, double lift_mm) {
    double const z = static_cast<double>(v.position[2]);
    for (double const dx : {0.0, -0.05, 0.05}) {
        for (double const dy : {0.0, -0.05, 0.05}) {
            double const s = toMillimetersF64(spawnSurfaceHeight(
                map, milliMetersF64(v.position[0] + dx), milliMetersF64(v.position[1] + dy)));
            if (std::abs(z - (s + lift_mm)) <= 1.0) return true;
        }
    }
    return false;
}

void expectEveryVertexOnTheSpawnSurface(GameMap const& map, std::vector<SpawnZoneFill> const& fills,
                                        double lift_mm, char const* what) {
    for (SpawnZoneFill const& fill : fills) {
        for (TerrainVertex const& v : fill.vertices) {
            EXPECT_TRUE(onSpawnSurface(map, v, lift_mm))
                << what << " zone " << fill.zone_index << " at " << v.position[0] << ","
                << v.position[1] << " z " << v.position[2] << " spawn surface "
                << spawnSurfaceAt(map, v) << " + lift " << lift_mm;
        }
    }
}

void expectNormal(TerrainVertex const& v, double nx, double ny, double nz) {
    EXPECT_NEAR(v.normal[0], nx, 1e-4) << v.position[0] << "," << v.position[1];
    EXPECT_NEAR(v.normal[1], ny, 1e-4) << v.position[0] << "," << v.position[1];
    EXPECT_NEAR(v.normal[2], nz, 1e-4) << v.position[0] << "," << v.position[1];
}

// Layer 0 flat at z = 0 but baked with a tilted normal, so "sampleGround's normal" and (0, 0, 1)
// are distinguishable.
constexpr double k_tilt = 0.3;

GameMap flatGroundWithTiltedNormal() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_grid, k_grid, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_grid, k_grid, k_cell_mm, k_tilt, 0.0, [](double, double) { return 0.0; }));
    buildRegionIndex(&map);
    return map;
}

StructurePrimitive boxAt(double cx_mm, double cy_mm, double half_mm, double top_mm,
                         double half_z_mm) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = cx_mm;
    box.center_y_mm = cy_mm;
    box.half_x_mm = half_mm;
    box.half_y_mm = half_mm;
    box.half_z_mm = half_z_mm;
    box.center_z_mm = top_mm - half_z_mm;
    return box;
}

TEST(SpawnZoneMesh, FillOverPlainGroundTakesTheGroundNormal) {
    GameMap map = flatGroundWithTiltedNormal();
    map.spawn_zones.push_back(circleZone(-1000.0, 2000.0, 2500.0, /*team=*/1));
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "plain");
    for (TerrainVertex const& v : fills[0].vertices) {
        GroundSample const g = groundAt(map, v);
        expectNormal(v, g.normal_x, g.normal_y, g.normal_z);
        EXPECT_LT(v.normal[2], 0.999f);  // really the tilted baked normal
    }
}

// Spawn layer 2 open on top of the rock between layers 1 and 2, baked with a normal tilted along
// y, over a layer 0 tilted along x: the two normals and (0, 0, 1) are all distinguishable.
GameMap upperSpawnLayerWithTiltedNormal() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_grid, k_grid, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_grid, k_grid, k_cell_mm, k_tilt, 0.0, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_grid, k_grid, k_cell_mm,
                                                         [](double, double) { return 3000.0; }));
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_grid, k_grid, k_cell_mm, 0.0, k_tilt, [](double, double) { return 4000.0; }));
    map.spawn_layer = 2;
    buildRegionIndex(&map);
    return map;
}

TEST(SpawnZoneMesh, FillOnAnUpperSpawnLayerTakesThatLayersNormal) {
    GameMap map = upperSpawnLayerWithTiltedNormal();
    map.spawn_zones.push_back(circleZone(-1000.0, 2000.0, 2500.0, /*team=*/1));
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "spawn layer 2");
    double const len = std::sqrt(1.0 + (k_tilt * k_tilt));
    for (TerrainVertex const& v : fills[0].vertices) {
        EXPECT_NEAR(static_cast<double>(v.position[2]), 4000.0 + k_lift_mm, 1.0);
        expectNormal(v, 0.0, -k_tilt / len, 1.0 / len);
    }
}

// Layer 0 buried: a solid region fills floor..ceiling, so the column is solid up to the slab top.
GameMap buriedLayerZeroUnderASlab() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_grid, k_grid, k_cell_mm);
    map.layers.push_back(map_fixtures_detail::buildTiltedLayer(
        k_grid, k_grid, k_cell_mm, k_tilt, 0.0, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_grid, k_grid, k_cell_mm,
                                                         [](double, double) { return 3000.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(k_grid, k_grid, k_cell_mm,
                                                         [](double, double) { return 4000.0; }));
    Region fill;
    fill.shape = RegionShape::k_circle;
    fill.sign = RegionSign::k_solid;
    fill.extent = RegionExtent::k_layer_gap;
    fill.base_layer = 0;
    fill.radius_mm = 5000.0;
    map.regions.push_back(fill);
    buildRegionIndex(&map);
    return map;
}

TEST(SpawnZoneMesh, FillOnASlabOverBuriedLayerZeroSitsOnTheSlabFacingUp) {
    GameMap map = buriedLayerZeroUnderASlab();
    map.spawn_zones.push_back(circleZone(0.0, 0.0, 2500.0, /*team=*/1));
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "buried");
    for (TerrainVertex const& v : fills[0].vertices) {
        // Above layer 0, so the climbed-ground rule gives straight up.
        EXPECT_GT(static_cast<double>(v.position[2]),
                  toMillimetersF64(groundAt(map, v).height_mm) + k_lift_mm + 1.0);
        expectNormal(v, 0.0, 0.0, 1.0);
    }
}

TEST(SpawnZoneMesh, FillUnderACeilingSitsOnTheFloorNotTheRoof) {
    GameMap map = flatSlabWithShaft();  // floor 0, slab [3000, 4000] outside the shaft
    map.spawn_zones.push_back(circleZone(5000.0, 5000.0, 1500.0, /*team=*/2));
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "ubd_cave");
    for (TerrainVertex const& v : fills[0].vertices) {
        EXPECT_LT(static_cast<double>(v.position[2]), 3000.0);
        GroundSample const g = groundAt(map, v);
        expectNormal(v, g.normal_x, g.normal_y, g.normal_z);
    }
}

TEST(SpawnZoneMesh, FillOverABoxStructureClimbsOnlyInsideItsTop) {
    GameMap map = flatGroundWithTiltedNormal();
    constexpr double k_top_mm = 1500.0;
    map.structures.push_back(boxAt(0.0, 0.0, 1050.0, k_top_mm, 750.0));
    map.spawn_zones.push_back(circleZone(500.0, 0.0, 3000.0, /*team=*/1));  // inside and outside
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 300.0, 6, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "box");
    int on_top = 0;
    int on_ground = 0;
    for (TerrainVertex const& v : fills[0].vertices) {
        GroundSample const g = groundAt(map, v);
        if (std::abs(v.position[2] - (k_top_mm + k_lift_mm)) < 1.0) {
            ++on_top;
            expectNormal(v, 0.0, 0.0, 1.0);
        } else {
            ++on_ground;
            EXPECT_NEAR(v.position[2], toMillimetersF64(g.height_mm) + k_lift_mm, 1.0);
            expectNormal(v, g.normal_x, g.normal_y, g.normal_z);
        }
    }
    EXPECT_GT(on_top, 0);
    EXPECT_GT(on_ground, 0);
}

TEST(SpawnZoneMesh, ZoneZSpanSelectsTheLowerCandidateUnderABox) {
    GameMap map = flatGroundWithTiltedNormal();
    constexpr double k_top_mm = 1500.0;
    map.structures.push_back(boxAt(0.0, 0.0, 1000.0, k_top_mm, 750.0));
    SpawnZone zone = circleZone(0.0, 0.0, 1500.0, /*team=*/1);  // rim off the box, centre on it
    zone.z_span = ZSpanMm{-100.0, 100.0};                       // admits the ground only
    map.spawn_zones.push_back(zone);
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "z_span");
    for (TerrainVertex const& v : fills[0].vertices) {
        EXPECT_LT(static_cast<double>(v.position[2]), k_top_mm);
    }
}

// The 1 mm tolerance of the normal rule, from both sides: a thin box whose top is 0.5 mm or
// 1.5 mm above the flat layer 0.
TEST(SpawnZoneMesh, NormalFollowsTheGroundOnlyWithinOneMillimetreOfIt) {
    for (double const above_mm : {0.5, 1.5}) {
        GameMap map = flatGroundWithTiltedNormal();
        map.structures.push_back(boxAt(0.0, 0.0, 4000.0, above_mm, above_mm / 2.0));
        map.spawn_zones.push_back(circleZone(0.0, 0.0, 2000.0, /*team=*/1));  // wholly on the box
        std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
        ASSERT_EQ(fills.size(), 1u);
        expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "thin box");
        for (TerrainVertex const& v : fills[0].vertices) {
            if (above_mm < 1.0) {
                GroundSample const g = groundAt(map, v);
                expectNormal(v, g.normal_x, g.normal_y, g.normal_z);
            } else {
                expectNormal(v, 0.0, 0.0, 1.0);
            }
        }
    }
}

// The stored position is the exact plan point rounded to float: authored polygon corners that no
// float represents come back as their float rounding, on a map far from the origin's precision.
TEST(SpawnZoneMesh, StoredPlanPositionIsTheExactPointRoundedToFloat) {
    GameMap map = slopedMap();
    std::vector<RegionPoint> const pts = {
        {-3000.1, -2999.7}, {3000.3, -3000.1}, {2999.9, 3000.7}, {-3000.7, 2999.3}};
    map.region_points = pts;
    SpawnZone zone;
    zone.footprint.shape = RegionShape::k_polygon;
    zone.footprint.first_point = 0;
    zone.footprint.point_count = 4;
    zone.team_id = 1;
    map.spawn_zones.push_back(zone);
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map, 400.0, 4, k_lift_mm);
    ASSERT_EQ(fills.size(), 1u);
    for (RegionPoint const& p : pts) {
        bool found = false;
        for (TerrainVertex const& v : fills[0].vertices) {
            if (v.position[0] == static_cast<float>(p.x_mm) &&
                v.position[1] == static_cast<float>(p.y_mm)) {
                found = true;
                // Height from the exact double point, then rounded to float.
                double const s = toMillimetersF64(
                    spawnSurfaceHeight(map, milliMetersF64(p.x_mm), milliMetersF64(p.y_mm)));
                EXPECT_EQ(v.position[2], static_cast<float>(s + k_lift_mm));
            }
        }
        EXPECT_TRUE(found) << p.x_mm << "," << p.y_mm;
    }
}

std::vector<char const*> const k_shipped_maps = {
    "ubd_cave",       "ubdev_cave_stress", "ubdev_rolling_hills",   "ubdev_testbed",
    "ubd_tutorial",   "ubd_drop",          "ubdev_pipe_park",       "ubd_skatepark",
    "ubd_stalactite", "ubd_slice_valley",  "katabatic_t2",          "dangerous_crossing_t2",
    "raindance_t2",   "t2_riverdance",     "raindance_t1",          "dangerous_crossing_t1",
    "katabatic_ta",   "raindance_ta",      "dangerous_crossing_ta", "arx_novena_ta",
    "ta_drydock",     "ubd_rabbit_hole",   "ubd_stalactite_s"};

TEST(SpawnZoneMesh, EveryFillVertexOfEveryShippedMapSitsOnTheSpawnSurface) {
    for (char const* name : k_shipped_maps) {
        GameMap const map = loadMap(std::string("maps/") + name + ".map.ubd");
        std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
        expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, name);
        for (SpawnZoneFill const& fill : fills) {
            for (TerrainVertex const& v : fill.vertices) {
                GroundSample const g = groundAt(map, v);
                // The vertex's own surface (checked above), not a re-query at the float point.
                double const above =
                    static_cast<double>(v.position[2]) - k_lift_mm - toMillimetersF64(g.height_mm);
                // Float plan positions: skip the band where the 1 mm rule could flip.
                if (std::abs(above) < 0.9) {
                    expectNormal(v, g.normal_x, g.normal_y, g.normal_z);
                } else if (std::abs(above) > 1.1) {
                    expectNormal(v, 0.0, 0.0, 1.0);
                }
            }
        }
    }
}

// Smoke: the skatepark, whose layer 0 is buried under every zone.
TEST(SpawnZoneShown, ATeamViewerSeesItsOwnZones) { EXPECT_TRUE(spawnZoneShown(1, 1)); }

TEST(SpawnZoneShown, ATeamViewerDoesNotSeeAnotherTeamsZones) { EXPECT_FALSE(spawnZoneShown(2, 1)); }

TEST(SpawnZoneShown, ATeamViewerSeesUnboundZones) { EXPECT_TRUE(spawnZoneShown(0, 1)); }

TEST(SpawnZoneShown, ViewerZeroSeesEveryOpenZone) {
    EXPECT_TRUE(spawnZoneShown(0, 0));
    EXPECT_TRUE(spawnZoneShown(1, 0));
    EXPECT_TRUE(spawnZoneShown(2, 0));
}

TEST(SpawnZoneShown, AClosedZoneIsHiddenFromEveryPlayer) {
    EXPECT_FALSE(spawnZoneShown(k_zone_closed, 0));
    EXPECT_FALSE(spawnZoneShown(k_zone_closed, 1));
}

TEST(SpawnZoneShown, ASpectatorSeesEveryZoneClosedOnesIncluded) {
    EXPECT_TRUE(spawnZoneShown(k_zone_closed, k_spectator_team));
    EXPECT_TRUE(spawnZoneShown(2, k_spectator_team));
    EXPECT_TRUE(spawnZoneShown(0, k_spectator_team));
}

TEST(SpawnZoneShown, FourTeamsEachViewerSeesOnlyItsOwnTeamsZones) {
    EXPECT_FALSE(spawnZoneShown(4, 3));
    EXPECT_TRUE(spawnZoneShown(3, 3));
}

// The neutral side base: everyone sees it, a numbered viewer without being served by it.
TEST(SpawnZoneShown, EveryViewerSeesAnUnownedFlagZone) {
    for (std::uint8_t const viewer :
         {std::uint8_t{0}, std::uint8_t{1}, std::uint8_t{4}, k_spectator_team}) {
        EXPECT_TRUE(spawnZoneShown(k_zone_neutral, viewer)) << int{viewer};
    }
    EXPECT_FALSE(zoneTeamServes(k_zone_neutral, 1));
    EXPECT_FALSE(zoneTeamServes(k_zone_neutral, 4));
}

// Every zone value but k_zone_neutral, which is shown without serving.
TEST(SpawnZoneShown, EqualsZoneTeamServesForEveryNonSpectatorViewer) {
    for (int viewer = 0; viewer < 255; ++viewer) {
        for (int zone = 0; zone < 256; ++zone) {
            auto const v = static_cast<std::uint8_t>(viewer);
            auto const z = static_cast<std::uint8_t>(zone);
            if (z == k_zone_neutral) continue;
            ASSERT_EQ(spawnZoneShown(z, v), zoneTeamServes(z, v)) << zone << " " << viewer;
        }
    }
}

TEST(SpawnZoneShown, IsUsableAtCompileTime) {
    static_assert(spawnZoneShown(1, 1));
    static_assert(!spawnZoneShown(2, 1));
}

// A palette whose every team slot, MERC's included, has its own hued effect colour.
ColorPalette recolouredPalette() {
    ColorPalette palette;
    for (std::size_t t = 0; t < palette.teams.size(); ++t) {
        palette.teams[t].effect = Color{static_cast<std::uint8_t>(200 + t), 10, 20, 255};
    }
    return palette;
}

TEST(SpawnZoneEffect, AnUnownedFlagZoneTakesTheNeutralColourUnderAnyPalette) {
    EXPECT_EQ(spawnZoneEffect(ColorPalette{}, k_zone_neutral), k_neutral_zone_effect);
    EXPECT_EQ(spawnZoneEffect(recolouredPalette(), k_zone_neutral), k_neutral_zone_effect);
}

TEST(SpawnZoneEffect, TheNeutralColourIsHueless) {
    EXPECT_EQ(k_neutral_zone_effect.r, k_neutral_zone_effect.g);
    EXPECT_EQ(k_neutral_zone_effect.g, k_neutral_zone_effect.b);
}

// Unbound (0) and closed zones included.
TEST(SpawnZoneEffect, EveryOtherZoneTakesItsTeamsEffectColour) {
    for (ColorPalette const& palette : {ColorPalette{}, recolouredPalette()}) {
        for (int zone = 0; zone < 256; ++zone) {
            auto const z = static_cast<std::uint8_t>(zone);
            if (z == k_zone_neutral) continue;
            EXPECT_EQ(spawnZoneEffect(palette, z), paletteTeam(palette, z).effect) << zone;
        }
        EXPECT_EQ(spawnZoneEffect(palette, 0), palette.teams[0].effect);
        EXPECT_EQ(spawnZoneEffect(palette, k_zone_closed), palette.teams[0].effect);
    }
}

TEST(SpawnZoneMeshSmoke, SkateparkFillsSitOnTheSpawnSurfaceNotOnBuriedLayerZero) {
    GameMap const map = loadMap("maps/ubd_skatepark.map.ubd");
    OverviewTerrain const overview =
        buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells);
    EXPECT_FALSE(std::all_of(overview.shade.begin(), overview.shade.end(),
                             [&](std::uint8_t s) { return s == overview.shade.front(); }));

    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    ASSERT_FALSE(fills.empty());
    expectEveryVertexOnTheSpawnSurface(map, fills, k_lift_mm, "ubd_skatepark");
    for (SpawnZoneFill const& fill : fills) {
        for (TerrainVertex const& v : fill.vertices) {
            EXPECT_GT(std::abs(static_cast<double>(v.position[2]) -
                               (toMillimetersF64(groundAt(map, v).height_mm) + k_lift_mm)),
                      1.0)
                << "zone " << fill.zone_index << " at " << v.position[0] << "," << v.position[1];
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
