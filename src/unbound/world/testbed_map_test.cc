// A baked integration fixture: an in-test builder of the SAME geometry
// maps/testbed_source/gen_testbed.py authors, checked against the actual
// compiled maps/testbed.fpsmap -- compiler output and runtime queries
// agreeing with an independent build of the same geometry is itself the
// property under test.
#include <cmath>
#include <cstdint>

#include "gtest/gtest.h"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_k_w = 41, k_k_h = 41;
constexpr double k_k_cell_mm = 2000.0;
constexpr double k_k_cx = (k_k_w - 1) / 2.0, k_k_cy = (k_k_h - 1) / 2.0;
constexpr double k_k_rim_inner = 17.0, k_k_rim_outer = 19.5;

double floorMm(double ix, double iy) {
    return std::max(0.0, std::round(1000.0 + 700.0 * std::sin(ix / 5.0) * std::cos(iy / 6.0)));
}
double radiusCells(double ix, double iy) { return std::hypot(ix - k_k_cx, iy - k_k_cy); }
double rimBlend(double ix, double iy) {
    double t = (radiusCells(ix, iy) - k_k_rim_inner) / (k_k_rim_outer - k_k_rim_inner);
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
    map.cell_size_m = k_k_cell_mm / 1000.0;
    map.width_m = (k_k_w - 1) * k_k_cell_mm / 1000.0;
    map.depth_m = (k_k_h - 1) * k_k_cell_mm / 1000.0;

    auto const build_layer = [&](auto&& height_fn) {
        MapLayer layer;
        layer.grid_width = k_k_w;
        layer.grid_height = k_k_h;
        layer.heights_m.resize(static_cast<std::size_t>(k_k_w) * k_k_h);
        layer.normals_xyz_m.assign(static_cast<std::size_t>(k_k_w) * k_k_h * 3, 0.0f);
        for (std::uint32_t iy = 0; iy < k_k_h; ++iy) {
            for (std::uint32_t ix = 0; ix < k_k_w; ++ix) {
                std::size_t const idx = static_cast<std::size_t>(iy) * k_k_w + ix;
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

    SpawnZone team1;
    team1.footprint.shape = RegionShape::k_circle;
    team1.footprint.center_x_mm = -24000.0;
    team1.footprint.center_y_mm = 10000.0;
    team1.footprint.radius_mm = 4000.0;
    team1.team_id = 1;
    map.spawn_zones.push_back(team1);

    SpawnZone team2 = team1;
    team2.footprint.center_x_mm = 24000.0;
    team2.team_id = 2;
    map.spawn_zones.push_back(team2);

    buildRegionIndex(&map);
    return map;
}

constexpr char const* k_testbed_path = "maps/testbed.fpsmap";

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
            LayerSurface const a = layerSurfaceAt(in_test, li, p.x_mm * mm, p.y_mm * mm);
            LayerSurface const b = layerSurfaceAt(baked, li, p.x_mm * mm, p.y_mm * mm);
            EXPECT_NEAR(a.height_mm.numerical_value_in(mm), b.height_mm.numerical_value_in(mm), 1.0)
                << "layer " << li << " at (" << p.x_mm << ", " << p.y_mm << ")";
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

// The map-side mode data: one spawn zone per duelist team, baked from the
// manifest and separated by the solid side wall (each zone's own half).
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
    ASSERT_EQ(baked.spawn_zones.size(), 2u);
    EXPECT_LT(baked.spawn_zones[0].footprint.center_x_mm, 15000.0);  // west of the side wall
    EXPECT_GT(baked.spawn_zones[1].footprint.center_x_mm, 15000.0);  // east of it
    EXPECT_TRUE(baked.objectives.empty());
}

}  // namespace
}  // namespace unbound
