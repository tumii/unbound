/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/heightfield_pick.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <functional>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound::render3d {
namespace {

// Builds a single-layer GameMap whose baked height at world (x_m, y_m) is
// height_fn(x_m, y_m) in metres. Normals are irrelevant to picking (it only
// reads height), so they are left as flat +z. The grid is centred on world
// (0, 0), matching sampleGround's convention.
GameMap makeMap(double width_m, double depth_m, double cell_size_m,
                std::function<double(double, double)> const& height_fn) {
    GameMap map;
    map.width_m = width_m;
    map.depth_m = depth_m;
    map.cell_size_m = cell_size_m;

    MapLayer layer;
    layer.grid_width = static_cast<std::uint32_t>(width_m / cell_size_m) + 1;
    layer.grid_height = static_cast<std::uint32_t>(depth_m / cell_size_m) + 1;
    layer.heights_m.resize(static_cast<std::size_t>(layer.grid_width) * layer.grid_height);
    layer.normals_xyz_m.resize(layer.heights_m.size() * 3);

    for (std::uint32_t iy = 0; iy < layer.grid_height; ++iy) {
        double const y = -depth_m / 2.0 + iy * cell_size_m;
        for (std::uint32_t ix = 0; ix < layer.grid_width; ++ix) {
            double const x = -width_m / 2.0 + ix * cell_size_m;
            std::size_t const idx = static_cast<std::size_t>(iy) * layer.grid_width + ix;
            layer.heights_m[idx] = static_cast<float>(height_fn(x, y));
            layer.normals_xyz_m[idx * 3 + 0] = 0.0f;
            layer.normals_xyz_m[idx * 3 + 1] = 0.0f;
            layer.normals_xyz_m[idx * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(std::move(layer));
    return map;
}

// A flat map at a constant height, and a tilted plane z_mm = x_mm (a linear
// height field, which sampleGround's bilinear interpolation reproduces
// exactly). Heights are stored in metres; sampleGround returns millimetres.
GameMap makeFlatMap(double height_m) {
    return makeMap(200.0, 200.0, 4.0, [height_m](double, double) { return height_m; });
}
GameMap makePlaneZEqualsXMap() {
    // height_m(x) = x_m  =>  height_mm = x_mm, i.e. the plane z = x.
    return makeMap(200.0, 200.0, 2.0, [](double x_m, double) { return x_m; });
}

TEST(HeightfieldPick, VerticalRayHitsExactCellHeight) {
    GameMap const map = makeFlatMap(5.0);  // flat ground at z = 5000 mm
    Ray const ray{{1'000.0, 2'000.0, 100'000.0}, {0.0, 0.0, -1.0}};

    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 500.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.x, 1'000.0, 1e-6);
    EXPECT_NEAR(hit.point.y, 2'000.0, 1e-6);
    EXPECT_NEAR(hit.point.z, 5'000.0, 1e-3);
}

TEST(HeightfieldPick, ObliqueRayHitsUphillFace) {
    // Plane z = x. A ray dropping in from above and travelling toward +x hits
    // the uphill (+x) slope. Origin (0,0,10000), dir (1,0,-1)/sqrt2:
    //   x(t) = t/sqrt2,  z(t) = 10000 - t/sqrt2,  ground z = x = t/sqrt2.
    //   crossing: 10000 - t/sqrt2 = t/sqrt2  =>  x = z = 5000.
    GameMap const map = makePlaneZEqualsXMap();
    double const inv_sqrt2 = 1.0 / std::sqrt(2.0);
    Ray const ray{{0.0, 0.0, 10'000.0}, {inv_sqrt2, 0.0, -inv_sqrt2}};

    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 100.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.x, 5'000.0, 1.0);
    EXPECT_NEAR(hit.point.y, 0.0, 1e-6);
    EXPECT_NEAR(hit.point.z, 5'000.0, 1.0);
    // On the plane z = x the hit point must satisfy z == x.
    EXPECT_NEAR(hit.point.z, hit.point.x, 1e-3);
}

TEST(HeightfieldPick, RayPointingAwayMisses) {
    GameMap const map = makeFlatMap(0.0);
    Ray const ray{{0.0, 0.0, 10'000.0}, {0.0, 0.0, 1.0}};  // straight up, away from ground

    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 500.0);

    EXPECT_FALSE(hit.hit);
}

TEST(HeightfieldPick, RayStartingBelowTerrainHitsAtOrigin) {
    // Documented degenerate behavior: an origin already at/under the ground
    // returns the origin itself as the hit rather than reporting a miss.
    GameMap const map = makeFlatMap(0.0);  // ground at z = 0
    Ray const ray{{1'234.0, -567.0, -5'000.0}, {0.0, 0.0, 1.0}};

    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 500.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.x, 1'234.0, 1e-9);
    EXPECT_NEAR(hit.point.y, -567.0, 1e-9);
    EXPECT_NEAR(hit.point.z, -5'000.0, 1e-9);
}

TEST(HeightfieldPick, RayTooShortMisses) {
    // The crossing exists but lies beyond max_distance_mm: reported as a miss.
    GameMap const map = makeFlatMap(0.0);
    Ray const ray{{0.0, 0.0, 100'000.0}, {0.0, 0.0, -1.0}};  // ground is 100 m down

    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 10'000.0, 500.0);

    EXPECT_FALSE(hit.hit);
}

// --- Orthographic map-select pick -------------------------------------------
// The map-select camera looks straight down (pitch -pi/2) with an
// orthographic projection: screenRay produces parallel rays whose origin
// walks the image plane, so a pick at a given pixel lands at the world (x,y)
// that pixel's ray column sits over, independent of camera altitude.

Camera3D makeTopDownOrthoCamera(double altitude_mm, double half_height_mm) {
    Camera3D cam;
    cam.orthographic = true;
    cam.yaw = 1.5707963267948966;     // +pi/2: world +x runs screen-right
    cam.pitch = -1.5707963267948966;  // straight down
    cam.ortho_half_height_mm = half_height_mm;
    cam.near_mm = 100.0;
    cam.far_mm = altitude_mm * 2.0;
    cam.position = {0.0, 0.0, altitude_mm};
    return cam;
}

TEST(HeightfieldPick, OrthoPickAtScreenCenterHitsCameraNadir) {
    GameMap const map = makeFlatMap(12.0);  // flat ground at z = 12000 mm
    Camera3D const cam = makeTopDownOrthoCamera(50'000.0, 8'000.0);
    double const w = 800.0;
    double const h = 600.0;

    Ray const ray = screenRay(cam, w / 2.0, h / 2.0, w, h);
    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 250.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.x, 0.0, 1e-3);
    EXPECT_NEAR(hit.point.y, 0.0, 1e-3);
    EXPECT_NEAR(hit.point.z, 12'000.0, 1e-3);
}

TEST(HeightfieldPick, OrthoPickAtKnownOffsetLandsAtExpectedWorldPoint) {
    GameMap const map = makeFlatMap(-3.0);  // flat ground at z = -3000 mm
    double const half_height_mm = 10'000.0;
    Camera3D const cam = makeTopDownOrthoCamera(60'000.0, half_height_mm);
    double const w = 1000.0;
    double const h = 500.0;
    double const aspect = w / h;

    // Quarter-width-right, quarter-height-up from centre.
    double const px = w * 0.75;
    double const py = h * 0.25;
    Ray const ray = screenRay(cam, px, py, w, h);
    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 250.0);

    ASSERT_TRUE(hit.hit);
    // sx = 0.5, sy = 0.5 in normalized screen coords; world offset scales by
    // the half-extents (right = +x, up = +y at this yaw/pitch -- see
    // makeTopDownOrthoCamera).
    double const expected_x = 0.5 * half_height_mm * aspect;
    double const expected_y = 0.5 * half_height_mm;
    EXPECT_NEAR(hit.point.x, expected_x, 1e-3);
    EXPECT_NEAR(hit.point.y, expected_y, 1e-3);
    EXPECT_NEAR(hit.point.z, -3'000.0, 1e-3);
}

TEST(HeightfieldPick, OrthoProjectedWorldPointRoundTripsThroughPick) {
    GameMap const map = makeFlatMap(7.5);  // flat ground at z = 7500 mm
    Camera3D const cam = makeTopDownOrthoCamera(80'000.0, 15'000.0);
    double const w = 1280.0;
    double const h = 720.0;

    Vec3 const world_point{4'321.0, -2'109.0, 7'500.0};  // on the ground
    ScreenPoint const sp = worldToScreen(cam, w, h, world_point);
    ASSERT_FALSE(sp.behind);

    Ray const ray = screenRay(cam, sp.x, sp.y, w, h);
    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 250.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_NEAR(hit.point.x, world_point.x, 1e-2);
    EXPECT_NEAR(hit.point.y, world_point.y, 1e-2);
    EXPECT_NEAR(hit.point.z, world_point.z, 1e-2);
}

TEST(HeightfieldHitOrFarPoint, ReturnsTheTerrainHitWhenTheRayMeetsTheGround) {
    GameMap const map = makeFlatMap(5.0);
    Ray const ray{{1'000.0, 2'000.0, 100'000.0}, {0.0, 0.0, -1.0}};

    Vec3 const aim = heightfieldHitOrFarPoint(ray, map, 1'000'000.0, 500.0);
    HeightfieldHit const hit = intersectRayWithHeightfield(ray, map, 1'000'000.0, 500.0);

    ASSERT_TRUE(hit.hit);
    EXPECT_DOUBLE_EQ(aim.x, hit.point.x);
    EXPECT_DOUBLE_EQ(aim.y, hit.point.y);
    EXPECT_DOUBLE_EQ(aim.z, hit.point.z);
}

TEST(HeightfieldHitOrFarPoint, ReturnsThePointMaxDistanceAlongTheRayWhenItMissesTheGround) {
    GameMap const map = makeFlatMap(5.0);
    Ray const ray{{0.0, 0.0, 100'000.0}, {0.0, 0.0, 2.0}};

    Vec3 const aim = heightfieldHitOrFarPoint(ray, map, 40'000.0, 500.0);

    EXPECT_NEAR(aim.x, 0.0, 1e-9);
    EXPECT_NEAR(aim.y, 0.0, 1e-9);
    EXPECT_NEAR(aim.z, 140'000.0, 1e-6);
}

TEST(HeightfieldHitOrFarPoint, AGroundCrossingBeyondMaxDistanceIsAMiss) {
    GameMap const map = makeFlatMap(0.0);
    Ray const ray{{0.0, 0.0, 100'000.0}, {0.0, 0.0, -1.0}};

    Vec3 const aim = heightfieldHitOrFarPoint(ray, map, 50'000.0, 500.0);

    EXPECT_NEAR(aim.z, 50'000.0, 1e-6);
}

TEST(HeightfieldTopMm, IsTheHighestFiniteLayerZeroCornerInMillimetres) {
    GameMap map = makeMap(40.0, 40.0, 4.0, [](double x_m, double y_m) { return 0.1 * x_m - y_m; });
    map.layers[0].heights_m[3] = std::nanf("");

    double expected_mm = -1e30;
    for (std::size_t i = 0; i < map.layers[0].heights_m.size(); ++i) {
        if (i == 3) continue;
        expected_mm =
            std::max(expected_mm, static_cast<double>(map.layers[0].heights_m[i]) * 1000.0);
    }

    EXPECT_DOUBLE_EQ(heightfieldTopMm(map), expected_mm);
}

TEST(HeightfieldTopMm, AMapWithoutLayersBoundsNothing) {
    EXPECT_TRUE(std::isinf(heightfieldTopMm(GameMap{})));
    EXPECT_GT(heightfieldTopMm(GameMap{}), 0.0);
}

// The top bound only saves samples: over rolling terrain, rays rising, level and descending, from
// above and below the top, on and off the map, give bit-identical results with and without it.
TEST(HeightfieldPick, TheGroundTopBoundNeverChangesTheResult) {
    GameMap const map = makeMap(400.0, 400.0, 4.0, [](double x_m, double y_m) {
        return 30.0 * std::sin(x_m * 0.05) * std::cos(y_m * 0.03) + 0.02 * x_m;
    });
    double const top_mm = heightfieldTopMm(map);
    int hits = 0;
    int misses = 0;
    for (double origin_z : {-50'000.0, 10'000.0, 45'000.0, 120'000.0, 2'000'000.0}) {
        for (double dz : {-1.0, -0.3, -0.05, -0.001, 0.0, 0.002, 0.2, 1.0}) {
            for (double step : {500.0, 250.0, 333.3}) {
                Ray const ray{{-150'000.0 + origin_z * 0.01, 20'000.0, origin_z}, {1.0, 0.4, dz}};
                HeightfieldHit const plain =
                    intersectRayWithHeightfield(ray, map, 3'000'000.0, step);
                HeightfieldHit const bounded =
                    intersectRayWithHeightfield(ray, map, 3'000'000.0, step, top_mm);
                ASSERT_EQ(plain.hit, bounded.hit) << origin_z << " " << dz << " " << step;
                if (plain.hit) {
                    ++hits;
                    EXPECT_EQ(plain.point.x, bounded.point.x);
                    EXPECT_EQ(plain.point.y, bounded.point.y);
                    EXPECT_EQ(plain.point.z, bounded.point.z);
                } else {
                    ++misses;
                }
                Vec3 const far_plain = heightfieldHitOrFarPoint(ray, map, 3'000'000.0, step);
                Vec3 const far_bounded =
                    heightfieldHitOrFarPoint(ray, map, 3'000'000.0, step, top_mm);
                EXPECT_EQ(far_plain.z, far_bounded.z);
            }
        }
    }
    EXPECT_GT(hits, 0);
    EXPECT_GT(misses, 0);
}

}  // namespace
}  // namespace unbound::render3d
