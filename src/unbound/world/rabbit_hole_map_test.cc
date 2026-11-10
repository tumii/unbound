// The baked maps/rabbit_hole.fpsmap against the generator's "Map contract"
// (maps/rabbit_hole_source/gen_rabbit_hole.py), every bullet as a relation. No hill amplitude,
// tunnel profile, pad height or orb position is pinned: the map is retuned by hand.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/play_bounds.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/structure/structure_primitive.hpp"

namespace unbound {
namespace {

constexpr double k_quant_mm = 2.0;  // one 16-bit quantisation step

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/rabbit_hole.fpsmap");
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

TEST(RabbitHoleMapTest, HasThreeLayersOverFourHundredMetresAtOneMetreCells) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    EXPECT_DOUBLE_EQ(map.width_m, 400.0);
    EXPECT_DOUBLE_EQ(map.depth_m, 400.0);
    EXPECT_DOUBLE_EQ(map.cell_size_m, 1.0);
    for (MapLayer const& layer : map.layers) {
        EXPECT_EQ(layer.grid_width, 401u);
        EXPECT_EQ(layer.grid_height, 401u);
        EXPECT_EQ(layer.heights_m.size(), 401u * 401u);
    }
}

TEST(RabbitHoleMapTest, PlayBoundsAreTheCentredSquareOfHalfWidthOneHundredFiftyMetres) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(map.play_bounds.has_value());
    EXPECT_EQ(map.play_bounds->shape, PlayBoundsShape::k_rectangle);
    EXPECT_DOUBLE_EQ(map.play_bounds->min_x_mm, -150000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->max_x_mm, 150000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->min_y_mm, -150000.0);
    EXPECT_DOUBLE_EQ(map.play_bounds->max_y_mm, 150000.0);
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

TEST(RabbitHoleMapTest, HoldsSevenStyledLayerGapVoidRegionsOneShaftCircleAndSixTrenchRectangles) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.regions.size(), 7u);
    int circles = 0, rectangles = 0;
    for (Region const& r : map.regions) {
        EXPECT_EQ(r.sign, RegionSign::k_void);
        EXPECT_EQ(r.extent, RegionExtent::k_layer_gap);
        EXPECT_EQ(r.base_layer, 1u);
        EXPECT_TRUE(r.style.has_value());
        if (r.shape == RegionShape::k_circle) {
            ++circles;
            EXPECT_DOUBLE_EQ(r.center_x_mm, 0.0);
            EXPECT_DOUBLE_EQ(r.center_y_mm, 0.0);
            EXPECT_DOUBLE_EQ(r.radius_mm, 3000.0);
        } else if (r.shape == RegionShape::k_polygon) {
            ++rectangles;
            ASSERT_GE(r.point_count, 4u);
            // Axis-aligned rectangle: every vertex on its bounding box's edges, the box with two
            // distinct x and two distinct y, and all four box corners among the vertices.
            double lo_x = 1e300, hi_x = -1e300, lo_y = 1e300, hi_y = -1e300;
            for (std::uint32_t i = 0; i < r.point_count; ++i) {
                RegionPoint const& v = map.region_points[r.first_point + i];
                lo_x = std::min(lo_x, v.x_mm);
                hi_x = std::max(hi_x, v.x_mm);
                lo_y = std::min(lo_y, v.y_mm);
                hi_y = std::max(hi_y, v.y_mm);
            }
            EXPECT_LT(lo_x, hi_x);
            EXPECT_LT(lo_y, hi_y);
            int corners = 0;
            for (std::uint32_t i = 0; i < r.point_count; ++i) {
                RegionPoint const& v = map.region_points[r.first_point + i];
                bool const on_x = v.x_mm == lo_x || v.x_mm == hi_x;
                bool const on_y = v.y_mm == lo_y || v.y_mm == hi_y;
                EXPECT_TRUE(on_x || on_y) << "vertex " << v.x_mm << "," << v.y_mm << " off the box";
                if (on_x && on_y) ++corners;
            }
            EXPECT_EQ(corners, 4);
        } else {
            ADD_FAILURE() << "unexpected region shape " << static_cast<int>(r.shape);
        }
    }
    EXPECT_EQ(circles, 1);
    EXPECT_EQ(rectangles, 6);
}

// An empty loop means the region's walls have nothing to draw (an unresolvable span somewhere).
TEST(RabbitHoleMapTest, EveryRegionHasADrawableBoundaryLoop) {
    GameMap const& map = rabbitHole();
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        EXPECT_FALSE(regionBoundaryLoop(map, map.regions[i], 500.0).empty()) << "region " << i;
    }
}

// The flat apron around the hill: inside the central ellipse, off the hill's foot and away from
// every tunnel and trench, one point per quadrant, at +1000 mm on every layer.
TEST(RabbitHoleMapTest, TheApronAroundTheHillLiesAtOneMetre) {
    struct Pt {
        double x_mm, y_mm;
    };
    for (Pt const p : {Pt{40000.0, 22000.0}, Pt{-40000.0, 22000.0}, Pt{40000.0, -22000.0},
                       Pt{-40000.0, -22000.0}}) {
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
    double const strip = b.max_y_mm - 0.2 * (b.max_y_mm - b.min_y_mm);  // 90000 mm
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
}

TEST(RabbitHoleMapTest, TheMainTunnelIsCoveredByAtLeastAMetreOfSlab) {
    for (double const sx : {-1.0, 1.0}) {
        for (double x = 12500.0; x < 32000.0; x += 500.0) expectCoveredTunnel(sx * x, 0.0);
    }
}

TEST(RabbitHoleMapTest, BothCrossTunnelsAreCoveredByAtLeastAMetreOfSlab) {
    for (double const sx : {-1.0, 1.0}) {
        for (double const sy : {-1.0, 1.0}) {
            for (double y = 5500.0; y < 13000.0; y += 500.0)
                expectCoveredTunnel(sx * 25000.0, sy * y);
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

// Outside the central ellipse (x / 62 m)^2 + (y / 36 m)^2 > 1 the three layers are one surface.
TEST(RabbitHoleMapTest, OutsideTheCentralEllipseAllThreeLayersCoincide) {
    GameMap const& map = rabbitHole();
    ASSERT_EQ(map.layers.size(), 3u);
    std::uint32_t const w = map.layers[0].grid_width, h = map.layers[0].grid_height;
    double const half = (w - 1) / 2.0;
    int checked = 0;
    for (std::uint32_t iy = 0; iy < h; ++iy) {
        for (std::uint32_t ix = 0; ix < w; ++ix) {
            double const x_m = ix - half, y_m = iy - half;
            if ((x_m / 62.0) * (x_m / 62.0) + (y_m / 36.0) * (y_m / 36.0) <= 1.0) continue;
            ++checked;
            double const l0 = heightMm(map.layers[0], ix, iy);
            ASSERT_NEAR(heightMm(map.layers[1], ix, iy), l0, 1e-3) << x_m << "," << y_m;
            ASSERT_NEAR(heightMm(map.layers[2], ix, iy), l0, 1e-3) << x_m << "," << y_m;
        }
    }
    EXPECT_GT(checked, 0);
}

TEST(RabbitHoleMapTest, HoldsNineteenStructuresOfTheDocumentedKinds) {
    GameMap const& map = rabbitHole();
    EXPECT_EQ(map.structures.size(), 19u);
    auto count = [&](StructureKind k) {
        return std::ranges::count_if(map.structures,
                                     [k](StructurePrimitive const& s) { return s.kind == k; });
    };
    EXPECT_EQ(count(StructureKind::k_box), 3);  // two podiums and the floating wall
    EXPECT_EQ(count(StructureKind::k_frustum), 4);
    EXPECT_EQ(count(StructureKind::k_arc), 4);
    EXPECT_EQ(count(StructureKind::k_bend), 4);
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

}  // namespace
}  // namespace unbound
