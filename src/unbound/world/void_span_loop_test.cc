/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// regionBoundaryLoop of a k_void k_z_span region (resampled per followed layer, with vertices
// where a layer crosses zlo or zhi) and solidIntervalsWithout.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 9;
constexpr double k_cell_mm = 2000.0;
constexpr double k_arc_mm = 300.0;

using HeightFn = std::function<double(double, double)>;

GameMap mapOf(std::vector<HeightFn> const& layers) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (HeightFn const& h : layers) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm, h));
    }
    return map;
}

// Adds a region of `shape` (an off-lattice quadrilateral or a circle, both around the origin).
Region& addRegion(GameMap* map, RegionShape shape, RegionSign sign, RegionExtent extent,
                  double z_min_mm, double z_max_mm) {
    Region r;
    r.shape = shape;
    r.sign = sign;
    r.extent = extent;
    r.z_min_mm = z_min_mm;
    r.z_max_mm = z_max_mm;
    if (shape == RegionShape::k_circle) {
        r.center_x_mm = 300.0;
        r.center_y_mm = -200.0;
        r.radius_mm = 3300.0;
    } else {
        r.first_point = static_cast<std::uint32_t>(map->region_points.size());
        r.point_count = 4;
        map->region_points.insert(
            map->region_points.end(),
            {{-3100.0, -2900.0}, {3300.0, -3100.0}, {2900.0, 3100.0}, {-3000.0, 3300.0}});
    }
    map->regions.push_back(r);
    buildRegionIndex(map);
    return map->regions.back();
}

double xOf(BoundaryLoopVertex const& v) { return v.x_mm.numerical_value_in(mm); }
double yOf(BoundaryLoopVertex const& v) { return v.y_mm.numerical_value_in(mm); }

double heightAt(GameMap const& map, std::size_t layer, double x, double y) {
    return layerSurfaceAt(map, layer, x * mm, y * mm).height_mm.numerical_value_in(mm);
}

bool crosses(double a, double b, double z) {
    return (a < z - 1e-6 && b > z + 1e-6) || (a > z + 1e-6 && b < z - 1e-6);
}

// The documented shape of a void z-span loop over `followed` layers.
void expectVoidSpanLoop(GameMap const& map, Region const& region,
                        std::vector<BoundaryLoopVertex> const& loop,
                        std::vector<std::size_t> const& followed) {
    double const zlo = std::min(region.z_min_mm, region.z_max_mm);
    double const zhi = std::max(region.z_min_mm, region.z_max_mm);
    ASSERT_GE(loop.size(), 4u);
    EXPECT_EQ(xOf(loop.front()), xOf(loop.back()));
    EXPECT_EQ(yOf(loop.front()), yOf(loop.back()));
    double area2 = 0.0;
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        area2 += xOf(loop[i]) * yOf(loop[i + 1]) - xOf(loop[i + 1]) * yOf(loop[i]);
    }
    EXPECT_GT(area2, 0.0) << "loop is not counter-clockwise";
    for (BoundaryLoopVertex const& v : loop) {
        EXPECT_EQ(v.z_bottom_mm.numerical_value_in(mm), zlo);
        EXPECT_EQ(v.z_top_mm.numerical_value_in(mm), zhi);
    }
    for (std::size_t i = 0; i + 1 < loop.size(); ++i) {
        double const ax = xOf(loop[i]);
        double const ay = yOf(loop[i]);
        double const bx = xOf(loop[i + 1]);
        double const by = yOf(loop[i + 1]);
        if (std::hypot(bx - ax, by - ay) < 1e-6) continue;
        for (std::size_t const layer : followed) {
            double const ha = heightAt(map, layer, ax, ay);
            double const hb = heightAt(map, layer, bx, by);
            double const hm = heightAt(map, layer, (ax + bx) / 2.0, (ay + by) / 2.0);
            EXPECT_NEAR(hm, (ha + hb) / 2.0, 0.01)
                << "layer " << layer << " bends between vertex " << i << " and " << i + 1;
            EXPECT_FALSE(crosses(ha, hb, zlo)) << "layer " << layer << " crosses zlo at " << i;
            EXPECT_FALSE(crosses(ha, hb, zhi)) << "layer " << layer << " crosses zhi at " << i;
        }
    }
}

// Plan positions of `loop`, for comparing two loops' vertex sequences.
std::vector<std::pair<double, double>> plan(std::vector<BoundaryLoopVertex> const& loop) {
    std::vector<std::pair<double, double>> out;
    for (BoundaryLoopVertex const& v : loop) out.emplace_back(xOf(v), yOf(v));
    return out;
}

// The loop of map.regions[0]'s shape following layer 0 alone (a k_layer_offset region on base layer
// 0): the lattice and diagonal resampling with no height crossing.
std::vector<BoundaryLoopVertex> layerZeroLoop(GameMap map) {
    Region& r = map.regions.at(0);
    r.sign = RegionSign::k_solid;
    r.extent = RegionExtent::k_layer_offset;
    r.base_layer = 0;
    r.z_min_mm = 0.0;
    r.z_max_mm = 1000.0;
    buildRegionIndex(&map);
    return regionBoundaryLoop(map, map.regions[0], k_arc_mm);
}

bool hasVertexAtHeight(GameMap const& map, std::vector<BoundaryLoopVertex> const& loop,
                       std::size_t layer, double z) {
    for (BoundaryLoopVertex const& v : loop) {
        if (std::abs(heightAt(map, layer, xOf(v), yOf(v)) - z) < 0.01) return true;
    }
    return false;
}

constexpr RegionShape k_shapes[] = {RegionShape::k_polygon, RegionShape::k_circle};

double slope(double x, double) { return 0.25 * x + 1000.0; }  // -1000 .. 3000 over the map

TEST(VoidZSpanLoopTest, OnAFlatLayerOnlyTheLatticeResamplingIsAdded) {
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({[](double, double) { return 0.0; }});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, 500.0, 1500.0);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_arc_mm);
        expectVoidSpanLoop(map, r, loop, {0});
        EXPECT_EQ(plan(loop), plan(layerZeroLoop(map)));
    }
}

TEST(VoidZSpanLoopTest, ASlopedLayerCrossingNeitherHeightAddsNoCrossing) {
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({slope});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, -5000.0, 5000.0);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_arc_mm);
        expectVoidSpanLoop(map, r, loop, {0});
        EXPECT_EQ(plan(loop), plan(layerZeroLoop(map)));
    }
}

TEST(VoidZSpanLoopTest, ASlopedLayerCrossingZloGetsAVertexAtZlo) {
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({slope});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, 500.0, 5000.0);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_arc_mm);
        expectVoidSpanLoop(map, r, loop, {0});
        EXPECT_TRUE(hasVertexAtHeight(map, loop, 0, 500.0));
    }
}

TEST(VoidZSpanLoopTest, ASlopedLayerCrossingZhiGetsAVertexAtZhi) {
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({slope});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, -5000.0, 1700.0);
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_arc_mm);
        expectVoidSpanLoop(map, r, loop, {0});
        EXPECT_TRUE(hasVertexAtHeight(map, loop, 0, 1700.0));
    }
}

TEST(VoidZSpanLoopTest, TwoLayersWithDifferentDiagonalsAreBothFollowed) {
    // Saddle-ish bumps whose least-deviation diagonals differ between the two layers.
    HeightFn const lower = [](double x, double y) {
        return 600.0 * std::sin(x / 2500.0) + 400.0 * std::cos(y / 1900.0);
    };
    HeightFn const upper = [](double x, double y) {
        return 3000.0 + 700.0 * std::cos(x / 2100.0 + 0.7) * std::sin(y / 2700.0 + 0.3);
    };
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({lower, upper});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, 200.0, 3100.0);
        expectVoidSpanLoop(map, r, regionBoundaryLoop(map, r, k_arc_mm), {0, 1});
    }
}

TEST(VoidZSpanLoopTest, ALayerWithAnotherGridSizeIsNotFollowed) {
    for (RegionShape const shape : k_shapes) {
        GameMap map = mapOf({slope});
        Region const r =
            addRegion(&map, shape, RegionSign::k_void, RegionExtent::k_z_span, 500.0, 5000.0);
        std::vector<BoundaryLoopVertex> const alone = regionBoundaryLoop(map, r, k_arc_mm);
        // A coarser layer whose surface crosses zlo inside the shape.
        map.layers.push_back(map_fixtures_detail::buildLayer(
            5, 5, 2.0 * k_cell_mm, [](double x, double y) { return 3000.0 + 0.4 * x - 0.3 * y; }));
        buildRegionIndex(&map);
        std::vector<BoundaryLoopVertex> const with_coarse = regionBoundaryLoop(map, r, k_arc_mm);
        EXPECT_EQ(plan(with_coarse), plan(alone));
    }
}

TEST(VoidZSpanLoopTest, SwappedZMinAndZMaxGiveTheSameLoop) {
    for (RegionShape const shape : k_shapes) {
        GameMap a = mapOf({slope});
        GameMap b = mapOf({slope});
        Region const ra =
            addRegion(&a, shape, RegionSign::k_void, RegionExtent::k_z_span, 500.0, 1700.0);
        Region const rb =
            addRegion(&b, shape, RegionSign::k_void, RegionExtent::k_z_span, 1700.0, 500.0);
        std::vector<BoundaryLoopVertex> const la = regionBoundaryLoop(a, ra, k_arc_mm);
        std::vector<BoundaryLoopVertex> const lb = regionBoundaryLoop(b, rb, k_arc_mm);
        expectVoidSpanLoop(b, rb, lb, {0});
        EXPECT_EQ(plan(la), plan(lb));
    }
}

TEST(VoidZSpanLoopTest, ASolidZSpanLoopOfTheSameShapeHoldsExactlyItsBaseVertices) {
    GameMap map = mapOf({slope});
    Region const r = addRegion(&map, RegionShape::k_polygon, RegionSign::k_solid,
                               RegionExtent::k_z_span, 500.0, 1700.0);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, k_arc_mm);
    ASSERT_EQ(loop.size(), 5u);
    for (std::size_t i = 0; i < 4; ++i) {
        EXPECT_EQ(xOf(loop[i]), map.region_points[i].x_mm);
        EXPECT_EQ(yOf(loop[i]), map.region_points[i].y_mm);
    }
}

TEST(VoidZSpanLoopTest, ALayerExactlyAtZloAlongAWholeEdgeAddsNoCrossing) {
    // The plane is 500 mm along x = 2000; the square's east edge runs there.
    GameMap map = mapOf({[](double x, double) { return 0.25 * x; }});
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = RegionSign::k_void;
    r.extent = RegionExtent::k_z_span;
    r.z_min_mm = 500.0;
    r.z_max_mm = 5000.0;
    r.first_point = 0;
    r.point_count = 4;
    map.region_points = {
        {-2700.0, -2300.0}, {2000.0, -2300.0}, {2000.0, 2500.0}, {-2700.0, 2500.0}};
    map.regions.push_back(r);
    buildRegionIndex(&map);
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, map.regions[0], k_arc_mm);
    expectVoidSpanLoop(map, map.regions[0], loop, {0});
    EXPECT_EQ(plan(loop), plan(layerZeroLoop(map)));
}

// --- solidIntervalsWithout ------------------------------------------------------------------

void expectSameIntervals(std::vector<SolidInterval> const& got,
                         std::vector<SolidInterval> const& want) {
    ASSERT_EQ(got.size(), want.size());
    for (std::size_t i = 0; i < got.size(); ++i) {
        ASSERT_EQ(got[i].lower.has_value(), want[i].lower.has_value());
        ASSERT_EQ(got[i].upper.has_value(), want[i].upper.has_value());
        if (got[i].lower) {
            EXPECT_EQ(got[i].lower->height_mm.numerical_value_in(mm),
                      want[i].lower->height_mm.numerical_value_in(mm));
            EXPECT_EQ(got[i].lower->face, want[i].lower->face);
        }
        if (got[i].upper) {
            EXPECT_EQ(got[i].upper->height_mm.numerical_value_in(mm),
                      want[i].upper->height_mm.numerical_value_in(mm));
            EXPECT_EQ(got[i].upper->face, want[i].upper->face);
        }
    }
}

TEST(SolidIntervalsWithoutTest, IsTheColumnOfTheMapWithoutThatRegion) {
    GameMap without = mapOf({slope});
    buildRegionIndex(&without);
    GameMap with = without;
    addRegion(&with, RegionShape::k_polygon, RegionSign::k_void, RegionExtent::k_z_span, 500.0,
              5000.0);
    for (double const x : {-1500.0, 0.0, 2500.0}) {
        SCOPED_TRACE(x);
        expectSameIntervals(solidIntervalsWithout(with, x * mm, 100.0 * mm, 0),
                            solidIntervals(without, x * mm, 100.0 * mm));
    }
}

TEST(SolidIntervalsWithoutTest, ANamelessRegionOrAPointOutsideItGivesSolidIntervals) {
    GameMap map = mapOf({slope});
    addRegion(&map, RegionShape::k_polygon, RegionSign::k_void, RegionExtent::k_z_span, 500.0,
              5000.0);
    expectSameIntervals(solidIntervalsWithout(map, 0.0 * mm, 0.0 * mm, 7),
                        solidIntervals(map, 0.0 * mm, 0.0 * mm));
    expectSameIntervals(solidIntervalsWithout(map, 6000.0 * mm, 6000.0 * mm, 0),
                        solidIntervals(map, 6000.0 * mm, 6000.0 * mm));
}

}  // namespace
}  // namespace unbound
