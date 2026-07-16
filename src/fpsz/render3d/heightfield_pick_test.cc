#include "src/fpsz/render3d/heightfield_pick.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <functional>

#include "src/fpsz/render3d/camera3d.hpp"
#include "src/fpsz/world/map_data.hpp"

namespace fpsz::render3d {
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

}  // namespace
}  // namespace fpsz::render3d
