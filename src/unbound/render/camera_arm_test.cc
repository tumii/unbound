/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/camera_arm.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/structure_grid.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound::render3d {
namespace {

// A single flat layer at `height_m`, matching heightfield_pick_test.cc's
// fixture convention (a self-built GameMap, not testing/map_fixtures, for the
// simple flat-ground cases).
GameMap makeFlatMap(double width_m, double depth_m, double cell_size_m, double height_m) {
    GameMap map;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;

    MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(width_m / cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(depth_m / cell_size_m) + 1;
    layer.heights_m.assign(static_cast<std::size_t>(layer.grid_width) * layer.grid_height,
                           static_cast<float>(height_m));
    layer.normals_xyz_m.assign(layer.heights_m.size() * 3, 0.0f);
    for (std::size_t i = 0; i < layer.heights_m.size(); ++i) layer.normals_xyz_m[i * 3 + 2] = 1.0f;
    map.layers.push_back(std::move(layer));
    return map;
}

// The plane z_mm = x_mm (height_m(x_m) = x_m), matching heightfield_pick_
// test.cc's makePlaneZEqualsXMap: bilinear interpolation reproduces a linear
// height field exactly, so the ground-crossing x for any camera height is
// exact hand-computable math, not an artifact of the grid's cell size.
GameMap makeSlopeMap() {
    GameMap map;
    double const width_m = 200.0;
    double const depth_m = 200.0;
    double const cell_size_m = 2.0;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;

    MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(width_m / cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(depth_m / cell_size_m) + 1;
    layer.heights_m.resize(static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    layer.normals_xyz_m.assign(layer.heights_m.size() * 3, 0.0f);
    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
            double const x = -width_m / 2.0 + ix * cell_size_m;
            std::size_t const idx = static_cast<std::size_t>(iy) * layer.grid_width + ix;
            layer.heights_m[idx] = static_cast<float>(x);
            layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(std::move(layer));
    return map;
}

// A flat floor with a ridge that rises above `ridge_height_m` for |x_m| <
// half_width_m, everywhere else flat at 0 -- a "hill spanning the whole arm"
// fixture (used where the exact crossing point does not matter).
GameMap makeRidgeMap(double ridge_height_m, double ridge_half_width_m) {
    GameMap map;
    double const width_m = 200.0;
    double const depth_m = 200.0;
    double const cell_size_m = 2.0;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;

    MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(width_m / cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(depth_m / cell_size_m) + 1;
    layer.heights_m.resize(static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    layer.normals_xyz_m.assign(layer.heights_m.size() * 3, 0.0f);
    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
            double const x = -width_m / 2.0 + ix * cell_size_m;
            std::size_t const idx = static_cast<std::size_t>(iy) * layer.grid_width + ix;
            layer.heights_m[idx] =
                static_cast<float>(std::abs(x) < ridge_half_width_m ? ridge_height_m : 0.0);
            layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(std::move(layer));
    return map;
}

constexpr double k_min_distance_mm = 1'000.0;
constexpr double k_clearance_mm = 250.0;
constexpr double k_step_mm = 250.0;

TEST(CameraArm, ClearPathReturnsTheFullyExtendedPosition) {
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 0.0);  // flat ground at z = 0
    Vec3 const pivot{0.0, 0.0, 5'000.0};                      // above the ground, no obstruction
    Vec3 const desired{10'000.0, 0.0, 5'000.0};               // 10 m out, same height

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_FALSE(result.clamped);
    EXPECT_NEAR(result.position.x, desired.x, 1e-6);
    EXPECT_NEAR(result.position.y, desired.y, 1e-6);
    EXPECT_NEAR(result.position.z, desired.z, 1e-6);
}

TEST(CameraArm, SlopeBetweenPivotAndDesiredShortensTheArm) {
    // Ground rises through the arm's fixed height (z = 5000 mm) at x = 5000 mm
    // (plane z_mm = x_mm); the arm would otherwise dolly straight through the
    // rising ground to the far side.
    GameMap const map = makeSlopeMap();
    Vec3 const pivot{-10'000.0, 0.0, 5'000.0};
    Vec3 const desired{10'000.0, 0.0, 5'000.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_TRUE(result.clamped);
    // Stops on the low (pivot) side of the crossing, not the far side.
    EXPECT_LT(result.position.x, 5'000.0);
    // Not collapsed all the way back to the pivot either -- the crossing is
    // well past the minimum-distance floor.
    double const distance_from_pivot = std::abs(result.position.x - pivot.x);
    EXPECT_GT(distance_from_pivot, k_min_distance_mm);
}

TEST(CameraArm, StoppingPointKeepsAtLeastTheClearanceMargin) {
    // Ground height_mm(x) = x_mm, so "blocked" (z < ground + clearance) starts
    // exactly at x = z - clearance = 5000 - 250 = 4750 mm -- hand-computable
    // because the plane is bilinear-exact, unlike a stepped/ridge grid.
    GameMap const map = makeSlopeMap();
    Vec3 const pivot{-10'000.0, 0.0, 5'000.0};
    Vec3 const desired{10'000.0, 0.0, 5'000.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    ASSERT_TRUE(result.clamped);
    // Refined by bisection (k_camera_arm_refine_iterations), so this is tight
    // regardless of the coarse marching step.
    EXPECT_NEAR(result.position.x, 4'750.0, 1.0);
    EXPECT_LE(result.position.x, 4'750.0 + 1e-3);
}

TEST(CameraArm, DesiredPositionBuriedInTheHillPullsBackToo) {
    // Ridge spans the whole segment (half-width covers both pivot and
    // desired), so the desired endpoint itself sits inside solid rock --
    // exercises the "embedded at the far end" path, not just a hill in the
    // middle.
    GameMap const map = makeRidgeMap(8.0, 50.0);
    Vec3 const pivot{-1'000.0, 0.0, 5'000.0};
    Vec3 const desired{1'000.0, 0.0, 5'000.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_TRUE(result.clamped);
    // Every point on this segment is under the ridge, so the arm collapses to
    // its minimum-distance floor.
    double const distance_from_pivot = std::abs(result.position.x - pivot.x);
    EXPECT_NEAR(distance_from_pivot, k_min_distance_mm, 1e-6);
}

TEST(CameraArm, NeverShortensPastTheMinimumDistance) {
    // A pivot embedded in rock from the start (degenerate: should not happen
    // in play, but must not collapse to the pivot itself or invert).
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 10'000.0);  // ground way above the pivot
    Vec3 const pivot{0.0, 0.0, 0.0};
    Vec3 const desired{5'000.0, 0.0, 0.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_TRUE(result.clamped);
    double const distance_from_pivot = std::abs(result.position.x - pivot.x);
    EXPECT_NEAR(distance_from_pivot, k_min_distance_mm, 1e-6);
}

TEST(CameraArm, ZeroLengthArmReturnsThePivotUnclamped) {
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const pivot{1'000.0, 2'000.0, 5'000.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, pivot, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_FALSE(result.clamped);
    EXPECT_NEAR(result.position.x, pivot.x, 1e-6);
    EXPECT_NEAR(result.position.y, pivot.y, 1e-6);
    EXPECT_NEAR(result.position.z, pivot.z, 1e-6);
}

// --- Volume-aware vs layer-0: the cave-ceiling case ------------------------
// This is the case that would silently pass a naive heightfield_pick-style
// probe (layer 0 only, per that library's own header): a cavern's ceiling is
// layer 1+ and a region-void shaft, not layer 0, so a layer-0-only raycast
// never sees it. flatSlabWithShaft (testing/map_fixtures.hpp) is exactly this
// shape -- floor at z=0, a slab roof at z=3000..4000mm with a round shaft
// punched through at the origin.

TEST(CameraArm, MarchingOutOfTheShaftIntoTheRoofSlabClampsTheArm) {
    GameMap const map =
        flatSlabWithShaft();  // floor z=0, roof z=3000..4000mm, shaft r=3000mm at origin
    // Pivot inside the shaft's radius (open the whole way up): clear. Desired
    // is outside the shaft, under the solid roof slab at the same height --
    // both points sit at z=3500mm, WELL ABOVE layer 0's flat floor at z=0, so
    // a layer-0-only probe (heightfield_pick's intersectRayWithHeightfield)
    // would call this whole segment clear; the roof slab that actually blocks
    // it is layer 1 plus the shaft region, invisible to that probe.
    Vec3 const pivot{-1'000.0, 0.0, 3'500.0};
    Vec3 const desired{5'000.0, 0.0, 3'500.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_TRUE(result.clamped);
    // Stops at (never past) the shaft's rim -- radius 3000mm -- rather than
    // reaching the desired position under the solid roof slab. The region
    // boundary itself is a hard wall (no lateral clearance budget, unlike the
    // vertical floor/ceiling case): the resolved point converges to the rim
    // from the clear side, so this is <=, not strictly <.
    EXPECT_LE(result.position.x, 3'000.0 + 1e-3);
    EXPECT_GT(result.position.x, pivot.x);
}

TEST(CameraArm, PivotEmbeddedInTheRoofSlabCollapsesToTheMinimum) {
    GameMap const map =
        flatSlabWithShaft();  // floor z=0, roof z=3000..4000mm, shaft r=3000mm at origin
    // Both points outside the shaft's radius, under the solid roof slab --
    // the pivot itself starts embedded (mirrors NeverShortensPastTheMinimum
    // Distance, but the obstruction is a cave ceiling, not layer-0 terrain).
    Vec3 const pivot{-4'000.0, 0.0, 3'500.0};
    Vec3 const desired{4'000.0, 0.0, 3'500.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_TRUE(result.clamped);
    double const distance_from_pivot = std::abs(result.position.x - pivot.x);
    EXPECT_NEAR(distance_from_pivot, k_min_distance_mm, 1e-6);
}

TEST(CameraArm, ShaftOpeningStaysClear) {
    GameMap const map = flatSlabWithShaft();  // shaft radius 3000mm at the origin
    // Both points inside the shaft's radius, between the floor and the roof:
    // open air the whole way, even though the SAME z-height is solid rock
    // just outside the shaft.
    Vec3 const pivot{-1'000.0, 0.0, 3'500.0};
    Vec3 const desired{1'000.0, 0.0, 3'500.0};

    SpringArmResult const result =
        resolveSpringArm(map, pivot, desired, k_min_distance_mm, k_clearance_mm, k_step_mm);

    EXPECT_FALSE(result.clamped);
    EXPECT_NEAR(result.position.x, desired.x, 1e-6);
}

// --- cameraPointClear ------------------------------------------------------

StructurePrimitive boxAt(Vec3 const& centre, double half_mm) {
    StructurePrimitive box;
    box.kind = StructureKind::k_box;
    box.center_x_mm = centre.x;
    box.center_y_mm = centre.y;
    box.center_z_mm = centre.z;
    box.half_x_mm = half_mm;
    box.half_y_mm = half_mm;
    box.half_z_mm = half_mm;
    return box;
}

void expectBitEqual(Vec3 const& a, Vec3 const& b) {
    EXPECT_EQ(a.x, b.x);
    EXPECT_EQ(a.y, b.y);
    EXPECT_EQ(a.z, b.z);
}

double distance(Vec3 const& a, Vec3 const& b) {
    return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) +
                     (a.z - b.z) * (a.z - b.z));
}

TEST(CameraPointClear, FlatFloorIsClearJustOverTheClearanceAndNotJustUnder) {
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    for (double const c : {k_clearance_mm, 0.0}) {
        EXPECT_TRUE(cameraPointClear(map, Vec3{100.0, 200.0, c + 1.0}, c)) << c;
        EXPECT_FALSE(cameraPointClear(map, Vec3{100.0, 200.0, c - 1.0}, c)) << c;
    }
}

// verticalSideCavern: a solid wall region whose west face stands at x = 7800 mm (8000 - 200),
// floor at 0 and ceiling at 4000; z = 2000 keeps far more than the clearance vertically.
TEST(CameraPointClear, ARegionWallNeedsTheClearanceSideways) {
    GameMap const map = verticalSideCavern();
    double const face_x = 7'800.0;
    for (double const c : {k_clearance_mm, 0.0}) {
        EXPECT_TRUE(cameraPointClear(map, Vec3{face_x - c - 1.0, 0.0, 2'000.0}, c)) << c;
        EXPECT_FALSE(cameraPointClear(map, Vec3{face_x - c + 1.0, 0.0, 2'000.0}, c)) << c;
    }
}

TEST(CameraPointClear, ABoxStructureNeedsTheClearanceAndItsInsideIsSolid) {
    GameMap map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const centre{0.0, 0.0, 5'000.0};
    map.structures.push_back(boxAt(centre, 1'000.0));
    double const face_x = 1'000.0;
    EXPECT_FALSE(cameraPointClear(map, Vec3{face_x + 1.0, 0.0, centre.z}, k_clearance_mm));
    EXPECT_TRUE(
        cameraPointClear(map, Vec3{face_x + k_clearance_mm + 1.0, 0.0, centre.z}, k_clearance_mm));
    EXPECT_FALSE(cameraPointClear(map, centre, 0.0));
    EXPECT_TRUE(cameraPointClear(map, Vec3{face_x + 1.0, 0.0, centre.z}, 0.0));
}

// A box whose near corner sits at p + (100, 100, 100): the six axis points (distance c along one
// axis only) miss it, but the cube-corner point p + (1, 1, 1) * c / sqrt(3) lies inside it.
TEST(CameraPointClear, ACubeCornerPointMeetingAStructureMakesItNotClear) {
    GameMap map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const p{0.0, 0.0, 5'000.0};
    double const half = 1'000.0;
    double const corner_offset = 100.0;
    ASSERT_LT(corner_offset, k_clearance_mm / std::sqrt(3.0));
    Vec3 const centre{p.x + corner_offset + half, p.y + corner_offset + half,
                      p.z + corner_offset + half};
    ASSERT_TRUE(cameraPointClear(map, p, k_clearance_mm)) << "premise: open without the box";
    map.structures.push_back(boxAt(centre, half));
    EXPECT_FALSE(cameraPointClear(map, p, k_clearance_mm));
}

/// A flat map holding a lattice of yawed, tilted boxes and spheres, with its structure grid built.
GameMap makeClutteredMap() {
    GameMap map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    for (int ix = -6; ix <= 6; ++ix) {
        for (int iy = -6; iy <= 6; ++iy) {
            Vec3 const centre{ix * 3'100.0, iy * 2'900.0,
                              1'500.0 + ((ix * 7 + iy * 3) % 5) * 600.0};
            StructurePrimitive s = boxAt(centre, 500.0 + ((ix + iy + 20) % 3) * 300.0);
            if ((ix + iy) % 4 == 0) {
                s.kind = StructureKind::k_sphere;
                s.radius_mm = 700.0;
            } else {
                s.yaw_rad = 0.3 * ix + 0.1 * iy;
                s.pitch_rad = 0.05 * iy;
                s.roll_rad = 0.04 * ix;
            }
            map.structures.push_back(s);
        }
    }
    map.structure_grid = buildStructureGrid(map.structures);
    return map;
}

// The obstacle list gathered once for a box answers like the per-point scan for every point
// inside it, with and without the structure grid.
TEST(CameraObstacles, AListGatheredForABoxAnswersLikeThePerPointTest) {
    GameMap const gridded = makeClutteredMap();
    GameMap ungridded = gridded;
    ungridded.structure_grid = {};
    Vec3 const lo{-9'000.0, -7'000.0, 300.0};
    Vec3 const hi{8'000.0, 9'000.0, 5'000.0};
    int blocked = 0;
    int clear = 0;
    for (GameMap const* map : {&gridded, static_cast<GameMap const*>(&ungridded)}) {
        std::vector<CameraObstacle> const obstacles = cameraObstacles(*map, lo, hi, k_clearance_mm);
        for (int i = 0; i < 2'000; ++i) {
            double const u = std::fmod(i * 0.6180339887, 1.0);
            double const v = std::fmod(i * 0.4142135623, 1.0);
            double const w = std::fmod(i * 0.7320508075, 1.0);
            Vec3 const p{lo.x + u * (hi.x - lo.x), lo.y + v * (hi.y - lo.y),
                         lo.z + w * (hi.z - lo.z)};
            bool const expected = cameraPointClear(*map, p, k_clearance_mm);
            EXPECT_EQ(cameraPointClear(*map, obstacles, p, k_clearance_mm), expected) << i;
            EXPECT_EQ(cameraPointClear(*map, obstacles, p, 100.0), cameraPointClear(*map, p, 100.0))
                << i;
            (expected ? clear : blocked) += 1;
        }
    }
    EXPECT_GT(blocked, 0);
    EXPECT_GT(clear, 0);
}

// The structure grid only narrows the boom's broad phase: booms through the clutter end bit for
// bit where the full structure scan puts them.
TEST(CameraBoom, TheStructureGridGivesTheSameBoomAsTheFullScan) {
    GameMap const gridded = makeClutteredMap();
    GameMap ungridded = gridded;
    ungridded.structure_grid = {};
    int shortened = 0;
    for (int i = 0; i < 300; ++i) {
        double const u = std::fmod(i * 0.6180339887, 1.0);
        double const v = std::fmod(i * 0.4142135623, 1.0);
        Vec3 const base{-15'000.0 + u * 30'000.0, -15'000.0 + v * 30'000.0,
                        400.0 + (i % 7) * 500.0};
        Vec3 const pivot{base.x, base.y, base.z + 1'700.0};
        double const yaw = i * 0.37;
        double const reach = 3'000.0 + (i % 5) * 4'000.0;
        Vec3 const desired{pivot.x - reach * std::cos(yaw), pivot.y - reach * std::sin(yaw),
                           pivot.z + (i % 3) * 800.0};
        Vec3 const a = resolveCameraBoom(gridded, base, pivot, desired, k_clearance_mm, k_step_mm);
        Vec3 const b =
            resolveCameraBoom(ungridded, base, pivot, desired, k_clearance_mm, k_step_mm);
        expectBitEqual(a, b);
        if (a.x != desired.x || a.y != desired.y || a.z != desired.z) ++shortened;
    }
    EXPECT_GT(shortened, 0);
}

// --- resolveCameraBoom -----------------------------------------------------

TEST(CameraBoom, OpenMapReturnsDesiredBitForBit) {
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const base{1'000.0, -2'000.0, 900.0};
    Vec3 const pivot{1'000.0, -2'000.0, 2'600.0};
    for (Vec3 const desired : {Vec3{-2'000.0, -3'000.0, 2'600.0}, Vec3{3'700.0, 400.0, 3'100.0},
                               Vec3{1'000.0, 1'000.0, 2'000.0}}) {
        expectBitEqual(resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, k_step_mm),
                       desired);
    }
}

TEST(CameraBoom, AWallBetweenPivotAndDesiredStopsTheBoomClearOfItOnLegTwo) {
    GameMap const map = verticalSideCavern();  // wall face at x = 7800
    Vec3 const base{5'000.0, 0.0, 900.0};
    Vec3 const pivot{5'000.0, 0.0, 2'000.0};
    Vec3 const desired{7'900.0, 0.0, 2'000.0};
    ASSERT_FALSE(cameraPointClear(map, desired, k_clearance_mm));
    Vec3 const r = resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, k_step_mm);
    // On leg 2 (the pivot is clear, so leg 2 runs pivot -> desired).
    EXPECT_EQ(r.y, 0.0);
    EXPECT_DOUBLE_EQ(r.z, pivot.z);
    EXPECT_GT(r.x, pivot.x);
    EXPECT_LT(distance(r, pivot), distance(desired, pivot));
    EXPECT_TRUE(cameraPointClear(map, r, k_clearance_mm));
    // Further along by more than the bisection resolution is no longer clear.
    EXPECT_FALSE(cameraPointClear(map, Vec3{r.x + 1.0, r.y, r.z}, k_clearance_mm));
    EXPECT_FALSE(cameraPointClear(map, Vec3{r.x + k_step_mm, r.y, r.z}, k_clearance_mm));
}

// Leg 2 is translated down with a blocked pivot: a ceiling below the pivot lowers the camera
// instead of collapsing it onto the body.
TEST(CameraBoom, ACeilingBelowThePivotTranslatesLegTwoDown) {
    GameMap const map = verticalSideCavern();  // ceiling at z = 4000
    double const ceiling_z = 4'000.0;
    Vec3 const base{0.0, 0.0, 900.0};
    Vec3 const pivot{0.0, 0.0, 5'000.0};
    Vec3 const desired{-3'000.0, 1'000.0, 5'000.0};
    ASSERT_TRUE(cameraPointClear(map, base, k_clearance_mm));
    ASSERT_FALSE(cameraPointClear(map, pivot, k_clearance_mm));
    Vec3 const r = resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, k_step_mm);
    EXPECT_LE(r.z, ceiling_z - k_clearance_mm);
    EXPECT_GT(r.z, base.z);
    EXPECT_NEAR(r.x - base.x, desired.x - pivot.x, 1e-6);
    EXPECT_NEAR(r.y - base.y, desired.y - pivot.y, 1e-6);
    EXPECT_TRUE(cameraPointClear(map, r, k_clearance_mm));
}

TEST(CameraBoom, ABaseThatIsNotClearIsReturned) {
    GameMap map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const base{0.0, 0.0, 900.0};
    map.structures.push_back(boxAt(base, 300.0));
    Vec3 const pivot{0.0, 0.0, 2'500.0};
    Vec3 const desired{-3'000.0, 0.0, 2'500.0};
    expectBitEqual(resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, k_step_mm), base);
}

// A wall just past the clearance from the base: the boom stops right at the base, with no
// minimum distance pushing it into the wall.
TEST(CameraBoom, AWallRightBehindTheBaseKeepsTheResultWithinOneStepOfTheBase) {
    GameMap const map = verticalSideCavern();  // wall face at x = 7800
    Vec3 const base{7'800.0 - k_clearance_mm - 20.0, 0.0, 2'000.0};
    Vec3 const desired{base.x + 3'000.0, 0.0, base.z};
    ASSERT_TRUE(cameraPointClear(map, base, k_clearance_mm));
    Vec3 const r = resolveCameraBoom(map, base, base, desired, k_clearance_mm, k_step_mm);
    EXPECT_LT(distance(r, base), k_step_mm);
    EXPECT_TRUE(cameraPointClear(map, r, k_clearance_mm));
    EXPECT_GE(r.x, base.x);
}

TEST(CameraBoom, ZeroLengthLegsReturnTheBase) {
    GameMap const map = makeFlatMap(200.0, 200.0, 2.0, 0.0);
    Vec3 const base{1'000.0, 2'000.0, 900.0};
    expectBitEqual(resolveCameraBoom(map, base, base, base, k_clearance_mm, k_step_mm), base);
}

TEST(CameraBoom, AStepBelowOneTerminatesAsIfItWereOne) {
    GameMap const map = verticalSideCavern();
    Vec3 const base{5'000.0, 0.0, 900.0};
    Vec3 const pivot{5'000.0, 0.0, 2'000.0};
    Vec3 const desired{9'000.0, 0.0, 2'000.0};
    Vec3 const tiny = resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, 1e-3);
    Vec3 const one = resolveCameraBoom(map, base, pivot, desired, k_clearance_mm, 1.0);
    expectBitEqual(tiny, one);
    Vec3 const open{6'000.0, 0.0, 2'000.0};
    expectBitEqual(resolveCameraBoom(map, base, pivot, open, k_clearance_mm, 1e-3), open);
}

}  // namespace
}  // namespace unbound::render3d
