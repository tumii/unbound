/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The bounded-pair predicates of layer_pair.hpp: which layers form a bounded pair, which regions
// are its footprints, and which grid samples of the pair are in use. Samples between "touched"
// and "more than two cells off" are never pinned.

#include "src/unbound/world/layer_pair.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound {
namespace {

// 17x17 samples 2 m apart: lattice lines at every even metre from -16 m to 16 m.
constexpr std::uint32_t k_n = 17;
constexpr double k_cell_mm = 2000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;

double latticeMm(std::uint32_t i) { return static_cast<double>(i) * k_cell_mm - k_half_mm; }

// `count` flat layers (ground 0, then 3 m, 4 m, 7 m, 8 m, ...), none flagged.
GameMap layeredMap(std::size_t count) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (std::size_t i = 0; i < count; ++i) {
        double const h = i == 0 ? 0.0
                                : 3000.0 * static_cast<double>((i + 1) / 2) +
                                      1000.0 * static_cast<double>(i / 2);
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    buildRegionIndex(&map);
    return map;
}

Region polygon(GameMap* map, std::vector<RegionPoint> const& points, RegionSign sign,
               RegionExtent extent, std::uint32_t base_layer) {
    Region r;
    r.shape = RegionShape::k_polygon;
    r.sign = sign;
    r.extent = extent;
    r.base_layer = base_layer;
    r.first_point = static_cast<std::uint32_t>(map->region_points.size());
    r.point_count = static_cast<std::uint32_t>(points.size());
    map->region_points.insert(map->region_points.end(), points.begin(), points.end());
    if (extent != RegionExtent::k_layer_gap) {
        r.z_min_mm = 0.0;
        r.z_max_mm = 1000.0;
    }
    return r;
}

Region square(GameMap* map, double x0, double y0, double x1, double y1, RegionSign sign,
              RegionExtent extent, std::uint32_t base_layer) {
    return polygon(map, {{x0, y0}, {x1, y0}, {x1, y1}, {x0, y1}}, sign, extent, base_layer);
}

Region circle(double cx, double cy, double radius, RegionSign sign, std::uint32_t base_layer) {
    Region r;
    r.shape = RegionShape::k_circle;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    r.center_x_mm = cx;
    r.center_y_mm = cy;
    r.radius_mm = radius;
    return r;
}

Region wall(double ax, double ay, double bx, double by, double half_width, RegionSign sign,
            std::uint32_t base_layer) {
    Region r;
    r.shape = RegionShape::k_wall;
    r.sign = sign;
    r.extent = RegionExtent::k_layer_gap;
    r.base_layer = base_layer;
    r.ax_mm = ax;
    r.ay_mm = ay;
    r.bx_mm = bx;
    r.by_mm = by;
    r.half_width_mm = half_width;
    return r;
}

Region solidGapSquare(GameMap* map, std::uint32_t base_layer) {
    return square(map, -5300.0, -5300.0, 5300.0, 5300.0, RegionSign::k_solid,
                  RegionExtent::k_layer_gap, base_layer);
}

// --- boundedPairCeiling ------------------------------------------------------

TEST(BoundedPairCeiling, BothLayersOfAFlaggedPairGiveTheOddLayer) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(map, 1), std::optional<std::size_t>{1});
    EXPECT_EQ(boundedPairCeiling(map, 2), std::optional<std::size_t>{1});
}

TEST(BoundedPairCeiling, LayerZeroIsNeverInAPair) {
    GameMap map = layeredMap(3);
    map.layers[0].pair_bounded = true;
    map.layers[1].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(map, 0), std::nullopt);
}

TEST(BoundedPairCeiling, UnflaggedPairHasNoCeiling) {
    GameMap const map = layeredMap(3);
    for (std::size_t i = 0; i < 4; ++i) EXPECT_EQ(boundedPairCeiling(map, i), std::nullopt) << i;
}

TEST(BoundedPairCeiling, FlaggedEvenLayerMakesNoPair) {
    GameMap map = layeredMap(5);
    map.layers[2].pair_bounded = true;
    for (std::size_t i = 0; i < 5; ++i) EXPECT_EQ(boundedPairCeiling(map, i), std::nullopt) << i;
}

TEST(BoundedPairCeiling, FlaggedTopLayerWithoutLayerAboveMakesNoPair) {
    GameMap map = layeredMap(2);
    map.layers[1].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(map, 1), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(map, 2), std::nullopt);
}

TEST(BoundedPairCeiling, OnlyTheFlaggedOfTwoStackedPairs) {
    GameMap lower = layeredMap(5);
    lower.layers[1].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(lower, 1), std::optional<std::size_t>{1});
    EXPECT_EQ(boundedPairCeiling(lower, 2), std::optional<std::size_t>{1});
    EXPECT_EQ(boundedPairCeiling(lower, 3), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(lower, 4), std::nullopt);

    GameMap upper = layeredMap(5);
    upper.layers[3].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(upper, 1), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(upper, 2), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(upper, 3), std::optional<std::size_t>{3});
    EXPECT_EQ(boundedPairCeiling(upper, 4), std::optional<std::size_t>{3});
}

TEST(BoundedPairCeiling, IndexAtOrBeyondTheLayerCountIsNoLayer) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    EXPECT_EQ(boundedPairCeiling(map, 3), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(map, 4), std::nullopt);
    EXPECT_EQ(boundedPairCeiling(map, 1000), std::nullopt);
}

TEST(BoundedPairCeiling, MapWithoutLayersHasNoPair) {
    GameMap const map;
    for (std::size_t i = 0; i < 3; ++i) EXPECT_EQ(boundedPairCeiling(map, i), std::nullopt) << i;
}

// --- isBoundedPairFootprint --------------------------------------------------

TEST(IsBoundedPairFootprint, SolidLayerGapOnTheCeilingOfEachShape) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    for (Region const& r :
         {solidGapSquare(&map, 1), circle(0.0, 0.0, 4000.0, RegionSign::k_solid, 1),
          wall(-4000.0, 0.0, 4000.0, 1000.0, 1500.0, RegionSign::k_solid, 1)}) {
        EXPECT_TRUE(isBoundedPairFootprint(map, r)) << static_cast<int>(r.shape);
    }
}

TEST(IsBoundedPairFootprint, OtherSignOrExtentOnTheCeilingIsNot) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    EXPECT_FALSE(isBoundedPairFootprint(map, circle(0.0, 0.0, 4000.0, RegionSign::k_void, 1)));
    EXPECT_FALSE(
        isBoundedPairFootprint(map, square(&map, -1000.0, -1000.0, 1000.0, 1000.0,
                                           RegionSign::k_solid, RegionExtent::k_layer_offset, 1)));
    EXPECT_FALSE(
        isBoundedPairFootprint(map, square(&map, -1000.0, -1000.0, 1000.0, 1000.0,
                                           RegionSign::k_solid, RegionExtent::k_z_span, 1)));
}

TEST(IsBoundedPairFootprint, SolidLayerGapOffTheBoundedCeilingIsNot) {
    GameMap map = layeredMap(5);
    map.layers[1].pair_bounded = true;
    map.layers[4].pair_bounded = true;  // a flagged even layer: no pair
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 0)));    // layer 0
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 2)));    // pair's upper layer
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 3)));    // unflagged ceiling
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 4)));    // flagged even layer
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 5)));    // beyond the layers
    EXPECT_FALSE(isBoundedPairFootprint(map, solidGapSquare(&map, 100)));  // far beyond
    EXPECT_TRUE(isBoundedPairFootprint(map, solidGapSquare(&map, 1)));
}

TEST(IsBoundedPairFootprint, FootprintShapeIsWhereTheSimHasTheSlab) {
    for (int shape = 0; shape < 3; ++shape) {
        SCOPED_TRACE(shape);
        GameMap map = layeredMap(3);
        map.layers[1].pair_bounded = true;
        Region const r =
            shape == 0   ? solidGapSquare(&map, 1)
            : shape == 1 ? circle(700.0, -300.0, 5300.0, RegionSign::k_solid, 1)
                         : wall(-6000.0, -1000.0, 5000.0, 2000.0, 1700.0, RegionSign::k_solid, 1);
        map.regions.push_back(r);
        buildRegionIndex(&map);
        ASSERT_TRUE(isBoundedPairFootprint(map, map.regions[0]));
        for (double y = -15'700.0; y < 16'000.0; y += 1300.0) {
            for (double x = -15'900.0; x < 16'000.0; x += 1300.0) {
                bool const inside = pointInRegionFootprint(map, map.regions[0], x, y);
                std::size_t const intervals = solidIntervals(map, x * mm, y * mm).size();
                EXPECT_EQ(intervals, inside ? 2u : 1u) << x << "," << y;
            }
        }
    }
}

// --- pairSampleInUse ---------------------------------------------------------

struct Box {
    double x0, y0, x1, y1;
};

// Every corner of every cell a point of `r`'s shape (sampled on and inside the cell's closed
// square) lies in is in use; every sample more than two cells off `box` in x or y is not.
void expectInUseRelations(GameMap const& map, Region const& r, Box box) {
    for (std::uint32_t cy = 0; cy + 1 < k_n; ++cy) {
        for (std::uint32_t cx = 0; cx + 1 < k_n; ++cx) {
            bool touched = false;
            for (int j = 0; j <= 20 && !touched; ++j) {
                for (int i = 0; i <= 20 && !touched; ++i) {
                    touched = pointInRegionFootprint(map, r, latticeMm(cx) + k_cell_mm * i / 20.0,
                                                     latticeMm(cy) + k_cell_mm * j / 20.0);
                }
            }
            if (!touched) continue;
            for (std::uint32_t dy = 0; dy < 2; ++dy) {
                for (std::uint32_t dx = 0; dx < 2; ++dx) {
                    EXPECT_TRUE(pairSampleInUse(map, 1, cx + dx, cy + dy))
                        << "corner " << cx + dx << "," << cy + dy << " of touched cell " << cx
                        << "," << cy;
                }
            }
        }
    }
    double const far = 2.0 * k_cell_mm;
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            double const x = latticeMm(ix);
            double const y = latticeMm(iy);
            bool const off = x < box.x0 - far - 1e-6 || x > box.x1 + far + 1e-6 ||
                             y < box.y0 - far - 1e-6 || y > box.y1 + far + 1e-6;
            if (off) EXPECT_FALSE(pairSampleInUse(map, 1, ix, iy)) << ix << "," << iy;
        }
    }
}

TEST(PairSampleInUse, EachShapeOnAndOffLatticeLines) {
    struct Case {
        char const* name;
        int shape;  // 0 polygon, 1 circle, 2 wall
        double a;   // polygon half side / circle radius / wall half width
    };
    for (Case const c :
         {Case{"square off lattice", 0, 5300.0}, Case{"square on lattice", 0, 6000.0},
          Case{"circle off lattice", 1, 5300.0}, Case{"circle on lattice", 1, 6000.0},
          Case{"wall off lattice", 2, 1700.0}, Case{"wall on lattice", 2, 2000.0}}) {
        SCOPED_TRACE(c.name);
        GameMap map = layeredMap(3);
        map.layers[1].pair_bounded = true;
        Box box{};
        if (c.shape == 0) {
            map.regions.push_back(square(&map, -c.a, -c.a, c.a, c.a, RegionSign::k_solid,
                                         RegionExtent::k_layer_gap, 1));
            box = {-c.a, -c.a, c.a, c.a};
        } else if (c.shape == 1) {
            map.regions.push_back(circle(0.0, 0.0, c.a, RegionSign::k_solid, 1));
            box = {-c.a, -c.a, c.a, c.a};
        } else {
            map.regions.push_back(wall(-4000.0, 0.0, 4000.0, 0.0, c.a, RegionSign::k_solid, 1));
            box = {-4000.0 - c.a, -c.a, 4000.0 + c.a, c.a};
        }
        buildRegionIndex(&map);
        expectInUseRelations(map, map.regions[0], box);
    }
}

TEST(PairSampleInUse, FootprintAtTheGridCornerReachesTheBorderSamples) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    map.regions.push_back(square(&map, -16'000.0, -16'000.0, -12'700.0, -12'700.0,
                                 RegionSign::k_solid, RegionExtent::k_layer_gap, 1));
    buildRegionIndex(&map);
    expectInUseRelations(map, map.regions[0], {-16'000.0, -16'000.0, -12'700.0, -12'700.0});
    EXPECT_TRUE(pairSampleInUse(map, 1, 0, 0));
}

void expectNoneInUse(GameMap const& map, std::size_t ceiling) {
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            EXPECT_FALSE(pairSampleInUse(map, ceiling, ix, iy)) << ix << "," << iy;
        }
    }
}

TEST(PairSampleInUse, NoneOnAnUnflaggedCeiling) {
    GameMap map = layeredMap(3);
    map.regions.push_back(solidGapSquare(&map, 1));
    buildRegionIndex(&map);
    expectNoneInUse(map, 1);
}

TEST(PairSampleInUse, NoneForAPairWithoutFootprint) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    buildRegionIndex(&map);
    expectNoneInUse(map, 1);
}

TEST(PairSampleInUse, NoneForAVoidRegionAlone) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    map.regions.push_back(circle(0.0, 0.0, 15'000.0, RegionSign::k_void, 1));
    buildRegionIndex(&map);
    expectNoneInUse(map, 1);
}

TEST(PairSampleInUse, NoneForAFootprintOfAnotherPair) {
    GameMap map = layeredMap(5);
    map.layers[1].pair_bounded = true;
    map.layers[3].pair_bounded = true;
    map.regions.push_back(solidGapSquare(&map, 3));
    buildRegionIndex(&map);
    expectNoneInUse(map, 1);
}

TEST(PairSampleInUse, NoneWhenTheLayerIsNotABoundedCeiling) {
    GameMap map = layeredMap(3);
    map.layers[1].pair_bounded = true;
    map.regions.push_back(solidGapSquare(&map, 1));
    buildRegionIndex(&map);
    expectNoneInUse(map, 0);
    expectNoneInUse(map, 2);
    expectNoneInUse(map, 3);
}

TEST(PairSampleInUse, NoneOnAMapWithoutLayers) {
    GameMap const map;
    EXPECT_FALSE(pairSampleInUse(map, 1, 0, 0));
}

}  // namespace
}  // namespace unbound
