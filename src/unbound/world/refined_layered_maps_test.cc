/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <limits>
#include <optional>
#include <sstream>
#include <string>
#include <vector>

#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

// The shipped multi-layer maps whose manifests refine their grid: each bakes at its refined cell
// size (1 m), has its cell shrunk by exactly the refine factor, keeps
// its authored samples, and (cave) answers solid-or-void like its unrefined bake away from every
// layer surface.
namespace unbound {
namespace {

struct Source {
    ManifestSpec spec;
    std::vector<LayerImage> images;
    std::optional<SkyboxImage> skybox;
};

Source loadSource(std::string const& name) {
    std::string const dir = "maps/" + name + "_source/";
    std::ifstream in(dir + name + ".json");
    std::stringstream text;
    text << in.rdbuf();
    Source src;
    src.spec = parseManifest(text.str());
    for (LayerSource const& l : src.spec.layers) {
        src.images.push_back(loadHeightmapPng(dir + l.heightmap_path));
    }
    if (src.spec.skybox && !src.spec.skybox->equirect_path.empty())
        src.skybox = loadSkyboxImage(dir + src.spec.skybox->equirect_path);
    return src;
}

GameMap bakeWithRefine(Source const& src, int refine) {
    ManifestSpec spec = src.spec;
    spec.refine = refine;
    std::ostringstream warnings;
    return bakeMap(spec, src.images, src.skybox, warnings);
}

struct Refined {
    std::string name;
    double cell_m;
};

class RefinedLayeredMapsTest : public ::testing::TestWithParam<Refined> {};

TEST_P(RefinedLayeredMapsTest, BakesAtItsRefinedCellSize) {
    GameMap const map = loadMap("maps/" + GetParam().name + ".map.ubd");
    EXPECT_DOUBLE_EQ(map.cell_size_m, GetParam().cell_m);
    EXPECT_GT(map.layers.size(), 1u);
}

TEST_P(RefinedLayeredMapsTest, CellShrinksByTheRefineFactor) {
    Source const src = loadSource(GetParam().name);
    ASSERT_GT(src.spec.refine, 1) << "the manifest does not refine";
    GameMap const shipped = loadMap("maps/" + GetParam().name + ".map.ubd");
    GameMap const coarse = bakeWithRefine(src, 1);
    EXPECT_DOUBLE_EQ(shipped.cell_size_m * src.spec.refine, coarse.cell_size_m);
    EXPECT_DOUBLE_EQ(shipped.width_m, coarse.width_m);
    EXPECT_DOUBLE_EQ(shipped.depth_m, coarse.depth_m);
}

TEST_P(RefinedLayeredMapsTest, AuthoredGridPointsKeepTheirDecodedHeights) {
    std::string const& name = GetParam().name;
    Source const src = loadSource(name);
    int const n = src.spec.refine;
    ASSERT_GT(n, 1) << "the manifest does not refine";
    GameMap const shipped = loadMap("maps/" + name + ".map.ubd");
    GameMap const coarse = bakeWithRefine(src, 1);
    ASSERT_EQ(shipped.layers.size(), coarse.layers.size());
    auto const un = static_cast<std::uint32_t>(n);
    for (std::size_t li = 0; li < coarse.layers.size(); ++li) {
        MapLayer const& c = coarse.layers[li];
        MapLayer const& r = shipped.layers[li];
        ASSERT_EQ(r.grid_width, (c.grid_width - 1) * un + 1);
        ASSERT_EQ(r.grid_height, (c.grid_height - 1) * un + 1);
        for (std::uint32_t y = 0; y < c.grid_height; ++y) {
            for (std::uint32_t x = 0; x < c.grid_width; ++x) {
                ASSERT_EQ(r.heights_m[static_cast<std::size_t>(y * un) * r.grid_width + x * un],
                          c.heights_m[static_cast<std::size_t>(y) * c.grid_width + x])
                    << name << " layer " << li << " at " << x << "," << y;
            }
        }
    }
}

INSTANTIATE_TEST_SUITE_P(Shipped, RefinedLayeredMapsTest,
                         ::testing::Values(Refined{"ubd_cave", 1.0},
                                           Refined{"ubdev_cave_stress", 1.0},
                                           Refined{"ubd_skatepark", 1.0},
                                           Refined{"ubdev_testbed", 1.0}),
                         [](auto const& info) { return info.param.name; });

// Vertical distance from z to the nearest layer surface of `map` at (x, y).
double distanceToLayersMm(GameMap const& map, double x_mm, double y_mm, double z_mm) {
    double best = std::numeric_limits<double>::infinity();
    for (std::size_t li = 0; li < map.layers.size(); ++li) {
        double const h =
            layerSurfaceAt(map, li, x_mm * mm, y_mm * mm).height_mm.numerical_value_in(mm);
        best = std::min(best, std::abs(z_mm - h));
    }
    return best;
}

TEST(RefinedCave, SolidOrVoidAwayFromTheLayersMatchesTheUnrefinedBake) {
    Source const src = loadSource("ubdev_cave_fixture");
    GameMap const refined = bakeWithRefine(src, src.spec.refine);
    GameMap const coarse = bakeWithRefine(src, 1);
    double const half_w = coarse.width_m * 500.0, half_d = coarse.depth_m * 500.0;
    std::size_t compared = 0;
    // An off-lattice sweep over the whole map, every 1.5 m up the column.
    for (double x = -half_w + 1300.0; x < half_w; x += 9700.0) {
        for (double y = -half_d + 2100.0; y < half_d; y += 9700.0) {
            for (double z = -3000.0; z < 60000.0; z += 1500.0) {
                if (distanceToLayersMm(refined, x, y, z) <= 2000.0) continue;
                if (distanceToLayersMm(coarse, x, y, z) <= 2000.0) continue;
                ++compared;
                EXPECT_EQ(pointInSolidColumn(refined, x * mm, y * mm, z * mm),
                          pointInSolidColumn(coarse, x * mm, y * mm, z * mm))
                    << "(" << x << ", " << y << ", " << z << ")";
            }
        }
    }
    EXPECT_GT(compared, 1000u);
}

}  // namespace
}  // namespace unbound
