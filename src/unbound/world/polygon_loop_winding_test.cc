/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// regionBoundaryLoop on polygon regions: the loop is counter-clockwise in plan view, starts at the
// polygon's first point and carries shape-outward edge normals, whichever way the polygon was
// authored.

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 17;
constexpr double k_cell = 1000.0;

// A flat floor at 0 with a flat roof above it, on a 16 m grid.
GameMap twoLayerMap() {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell);
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 0.0; }));
    map.layers.push_back(
        map_fixtures_detail::buildLayer(k_n, k_n, k_cell, [](double, double) { return 3000.0; }));
    return map;
}

// An L-shaped (concave) hexagon, counter-clockwise, its corners off the grid lattice.
std::vector<RegionPoint> lShapeCcw() {
    return {{.x_mm = -3500.0, .y_mm = -2500.0}, {.x_mm = 2500.0, .y_mm = -2500.0},
            {.x_mm = 2500.0, .y_mm = 500.0},    {.x_mm = -500.0, .y_mm = 500.0},
            {.x_mm = -500.0, .y_mm = 3500.0},   {.x_mm = -3500.0, .y_mm = 3500.0}};
}

// The same shape clockwise, keeping the first point: p0, p5, p4, ..., p1.
std::vector<RegionPoint> lShapeCwSameStart() {
    std::vector<RegionPoint> pts = lShapeCcw();
    std::reverse(pts.begin() + 1, pts.end());
    return pts;
}

// The same shape clockwise as a plain reversal (first point differs).
std::vector<RegionPoint> lShapeCwReversed() {
    std::vector<RegionPoint> pts = lShapeCcw();
    std::reverse(pts.begin(), pts.end());
    return pts;
}

Region polygonRegion(GameMap* map, std::vector<RegionPoint> const& pts, RegionExtent extent) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_solid;
    r.extent = extent;
    r.base_layer = 0;
    if (extent == RegionExtent::k_z_span) {
        r.z_min_mm = 500.0;
        r.z_max_mm = 2500.0;
    } else if (extent == RegionExtent::k_layer_offset) {
        r.z_min_mm = 0.0;
        r.z_max_mm = 1000.0;
    }
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(pts.size());
    map->region_points.insert(map->region_points.end(), pts.begin(), pts.end());
    return r;
}

double xOf(BoundaryLoopVertex const& v) { return v.x_mm.numerical_value_in(mm); }
double yOf(BoundaryLoopVertex const& v) { return v.y_mm.numerical_value_in(mm); }

// Even-odd point-in-polygon, for probes well off the boundary.
bool insidePolygon(std::vector<RegionPoint> const& pts, double x, double y) {
    bool in = false;
    for (std::size_t i = 0, j = pts.size() - 1; i < pts.size(); j = i++) {
        if ((pts[i].y_mm > y) != (pts[j].y_mm > y) &&
            x < (pts[j].x_mm - pts[i].x_mm) * (y - pts[i].y_mm) / (pts[j].y_mm - pts[i].y_mm) +
                    pts[i].x_mm) {
            in = !in;
        }
    }
    return in;
}

// The contract every polygon loop meets: closed, counter-clockwise, starting at the polygon's
// first point, each vertex's normal unit, perpendicular to the segment leaving it and pointing out
// of the shape (probed a small step off that segment's midpoint).
void expectCcwOutwardLoop(std::vector<RegionPoint> const& pts,
                          std::vector<BoundaryLoopVertex> const& loop) {
    ASSERT_GE(loop.size(), pts.size() + 1);
    EXPECT_EQ(loop.front().x_mm, loop.back().x_mm);
    EXPECT_EQ(loop.front().y_mm, loop.back().y_mm);
    EXPECT_DOUBLE_EQ(xOf(loop.front()), pts.front().x_mm);
    EXPECT_DOUBLE_EQ(yOf(loop.front()), pts.front().y_mm);

    double area2 = 0.0;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        area2 += xOf(loop[i]) * yOf(loop[i + 1]) - xOf(loop[i + 1]) * yOf(loop[i]);
    }
    EXPECT_GT(area2, 0.0);

    constexpr double k_step_mm = 10.0;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        BoundaryLoopVertex const& v = loop[i];
        double const ex = xOf(loop[i + 1]) - xOf(v);
        double const ey = yOf(loop[i + 1]) - yOf(v);
        double const len = std::hypot(ex, ey);
        ASSERT_GT(len, 0.0) << "vertex " << i;
        EXPECT_NEAR(std::hypot(v.normal_x, v.normal_y), 1.0, 1e-9) << "vertex " << i;
        EXPECT_NEAR((ex * v.normal_x + ey * v.normal_y) / len, 0.0, 1e-9) << "vertex " << i;
        double const mx = xOf(v) + ex / 2.0;
        double const my = yOf(v) + ey / 2.0;
        EXPECT_FALSE(insidePolygon(pts, mx + k_step_mm * v.normal_x, my + k_step_mm * v.normal_y))
            << "vertex " << i;
        EXPECT_TRUE(insidePolygon(pts, mx - k_step_mm * v.normal_x, my - k_step_mm * v.normal_y))
            << "vertex " << i;
    }
}

std::vector<BoundaryLoopVertex> loopOf(std::vector<RegionPoint> const& pts, RegionExtent extent) {
    GameMap map = twoLayerMap();
    Region const r = polygonRegion(&map, pts, extent);
    map.regions.push_back(r);
    buildRegionIndex(&map);
    return regionBoundaryLoop(map, r, 300.0);
}

// (from, to, normal) of every loop segment, rounded to a micrometre so two authorings compare.
using Edge = std::tuple<long long, long long, long long, long long, long long, long long>;
std::vector<Edge> edgesOf(std::vector<BoundaryLoopVertex> const& loop) {
    auto q = [](double v) { return std::llround(v * 1000.0); };
    std::vector<Edge> edges;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        edges.emplace_back(q(xOf(loop[i])), q(yOf(loop[i])), q(xOf(loop[i + 1])),
                           q(yOf(loop[i + 1])), std::llround(loop[i].normal_x * 1e6),
                           std::llround(loop[i].normal_y * 1e6));
    }
    std::sort(edges.begin(), edges.end());
    return edges;
}

TEST(PolygonLoopWinding, CounterClockwiseZSpanPolygonWalksAuthoredOrder) {
    std::vector<RegionPoint> const pts = lShapeCcw();
    std::vector<BoundaryLoopVertex> const loop = loopOf(pts, RegionExtent::k_z_span);
    expectCcwOutwardLoop(pts, loop);
    ASSERT_EQ(loop.size(), pts.size() + 1);  // a k_z_span loop holds exactly the base vertices
    for (std::size_t i = 0; i < pts.size(); ++i) {
        EXPECT_DOUBLE_EQ(xOf(loop[i]), pts[i].x_mm) << i;
        EXPECT_DOUBLE_EQ(yOf(loop[i]), pts[i].y_mm) << i;
    }
}

TEST(PolygonLoopWinding, ClockwiseZSpanPolygonWalksBackwardsFromItsFirstPoint) {
    std::vector<RegionPoint> const pts = lShapeCwReversed();
    std::vector<BoundaryLoopVertex> const loop = loopOf(pts, RegionExtent::k_z_span);
    expectCcwOutwardLoop(pts, loop);
    ASSERT_EQ(loop.size(), pts.size() + 1);
    // point 0, then the last, down to point 1.
    EXPECT_DOUBLE_EQ(xOf(loop[0]), pts[0].x_mm);
    EXPECT_DOUBLE_EQ(yOf(loop[0]), pts[0].y_mm);
    for (std::size_t i = 1; i < pts.size(); ++i) {
        EXPECT_DOUBLE_EQ(xOf(loop[i]), pts[pts.size() - i].x_mm) << i;
        EXPECT_DOUBLE_EQ(yOf(loop[i]), pts[pts.size() - i].y_mm) << i;
    }
}

TEST(PolygonLoopWinding, BothAuthoringsWithTheSameFirstPointGiveTheSameLoop) {
    std::vector<BoundaryLoopVertex> const ccw = loopOf(lShapeCcw(), RegionExtent::k_z_span);
    std::vector<BoundaryLoopVertex> const cw = loopOf(lShapeCwSameStart(), RegionExtent::k_z_span);
    ASSERT_EQ(ccw.size(), cw.size());
    for (std::size_t i = 0; i < ccw.size(); ++i) {
        EXPECT_EQ(ccw[i].x_mm, cw[i].x_mm) << i;
        EXPECT_EQ(ccw[i].y_mm, cw[i].y_mm) << i;
        EXPECT_NEAR(ccw[i].normal_x, cw[i].normal_x, 1e-9) << i;
        EXPECT_NEAR(ccw[i].normal_y, cw[i].normal_y, 1e-9) << i;
    }
}

TEST(PolygonLoopWinding, BothAuthoringsShareTheirVerticesAndEdgeNormals) {
    std::vector<BoundaryLoopVertex> const ccw = loopOf(lShapeCcw(), RegionExtent::k_z_span);
    std::vector<BoundaryLoopVertex> const cw = loopOf(lShapeCwReversed(), RegionExtent::k_z_span);
    EXPECT_EQ(edgesOf(ccw), edgesOf(cw));
}

TEST(PolygonLoopWinding, ResampledLayerGapPolygonIsCcwForBothAuthorings) {
    for (std::vector<RegionPoint> const& pts : {lShapeCcw(), lShapeCwReversed()}) {
        std::vector<BoundaryLoopVertex> const loop = loopOf(pts, RegionExtent::k_layer_gap);
        expectCcwOutwardLoop(pts, loop);
        EXPECT_GT(loop.size(), pts.size() + 1);  // grid crossings were inserted
    }
}

TEST(PolygonLoopWinding, ResampledLayerOffsetPolygonIsCcwForBothAuthorings) {
    for (std::vector<RegionPoint> const& pts : {lShapeCcw(), lShapeCwReversed()}) {
        std::vector<BoundaryLoopVertex> const loop = loopOf(pts, RegionExtent::k_layer_offset);
        expectCcwOutwardLoop(pts, loop);
        EXPECT_GT(loop.size(), pts.size() + 1);
    }
}

TEST(PolygonLoopWinding, ResampledBothAuthoringsShareTheirVerticesAndEdgeNormals) {
    std::vector<BoundaryLoopVertex> const ccw = loopOf(lShapeCcw(), RegionExtent::k_layer_gap);
    std::vector<BoundaryLoopVertex> const cw =
        loopOf(lShapeCwReversed(), RegionExtent::k_layer_gap);
    EXPECT_EQ(edgesOf(ccw), edgesOf(cw));
}

TEST(PolygonLoopWinding, ClockwisePolygonWithTwoPointsStillGivesAnEmptyLoop) {
    std::vector<RegionPoint> const pts = {{.x_mm = 1000.0, .y_mm = 0.0},
                                          {.x_mm = 0.0, .y_mm = 0.0}};
    EXPECT_TRUE(loopOf(pts, RegionExtent::k_z_span).empty());
}

}  // namespace
}  // namespace unbound
