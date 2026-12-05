/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/region_wall_faces.hpp"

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
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

// 9x9 cells, 2000 mm apart: a flat floor at 0 and a layer 1 at max(0, -x), so the two layers
// coincide over x >= 0 and part from each other west of it.
GameMap pinchedGapMap() {
    constexpr std::uint32_t k_n = 9;
    constexpr double k_cell = 2000.0;
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(map_fixtures_detail::buildLayer(
        k_n, k_n, k_cell, [](double x_mm, double) { return std::max(0.0, -x_mm); }));
    return map;
}

// A k_layer_gap region (base_layer 0) of `shape` centred on `x0`: straddling x = 0 at x0 = 0
// (zero span at some vertices), wholly east of it at x0 = 4000 (zero span everywhere).
Region gapRegion(GameMap* map, RegionShape shape, RegionSign sign, double x0) {
    Region r;
    r.shape = shape;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = 0;
    switch (shape) {
        case RegionShape::k_circle:
            r.center_x_mm = x0;
            r.radius_mm = 2000.0;
            break;
        case RegionShape::k_wall:
            r.ax_mm = x0 - 2000.0;
            r.bx_mm = x0 + 2000.0;
            r.half_width_mm = 1000.0;
            break;
        case RegionShape::k_polygon:
            r.first_point = static_cast<std::uint32_t>(map->region_points.size());
            map->region_points.push_back({.x_mm = x0 - 2000.0, .y_mm = -2000.0});
            map->region_points.push_back({.x_mm = x0 + 2000.0, .y_mm = -2000.0});
            map->region_points.push_back({.x_mm = x0 + 2000.0, .y_mm = 2000.0});
            map->region_points.push_back({.x_mm = x0 - 2000.0, .y_mm = 2000.0});
            r.point_count = 4;
            break;
    }
    return r;
}

constexpr RegionShape k_all_shapes[] = {RegionShape::k_circle, RegionShape::k_wall,
                                        RegionShape::k_polygon};
constexpr RegionSign k_both_signs[] = {RegionSign::k_void, RegionSign::k_solid};

bool zeroSpan(BoundaryLoopVertex const& v) { return v.z_top_mm <= v.z_bottom_mm; }

double xOf(BoundaryLoopVertex const& v) { return v.x_mm.numerical_value_in(mm); }
double yOf(BoundaryLoopVertex const& v) { return v.y_mm.numerical_value_in(mm); }

bool atPlan(std::array<float, 3> const& p, BoundaryLoopVertex const& v) {
    return std::abs(p[0] - xOf(v)) < 0.5 && std::abs(p[1] - yOf(v)) < 0.5;
}

// The plan-view normal of the triangle a, b, c's face (z dropped), dotted with (nx, ny, 0).
double faceDotPlanNormal(std::array<float, 3> const& a, std::array<float, 3> const& b,
                         std::array<float, 3> const& c, float nx, float ny) {
    double const ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    double const vx = c[0] - a[0], vy = c[1] - a[1], vz = c[2] - a[2];
    double const fx = uy * vz - uz * vy;
    double const fy = uz * vx - ux * vz;
    return fx * nx + fy * ny;
}

struct Counts {
    std::size_t one_zero = 0;
    std::size_t positive = 0;
};

// Checks every quad of `faces` against its loop segment (quads in loop order, both-zero segments
// skipped) and returns how many segments of each emitting class it saw.
Counts expectQuadsFollowSegments(Region const& region, std::vector<BoundaryLoopVertex> const& loop,
                                 RegionFaces const& faces) {
    Counts counts;
    std::size_t emitting = 0;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        if (!(zeroSpan(loop[i]) && zeroSpan(loop[i + 1]))) ++emitting;
    }
    EXPECT_EQ(faces.quads.size(), emitting);
    if (faces.quads.size() != emitting) return counts;

    std::size_t q = 0;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        BoundaryLoopVertex const& a = loop[i];
        BoundaryLoopVertex const& b = loop[i + 1];
        if (zeroSpan(a) && zeroSpan(b)) continue;
        WallQuad const& quad = faces.quads[q++];
        SCOPED_TRACE(testing::Message() << "segment " << i);
        // Corners 0 and 3 share one loop vertex, 1 and 2 the other.
        bool const first_at_a = atPlan(quad.position[0], a);
        BoundaryLoopVertex const& p = first_at_a ? a : b;
        BoundaryLoopVertex const& o = first_at_a ? b : a;
        EXPECT_TRUE(atPlan(quad.position[0], p));
        EXPECT_TRUE(atPlan(quad.position[3], p));
        EXPECT_TRUE(atPlan(quad.position[1], o));
        EXPECT_TRUE(atPlan(quad.position[2], o));
        // Each corner's z is its own loop vertex's bottom or top.
        EXPECT_NEAR(quad.position[0][2], p.z_bottom_mm.numerical_value_in(mm), 1e-2);
        EXPECT_NEAR(quad.position[3][2], p.z_top_mm.numerical_value_in(mm), 1e-2);
        EXPECT_NEAR(quad.position[1][2], o.z_bottom_mm.numerical_value_in(mm), 1e-2);
        EXPECT_NEAR(quad.position[2][2], o.z_top_mm.numerical_value_in(mm), 1e-2);

        if (zeroSpan(p)) {
            EXPECT_EQ(quad.position[0], quad.position[3]);
            EXPECT_GT(quad.position[2][2], quad.position[1][2]);
        } else if (zeroSpan(o)) {
            EXPECT_EQ(quad.position[1], quad.position[2]);
            EXPECT_GT(quad.position[3][2], quad.position[0][2]);
        }
        if (zeroSpan(p) || zeroSpan(o)) {
            ++counts.one_zero;
        } else {
            ++counts.positive;
        }

        // The visible face: inward (against the shape-outward normal) for k_void, outward for
        // k_solid, and the non-degenerate triangle wound CCW seen from it.
        double const facing = quad.nx * a.normal_x + quad.ny * a.normal_y;
        if (region.sign == RegionSign::k_void) {
            EXPECT_LT(facing, 0.0);
        } else {
            EXPECT_GT(facing, 0.0);
        }
        double const winding = zeroSpan(p) ? faceDotPlanNormal(quad.position[0], quad.position[1],
                                                               quad.position[2], quad.nx, quad.ny)
                                           : faceDotPlanNormal(quad.position[0], quad.position[1],
                                                               quad.position[3], quad.nx, quad.ny);
        EXPECT_GT(winding, 0.0);
    }
    return counts;
}

TEST(EmitRegionFacesTest, SegmentClassesForEveryShapeAndSign) {
    for (RegionShape const shape : k_all_shapes) {
        for (RegionSign const sign : k_both_signs) {
            GameMap map = pinchedGapMap();
            Region const r = gapRegion(&map, shape, sign, 0.0);
            std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 500.0);
            SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape) << " sign "
                                            << static_cast<int>(sign));
            ASSERT_GE(loop.size(), 4u);
            RegionFaces const faces = emitRegionFaces(map, r, loop);
            Counts const counts = expectQuadsFollowSegments(r, loop, faces);
            // The fixture exercises every segment class.
            EXPECT_GT(counts.one_zero, 0u);
            EXPECT_GT(counts.positive, 0u);
            EXPECT_LT(faces.quads.size(), loop.size() - 1);
            EXPECT_TRUE(faces.triangles.empty());  // k_layer_gap has no cap
        }
    }
}

TEST(EmitRegionFacesTest, ZeroSpanEverywhereEmitsNothing) {
    for (RegionShape const shape : k_all_shapes) {
        for (RegionSign const sign : k_both_signs) {
            GameMap map = pinchedGapMap();
            Region const r = gapRegion(&map, shape, sign, 4000.0);
            std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 500.0);
            SCOPED_TRACE(testing::Message() << "shape " << static_cast<int>(shape) << " sign "
                                            << static_cast<int>(sign));
            ASSERT_GE(loop.size(), 4u);
            RegionFaces const faces = emitRegionFaces(map, r, loop);
            EXPECT_TRUE(faces.quads.empty());
            EXPECT_TRUE(faces.triangles.empty());
        }
    }
}

}  // namespace
}  // namespace unbound::render3d
