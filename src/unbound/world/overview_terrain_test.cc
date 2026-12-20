/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/world/overview_terrain.hpp"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/overview_surface.hpp"
#include "src/unbound/world/overview_terrain_build.hpp"
#include "src/unbound/world/top_surface.hpp"
#include "unbound/common/units.hpp"
#include "unbound/test_support/quantity_matchers.hpp"

// buildOverviewTerrain's own contract: cols*rows bytes normalised against
// THIS map's sampled min/max (a flat map -> all zero), the row-major storage
// OverviewTerrain::at() indexes, and the cols=rows=1 boundary.
namespace unbound {
namespace {

// A single MapLayer whose height is a pure linear function of world (x, y):
// height_m = k_slope_x * x_m + k_slope_y * y_m. sampleGround's per-square two-triangle split
// (world/terrain_square.hpp's least-deviation diagonal) of a grid sampled from a truly linear
// (planar) function is exact everywhere within it regardless of which diagonal a given square
// picks -- both triangles of a plane's own samples are coplanar with it -- so
// buildOverviewTerrain's cell-centre samples read the plane's analytic value regardless of how
// coarse/fine the overview's own cols/rows grid is.
GameMap linearHeightMap(double slope_x, double slope_y) {
    constexpr std::uint32_t k_n = 21;    // grid vertices per axis
    constexpr double k_cell_mm = 100.0;  // 100 mm apart -> 2000 mm (2 m) map
    GameMap map;
    map.cell_size_m = k_cell_mm / 1000.0;
    map.width_m = static_cast<double>(k_n - 1) * k_cell_mm / 1000.0;
    map.depth_m = static_cast<double>(k_n - 1) * k_cell_mm / 1000.0;
    MapLayer layer;
    layer.grid_width = k_n;
    layer.grid_height = k_n;
    layer.heights_m.resize(static_cast<std::size_t>(k_n) * k_n);
    layer.normals_xyz_m.assign(static_cast<std::size_t>(k_n) * k_n * 3, 0.0f);
    double const half_mm = static_cast<double>(k_n - 1) * k_cell_mm / 2.0;
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        double const y_m = (static_cast<double>(iy) * k_cell_mm - half_mm) / 1000.0;
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            double const x_m = (static_cast<double>(ix) * k_cell_mm - half_mm) / 1000.0;
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            layer.heights_m[i] = static_cast<float>(slope_x * x_m + slope_y * y_m);
            layer.normals_xyz_m[i * 3 + 2] = 1.0f;
        }
    }
    map.layers.push_back(layer);
    return map;
}

TEST(BuildOverviewTerrainTest, FlatMapYieldsAllZeroShadeAtTheDocumentedByteCountAndMapDims) {
    GameMap const map = flatFloor();  // 16 m x 16 m, height 0 everywhere
    OverviewTerrain const terrain = buildOverviewTerrain(map, 6, 4);
    EXPECT_EQ(terrain.cols, 6u);
    EXPECT_EQ(terrain.rows, 4u);
    ASSERT_EQ(terrain.shade.size(), 24u);
    for (std::uint8_t s : terrain.shade) {
        EXPECT_EQ(s, 0);
    }
    EXPECT_EQ(terrain.map_width_mm, static_cast<std::int32_t>(std::llround(map.width_m * 1000)));
    EXPECT_EQ(terrain.map_depth_mm, static_cast<std::int32_t>(std::llround(map.depth_m * 1000)));
}

// A pure single-sample-point request (cols = rows = 1): the one sample's height is trivially
// both the min and the max, so the range is floored at 1 mm and the lone cell reads 0 -- the
// same "no divide by zero" rule the flat-map case exercises, but forced by a degenerate grid
// rather than a degenerate map.
TEST(BuildOverviewTerrainTest, OneByOneGridGivesExactlyOneZeroCell) {
    GameMap const map = linearHeightMap(/*slope_x=*/5.0, /*slope_y=*/0.0);
    OverviewTerrain const terrain = buildOverviewTerrain(map, 1, 1);
    EXPECT_EQ(terrain.cols, 1u);
    EXPECT_EQ(terrain.rows, 1u);
    ASSERT_EQ(terrain.shade.size(), 1u);
    EXPECT_EQ(terrain.at(0, 0), 0);
}

// height rising with x: shade must be non-decreasing along a row, and (with a big enough,
// distinctly-quantised spread) the row's own min (0) and max (255) each show up at exactly one
// cell -- the leftmost and rightmost columns.
TEST(BuildOverviewTerrainTest, ShadeIsNonDecreasingAlongARowForAMapRisingWithX) {
    GameMap const map = linearHeightMap(/*slope_x=*/10.0, /*slope_y=*/0.0);
    constexpr std::uint32_t k_cols = 8;
    OverviewTerrain const terrain = buildOverviewTerrain(map, k_cols, 3);

    for (std::uint32_t row = 0; row < 3; ++row) {
        int zero_count = 0;
        int max_count = 0;
        std::uint8_t previous = terrain.at(0, row);
        for (std::uint32_t col = 0; col < k_cols; ++col) {
            std::uint8_t const shade = terrain.at(col, row);
            EXPECT_GE(shade, previous) << "row " << row << " col " << col;
            previous = shade;
            if (shade == 0) ++zero_count;
            if (shade == 255) ++max_count;
        }
        EXPECT_EQ(zero_count, 1) << "row " << row;
        EXPECT_EQ(max_count, 1) << "row " << row;
        EXPECT_EQ(terrain.at(0, row), 0) << "row " << row;
        EXPECT_EQ(terrain.at(k_cols - 1, row), 255) << "row " << row;
    }
}

// at(col, row) is documented as row-major (row = y outer, col = x inner). Build a plane whose
// height depends strongly on x and weakly (but distinctly) on y, on a deliberately non-square
// grid (2 cols x 3 rows), so a col/row mix-up in at() cannot coincidentally read the right byte:
// within a fixed column, shade must still increase with row (the weak y-term), and within a
// fixed row, shade must increase with col (the dominant x-term).
TEST(BuildOverviewTerrainTest, AtIndexesColumnAlongXAndRowAlongY) {
    GameMap const map = linearHeightMap(/*slope_x=*/100.0, /*slope_y=*/1.0);
    OverviewTerrain const terrain = buildOverviewTerrain(map, 2, 3);
    ASSERT_EQ(terrain.shade.size(), 6u);

    for (std::uint32_t col = 0; col < 2; ++col) {
        EXPECT_LT(terrain.at(col, 0), terrain.at(col, 1)) << "col " << col;
        EXPECT_LT(terrain.at(col, 1), terrain.at(col, 2)) << "col " << col;
    }
    for (std::uint32_t row = 0; row < 3; ++row) {
        EXPECT_LT(terrain.at(0, row), terrain.at(1, row)) << "row " << row;
    }
}

// --- the top surface ---------------------------------------------------------

std::vector<double> topSurfaceAtCellCentres(GameMap const& map, std::uint32_t cols,
                                            std::uint32_t rows) {
    double const w_mm = map.width_m * 1000.0;
    double const d_mm = map.depth_m * 1000.0;
    std::vector<double> heights;
    for (std::uint32_t r = 0; r < rows; ++r) {
        double const y = -d_mm / 2.0 + (r + 0.5) * (d_mm / rows);
        for (std::uint32_t c = 0; c < cols; ++c) {
            double const x = -w_mm / 2.0 + (c + 0.5) * (w_mm / cols);
            heights.push_back(
                toMillimetersF64(topSurfaceHeight(map, milliMetersF64(x), milliMetersF64(y))));
        }
    }
    return heights;
}

// The documented byte mapping: floor(clamp((h - min) / range, 0, 1) * 255), range floored at 1 mm.
void expectNormalisedTopSurface(GameMap map, std::uint32_t cols, std::uint32_t rows) {
    map.overview_layer = upmostGroundLayer(map);
    std::vector<double> const h = topSurfaceAtCellCentres(map, cols, rows);
    double const lo = *std::min_element(h.begin(), h.end());
    double const hi = *std::max_element(h.begin(), h.end());
    double const range = std::max(hi - lo, 1.0);
    OverviewTerrain const terrain = buildOverviewTerrain(map, cols, rows);
    ASSERT_EQ(terrain.shade.size(), h.size());
    for (std::uint32_t r = 0; r < rows; ++r) {
        for (std::uint32_t c = 0; c < cols; ++c) {
            double const t = std::clamp((h[r * cols + c] - lo) / range, 0.0, 1.0);
            auto const expected = static_cast<std::uint8_t>(std::floor(t * 255.0));
            EXPECT_EQ(terrain.at(c, r), expected)
                << cols << "x" << rows << " cell " << c << "," << r;
        }
    }
}

bool isConstant(OverviewTerrain const& terrain) {
    return std::all_of(terrain.shade.begin(), terrain.shade.end(),
                       [&](std::uint8_t s) { return s == terrain.shade.front(); });
}

TEST(BuildOverviewTerrainTest, ShadesTheNormalisedTopSurfaceOnStackedFixtures) {
    for (GameMap const& map : {hillyGroundWithRoundShaft(), flatSlabWithShaft()}) {
        expectNormalisedTopSurface(map, 1, 1);
        expectNormalisedTopSurface(map, 7, 7);
        expectNormalisedTopSurface(map, 12, 5);
    }
}

TEST(BuildOverviewTerrainTest, ShadesTheNormalisedTopSurfaceOnShippedMaps) {
    for (char const* path : {"maps/ubd_skatepark.map.ubd", "maps/ubdev_pipe_park.map.ubd"}) {
        GameMap const map = loadMap(path);
        expectNormalisedTopSurface(map, 1, 1);
        expectNormalisedTopSurface(map, 16, 16);
        expectNormalisedTopSurface(map, 20, 9);
    }
}

TEST(BuildOverviewTerrainOnLayerTest, TheDefaultLayerIsBuildOverviewTerrainByteForByte) {
    using Key = std::optional<std::uint32_t>;
    for (Key const key : {Key{}, Key{0u}, Key{2u}}) {
        GameMap map = flatSlabWithShaft();
        map.overview_layer = key;
        OverviewTerrain const a = buildOverviewTerrain(map, 16, 9);
        OverviewTerrain const b =
            buildOverviewTerrainOnLayer(map, defaultOverviewLayer(map), 16, 9);
        EXPECT_EQ(a.cols, b.cols);
        EXPECT_EQ(a.rows, b.rows);
        EXPECT_EQ(a.map_width_mm, b.map_width_mm);
        EXPECT_EQ(a.map_depth_mm, b.map_depth_mm);
        EXPECT_EQ(a.shade, b.shade);
    }
}

TEST(BuildOverviewTerrainOnLayerTest, LayerZeroUnderASlabIsFlatAndTheTopIsNot) {
    // flatSlabWithShaft: a flat floor; the top reads the slab with the shaft through it.
    GameMap const map = flatSlabWithShaft();
    EXPECT_TRUE(isConstant(buildOverviewTerrainOnLayer(map, 0, 16, 16)));
    EXPECT_FALSE(isConstant(buildOverviewTerrainOnLayer(map, 2, 16, 16)));
}

TEST(BuildOverviewTerrainTest, FlatTopSurfaceOverStackedLayersIsAllZero) {
    GameMap map = twoStackedGaps();
    map.overview_layer = upmostGroundLayer(map);
    OverviewTerrain const terrain = buildOverviewTerrain(map, 8, 5);
    for (std::uint8_t s : terrain.shade) {
        EXPECT_EQ(s, 0);
    }
}

TEST(BuildOverviewTerrainTest, FlatLayerZeroUnderAnUnevenTopIsNotConstant) {
    // Layer 0 is flat; the slab top and the shaft floor differ.
    GameMap map = flatSlabWithShaft();
    map.overview_layer = upmostGroundLayer(map);
    OverviewTerrain const terrain = buildOverviewTerrain(map, 16, 16);
    EXPECT_FALSE(isConstant(terrain));
    // The shaft (centre) reads darker than the slab (corner).
    EXPECT_LT(terrain.at(8, 8), terrain.at(0, 0));
}

// On single-layer maps without carve regions the top surface is layer 0 bit for bit at every
// overview cell centre, so the overview shades exactly what it shaded from layer 0.
TEST(BuildOverviewTerrainTest, SingleLayerShippedMapsShadeLayerZeroUnchanged) {
    for (char const* path : {"maps/dangerous_crossing_t2.map.ubd", "maps/ubdev_pipe_park.map.ubd",
                             "maps/ta_dangerous_crossing.map.ubd"}) {
        GameMap const map = loadMap(path);
        ASSERT_TRUE(map.regions.empty()) << path;
        double const w_mm = map.width_m * 1000.0;
        double const d_mm = map.depth_m * 1000.0;
        std::uint32_t const n = k_overview_terrain_cells;
        for (std::uint32_t r = 0; r < n; ++r) {
            for (std::uint32_t c = 0; c < n; ++c) {
                MilliMeterF64 const x = milliMetersF64(-w_mm / 2.0 + (c + 0.5) * (w_mm / n));
                MilliMeterF64 const y = milliMetersF64(-d_mm / 2.0 + (r + 0.5) * (d_mm / n));
                EXPECT_QUANTITY_EQ(sampleGround(map, x, y).height_mm, topSurfaceHeight(map, x, y))
                    << path << " cell " << c << "," << r;
            }
        }
        expectNormalisedTopSurface(map, n, n);
    }
}

TEST(BuildOverviewTerrainTest, SkateparkIsNotConstant) {
    GameMap map = loadMap("maps/ubd_skatepark.map.ubd");
    map.overview_layer = upmostGroundLayer(map);
    EXPECT_FALSE(
        isConstant(buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)));
}

// With the floor as the overview layer the slab and the shaft are cut away: the flat floor
// shades flat.
TEST(BuildOverviewTerrainTest, ShadesTheOverviewLayerNotTheTopSurface) {
    GameMap map = flatSlabWithShaft();
    map.overview_layer = 0u;
    OverviewTerrain const terrain = buildOverviewTerrain(map, 16, 16);
    for (std::uint8_t s : terrain.shade) {
        EXPECT_EQ(s, 0);
    }
}

// Smoke: the shipped cave reads its floor, so the high flag levels and walls shade brighter than
// the pool at the centre instead of the flat roof shading uniformly.
TEST(BuildOverviewTerrainTest, StalactiteShadesItsFloorWithTheHighGroundBrighterThanThePool) {
    GameMap const map = loadMap("maps/ubd_stalactite.map.ubd");
    std::uint32_t const n = k_overview_terrain_cells;
    OverviewTerrain const terrain = buildOverviewTerrain(map, n, n);
    ASSERT_EQ(terrain.shade.size(), static_cast<std::size_t>(n) * n);
    EXPECT_FALSE(isConstant(terrain));
    double const w_mm = map.width_m * 1000.0;
    double const d_mm = map.depth_m * 1000.0;
    std::uint32_t const centre = n / 2;  // the cell whose lower corner is the map centre
    int high_cells = 0;
    for (std::uint32_t r = 0; r < n; ++r) {
        for (std::uint32_t c = 0; c < n; ++c) {
            MilliMeterF64 const x = milliMetersF64(-w_mm / 2.0 + (c + 0.5) * (w_mm / n));
            MilliMeterF64 const y = milliMetersF64(-d_mm / 2.0 + (r + 0.5) * (d_mm / n));
            if (sampleGround(map, x, y).height_mm > milliMetersF64(270'000.0)) {
                ++high_cells;
                EXPECT_GT(terrain.at(c, r), terrain.at(centre, centre)) << "cell " << c << "," << r;
            }
        }
    }
    EXPECT_GT(high_cells, 0);
}

}  // namespace
}  // namespace unbound
