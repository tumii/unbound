/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// The cave's own baked integration fixture, on the testbed_map_test.cc
// pattern: an in-test builder of the SAME geometry
// maps/ubdev_cave_fixture_source/gen_cave_fixture.py authors, checked against the actual compiled
// maps/ubdev_cave_fixture.map.ubd -- compiler output and runtime queries agreeing with an
// independent build of the same geometry is itself the property under test.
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

constexpr std::uint32_t k_w = 101, k_h = 101;
constexpr double k_cell_mm = 4000.0;
constexpr double k_cx = (k_w - 1) / 2.0, k_cy = (k_h - 1) / 2.0;
constexpr double k_rim_inner = 38.0, k_rim_outer = 46.0;

double radiusCells(double ix, double iy) { return std::hypot(ix - k_cx, iy - k_cy); }

double floorMm(double ix, double iy) {
    return std::max(0.0, std::round(1200.0 + 1200.0 * std::sin(ix / 9.0) * std::cos(iy / 11.0)));
}

double rimBlend(double ix, double iy) {
    double t = (radiusCells(ix, iy) - k_rim_inner) / (k_rim_outer - k_rim_inner);
    t = std::clamp(t, 0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

double ceilingMm(double ix, double iy) {
    double const dome = std::max(0.0, 1.0 - std::pow(radiusCells(ix, iy) / 45.0, 2.0));
    double const cavern = 6000.0 + 18000.0 * dome;
    double const floor = floorMm(ix, iy);
    double const blend = rimBlend(ix, iy);
    return std::max(floor, std::round(cavern + (floor - cavern) * blend));
}

double topMm(double ix, double iy) {
    double const dome = std::max(0.0, 1.0 - std::pow(radiusCells(ix, iy) / 60.0, 2.0));
    return std::round(40000.0 + 20000.0 * dome);
}

// Builds the identical GameMap gen_cave_fixture.py's manifest bakes: same grid, same
// three per-cell height formulas, same five exit-shaft void regions plus the
// two showcase solid regions.
GameMap buildCaveFixture() {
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

    struct Exit {
        double cx, cy, r;  // cells
    };
    constexpr Exit k_exits[] = {
        {k_cx, k_cy, 12.0},       {k_cx - 28.0, k_cy, 7.0}, {k_cx + 28.0, k_cy, 7.0},
        {k_cx, k_cy - 28.0, 7.0}, {k_cx, k_cy + 28.0, 7.0},
    };
    for (Exit const& e : k_exits) {
        Region shaft;
        shaft.shape = RegionShape::k_circle;
        shaft.sign = RegionSign::k_void;
        shaft.extent = RegionExtent::k_layer_gap;
        shaft.base_layer = 1;
        shaft.center_x_mm = (e.cx - k_cx) * k_cell_mm;
        shaft.center_y_mm = (e.cy - k_cy) * k_cell_mm;
        shaft.radius_mm = e.r * k_cell_mm;
        map.regions.push_back(shaft);
    }

    Region side_wall;
    side_wall.shape = RegionShape::k_wall;
    side_wall.sign = RegionSign::k_solid;
    side_wall.extent = RegionExtent::k_layer_gap;
    side_wall.base_layer = 0;
    side_wall.ax_mm = -30000.0;
    side_wall.ay_mm = -70000.0;
    side_wall.bx_mm = 30000.0;
    side_wall.by_mm = -70000.0;
    side_wall.half_width_mm = 1500.0;
    map.regions.push_back(side_wall);

    Region divider;
    divider.shape = RegionShape::k_wall;
    divider.sign = RegionSign::k_solid;
    divider.extent = RegionExtent::k_layer_offset;
    divider.base_layer = 0;
    divider.z_min_mm = 0.0;
    divider.z_max_mm = 2200.0;
    divider.ax_mm = 70000.0;
    divider.ay_mm = -30000.0;
    divider.bx_mm = 70000.0;
    divider.by_mm = 30000.0;
    divider.half_width_mm = 600.0;
    map.regions.push_back(divider);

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

constexpr char const* k_cave_path = "maps/ubdev_cave_fixture.map.ubd";

GameMap const& bakedCave() {
    static GameMap const k_map = loadMap(k_cave_path);
    return k_map;
}

// layerSurfaceAt: every layer's height/normal at a handful of points must
// agree between the compiler's baked output and the in-test builder. The
// central skylight and one side exit are included -- their columns must
// still report the SAME underlying height (regions mask solidity, never the
// surface height itself).
TEST(CaveIntegrationFixture, LayerSurfaceAgreesAtSamplePoints) {
    GameMap const in_test = buildCaveFixture();
    GameMap const& baked = bakedCave();

    struct Pt {
        double x_mm, y_mm;
    };
    Pt const pts[] = {{0.0, 0.0},           {-112000.0, 0.0},    {0.0, 112000.0},
                      {-30000.0, -70000.0}, {70000.0, -30000.0}, {150000.0, 150000.0}};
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

// solidIntervals: the central skylight's own column (void through the slab)
// must agree between the two builds -- same interval count, same bounds.
TEST(CaveIntegrationFixture, SolidIntervalsAgreeAtTheSkylightColumn) {
    GameMap const in_test = buildCaveFixture();
    GameMap const& baked = bakedCave();

    std::vector<SolidInterval> const a = solidIntervals(in_test, 0.0 * mm, 0.0 * mm);
    std::vector<SolidInterval> const b = solidIntervals(baked, 0.0 * mm, 0.0 * mm);
    ASSERT_EQ(a.size(), b.size());
    for (std::size_t i = 0; i < a.size(); ++i) {
        EXPECT_EQ(a[i].lower.has_value(), b[i].lower.has_value()) << i;
        EXPECT_EQ(a[i].upper.has_value(), b[i].upper.has_value()) << i;
        if (a[i].lower.has_value() && b[i].lower.has_value()) {
            EXPECT_NEAR(a[i].lower->height_mm.numerical_value_in(mm),
                        b[i].lower->height_mm.numerical_value_in(mm), 1.0)
                << i;
        }
        if (a[i].upper.has_value() && b[i].upper.has_value()) {
            EXPECT_NEAR(a[i].upper->height_mm.numerical_value_in(mm),
                        b[i].upper->height_mm.numerical_value_in(mm), 1.0)
                << i;
        }
    }
}

// nearestBoundaries: the vertical cavern side's boundary contact for a body
// next to it must agree between the two builds (signed distance and normal).
TEST(CaveIntegrationFixture, NearestBoundariesAgreeAtTheVerticalSide) {
    GameMap const in_test = buildCaveFixture();
    GameMap const& baked = bakedCave();

    FootprintCylinder cyl;
    cyl.x_mm = 0.0 * mm;
    cyl.y_mm = -68000.0 * mm;  // ~2 m clear of the wall's solid face (at y=-70000)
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

}  // namespace
}  // namespace unbound
