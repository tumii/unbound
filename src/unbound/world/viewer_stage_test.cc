/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/viewer_stage.hpp"

#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <utility>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/spawn_surface.hpp"
#include "unbound/common/suit/suits.hpp"
#include "unbound/common/units.hpp"
#include "unbound/structure/structure_primitive.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_points = 201;
constexpr double k_half_extent_mm = 500'000.0;
constexpr double k_cell_mm = 5'000.0;

double gridCoordMm(std::uint32_t i) { return -k_half_extent_mm + k_cell_mm * i; }

// --- stageGroundHeightMm ---

TEST(StageGroundHeightTest, IsZeroAtTheOrigin) {
    EXPECT_DOUBLE_EQ(stageGroundHeightMm(0.0, 0.0), 0.0);
}

TEST(StageGroundHeightTest, StaysWithinTheDocumentedBandOnASampleGrid) {
    for (double x = -500'000.0; x <= 500'000.0; x += 2'500.0) {
        for (double y = -500'000.0; y <= 500'000.0; y += 2'500.0) {
            double const h = stageGroundHeightMm(x, y);
            EXPECT_LE(h, 0.0) << x << "," << y;
            EXPECT_GE(h, -1600.0) << x << "," << y;
        }
    }
}

TEST(StageGroundHeightTest, IsSymmetricUnderPointReflection) {
    for (double x = -480'000.0; x <= 480'000.0; x += 17'300.0) {
        for (double y = -480'000.0; y <= 480'000.0; y += 23'900.0) {
            EXPECT_NEAR(stageGroundHeightMm(x, y), stageGroundHeightMm(-x, -y), 1e-6)
                << x << "," << y;
        }
    }
}

TEST(StageGroundHeightTest, IsNotFlat) {
    bool varies = false;
    for (double x = 0.0; x <= 100'000.0; x += 5'000.0) {
        if (stageGroundHeightMm(x, 0.0) < -1.0) varies = true;
    }
    EXPECT_TRUE(varies);
}

// --- viewerStageMap: terrain ---

TEST(ViewerStageMapTest, OneLayerOf201By201PointsOverTheDocumentedExtent) {
    GameMap const map = viewerStageMap();
    EXPECT_DOUBLE_EQ(map.width_m, k_stage_extent_m);
    EXPECT_DOUBLE_EQ(map.depth_m, k_stage_extent_m);
    EXPECT_DOUBLE_EQ(map.cell_size_m, k_stage_cell_m);
    ASSERT_EQ(map.layers.size(), 1U);
    MapLayer const& layer = map.layers[0];
    EXPECT_EQ(layer.grid_width, k_points);
    EXPECT_EQ(layer.grid_height, k_points);
    EXPECT_EQ(layer.heights_m.size(), std::size_t{k_points} * k_points);
    EXPECT_EQ(layer.normals_xyz_m.size(), std::size_t{k_points} * k_points * 3);
}

TEST(ViewerStageMapTest, GridHeightsAreTheGroundFunction) {
    GameMap const map = viewerStageMap();
    ASSERT_EQ(map.layers.size(), 1U);
    MapLayer const& layer = map.layers[0];
    ASSERT_EQ(layer.heights_m.size(), std::size_t{k_points} * k_points);
    for (std::uint32_t j = 0; j < k_points; j += 7) {
        for (std::uint32_t i = 0; i < k_points; i += 7) {
            double const stored_mm = 1000.0 * layer.heights_m[std::size_t{j} * k_points + i];
            EXPECT_NEAR(stored_mm, stageGroundHeightMm(gridCoordMm(i), gridCoordMm(j)), 0.5)
                << i << "," << j;
        }
    }
}

// Unit length, pointing up, and tilted against the ground's slope (a central difference of the
// ground function stands in for its gradient).
TEST(ViewerStageMapTest, NormalsAreUnitAndFollowTheSlope) {
    GameMap const map = viewerStageMap();
    ASSERT_EQ(map.layers.size(), 1U);
    MapLayer const& layer = map.layers[0];
    ASSERT_EQ(layer.normals_xyz_m.size(), std::size_t{k_points} * k_points * 3);
    for (std::uint32_t j = 1; j + 1 < k_points; j += 9) {
        for (std::uint32_t i = 1; i + 1 < k_points; i += 9) {
            std::size_t const c = (std::size_t{j} * k_points + i) * 3;
            double const nx = layer.normals_xyz_m[c];
            double const ny = layer.normals_xyz_m[c + 1];
            double const nz = layer.normals_xyz_m[c + 2];
            EXPECT_NEAR(std::sqrt(nx * nx + ny * ny + nz * nz), 1.0, 1e-5) << i << "," << j;
            EXPECT_GT(nz, 0.0);
            double const x = gridCoordMm(i);
            double const y = gridCoordMm(j);
            double const d = 1.0;
            double const gx = (stageGroundHeightMm(x + d, y) - stageGroundHeightMm(x - d, y)) / 2;
            double const gy = (stageGroundHeightMm(x, y + d) - stageGroundHeightMm(x, y - d)) / 2;
            double const len = std::sqrt(gx * gx + gy * gy + 1.0);
            EXPECT_NEAR(nx, -gx / len, 1e-4) << i << "," << j;
            EXPECT_NEAR(ny, -gy / len, 1e-4) << i << "," << j;
        }
    }
}

TEST(ViewerStageMapTest, TheGroundIsFilledWithoutGridOrHeightLines) {
    GameMap const map = viewerStageMap();
    ASSERT_EQ(map.layers.size(), 1U);
    LayerStyle const& style = map.layers[0].style;
    EXPECT_EQ(style.fill_color, k_stage_ground_color);
    EXPECT_FLOAT_EQ(style.grid_color.a, 0.0f);
    EXPECT_FLOAT_EQ(style.height_line_color.a, 0.0f);
}

// --- viewerStageMap: the pillar ---

TEST(ViewerStageMapTest, OnePillarCylinderOnTheOrigin) {
    GameMap const map = viewerStageMap();
    ASSERT_EQ(map.structures.size(), 1U);
    StructurePrimitive const& p = map.structures[0];
    EXPECT_EQ(p.kind, StructureKind::k_frustum);
    EXPECT_DOUBLE_EQ(p.center_x_mm, 0.0);
    EXPECT_DOUBLE_EQ(p.center_y_mm, 0.0);
    double const heavy_radius_mm =
        static_cast<double>(suit::describe(suit::SuitType::k_heavy).radius.numerical_value_in(mm));
    EXPECT_NEAR(p.radius_mm, k_stage_pillar_radius_share * heavy_radius_mm, 1e-6);
    EXPECT_DOUBLE_EQ(p.top_radius_mm, p.radius_mm);
    EXPECT_GT(p.radius_mm, heavy_radius_mm);
    EXPECT_NEAR(p.center_z_mm + p.half_z_mm, k_stage_pillar_height_mm, 1e-6);
    EXPECT_NEAR(p.center_z_mm - p.half_z_mm, -k_stage_pillar_sink_mm, 1e-6);
}

TEST(ViewerStageMapTest, ThePillarIsFilledWithoutGridOrOutline) {
    GameMap const map = viewerStageMap();
    ASSERT_EQ(map.structures.size(), 1U);
    StructureStyle const& style = map.structures[0].style;
    EXPECT_EQ(style.fill_color, k_stage_pillar_color);
    EXPECT_FLOAT_EQ(style.grid_color.a, 0.0f);
    EXPECT_FLOAT_EQ(style.outline_color.a, 0.0f);
}

TEST(ViewerStageMapTest, SpawnSurfaceIsThePillarTopAtTheOrigin) {
    GameMap const map = viewerStageMap();
    EXPECT_QUANTITY_NEAR(k_stage_pillar_height_mm * mm, spawnSurfaceHeight(map, 0.0 * mm, 0.0 * mm),
                         1e-6 * mm);
}

// 50 m out (a grid point in every direction) the pillar is far away: the surface is the ground.
TEST(ViewerStageMapTest, SpawnSurfaceIsTheGroundAwayFromThePillar) {
    GameMap const map = viewerStageMap();
    for (auto const [x, y] : {std::pair{50'000.0, 0.0}, std::pair{0.0, 50'000.0},
                              std::pair{-50'000.0, 0.0}, std::pair{0.0, -50'000.0}}) {
        EXPECT_QUANTITY_NEAR(stageGroundHeightMm(x, y) * mm,
                             spawnSurfaceHeight(map, x * mm, y * mm), 1.0 * mm)
            << x << "," << y;
    }
}

// --- viewerStageMap: the rest ---

TEST(ViewerStageMapTest, CarriesTheStageSkyColour) {
    GameMap const map = viewerStageMap();
    ASSERT_TRUE(map.sky_color.has_value());
    EXPECT_EQ(*map.sky_color, k_stage_sky_color);
}

TEST(ViewerStageMapTest, HasNoModeDataOrPlayBoundsAndABuiltRegionIndex) {
    GameMap const map = viewerStageMap();
    EXPECT_TRUE(map.regions.empty());
    EXPECT_TRUE(map.zones.empty());
    EXPECT_TRUE(map.spawn_zones.empty());
    EXPECT_TRUE(map.objectives.empty());
    EXPECT_FALSE(map.play_bounds.has_value());
    EXPECT_FALSE(map.region_index_offsets.empty());
}

TEST(ViewerStageMapTest, IsDeterministic) {
    GameMap const a = viewerStageMap();
    GameMap const b = viewerStageMap();
    ASSERT_EQ(a.layers.size(), b.layers.size());
    for (std::size_t l = 0; l < a.layers.size(); ++l) {
        EXPECT_EQ(a.layers[l].heights_m, b.layers[l].heights_m);
        EXPECT_EQ(a.layers[l].normals_xyz_m, b.layers[l].normals_xyz_m);
        EXPECT_EQ(a.layers[l].style, b.layers[l].style);
    }
    ASSERT_EQ(a.structures.size(), b.structures.size());
    for (std::size_t s = 0; s < a.structures.size(); ++s) {
        EXPECT_EQ(a.structures[s].kind, b.structures[s].kind);
        EXPECT_EQ(a.structures[s].radius_mm, b.structures[s].radius_mm);
        EXPECT_EQ(a.structures[s].center_z_mm, b.structures[s].center_z_mm);
        EXPECT_EQ(a.structures[s].half_z_mm, b.structures[s].half_z_mm);
        EXPECT_EQ(a.structures[s].style, b.structures[s].style);
    }
    EXPECT_EQ(a.sky_color, b.sky_color);
    EXPECT_EQ(a.region_index_offsets, b.region_index_offsets);
}

}  // namespace
}  // namespace unbound
