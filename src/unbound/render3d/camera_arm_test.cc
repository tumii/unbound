#include "src/unbound/render3d/camera_arm.hpp"

#include <gtest/gtest.h>

#include <cmath>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"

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

}  // namespace
}  // namespace unbound::render3d
