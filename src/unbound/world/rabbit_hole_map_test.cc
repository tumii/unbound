/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The baked maps/ubd_rabbit_hole.ubdmap against the generator's "Map contract"
// (maps/ubd_rabbit_hole_source/gen_rabbit_hole.py), every bullet as a relation. No hill amplitude,
// tunnel profile, pad height or orb position is pinned: the map is retuned by hand.
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/paint_outline.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_bounds.hpp"
#include "src/unbound/world/structure_contains.hpp"
#include "src/unbound/world/structure_footprint.hpp"
#include "src/unbound/world/terrain_paint.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/structure/layer_style.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr double k_quant_mm = 4.0;  // one 16-bit quantisation step

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/ubd_rabbit_hole.ubdmap");
    return k_map;
}

double layerMm(std::size_t layer, double x_mm, double y_mm) {
    return layerSurfaceAt(rabbitHole(), layer, x_mm * mm, y_mm * mm)
        .height_mm.numerical_value_in(mm);
}

double heightMm(MapLayer const& layer, std::uint32_t ix, std::uint32_t iy) {
    return static_cast<double>(
               layer.heights_m[static_cast<std::size_t>(iy) * layer.grid_width + ix]) *
           1000.0;
}

TEST(RabbitHoleMapTest, HasThreeLayersOverNineHundredMetresAtOneMetreCells) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_DOUBLE_EQ(map.width_m, 900.0);
    EXPECT_DOUBLE_EQ(map.depth_m, 900.0);
    EXPECT_DOUBLE_EQ(map.cell_size_m, 1.0);
    for (MapLayer const& layer : map.layers) {
        EXPECT_EQ(layer.grid_width, 901u);
        EXPECT_EQ(layer.grid_height, 901u);
        EXPECT_EQ(layer.heights_m.size(), 901u * 901u);
    }
}

TEST(RabbitHoleMapTest, PlayBoundsAreTheCentredSquareOfHalfWidthThreeHundredFiftyMetres) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    EXPECT_EQ(map.play_bounds->shape, PlayBoundsShape::k_rectangle);
    EXPECT_DOUBLE_EQ(map.play_bounds->min_x_mm, -350000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->max_x_mm, 350000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->min_y_mm, -350000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->max_y_mm, 350000.0);
}

TEST(RabbitHoleMapTest, EverySampleKeepsTheLayerOrder) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    int violations = 0;
    for (std::uint32_t iy = 0; iy < map.layers[0].grid_height; ++iy) {
        for (std::uint32_t ix = 0; ix < map.layers[0].grid_width; ++ix) {
            double const l0 = heightMm(map.layers[0], ix, iy);
            double const l1 = heightMm(map.layers[1], ix, iy);
            double const l2 = heightMm(map.layers[2], ix, iy);
            if (!(l0 <= l1 && l1 <= l2)) {
                if (++violations <= 5)
                    ADD_FAILURE() << "order broken at sample " << ix << "," << iy;
            }
        }
    }
    EXPECT_EQ(violations, 0);
}

TEST(RabbitHoleMapTest, EveryLayerIsMirrorSymmetricInXAndY) {
    GameMap const& map = rabbitHole();
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        MapLayer const& layer = map.layers[li];
        std::uint32_t const w = layer.grid_width, h = layer.grid_height;
        double worst_x = 0.0, worst_y = 0.0;
        for (std::uint32_t iy = 0; iy < h; ++iy) {
            for (std::uint32_t ix = 0; ix < w; ++ix) {
                double const v = heightMm(layer, ix, iy);
                worst_x = std::max(worst_x, std::abs(v - heightMm(layer, w - 1 - ix, iy)));
                worst_y = std::max(worst_y, std::abs(v - heightMm(layer, ix, h - 1 - iy)));
            }
        }
        EXPECT_LE(worst_x, k_quant_mm + 1e-3) << "layer " << li << " under x -> -x";
        EXPECT_LE(worst_y, k_quant_mm + 1e-3) << "layer " << li << " under y -> -y";
    }
}

struct Box {
    double lo_x = 1e300, hi_x = -1e300, lo_y = 1e300, hi_y = -1e300;  // mm
};

Box boxOf(GameMap const& map, Region const& r) {
    Box b;
    for (std::uint32_t i = 0; i < r.point_count; ++i) {
        RegionPoint const& v = map.region_points[r.first_point + i];
        b = {std::min(b.lo_x, v.x_mm), std::max(b.hi_x, v.x_mm), std::min(b.lo_y, v.y_mm),
             std::max(b.hi_y, v.y_mm)};
    }
    return b;
}

// Every vertex of a, mirrored by (mx, my) in {-1, 1}, lies within 1 mm of a vertex of b, and
// both have the same vertex count.
bool isMirrorOf(GameMap const& map, Region const& a, Region const& b, double mx, double my) {
    if (a.shape != RegionShape::k_polygon || b.shape != RegionShape::k_polygon) return false;
    if (a.point_count != b.point_count) return false;
    for (std::uint32_t i = 0; i < a.point_count; ++i) {
        RegionPoint const& v = map.region_points[a.first_point + i];
        bool found = false;
        for (std::uint32_t j = 0; j < b.point_count && !found; ++j) {
            RegionPoint const& u = map.region_points[b.first_point + j];
            found = std::abs(mx * v.x_mm - u.x_mm) <= 1.0 && std::abs(my * v.y_mm - u.y_mm) <= 1.0;
        }
        if (!found) return false;
    }
    return true;
}

/// \brief The footprint of the bounded pair: the last region. \pre The map has regions.
Region const& roof() { return rabbitHole().regions.back(); }

bool inRoof(double x_mm, double y_mm) {
    return pointInRegionFootprint(rabbitHole(), roof(), x_mm, y_mm);
}

TEST(RabbitHoleMapTest, LayerOneAloneIsBounded) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_FALSE(map.layers[0].pair_bounded);
    EXPECT_TRUE(map.layers[1].pair_bounded);
    EXPECT_FALSE(map.layers[2].pair_bounded);
}

TEST(RabbitHoleMapTest, SixMouthsThenTheShaftThenFourSkatePitsThenTheUnstyledFootprintLast) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.regions.size(), 12u);
    for (std::size_t i = 0; i < 7; ++i) {
        Region const& r = map.regions[i];
        EXPECT_EQ(r.sign, RegionSign::k_void) << "region " << i;
        EXPECT_EQ(r.extent, RegionExtent::k_layer_gap) << "region " << i;
        EXPECT_EQ(r.base_layer, 1u) << "region " << i;
        EXPECT_TRUE(r.style.has_value()) << "region " << i;
        EXPECT_FALSE(isBoundedPairFootprint(map, r)) << "region " << i;
        if (i < 6) EXPECT_EQ(r.shape, RegionShape::k_polygon) << "region " << i;
    }
    // Order main +x, main -x, NE, NW, SE, SW: the main pair shares one colour, each cross mouth
    // has its own, and each mouth mirrors its partners.
    ASSERT_TRUE(map.regions[0].style.has_value() && map.regions[2].style.has_value());
    EXPECT_EQ(map.regions[0].style, map.regions[1].style);
    for (std::size_t i = 2; i < 6; ++i) {
        EXPECT_NE(map.regions[i].style, map.regions[0].style) << "region " << i;
        for (std::size_t j = i + 1; j < 6; ++j)
            EXPECT_NE(map.regions[i].style, map.regions[j].style) << i << " vs " << j;
    }
    EXPECT_TRUE(isMirrorOf(map, map.regions[0], map.regions[1], -1.0, 1.0));
    EXPECT_TRUE(isMirrorOf(map, map.regions[2], map.regions[3], -1.0, 1.0));
    EXPECT_TRUE(isMirrorOf(map, map.regions[4], map.regions[5], -1.0, 1.0));
    EXPECT_TRUE(isMirrorOf(map, map.regions[2], map.regions[4], 1.0, -1.0));
    EXPECT_TRUE(isMirrorOf(map, map.regions[3], map.regions[5], 1.0, -1.0));
    Region const& shaft = map.regions[6];
    ASSERT_EQ(shaft.shape, RegionShape::k_circle);
    EXPECT_DOUBLE_EQ(shaft.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(shaft.center_y_mm, 0.0);
    EXPECT_DOUBLE_EQ(shaft.radius_mm, 3000.0);
    for (std::size_t i = 7; i < 11; ++i) {
        Region const& pit = map.regions[i];
        EXPECT_EQ(pit.shape, RegionShape::k_polygon) << "region " << i;
        EXPECT_EQ(pit.sign, RegionSign::k_void) << "region " << i;
        EXPECT_EQ(pit.extent, RegionExtent::k_z_span) << "region " << i;
        EXPECT_EQ(pit.base_layer, 0u) << "region " << i;
        EXPECT_FALSE(pit.style.has_value()) << "region " << i;
        EXPECT_FALSE(isBoundedPairFootprint(map, pit)) << "region " << i;
    }
    Region const& footprint = map.regions[11];
    EXPECT_TRUE(isBoundedPairFootprint(map, footprint));
    EXPECT_EQ(footprint.shape, RegionShape::k_polygon);
    EXPECT_EQ(footprint.sign, RegionSign::k_solid);
    EXPECT_EQ(footprint.extent, RegionExtent::k_layer_gap);
    EXPECT_EQ(footprint.base_layer, 1u);
    EXPECT_FALSE(footprint.style.has_value());
}

// Inside the footprint at least 1 m from its border: the point and its neighbours a hair under
// 1 m away in eight directions (a point exactly 1 m off the border meets the contract).
bool inRoofWithMetreMargin(double x_mm, double y_mm) {
    constexpr double k_r = 999.0;
    constexpr double k_d = k_r * 0.70710678;
    for (std::array<double, 2> const d : {std::array{0.0, 0.0},
                                          {k_r, 0.0},
                                          {-k_r, 0.0},
                                          {0.0, k_r},
                                          {0.0, -k_r},
                                          {k_d, k_d},
                                          {k_d, -k_d},
                                          {-k_d, k_d},
                                          {-k_d, -k_d}}) {
        if (!inRoof(x_mm + d[0], y_mm + d[1])) return false;
    }
    return true;
}

// The outermost sample of each tunnel class, named by the map contract: the main tunnel's ends
// and the cross tunnels' ends, each on the axis and at both band edges. The mouth polygons reach a
// metre past the band's end, where no tunnel sample lies; their vertices lie inside the footprint.
TEST(RabbitHoleMapTest, EveryTunnelClassAtItsOutermostSampleLiesInsideTheFootprint) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const d : {-5000.0, 0.0, 5000.0}) {
            EXPECT_TRUE(inRoofWithMetreMargin(sx * 100000.0, d)) << "main tunnel end " << sx;
        }
        for (double const sy : {-1.0, 1.0}) {
            for (double const d : {-3000.0, 0.0, 3000.0}) {
                EXPECT_TRUE(inRoofWithMetreMargin(sx * 50000.0 + d, sy * 37500.0))
                    << "cross tunnel end";
            }
        }
    }
    GameMap const& map = rabbitHole();
    for (std::size_t i = 0; i < 6; ++i) {
        Region const& r = map.regions[i];
        for (std::uint32_t k = 0; k < r.point_count; ++k) {
            RegionPoint const& v = map.region_points[r.first_point + k];
            EXPECT_TRUE(inRoof(v.x_mm, v.y_mm))
                << "mouth " << i << " at " << v.x_mm << "," << v.y_mm;
        }
    }
}

// Map contract "Mouths": a mouth spans its tunnel's band |d| <= w, its inner edge (the lip) lies
// inward of the band's end and its outer edge lies past it. Order main +x, main -x, NE, NW, SE, SW.
TEST(RabbitHoleMapTest, EachMouthSpansItsTunnelBandFromInsideToPastTheBandEnd) {
    struct Band {
        double sx, sy;    // the tunnel's outward direction: main along x, cross along y
        bool along_x;     // a measured along x (main) or along y (cross)
        double offset;    // the tunnel axis' fixed coordinate
        double w, a_end;  // half-width and band end, mm
    };
    constexpr std::array<Band, 6> k_bands = {{
        {1.0, 0.0, true, 0.0, 5000.0, 100000.0},
        {-1.0, 0.0, true, 0.0, 5000.0, 100000.0},
        {0.0, 1.0, false, 50000.0, 3000.0, 37500.0},
        {0.0, 1.0, false, -50000.0, 3000.0, 37500.0},
        {0.0, -1.0, false, 50000.0, 3000.0, 37500.0},
        {0.0, -1.0, false, -50000.0, 3000.0, 37500.0},
    }};
    GameMap const& map = rabbitHole();
    ASSERT_GE(map.regions.size(), 6u);
    for (std::size_t i = 0; i < 6; ++i) {
        Band const& b = k_bands[i];
        Region const& r = map.regions[i];
        ASSERT_EQ(r.shape, RegionShape::k_polygon) << "mouth " << i;
        double a_min = 1e12, a_max = -1e12;
        for (std::uint32_t k = 0; k < r.point_count; ++k) {
            RegionPoint const& v = map.region_points[r.first_point + k];
            double const a = b.along_x ? b.sx * v.x_mm : b.sy * v.y_mm;
            double const d = b.along_x ? v.y_mm - b.offset : v.x_mm - b.offset;
            EXPECT_LE(std::abs(d), b.w + 1.0) << "mouth " << i << " vertex " << k;
            a_min = std::min(a_min, a);
            a_max = std::max(a_max, a);
        }
        EXPECT_LT(a_min, b.a_end) << "mouth " << i << ": the lip lies inward of the band end";
        EXPECT_GT(a_min, 0.0) << "mouth " << i << ": the lip lies on the outward side";
        EXPECT_GT(a_max, b.a_end) << "mouth " << i << ": the outer edge lies past the band end";
    }
}

// grid(): a tunnel sample (the cavern, every tunnel and trench) has its floor on layer 0 below its
// ceiling on layer 1; every other sample has layers 0 and 1 equal. So every sample with l0 below
// l1 is a tunnel sample, and each must lie in the footprint 1 m clear of its border.
TEST(RabbitHoleMapTest, EverySampleWithAVoidBetweenLayersZeroAndOneLiesInsideTheFootprint) {
    GameMap const& map = rabbitHole();
    std::uint32_t const w = map.layers[0].grid_width, h = map.layers[0].grid_height;
    double const half = (w - 1) / 2.0;
    int tunnel = 0, faults = 0;
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            if (heightMm(map.layers[1], ix, iy) - heightMm(map.layers[0], ix, iy) <= k_quant_mm)
                continue;
            ++tunnel;
            double const x = (ix - half) * map.cell_size_m * 1000.0,
                         y = (iy - half) * map.cell_size_m * 1000.0;
            if (!inRoofWithMetreMargin(x, y) && ++faults <= 5)
                ADD_FAILURE() << "tunnel sample " << x << "," << y << " not 1 m inside";
        }
    }
    EXPECT_GT(tunnel, 0);
    EXPECT_EQ(faults, 0);
}

// An empty loop means the region's walls have nothing to draw (an unresolvable span somewhere).
TEST(RabbitHoleMapTest, EveryRegionHasADrawableBoundaryLoop) {
    GameMap const& map = rabbitHole();
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        EXPECT_FALSE(regionBoundaryLoop(map, map.regions[i], 500.0).empty()) << "region " << i;
    }
}

// The flat apron around the hill: inside the central ellipse, off the hill's foot, outside the
// footprint and away from every tunnel, trench and pad, one point per quadrant, at +1000 mm on
// every layer.
TEST(RabbitHoleMapTest, TheApronAroundTheHillLiesAtOneMetre) {
    struct Pt {
        double x_mm, y_mm;
    };
    for (Pt const p : {Pt{20000.0, 43000.0}, Pt{-20000.0, 43000.0}, Pt{20000.0, -43000.0},
                       Pt{-20000.0, -43000.0}}) {
        ASSERT_FALSE(inRoof(p.x_mm, p.y_mm)) << p.x_mm << "," << p.y_mm;
        for (std::size_t li = 0; li < 3; ++li) {
            EXPECT_NEAR(layerMm(li, p.x_mm, p.y_mm), 1000.0, k_quant_mm)
                << "layer " << li << " at " << p.x_mm << "," << p.y_mm;
        }
    }
}

SpawnZone const* zoneOf(std::uint8_t team) {
    for (SpawnZone const& z : rabbitHole().spawn_zones) {
        if (z.team_id == team) return &z;
    }
    return nullptr;
}

// Team 1 in the southern 20% strip, team 2 in the northern; each spans the play-bounds width.
TEST(RabbitHoleMapTest, EachTeamsSpawnZoneSpansTheWidthInsideItsTwentyPercentStrip) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    PlayBoundsMm const& b = *map.play_bounds;
    ASSERT_EQ(map.spawn_zones.size(), 2u);
    double const strip = b.max_y_mm - 0.2 * (b.max_y_mm - b.min_y_mm);
    for (std::uint8_t const team : {std::uint8_t{1}, std::uint8_t{2}}) {
        SpawnZone const* zone = zoneOf(team);
        ASSERT_NE(zone, nullptr) << "team " << int{team};
        double const side = team == 2 ? 1.0 : -1.0;
        int inside = 0;
        for (double y = b.min_y_mm; y <= b.max_y_mm; y += 1000.0) {
            bool const in_strip = side * y >= strip;
            for (double x = b.min_x_mm; x <= b.max_x_mm; x += 1000.0) {
                bool const in = pointInOrOnPlanShape(map, zone->footprint, x, y);
                inside += in ? 1 : 0;
                EXPECT_EQ(in, in_strip) << "team " << int{team} << " at " << x << "," << y;
            }
        }
        EXPECT_GT(inside, 0) << "team " << int{team};
    }
}

TEST(RabbitHoleMapTest, OneNeutralFlagStandOnTheCavernFloorFarBelowTheHilltop) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.objectives.size(), 1u);
    MapObjective const& flag = map.objectives.front();
    EXPECT_EQ(flag.kind, ObjectiveKind::k_flag_stand);
    EXPECT_EQ(flag.team_id, 0);
    EXPECT_DOUBLE_EQ(flag.x_mm, 0.0);
    EXPECT_DOUBLE_EQ(flag.y_mm, 0.0);
    EXPECT_NEAR(flag.z_mm, layerMm(0, 0.0, 0.0), k_quant_mm);
    EXPECT_NEAR(flag.z_mm, -9000.0, k_quant_mm);
    EXPECT_GT(layerMm(2, 0.0, 0.0) - flag.z_mm, 30000.0);
}

// Two intervals: the bedrock under the tunnel floor, then the slab over the tunnel void.
void expectCoveredTunnel(double x_mm, double y_mm) {
    std::vector<SolidInterval> const iv = solidIntervals(rabbitHole(), x_mm * mm, y_mm * mm);
    ASSERT_EQ(iv.size(), 2u) << "at " << x_mm << "," << y_mm;
    ASSERT_TRUE(iv[0].upper.has_value());
    ASSERT_TRUE(iv[1].lower.has_value()) << "at " << x_mm << "," << y_mm;
    ASSERT_TRUE(iv[1].upper.has_value()) << "at " << x_mm << "," << y_mm;
    EXPECT_GT(iv[1].lower->height_mm.numerical_value_in(mm),
              iv[0].upper->height_mm.numerical_value_in(mm))
        << "no void at " << x_mm << "," << y_mm;
    EXPECT_GE(iv[1].upper->height_mm.numerical_value_in(mm) -
                  iv[1].lower->height_mm.numerical_value_in(mm),
              1000.0)
        << "slab thinner than 1 m at " << x_mm << "," << y_mm;
    EXPECT_NEAR(iv[0].upper->height_mm.numerical_value_in(mm), layerMm(0, x_mm, y_mm), 1e-6);
    EXPECT_NEAR(iv[1].lower->height_mm.numerical_value_in(mm), layerMm(1, x_mm, y_mm), 1e-6);
    EXPECT_NEAR(iv[1].upper->height_mm.numerical_value_in(mm), layerMm(2, x_mm, y_mm), 1e-6)
        << "the slab does not reach the hill at " << x_mm << "," << y_mm;
}

/// \brief Expects one run from bedrock topping at layer `top_layer`, open above.
void expectOneRunToLayer(double x_mm, double y_mm, std::size_t top_layer) {
    std::vector<SolidInterval> const iv = solidIntervals(rabbitHole(), x_mm * mm, y_mm * mm);
    ASSERT_EQ(iv.size(), 1u) << "at " << x_mm << "," << y_mm;
    EXPECT_FALSE(iv[0].lower.has_value());
    ASSERT_TRUE(iv[0].upper.has_value());
    EXPECT_NEAR(iv[0].upper->height_mm.numerical_value_in(mm), layerMm(top_layer, x_mm, y_mm), 1e-6)
        << "at " << x_mm << "," << y_mm;
}

TEST(RabbitHoleMapTest, ATrenchInteriorIsOneRunOpenAbove) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.regions.size(), 12u);
    for (std::size_t i = 0; i < 6; ++i) {
        Box const b = boxOf(map, map.regions[i]);
        double const x = (b.lo_x + b.hi_x) / 2.0, y = (b.lo_y + b.hi_y) / 2.0;
        expectOneRunToLayer(x, y, 0);
        EXPECT_LT(layerMm(0, x, y), layerMm(2, x, y)) << "trench " << i << " is not sunk";
    }
}

// Inside the footprint, off every tunnel: layers 0 and 1 meet at the apron's height, layer 2 is the
// hill above them, and the column is one run to layer 2.
TEST(RabbitHoleMapTest, TheHillBesideATunnelIsOneRunToLayerTwo) {
    struct Pt {
        double x_mm, y_mm;
    };
    for (Pt const p : {Pt{10000.0, 20000.0}, Pt{-40000.0, -15000.0}, Pt{12000.0, -8000.0}}) {
        ASSERT_TRUE(inRoof(p.x_mm, p.y_mm)) << p.x_mm << "," << p.y_mm;
        ASSERT_NEAR(layerMm(0, p.x_mm, p.y_mm), layerMm(1, p.x_mm, p.y_mm), k_quant_mm)
            << "not off the tunnels at " << p.x_mm << "," << p.y_mm;
        EXPECT_NEAR(layerMm(0, p.x_mm, p.y_mm), 1000.0, k_quant_mm)
            << "at " << p.x_mm << "," << p.y_mm;
        EXPECT_GT(layerMm(2, p.x_mm, p.y_mm), layerMm(1, p.x_mm, p.y_mm) + k_quant_mm)
            << "no hill at " << p.x_mm << "," << p.y_mm;
        expectOneRunToLayer(p.x_mm, p.y_mm, 2);
    }
}

// Across every edge of the footprint (axis-aligned and diagonal), a quarter metre either side of
// its midpoint: one run each, inside to layer 2, outside to layer 0, and the two tops differ by no
// more than the ground changes over the step.
TEST(RabbitHoleMapTest, ColumnsJustInsideAndJustOutsideEveryFootprintEdgeMeetWithoutAStep) {
    GameMap const& map = rabbitHole();
    Region const& r = roof();
    ASSERT_GE(r.point_count, 3u);
    int axis = 0, diagonal = 0;
    for (std::uint32_t i = 0; i < r.point_count; ++i) {
        RegionPoint const& a = map.region_points[r.first_point + i];
        RegionPoint const& b = map.region_points[r.first_point + (i + 1) % r.point_count];
        double const dx = b.x_mm - a.x_mm, dy = b.y_mm - a.y_mm;
        double const len = std::hypot(dx, dy);
        ASSERT_GT(len, 0.0);
        (dx == 0.0 || dy == 0.0 ? axis : diagonal) += 1;
        double const mx = (a.x_mm + b.x_mm) / 2.0, my = (a.y_mm + b.y_mm) / 2.0;
        double const nx = 250.0 * dy / len, ny = -250.0 * dx / len;
        // The normal (dy, -dx) points out for a counter-clockwise loop; take whichever side is in.
        double ix = mx - nx, iy = my - ny, ox = mx + nx, oy = my + ny;
        if (!inRoof(ix, iy)) {
            std::swap(ix, ox);
            std::swap(iy, oy);
        }
        ASSERT_TRUE(inRoof(ix, iy)) << "edge " << i;
        ASSERT_FALSE(inRoof(ox, oy)) << "edge " << i;
        std::vector<SolidInterval> const in = solidIntervals(map, ix * mm, iy * mm);
        std::vector<SolidInterval> const out = solidIntervals(map, ox * mm, oy * mm);
        expectOneRunToLayer(ix, iy, 2);
        expectOneRunToLayer(ox, oy, 0);
        if (in.size() != 1u || out.size() != 1u || !in[0].upper || !out[0].upper) continue;
        double const step = std::abs(in[0].upper->height_mm.numerical_value_in(mm) -
                                     out[0].upper->height_mm.numerical_value_in(mm));
        double const ground = std::abs(layerMm(0, ix, iy) - layerMm(0, ox, oy));
        EXPECT_LE(step, ground + k_quant_mm) << "edge " << i;
    }
    EXPECT_GT(axis, 0);
    EXPECT_GT(diagonal, 0);
}

TEST(RabbitHoleMapTest, AFarColumnIsTheGroundAlone) {
    expectOneRunToLayer(100000.0, -100000.0, 0);
    expectOneRunToLayer(-120000.0, 60000.0, 0);
}

bool inSkatePit(double x_mm, double y_mm) {
    GameMap const& map = rabbitHole();
    return std::ranges::any_of(map.regions, [&](Region const& r) {
        return r.extent == RegionExtent::k_z_span && pointInRegionFootprint(map, r, x_mm, y_mm);
    });
}

// Outside the footprint the bounded pair is absent: every column off the skate pits is layer 0
// alone.
TEST(RabbitHoleMapTest, OutsideTheFootprintEveryColumnIsLayerZeroAlone) {
    ASSERT_TRUE(rabbitHole().play_bounds.has_value());
    PlayBoundsMm const& b = *rabbitHole().play_bounds;
    int checked = 0;
    for (double y = b.min_y_mm; y <= b.max_y_mm; y += 3000.0) {
        for (double x = b.min_x_mm; x <= b.max_x_mm; x += 3000.0) {
            if (inRoof(x, y) || inSkatePit(x, y)) continue;
            ++checked;
            expectOneRunToLayer(x, y, 0);
            if (HasFatalFailure()) return;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(RabbitHoleMapTest, TheMainTunnelIsCoveredByAtLeastAMetreOfSlab) {
    for (double const sx : {-1.0, 1.0}) {
        for (double x = 12500.0; x < 64000.0; x += 500.0) expectCoveredTunnel(sx * x, 0.0);
    }
}

TEST(RabbitHoleMapTest, BothCrossTunnelsAreCoveredByAtLeastAMetreOfSlab) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double y = 5500.0; y < 19500.0; y += 500.0)
                expectCoveredTunnel(sx * 50000.0, sy * y);
        }
    }
}

TEST(RabbitHoleMapTest, TheShaftOpensTheCavernFloorToTheSky) {
    std::vector<SolidInterval> const iv = solidIntervals(rabbitHole(), 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(iv.size(), 1u);
    EXPECT_FALSE(iv[0].lower.has_value());
    ASSERT_TRUE(iv[0].upper.has_value());
    EXPECT_NEAR(iv[0].upper->height_mm.numerical_value_in(mm), layerMm(0, 0.0, 0.0), k_quant_mm);
}

// Outside the central ellipse (x / 112 m)^2 + (y / 48.5 m)^2 > 1 the three layers are one surface.
TEST(RabbitHoleMapTest, OutsideTheCentralEllipseAllThreeLayersCoincide) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    std::uint32_t const w = map.layers[0].grid_width, h = map.layers[0].grid_height;
    double const half = (w - 1) / 2.0;
    int checked = 0;
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            double const x_m = (ix - half) * map.cell_size_m, y_m = (iy - half) * map.cell_size_m;
            if ((x_m / 112.0) * (x_m / 112.0) + (y_m / 48.5) * (y_m / 48.5) <= 1.0) continue;
            ++checked;
            double const l0 = heightMm(map.layers[0], ix, iy);
            ASSERT_NEAR(heightMm(map.layers[1], ix, iy), l0, 1e-3) << x_m << "," << y_m;
            ASSERT_NEAR(heightMm(map.layers[2], ix, iy), l0, 1e-3) << x_m << "," << y_m;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(RabbitHoleMapTest, HoldsSixtyTwoStructuresOfTheDocumentedKinds) {
    GameMap const& map = rabbitHole();
    EXPECT_EQ(map.structures.size(), 62u);
    auto count = [&](StructureKind k) {
        return std::ranges::count_if(map.structures,
                                     [k](StructurePrimitive const& s) { return s.kind == k; });
    };
    EXPECT_EQ(count(StructureKind::k_box), 10);  // two table boxes per skate square, two walls
    EXPECT_EQ(count(StructureKind::k_frustum), 16);
    EXPECT_EQ(count(StructureKind::k_arc), 16);
    EXPECT_EQ(count(StructureKind::k_bend), 16);
    EXPECT_EQ(count(StructureKind::k_sphere), 4);
}

// bakeMap resolves a structure's colour keys against the map's default style; a structure
// without keys carries the default unchanged.
TEST(RabbitHoleMapTest, OnlyTheSpheresCarryTheirOwnColours) {
    GameMap const& map = rabbitHole();
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind == StructureKind::k_sphere) {
            EXPECT_NE(s.style, map.structure_style)
                << "sphere at " << s.center_x_mm << "," << s.center_y_mm;
        } else {
            EXPECT_EQ(s.style, map.structure_style) << "kind " << static_cast<int>(s.kind) << " at "
                                                    << s.center_x_mm << "," << s.center_y_mm;
        }
    }
}

// ---- Layer rule per class (the generator's layer-rule table) ----

constexpr double k_near_trench_mm = 1000.0;

// Plan distance from (x, y) to an axis-aligned box, 0 inside it.
double boxDistanceMm(Box const& b, double x_mm, double y_mm) {
    double const dx = std::max({b.lo_x - x_mm, 0.0, x_mm - b.hi_x});
    double const dy = std::max({b.lo_y - y_mm, 0.0, y_mm - b.hi_y});
    return std::hypot(dx, dy);
}

// Within 1 m of one of the six trench rectangles (the first six regions), inside included.
bool nearTrench(double x_mm, double y_mm) {
    GameMap const& map = rabbitHole();
    for (std::size_t i = 0; i < 6; ++i) {
        if (boxDistanceMm(boxOf(map, map.regions[i]), x_mm, y_mm) <= k_near_trench_mm) return true;
    }
    return false;
}

// Inside a terrain paint (a tunnel footprint) or within 1 m of its outline.
bool nearPaint(double x_mm, double y_mm) {
    return std::ranges::any_of(rabbitHole().terrain_paints, [&](TerrainPaint const& p) {
        return pointInPaintOutline(p.outline, x_mm, y_mm) ||
               paintOutlineDistanceMm(p.outline, x_mm, y_mm) <= 1000.0;
    });
}

// Every sample by its class: outside ROOF the three layers are one surface; inside ROOF off the
// tunnels (layers 0 and 1 meet) both lie at the apron height under layer 2; on a tunnel (a void
// between layers 0 and 1) layer 1 never rises above layer 2. Each class holds samples.
TEST(RabbitHoleMapTest, EverySampleFollowsTheLayerRuleOfItsClass) {
    GameMap const& map = rabbitHole();
    std::uint32_t const w = map.layers[0].grid_width, h = map.layers[0].grid_height;
    double const half = (w - 1) / 2.0;
    int outside = 0, buried = 0, tunnel = 0;
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            double const x = (ix - half) * map.cell_size_m * 1000.0,
                         y = (iy - half) * map.cell_size_m * 1000.0;
            double const l0 = heightMm(map.layers[0], ix, iy);
            double const l1 = heightMm(map.layers[1], ix, iy);
            double const l2 = heightMm(map.layers[2], ix, iy);
            if (!inRoof(x, y)) {
                ++outside;
                ASSERT_NEAR(l1, l0, k_quant_mm) << "outside ROOF at " << x << "," << y;
                ASSERT_NEAR(l2, l0, k_quant_mm) << "outside ROOF at " << x << "," << y;
            } else if (l1 - l0 <= k_quant_mm) {
                // A tunnel's floor meets its ceiling along its sides and at the trench ends, so a
                // sample within 1 m of a trench or a tunnel's footprint (its paint) is not known
                // to be off the tunnels.
                if (nearTrench(x, y) || nearPaint(x, y)) continue;
                ++buried;
                ASSERT_NEAR(l0, 1000.0, k_quant_mm) << "under the hill at " << x << "," << y;
                ASSERT_NEAR(l1, 1000.0, k_quant_mm) << "under the hill at " << x << "," << y;
                ASSERT_GE(l2, l1 - k_quant_mm) << "under the hill at " << x << "," << y;
            } else {
                ++tunnel;
                ASSERT_LE(l1, l2 + k_quant_mm)
                    << "tunnel ceiling over the surface at " << x << "," << y;
                ASSERT_TRUE(nearPaint(x, y)) << "unpainted tunnel at " << x << "," << y;
            }
        }
    }
    EXPECT_GT(outside, 0);
    EXPECT_GT(buried, 0);
    EXPECT_GT(tunnel, 0);
}

// ---- The drawn hill surface ----

constexpr double k_normal_bound_deg = 10.0;
constexpr double k_normal_bound_near_trench_deg = 15.0;
constexpr double k_coincide_mm = 1.0;

// In |x| <= 120 m, |y| <= 60 m: the drawn surface's baked normal (layer 0's where all three
// layers coincide within 1 mm, else layer 2's) is within 10 degrees of the central-difference
// normal of layer 2's heights, 15 degrees within 1 m of a trench rectangle. Both kinds of drawn
// sample occur in the window.
TEST(RabbitHoleMapTest, TheDrawnHillSurfaceFollowsTheSlopeOfLayerTwo) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.regions.size(), 12u);
    MapLayer const& l2 = map.layers[2];
    std::uint32_t const w = l2.grid_width;
    int const half = static_cast<int>((w - 1) / 2);
    double const cell_mm = map.cell_size_m * 1000.0;
    int drawn0 = 0, drawn2 = 0, faults = 0;
    int const reach_y = static_cast<int>(std::lround(60000.0 / cell_mm));
    int const reach_x = 2 * reach_y;
    for (int ym = -reach_y; ym <= reach_y; ++ym) {
        for (int xm = -reach_x; xm <= reach_x; ++xm) {
            auto const ix = static_cast<std::uint32_t>(xm + half);
            auto const iy = static_cast<std::uint32_t>(ym + half);
            double const h0 = heightMm(map.layers[0], ix, iy);
            double const h1 = heightMm(map.layers[1], ix, iy);
            double const h2 = heightMm(l2, ix, iy);
            bool const coincide =
                std::abs(h0 - h1) <= k_coincide_mm && std::abs(h1 - h2) <= k_coincide_mm;
            MapLayer const& drawn = coincide ? map.layers[0] : l2;
            (coincide ? drawn0 : drawn2) += 1;
            std::size_t const k = 3 * (static_cast<std::size_t>(iy) * w + ix);
            double const nx = drawn.normals_xyz_m[k], ny = drawn.normals_xyz_m[k + 1],
                         nz = drawn.normals_xyz_m[k + 2];
            double const dzdx =
                (heightMm(l2, ix + 1, iy) - heightMm(l2, ix - 1, iy)) / (2.0 * cell_mm);
            double const dzdy =
                (heightMm(l2, ix, iy + 1) - heightMm(l2, ix, iy - 1)) / (2.0 * cell_mm);
            double const cn = std::sqrt(dzdx * dzdx + dzdy * dzdy + 1.0);
            double const dn = std::sqrt(nx * nx + ny * ny + nz * nz);
            double const cosang = (-dzdx * nx - dzdy * ny + nz) / (cn * dn);
            double const deg = std::acos(std::clamp(cosang, -1.0, 1.0)) * 180.0 / M_PI;
            double const x = xm * cell_mm, y = ym * cell_mm;
            double const bound =
                nearTrench(x, y) ? k_normal_bound_near_trench_deg : k_normal_bound_deg;
            if (deg > bound && ++faults <= 10) {
                ADD_FAILURE() << "normal off by " << deg << " deg (bound " << bound << ") at " << x
                              << "," << y << " mm, drawn layer " << (coincide ? 0 : 2);
            }
        }
    }
    EXPECT_EQ(faults, 0);
    EXPECT_GT(drawn0, 0);
    EXPECT_GT(drawn2, 0);
}

// ---- Skate pits ----

struct Pit {
    Region const* region;
    double cx_mm, cy_mm;
    std::vector<StructurePrimitive const*> square;  // the skate square's primitives in the pit
};

constexpr double k_square_reach_mm = 15000.0;  // a square's primitives lie this near its pit centre

std::vector<Pit> skatePits() {
    GameMap const& map = rabbitHole();
    std::vector<Pit> pits;
    for (Region const& r : map.regions) {
        if (r.extent != RegionExtent::k_z_span || r.point_count == 0) continue;
        Box const b = boxOf(map, r);
        Pit p{&r, (b.lo_x + b.hi_x) / 2.0, (b.lo_y + b.hi_y) / 2.0, {}};
        for (StructurePrimitive const& s : map.structures) {
            if (s.kind == StructureKind::k_sphere) continue;
            if (std::hypot(s.center_x_mm - p.cx_mm, s.center_y_mm - p.cy_mm) < k_square_reach_mm)
                p.square.push_back(&s);
        }
        pits.push_back(std::move(p));
    }
    return pits;
}

TEST(RabbitHoleMapTest, FourSkatePitsEachHoldOneSkateSquare) {
    std::vector<Pit> const pits = skatePits();
    ASSERT_EQ(pits.size(), 4u);
    for (Pit const& p : pits) {
        EXPECT_EQ(p.square.size(), 14u) << "pit at " << p.cx_mm << "," << p.cy_mm;
        EXPECT_FALSE(inRoof(p.cx_mm, p.cy_mm)) << "pit at " << p.cx_mm << "," << p.cy_mm;
    }
}

// Whether any primitive of the pit's square holds a point of the column (x, y) in [z_lo, z_hi],
// probed every dz from z_hi down (the shell's widest plan reach is at its lip, z_hi).
bool squareReaches(Pit const& p, double x, double y, double z_lo, double z_hi, double dz) {
    for (StructurePrimitive const* s : p.square) {
        StructureBounds const b = structureBounds(*s);
        if (x < b.min_mm.x || x > b.max_mm.x || y < b.min_mm.y || y > b.max_mm.y) continue;
        for (double z = z_hi; z >= z_lo; z -= dz) {
            if (structureContainsPoint(*s, Vec3<double>{x, y, z})) return true;
        }
    }
    return false;
}

// No point of a square's shell lies outside its pit's polygon. Sampled on a 200 mm plan grid over
// the square's reach, and densely in a band just outside every polygon edge (every 10 mm along
// it, 1 to 10 mm out, 20 mm in z), so a shell crossing the outline by a few millimetres is caught.
TEST(RabbitHoleMapTest, EveryPitPolygonContainsItsSquaresShell) {
    GameMap const& map = rabbitHole();
    for (Pit const& p : skatePits()) {
        ASSERT_FALSE(p.square.empty());
        double z_lo = 1e300, z_hi = -1e300;
        for (StructurePrimitive const* s : p.square) {
            StructureBounds const b = structureBounds(*s);
            z_lo = std::min(z_lo, b.min_mm.z);
            z_hi = std::max(z_hi, b.max_mm.z);
        }
        int outside_points = 0, faults = 0;
        auto probe = [&](double x, double y, double dz) {
            if (pointInRegionFootprint(map, *p.region, x, y)) return;
            ++outside_points;
            if (squareReaches(p, x, y, z_lo, z_hi, dz) && ++faults <= 5) {
                ADD_FAILURE() << "shell outside the pit at " << x << "," << y;
            }
        };
        for (double y = p.cy_mm - 13000.0; y <= p.cy_mm + 13000.0; y += 200.0) {
            for (double x = p.cx_mm - 13000.0; x <= p.cx_mm + 13000.0; x += 200.0)
                probe(x, y, 100.0);
        }
        Region const& r = *p.region;
        for (std::uint32_t i = 0; i < r.point_count; ++i) {
            RegionPoint const& a = map.region_points[r.first_point + i];
            RegionPoint const& b = map.region_points[r.first_point + (i + 1) % r.point_count];
            double const len = std::hypot(b.x_mm - a.x_mm, b.y_mm - a.y_mm);
            if (len == 0.0) continue;
            double const ux = (b.x_mm - a.x_mm) / len, uy = (b.y_mm - a.y_mm) / len;
            // The outward normal: the side of the edge's midpoint that is off the polygon.
            double nx = uy, ny = -ux;
            double const mx = (a.x_mm + b.x_mm) / 2.0, my = (a.y_mm + b.y_mm) / 2.0;
            if (pointInRegionFootprint(map, r, mx + nx * 5.0, my + ny * 5.0)) {
                nx = -nx;
                ny = -ny;
            }
            for (double t = 0.0; t <= len; t += 10.0) {
                for (double const d : {1.0, 3.0, 6.0, 10.0}) {
                    probe(a.x_mm + ux * t + nx * d, a.y_mm + uy * t + ny * d, 20.0);
                }
            }
        }
        EXPECT_GT(outside_points, 0);
        EXPECT_EQ(faults, 0) << "pit at " << p.cx_mm << "," << p.cy_mm;
    }
}

TEST(RabbitHoleMapTest, EveryPitFloorLiesAtOrBelowItsSquaresLowestPoint) {
    for (Pit const& p : skatePits()) {
        for (StructurePrimitive const* s : p.square) {
            double const lowest = structureBounds(*s).min_mm.z + k_structure_bounds_slack_mm;
            EXPECT_LE(p.region->z_min_mm, lowest)
                << "pit at " << p.cx_mm << "," << p.cy_mm << ", kind " << static_cast<int>(s->kind);
        }
    }
}

// The square's lip (its highest top, which the docstring puts at the apron height) is flush with
// the terrain at every vertex of the pit's rim, within one quantisation step, and the pit's void
// reaches above it so the bowl is open to the sky.
TEST(RabbitHoleMapTest, EveryPitRimIsFlushWithItsSquaresLip) {
    GameMap const& map = rabbitHole();
    for (Pit const& p : skatePits()) {
        double lip = -1e300;
        for (StructurePrimitive const* s : p.square) {
            // A bend's footprint top is center + r_out whatever its section, so the lip is read
            // off the straight sections and the table.
            if (s->kind != StructureKind::k_arc && s->kind != StructureKind::k_box) continue;
            lip = std::max(lip, structureFootprint(*s).top_z_mm);
        }
        EXPECT_NEAR(lip, 1000.0, k_quant_mm) << "pit at " << p.cx_mm << "," << p.cy_mm;
        EXPECT_GT(p.region->z_max_mm, lip) << "pit at " << p.cx_mm << "," << p.cy_mm;
        for (std::uint32_t i = 0; i < p.region->point_count; ++i) {
            RegionPoint const& v = map.region_points[p.region->first_point + i];
            for (std::size_t li = 0; li < 3; ++li) {
                EXPECT_NEAR(layerMm(li, v.x_mm, v.y_mm), lip, k_quant_mm)
                    << "layer " << li << " at rim vertex " << v.x_mm << "," << v.y_mm;
            }
        }
    }
}

// ---- Spheres and walls ----

TEST(RabbitHoleMapTest, EverySphereLiesInsideThePlayBoundsWithItsRadius) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    PlayBoundsMm const& b = *map.play_bounds;
    int spheres = 0;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_sphere) continue;
        ++spheres;
        EXPECT_GE(s.center_x_mm - s.radius_mm, b.min_x_mm) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_LE(s.center_x_mm + s.radius_mm, b.max_x_mm) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_GE(s.center_y_mm - s.radius_mm, b.min_y_mm) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_LE(s.center_y_mm + s.radius_mm, b.max_y_mm) << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_GT(s.center_z_mm - s.radius_mm, layerMm(2, s.center_x_mm, s.center_y_mm))
            << "sphere in the ground at " << s.center_x_mm << "," << s.center_y_mm;
    }
    EXPECT_EQ(spheres, 4);
}

// Map contract: the spheres sit at (+-229.5, +-229.5) m, one per quadrant.
TEST(RabbitHoleMapTest, TheFourSpheresSitAtTheDocumentedQuadrantCentres) {
    GameMap const& map = rabbitHole();
    std::array<int, 4> per_quadrant{};
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_sphere) continue;
        EXPECT_NEAR(std::abs(s.center_x_mm), 229500.0, 1.0)
            << s.center_x_mm << "," << s.center_y_mm;
        EXPECT_NEAR(std::abs(s.center_y_mm), 229500.0, 1.0)
            << s.center_x_mm << "," << s.center_y_mm;
        ++per_quadrant[(s.center_x_mm > 0.0 ? 1 : 0) + (s.center_y_mm > 0.0 ? 2 : 0)];
    }
    for (int const n : per_quadrant) EXPECT_EQ(n, 1);
}

// ---- Junctions ----

// Map contract "Junctions": at a cross tunnel's side samples on the main band edge, (+-47, +-5)
// and (+-53, +-5) m, layer 1 - layer 0 is at most one step: no vertical slot.
TEST(RabbitHoleMapTest, NoCrossJunctionHasAVerticalSlotAtItsSides) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double const x : {47000.0, 53000.0}) {
                double const px = sx * x, py = sy * 5000.0;
                EXPECT_LE(layerMm(1, px, py) - layerMm(0, px, py), k_quant_mm + 1e-3)
                    << "slot at " << px << "," << py;
            }
        }
    }
}

// Map contract "Junctions": the main tunnel's seam at the cavern lies at the rim floor, -6 m,
// lifted by 1 m: at (+-11, +-5) and (+-12, +-5) m layer 0 lies within 500 mm of -5000 mm.
TEST(RabbitHoleMapTest, TheMainTunnelSidesMeetTheCavernAtItsRimFloor) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double const x : {11000.0, 12000.0}) {
                EXPECT_NEAR(layerMm(0, sx * x, sy * 5000.0), -5000.0, 500.0)
                    << "at " << sx * x << "," << sy * 5000.0;
            }
        }
    }
}

// The junctions stay open: 2.5 m inside each junction band (toward a cross tunnel's axis, or
// toward the main axis beside the cavern) the column still has a void between layers 0 and 1.
TEST(RabbitHoleMapTest, EachJunctionStaysOpenJustInsideItsBand) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double const x : {47500.0, 52500.0}) {
                double const px = sx * x, py = sy * 5000.0;
                EXPECT_GT(layerMm(1, px, py) - layerMm(0, px, py), k_quant_mm)
                    << "cross junction closed at " << px << "," << py;
            }
            double const px = sx * 12000.0, py = sy * 2500.0;
            EXPECT_GT(layerMm(1, px, py) - layerMm(0, px, py), k_quant_mm)
                << "cavern junction closed at " << px << "," << py;
        }
    }
}

// ---- Outer border ----

// Layer 2 on whole-metre sample offsets from the centre. `half` counts the samples from the centre
// to the map edge, `bound` those from the centre to the bounds.
struct BorderGrid {
    MapLayer const* l2;
    int half;
    int bound;
    double at(int xm, int ym) const {
        return heightMm(*l2, static_cast<std::uint32_t>(xm + half),
                        static_cast<std::uint32_t>(ym + half));
    }
};

BorderGrid borderGrid() {
    GameMap const& map = rabbitHole();
    return {&map.layers[2], static_cast<int>((map.layers[2].grid_width - 1) / 2),
            static_cast<int>(std::lround(map.play_bounds->max_x_mm / (map.cell_size_m * 1000.0)))};
}

// Map contract "Outer rule": at least 90 % of the bounds' perimeter samples have a layer 2 that is
// non-decreasing outward over the last 20 m, walked along the axis normal to their side (a corner
// counted once, on its x side).
TEST(RabbitHoleMapTest, MostBoundsPerimeterSamplesRiseOutwardOverTheLastTwentyMetres) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    BorderGrid const g = borderGrid();
    int const last = static_cast<int>(std::lround(20.0 / map.cell_size_m));
    int perimeter = 0, rising = 0;
    for (int i = -g.bound; i <= g.bound; ++i) {
        for (int side = 0; side < 4; ++side) {
            int const sign = side % 2 == 0 ? 1 : -1;
            bool const along_x = side < 2;
            if (!along_x && std::abs(i) == g.bound) continue;
            ++perimeter;
            bool ok = true;
            for (int k = g.bound - last; k < g.bound && ok; ++k) {
                double const inner = along_x ? g.at(sign * k, i) : g.at(i, sign * k);
                double const outer = along_x ? g.at(sign * (k + 1), i) : g.at(i, sign * (k + 1));
                ok = outer >= inner;
            }
            rising += ok ? 1 : 0;
        }
    }
    ASSERT_GT(perimeter, 0);
    EXPECT_GE(static_cast<double>(rising) / perimeter, 0.90)
        << rising << " of " << perimeter << " perimeter samples rise outward";
}

// Map contract "Outer rule": no sample beyond the bounds is higher than its outward neighbour
// along the axis of the larger coordinate (both axes on a diagonal).
TEST(RabbitHoleMapTest, BeyondTheBoundsLayerTwoNeverFallsOutward) {
    BorderGrid const g = borderGrid();
    int faults = 0, checked = 0;
    for (int ym = -g.half; ym <= g.half; ++ym) {
        for (int xm = -g.half; xm <= g.half; ++xm) {
            int const ax = std::abs(xm), ay = std::abs(ym);
            if (std::max(ax, ay) <= g.bound) continue;
            double const h = g.at(xm, ym);
            if (ax >= ay && ax < g.half) {
                ++checked;
                if (h > g.at(xm + (xm > 0 ? 1 : -1), ym) && ++faults <= 5)
                    ADD_FAILURE() << "falls outward in x at " << xm << "," << ym << " m";
            }
            if (ay >= ax && ay < g.half) {
                ++checked;
                if (h > g.at(xm, ym + (ym > 0 ? 1 : -1)) && ++faults <= 5)
                    ADD_FAILURE() << "falls outward in y at " << xm << "," << ym << " m";
            }
        }
    }
    EXPECT_GT(checked, 0);
    EXPECT_EQ(faults, 0);
}

// ---- Height fade ----

// Map contract "Height fade": every layer fades fully (alpha 1) above every playable sample: its
// start lies above the highest layer 2 sample inside the bounds and its full height above that.
TEST(RabbitHoleMapTest, EveryLayerFadesAboveTheHighestPlayableSample) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    BorderGrid const g = borderGrid();
    double highest = -1e300;
    for (int ym = -g.bound; ym <= g.bound; ++ym) {
        for (int xm = -g.bound; xm <= g.bound; ++xm) highest = std::max(highest, g.at(xm, ym));
    }
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        LayerStyle const& s = map.layers[li].style;
        EXPECT_FLOAT_EQ(s.fade_color.a, 1.0f) << "layer " << li;
        EXPECT_GT(s.fade_start_mm, highest) << "layer " << li;
        EXPECT_GT(s.fade_full_mm, s.fade_start_mm) << "layer " << li;
    }
}

// The boxes outside every skate square are the two walls: one north, one south, each across its
// pad line y = +-88 m, floating clear of the ground, mirror images of each other.
TEST(RabbitHoleMapTest, OneFloatingWallStandsOverEachPad) {
    GameMap const& map = rabbitHole();
    std::vector<Pit> const pits = skatePits();
    std::vector<StructurePrimitive const*> walls;
    for (StructurePrimitive const& s : map.structures) {
        if (s.kind != StructureKind::k_box) continue;
        bool const in_square = std::ranges::any_of(
            pits, [&](Pit const& p) { return std::ranges::find(p.square, &s) != p.square.end(); });
        if (!in_square) walls.push_back(&s);
    }
    ASSERT_EQ(walls.size(), 2u);
    for (double const sy : {-1.0, 1.0}) {
        auto const n = std::ranges::count_if(
            walls, [&](StructurePrimitive const* s) { return s->center_y_mm * sy > 0.0; });
        EXPECT_EQ(n, 1) << "walls on side " << sy;
    }
    for (StructurePrimitive const* s : walls) {
        double const pad_y = s->center_y_mm > 0.0 ? 88000.0 : -88000.0;
        EXPECT_LE(std::abs(s->center_y_mm - pad_y), s->half_y_mm) << "wall at " << s->center_y_mm;
        EXPECT_GT(s->center_z_mm - s->half_z_mm, layerMm(2, s->center_x_mm, s->center_y_mm))
            << "wall not floating at " << s->center_x_mm << "," << s->center_y_mm;
    }
    EXPECT_NEAR(walls[0]->center_y_mm, -walls[1]->center_y_mm, 1.0);
    EXPECT_NEAR(walls[0]->center_x_mm, walls[1]->center_x_mm, 1.0);
    EXPECT_NEAR(walls[0]->center_z_mm, walls[1]->center_z_mm, k_quant_mm);
}

// ---- Terrain paints ----

TEST(RabbitHoleMapTest, SixValidPaintsOnLayersZeroAndOneOnly) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.terrain_paints.size(), 6u);
    for (std::size_t i = 0; i < map.terrain_paints.size(); ++i) {
        TerrainPaint const& p = map.terrain_paints[i];
        EXPECT_EQ(p.layer_mask, 0b11u) << "paint " << i;
        EXPECT_FALSE(paintOutlineError(p.outline).has_value()) << "paint " << i;
    }
}

// The outline's vertex mean; for the cavern's two-vertex circle, its centre.
std::pair<double, double> paintCentre(TerrainPaint const& p) {
    double sx = 0.0, sy = 0.0;
    for (PaintVertex const& v : p.outline) {
        sx += v.x_mm;
        sy += v.y_mm;
    }
    auto const n = static_cast<double>(p.outline.size());
    return {sx / n, sy / n};
}

bool inTrench(double x_mm, double y_mm) {
    GameMap const& map = rabbitHole();
    for (std::size_t i = 0; i < 6; ++i) {
        if (pointInRegionFootprint(map, map.regions[i], x_mm, y_mm)) return true;
    }
    return false;
}

// Each paint covers a tunnel: its centre lies inside it, over a column with a void between layer 0
// and layer 1, unless a trench removes the slab there.
TEST(RabbitHoleMapTest, EveryPaintCentreLiesOverATunnel) {
    GameMap const& map = rabbitHole();
    ASSERT_FALSE(map.terrain_paints.empty());
    for (std::size_t i = 0; i < map.terrain_paints.size(); ++i) {
        TerrainPaint const& p = map.terrain_paints[i];
        auto const [x, y] = paintCentre(p);
        EXPECT_TRUE(pointInPaintOutline(p.outline, x, y)) << "paint " << i;
        bool const void_between = layerMm(1, x, y) - layerMm(0, x, y) > k_quant_mm;
        EXPECT_TRUE(void_between || inTrench(x, y))
            << "paint " << i << " centre " << x << "," << y << " over no tunnel";
    }
}

// A point 1 m outside either long side of a cross-tunnel paint rectangle (the four-vertex paints
// longer in y than in x) lies outside every paint, along the side's whole length.
TEST(RabbitHoleMapTest, OneMetreOutsideACrossPaintsLongSideIsUnpainted) {
    GameMap const& map = rabbitHole();
    int crosses = 0;
    for (TerrainPaint const& p : map.terrain_paints) {
        if (p.outline.size() != 4) continue;
        Box b;
        for (PaintVertex const& v : p.outline) {
            b = {std::min(b.lo_x, v.x_mm), std::max(b.hi_x, v.x_mm), std::min(b.lo_y, v.y_mm),
                 std::max(b.hi_y, v.y_mm)};
        }
        if (b.hi_y - b.lo_y <= b.hi_x - b.lo_x) continue;
        ++crosses;
        for (double const x : {b.lo_x - 1000.0, b.hi_x + 1000.0}) {
            // The short side at the main tunnel meets the W-E paint, so the side is walked from
            // 1 m past either end.
            for (double y = b.lo_y + 1000.0; y <= b.hi_y - 1000.0; y += 500.0) {
                for (std::size_t j = 0; j < map.terrain_paints.size(); ++j) {
                    EXPECT_FALSE(pointInPaintOutline(map.terrain_paints[j].outline, x, y))
                        << "paint " << j << " at " << x << "," << y;
                }
            }
        }
    }
    EXPECT_EQ(crosses, 4);
}

// The docstring's rule: every 1 m terrain cell with a corner sample where layer 0 lies below
// layer 1 lies inside the paints: every point of a 250 mm lattice over the cell, corners
// included, is in some paint or within 1 mm of a paint's outline, where pointInPaintOutline
// may answer either way. A cell on a seam (the cross tunnels meet the W-E paint at |y| = 5 m)
// is covered by two paints together.
TEST(RabbitHoleMapTest, EveryCellWithATunnelCornerLiesInsideThePaints) {
    GameMap const& map = rabbitHole();
    ASSERT_FALSE(map.terrain_paints.empty());
    std::uint32_t const w = map.layers[0].grid_width, h = map.layers[0].grid_height;
    double const half = (w - 1) / 2.0;
    auto tunnel_corner = [&](std::uint32_t ix, std::uint32_t iy) {
        return heightMm(map.layers[1], ix, iy) - heightMm(map.layers[0], ix, iy) > k_quant_mm;
    };
    int cells = 0, faults = 0;
    for (std::uint32_t iy = 0; iy + 1 < h; ++iy) {
        for (std::uint32_t ix = 0; ix + 1 < w; ++ix) {
            if (!tunnel_corner(ix, iy) && !tunnel_corner(ix + 1, iy) &&
                !tunnel_corner(ix, iy + 1) && !tunnel_corner(ix + 1, iy + 1)) {
                continue;
            }
            ++cells;
            double const x0 = (ix - half) * map.cell_size_m * 1000.0,
                         y0 = (iy - half) * map.cell_size_m * 1000.0;
            bool covered = true;
            for (int j = 0; j <= 4 && covered; ++j) {
                for (int i = 0; i <= 4 && covered; ++i) {
                    double const x = x0 + map.cell_size_m * 250.0 * i,
                                 y = y0 + map.cell_size_m * 250.0 * j;
                    covered = std::ranges::any_of(map.terrain_paints, [&](TerrainPaint const& p) {
                        return pointInPaintOutline(p.outline, x, y) ||
                               paintOutlineDistanceMm(p.outline, x, y) < 1.0;
                    });
                }
            }
            if (!covered && ++faults <= 10) {
                ADD_FAILURE() << "unpainted tunnel cell at " << x0 << "," << y0;
            }
        }
    }
    EXPECT_GT(cells, 0);
    EXPECT_EQ(faults, 0);
}

}  // namespace
}  // namespace unbound
