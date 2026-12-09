/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A baked integration fixture: an in-test builder of the SAME geometry
// maps/ubdev_testbed_source/gen_testbed.py authors, checked against the actual
// compiled maps/ubdev_testbed.map.ubd -- compiler output and runtime queries
// agreeing with an independent build of the same geometry is itself the
// property under test.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/terrain_refine.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_w = 41, k_h = 41;
constexpr double k_cell_mm = 2000.0;
constexpr double k_cx = (k_w - 1) / 2.0, k_cy = (k_h - 1) / 2.0;
constexpr double k_rim_inner = 17.0, k_rim_outer = 19.5;

double floorMm(double ix, double iy) {
    return std::max(0.0, std::round(1000.0 + 700.0 * std::sin(ix / 5.0) * std::cos(iy / 6.0)));
}
double radiusCells(double ix, double iy) { return std::hypot(ix - k_cx, iy - k_cy); }
double rimBlend(double ix, double iy) {
    double t = (radiusCells(ix, iy) - k_rim_inner) / (k_rim_outer - k_rim_inner);
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}
double ceilingMm(double ix, double iy) {
    double const floor = floorMm(ix, iy);
    double const cavern = floor + 4500.0;
    double const blend = rimBlend(ix, iy);
    return std::max(floor, std::round(cavern + (floor - cavern) * blend));
}
double topMm(double ix, double iy) { return ceilingMm(ix, iy) + 1500.0; }

// Builds the identical GameMap gen_testbed.py's manifest bakes: same grid,
// same three per-cell height formulas, same three regions.
GameMap buildTestbedFixture() {
    GameMap map;
    map.cell_size_m = k_cell_mm / 1000.0;
    map.width_m = (k_w - 1) * k_cell_mm / 1000.0;
    map.depth_m = (k_h - 1) * k_cell_mm / 1000.0;

    auto const build_layer = [&](auto&& height_fn) {
        MapLayer layer;
        layer.grid_width = k_w;
        layer.grid_height = k_h;
        layer.heights_m.resize(static_cast<std::size_t>(k_w) * k_h);
        layer.normals_xyz_m.assign(static_cast<std::size_t>(k_w) * k_h * 3, 0.0f);
        for (std::uint32_t iy = 0; iy < k_h; ++iy) {
            for (std::uint32_t ix = 0; ix < k_w; ++ix) {
                std::size_t const idx = static_cast<std::size_t>(iy) * k_w + ix;
                layer.heights_m[idx] = static_cast<float>(
                    height_fn(static_cast<double>(ix), static_cast<double>(iy)) / 1000.0);
                layer.normals_xyz_m[idx * 3 + 2] = 1.0f;  // flat normal is enough for this check
            }
        }
        return layer;
    };
    map.layers.push_back(build_layer(floorMm));
    map.layers.push_back(build_layer(ceilingMm));
    map.layers.push_back(build_layer(topMm));

    Region shaft;
    shaft.shape = RegionShape::k_circle;
    shaft.sign = RegionSign::k_void;
    shaft.extent = RegionExtent::k_layer_gap;
    shaft.base_layer = 1;
    shaft.center_x_mm = -15000.0;
    shaft.center_y_mm = 0.0;
    shaft.radius_mm = 6000.0;
    map.regions.push_back(shaft);

    Region side_wall;
    side_wall.shape = RegionShape::k_wall;
    side_wall.sign = RegionSign::k_solid;
    side_wall.extent = RegionExtent::k_layer_gap;
    side_wall.base_layer = 0;
    side_wall.ax_mm = 15000.0;
    side_wall.ay_mm = -18000.0;
    side_wall.bx_mm = 15000.0;
    side_wall.by_mm = 18000.0;
    side_wall.half_width_mm = 800.0;
    map.regions.push_back(side_wall);

    Region divider;
    divider.shape = RegionShape::k_wall;
    divider.sign = RegionSign::k_solid;
    divider.extent = RegionExtent::k_layer_offset;
    divider.base_layer = 0;
    divider.z_min_mm = 0.0;
    divider.z_max_mm = 2200.0;
    divider.ax_mm = -9000.0;
    divider.ay_mm = -14000.0;
    divider.bx_mm = 9000.0;
    divider.by_mm = -14000.0;
    divider.half_width_mm = 600.0;
    map.regions.push_back(divider);

    // Spawn zones (see gen_testbed.py for the sizing rationale): three for
    // team 1 (west of the side wall, roomy) at 10500mm radius, two for team 2
    // (east, squeezed between the wall and the inward-curving rim) at
    // 7300mm -- both comfortably past 6000mm, unlike uniform 6000mm
    // circles, which leave the search zero room to relocate a duelist away from
    // a camping enemy.
    double const team1_centers_mm[3][2] = {
        {-13000.0, -17500.0}, {2500.0, 21500.0}, {2500.0, -1000.0}};
    double const team2_centers_mm[2][2] = {{24200.0, -8000.0}, {24200.0, 8000.0}};
    auto const push_zones = [&](auto const& centers_mm, std::uint8_t team_id, double radius_mm) {
        for (auto const& c : centers_mm) {
            SpawnZone zone;
            zone.footprint.shape = RegionShape::k_circle;
            zone.footprint.center_x_mm = c[0];
            zone.footprint.center_y_mm = c[1];
            zone.footprint.radius_mm = radius_mm;
            zone.team_id = team_id;
            map.spawn_zones.push_back(zone);
        }
    };
    push_zones(team1_centers_mm, 1, 10500.0);
    push_zones(team2_centers_mm, 2, 7300.0);

    buildRegionIndex(&map);
    return map;
}

// The in-test fixture interpolates the authored grid bilinearly; the shipped map is baked
// refined, and bakeMap keeps every baked height inside the corner range of the authored cell it is
// in (an upper layer within k_layer_contact_mm of it, restoreLayerOrder). So a baked value off
// the authored lattice lies within the fixture's values at the corners of the authored cell
// around the point; on the lattice it is the fixture's own value. `k_fixture_mm` is the
// fixture-versus-bake slack the authored samples always had (float metres, bilinear rounding).
constexpr double k_fixture_mm = 1.0;

// The fixture's authored-cell corners around (x, y); one point when (x, y) is a lattice point.
std::vector<std::pair<double, double>> fixtureCellCorners(GameMap const& in_test, double x_mm,
                                                          double y_mm) {
    double const cell = in_test.cell_size_m * 1000.0;
    double const x0 = -in_test.width_m * 500.0, y0 = -in_test.depth_m * 500.0;
    double const fx = (x_mm - x0) / cell, fy = (y_mm - y0) / cell;
    std::vector<double> xs = {x0 + std::floor(fx) * cell};
    std::vector<double> ys = {y0 + std::floor(fy) * cell};
    if (fx != std::floor(fx)) xs.push_back(xs[0] + cell);
    if (fy != std::floor(fy)) ys.push_back(ys[0] + cell);
    std::vector<std::pair<double, double>> out;
    for (double cx : xs) {
        for (double cy : ys) out.emplace_back(cx, cy);
    }
    return out;
}

// `baked` within the range of `fixture_at` over the fixture cell's corners around (x, y), grown
// by the contact tolerance and the fixture slack.
template <typename F>
void expectInFixtureCellRange(GameMap const& in_test, double x_mm, double y_mm, double baked,
                              F fixture_at) {
    double lo = 1e300, hi = -1e300;
    for (auto const& [cx, cy] : fixtureCellCorners(in_test, x_mm, y_mm)) {
        double const v = fixture_at(cx, cy);
        lo = std::min(lo, v);
        hi = std::max(hi, v);
    }
    double const slack = k_fixture_mm + k_layer_contact_mm;
    EXPECT_GE(baked, lo - slack) << "at (" << x_mm << ", " << y_mm << ")";
    EXPECT_LE(baked, hi + slack) << "at (" << x_mm << ", " << y_mm << ")";
}

constexpr char const* k_testbed_path = "maps/ubdev_testbed.map.ubd";

GameMap const& bakedTestbed() {
    static GameMap const k_map = loadMap(k_testbed_path);
    return k_map;
}

// layerSurfaceAt: every layer's height/normal at a handful of points must
// agree between the compiler's baked output and the in-test builder.
TEST(TestbedIntegrationFixture, LayerSurfaceAgreesAtSamplePoints) {
    GameMap const in_test = buildTestbedFixture();
    GameMap const& baked = bakedTestbed();

    struct Pt {
        double x_mm, y_mm;
    };
    Pt const pts[] = {
        {-15000.0, 0.0}, {-15000.0, 3000.0}, {15000.0, 0.0}, {-9000.0, -14000.0}, {0.0, 0.0}};
    for (std::size_t li = 0; li < in_test.layers.size(); ++li) {
        for (Pt const& p : pts) {
            LayerSurface const b = layerSurfaceAt(baked, li, p.x_mm * mm, p.y_mm * mm);
            SCOPED_TRACE(::testing::Message() << "layer " << li);
            expectInFixtureCellRange(in_test, p.x_mm, p.y_mm, b.height_mm.numerical_value_in(mm),
                                     [&](double x, double y) {
                                         return layerSurfaceAt(in_test, li, x * mm, y * mm)
                                             .height_mm.numerical_value_in(mm);
                                     });
        }
    }
}

// solidIntervals: the shaft's own column (void through the slab) must agree
// between the two builds -- same interval count, same bounds.
TEST(TestbedIntegrationFixture, SolidIntervalsAgreeAtTheShaftColumn) {
    GameMap const in_test = buildTestbedFixture();
    GameMap const& baked = bakedTestbed();

    std::vector<SolidInterval> const a = solidIntervals(in_test, -15000.0 * mm, 0.0 * mm);
    std::vector<SolidInterval> const b = solidIntervals(baked, -15000.0 * mm, 0.0 * mm);
    ASSERT_EQ(a.size(), b.size());
    // Each bound against the same bound of the fixture's column at the authored cell's corners.
    auto bound = [&](double x, double y, std::size_t i, bool lower) {
        std::vector<SolidInterval> const c = solidIntervals(in_test, x * mm, y * mm);
        EXPECT_EQ(c.size(), a.size()) << "corner (" << x << ", " << y << ")";
        if (i >= c.size()) return 0.0;
        auto const& s = lower ? c[i].lower : c[i].upper;
        EXPECT_TRUE(s.has_value()) << "corner (" << x << ", " << y << ")";
        return s.has_value() ? s->height_mm.numerical_value_in(mm) : 0.0;
    };
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].lower.has_value(), b[i].lower.has_value()) << i;
        EXPECT_EQ(a[i].upper.has_value(), b[i].upper.has_value()) << i;
        SCOPED_TRACE(::testing::Message() << "interval " << i);
        if (a[i].lower.has_value() && b[i].lower.has_value()) {
            expectInFixtureCellRange(in_test, -15000.0, 0.0,
                                     b[i].lower->height_mm.numerical_value_in(mm),
                                     [&](double x, double y) { return bound(x, y, i, true); });
        }
        if (a[i].upper.has_value() && b[i].upper.has_value()) {
            expectInFixtureCellRange(in_test, -15000.0, 0.0,
                                     b[i].upper->height_mm.numerical_value_in(mm),
                                     [&](double x, double y) { return bound(x, y, i, false); });
        }
    }
}

// nearestBoundaries: the side-wall region's boundary contact for a body next
// to it must agree between the two builds (signed distance and normal).
TEST(TestbedIntegrationFixture, NearestBoundariesAgreeAtTheSideWall) {
    GameMap const in_test = buildTestbedFixture();
    GameMap const& baked = bakedTestbed();

    FootprintCylinder cyl;
    cyl.x_mm = 14000.0 * mm;  // 1 m clear of the wall's solid face
    cyl.y_mm = 0.0 * mm;
    cyl.radius_mm = 300.0 * mm;
    cyl.z_bottom_mm = 500.0 * mm;
    cyl.z_top_mm = 2000.0 * mm;

    std::vector<BoundaryContact> const a = nearestBoundaries(in_test, cyl);
    std::vector<BoundaryContact> const b = nearestBoundaries(baked, cyl);
    ASSERT_EQ(a.size(), b.size());
    ASSERT_GE(a.size(), 1u);
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_NEAR(a[i].signed_distance_mm.numerical_value_in(mm),
                    b[i].signed_distance_mm.numerical_value_in(mm), 1.0);
        EXPECT_NEAR(a[i].normal_x, b[i].normal_x, 1e-6);
        EXPECT_NEAR(a[i].normal_y, b[i].normal_y, 1e-6);
    }
}

// The map-side mode data: three spawn zones for team 1, two for team 2 (see
// gen_testbed.py's sizing comment), baked from the manifest and separated by
// the solid side wall (each team's own half).
TEST(TestbedIntegrationFixture, TeamSpawnZonesAgreeWithTheSource) {
    GameMap const in_test = buildTestbedFixture();
    GameMap const& baked = bakedTestbed();

    ASSERT_EQ(baked.spawn_zones.size(), in_test.spawn_zones.size());
    for (std::size_t i = 0; i < in_test.spawn_zones.size(); ++i) {
        SpawnZone const& a = in_test.spawn_zones[i];
        SpawnZone const& b = baked.spawn_zones[i];
        EXPECT_EQ(a.team_id, b.team_id) << i;
        EXPECT_EQ(a.footprint.shape, b.footprint.shape) << i;
        EXPECT_DOUBLE_EQ(a.footprint.center_x_mm, b.footprint.center_x_mm) << i;
        EXPECT_DOUBLE_EQ(a.footprint.center_y_mm, b.footprint.center_y_mm) << i;
        EXPECT_DOUBLE_EQ(a.footprint.radius_mm, b.footprint.radius_mm) << i;
    }
    ASSERT_EQ(baked.spawn_zones.size(), 5u);
    for (SpawnZone const& zone : baked.spawn_zones) {
        // West of the side wall is team 1's half, east is team 2's.
        if (zone.team_id == 1) {
            EXPECT_LT(zone.footprint.center_x_mm, 15000.0);
        } else if (zone.team_id == 2) {
            EXPECT_GT(zone.footprint.center_x_mm, 15000.0);
        }
        // Past 6000mm: the point of sizing these off uniform
        // 6000mm circles, which leave the search zero room to
        // relocate a duelist away from a camping enemy.
        EXPECT_GT(zone.footprint.radius_mm, 6000.0);
    }
    EXPECT_TRUE(baked.objectives.empty());
}

}  // namespace
}  // namespace unbound
