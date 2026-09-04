#include "src/unbound/world/jet_clearance.hpp"

#include <gtest/gtest.h>

#include <numbers>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/structure_primitive.hpp"

// clearanceAlong's contract (PLAN-jetpack-blast, Phase A): march from start_mm along a unit
// direction, probe_mm then in step_mm strides out to range_mm, and report the first sample (map
// terrain, a region, or a structure) that reads solid. Terrain/region cases use the shared
// world-doctrine fixtures (testing/map_fixtures.hpp); structure cases build their own tiny map.
namespace unbound {
namespace {

// A single flat layer at z=0 over a wide extent -- ground solid at and below z=0, open air
// above. Matches the flat-map convention other packages' tests use (e.g.
// physics_world_test.cc's makeFlatTestMap).
GameMap flatGroundMap() {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {0.0f, 0.0f, 0.0f, 0.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    return map;
}

// Flat terrain far below (z=-100'000mm) so it never intervenes, plus one StructurePrimitive --
// for isolating a structure hit from the terrain solidIntervals path.
GameMap mapWithStructure(StructurePrimitive const& structure) {
    GameMap map;
    map.width_m = 100.0;
    map.depth_m = 100.0;
    map.cell_size_m = 50.0;
    MapLayer layer;
    layer.grid_width = 2;
    layer.grid_height = 2;
    layer.heights_m = {-100'000.0f, -100'000.0f, -100'000.0f, -100'000.0f};
    layer.normals_xyz_m = {0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1};
    map.layers.push_back(layer);
    map.structures.push_back(structure);
    return map;
}

StructurePrimitive boxAt(double cx, double cy, double cz, double hx, double hy, double hz) {
    StructurePrimitive s;
    s.kind = StructureKind::k_box;
    s.center_x_mm = cx;
    s.center_y_mm = cy;
    s.center_z_mm = cz;
    s.half_x_mm = hx;
    s.half_y_mm = hy;
    s.half_z_mm = hz;
    return s;
}

}  // namespace

TEST(ClearanceAlongTest, StraightDownFromAboveFlatTerrainHitsAtTheGroundDistance) {
    GameMap const map = flatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);  // k=4, 4*250mm
}

TEST(ClearanceAlongTest, StartingJustAboveTheGroundHitsOnTheProbeSample) {
    GameMap const map = flatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 20}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 0.0);
}

TEST(ClearanceAlongTest, CastingUpAwayFromTerrainNeverHits) {
    GameMap const map = flatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, 1}, 3000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

TEST(ClearanceAlongTest, FloorBeyondTheRangeIsNeverSampled) {
    GameMap const map = flatGroundMap();
    // The ground is 3200mm below the start; the cast only reaches 3000mm (12 * 250mm).
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 3200}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

TEST(ClearanceAlongTest, ZeroProbeStartingExactlyOnTheSurfaceHitsAtZero) {
    GameMap const map = flatGroundMap();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 0}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 0.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 0.0);
}

TEST(ClearanceAlongTest, HorizontalCastHitsABoxStructurePastItsNearFace) {
    // Near face of the box at x=600mm from the start; first sample beyond it is k=3 (750mm).
    GameMap const map = mapWithStructure(boxAt(1000, 0, 1000, 400, 1000, 1000));
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{1, 0, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 750.0);
}

TEST(ClearanceAlongTest, HorizontalCastHitsAWedgeStructure) {
    // Centred at the origin, half_x == half_z: at local x=+half_x (the tall edge) the ramp
    // condition (local_z <= local_x*hz/hx) is satisfied for every local_z in [-half_z, half_z],
    // i.e. that whole edge is a full box cross-section -- so a cast along y fixed at world
    // x=+half_x, z=0 sees exactly the same near/far face behaviour as a plain box in y.
    StructurePrimitive wedge;
    wedge.kind = StructureKind::k_wedge;
    wedge.half_x_mm = 1000.0;
    wedge.half_y_mm = 1000.0;
    wedge.half_z_mm = 300.0;
    GameMap const map = mapWithStructure(wedge);
    // Near face at y=-1000mm, 600mm from the start; first sample past it is k=3 (750mm).
    ClearanceHit const hit = clearanceAlong(map, Vec3<double>{1000, -1600, 0},
                                            Vec3<double>{0, 1, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 750.0);
}

TEST(ClearanceAlongTest, VerticalCastHitsAPipeStructure) {
    StructurePrimitive pipe;
    pipe.kind = StructureKind::k_arc;
    pipe.center_z_mm = 1000.0;  // axis at (0,0,1000)
    pipe.radius_mm = 1000.0;
    pipe.sweep_rad = std::numbers::pi / 2.0;
    pipe.length_mm = 4000.0;
    pipe.thickness_mm = 300.0;
    pipe.arc_concave = true;
    GameMap const map = mapWithStructure(pipe);
    // Starting exactly on the axis (the bore centre): straight down (angle 0, within the sweep)
    // reaches the inner (ride) shell after travelling exactly radius_mm.
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, -1}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);
}

// A solid region (halfHeightDivider's dividing wall, z in [0, 2500], |y| <= 200mm) hit by a
// horizontal cast crossing from outside its band into it.
TEST(ClearanceAlongTest, HitsASolidRegion) {
    GameMap const map = halfHeightDivider();
    ClearanceHit const hit = clearanceAlong(map, Vec3<double>{0, -1000, 1000},
                                            Vec3<double>{0, 1, 0}, 3000.0, 250.0, 20.0);
    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(hit.distance_mm, 1000.0);
}

// flatSlabWithShaft's void shaft carves the roof slab out entirely at its centre column: a cast
// straight up through it, from below the slab to well above where the slab would have been,
// never finds a solid sample.
TEST(ClearanceAlongTest, ACarvedRegionColumnReadsAsAir) {
    GameMap const map = flatSlabWithShaft();
    ClearanceHit const hit =
        clearanceAlong(map, Vec3<double>{0, 0, 1000}, Vec3<double>{0, 0, 1}, 6000.0, 250.0, 20.0);
    EXPECT_FALSE(hit.hit);
}

}  // namespace unbound

// clang-tidy k_k_ doubling repro probe (temporary, reverted after diagnosis).
