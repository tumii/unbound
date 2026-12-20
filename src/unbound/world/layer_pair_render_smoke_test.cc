/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// End-to-end smoke for a bounded layer pair's render: manifest -> parseManifest -> bakeMap ->
// buildTerrainChunks + buildRegionWallMesh, the entry points the map tool and the game use. The
// pair's layers draw only inside the footprint, and the footprint's border gets its wall.

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_compile_lib.hpp"
#include "src/unbound/world/map_data.hpp"

namespace unbound {
namespace {

constexpr std::uint32_t k_n = 21;  // 1 m cells, +-10 m
constexpr double k_cell_mm = 1000.0;
constexpr double k_half_mm = (k_n - 1) * k_cell_mm / 2.0;
constexpr double k_radius_mm = 3500.0;
constexpr std::uint16_t k_ground_mm = 2000;
constexpr std::uint16_t k_ceiling_mm = 3000;
constexpr std::uint16_t k_top_mm = 4000;

// Ordered heights within 7 m of the centre; beyond it the pair is inverted and far above, which
// only a bounded pair that ignores its unused samples bakes and draws cleanly.
std::vector<LayerImage> images() {
    std::vector<LayerImage> out(3);
    for (std::size_t l = 0; l < 3; ++l) {
        out[l].width = k_n;
        out[l].height = k_n;
        out[l].samples.resize(static_cast<std::size_t>(k_n) * k_n);
    }
    for (std::uint32_t iy = 0; iy < k_n; ++iy) {
        for (std::uint32_t ix = 0; ix < k_n; ++ix) {
            double const x = ix * k_cell_mm - k_half_mm;
            double const y = iy * k_cell_mm - k_half_mm;
            bool const near = std::abs(x) <= 7000.0 && std::abs(y) <= 7000.0;
            std::size_t const i = static_cast<std::size_t>(iy) * k_n + ix;
            out[0].samples[i] = k_ground_mm;
            out[1].samples[i] = near ? k_ceiling_mm : 30'000;
            out[2].samples[i] = near ? k_top_mm : 25'000;
        }
    }
    return out;
}

TEST(LayerPairRenderSmoke, BakedBoundedPairDrawsOnlyInsideItsFootprintWithAWall) {
    constexpr char const* k_text =
        R"json({ "cell_size_mm": 1000, "spawn_layer": 0, "overview_layer": 2, "layers": [
        { "heightmap": "l0.png", "z_zero_mm": 0, "z_step_mm": 1 },
        { "heightmap": "l1.png", "z_zero_mm": 0, "z_step_mm": 1, "bounded": true },
        { "heightmap": "l2.png", "z_zero_mm": 0, "z_step_mm": 1 } ],
      "regions": [ { "shape": "circle", "sign": "solid", "extent": "layer_gap", "base_layer": 1,
                     "center_mm": [0, 0], "radius_mm": 3500 } ] })json";
    GameMap const map = bakeMap(parseManifest(k_text), images());
    ASSERT_EQ(map.layers.size(), 3u);
    ASSERT_TRUE(map.layers[1].pair_bounded);

    std::vector<render3d::TerrainChunk> const chunks = render3d::buildTerrainChunks(map);
    bool drew[3] = {false, false, false};
    for (render3d::TerrainChunk const& chunk : chunks) {
        ASSERT_LT(chunk.layer, 3u);
        if (!chunk.indices.empty()) drew[chunk.layer] = true;
        if (chunk.layer == 0) continue;
        for (std::uint32_t const index : chunk.indices) {
            render3d::TerrainVertex const& v = chunk.vertices[index];
            EXPECT_LE(std::hypot(v.position[0], v.position[1]), k_radius_mm + 1.0)
                << "layer " << chunk.layer;
            EXPECT_GE(v.position[2], k_ceiling_mm - 1.0f);
            EXPECT_LE(v.position[2], k_top_mm + 1.0f);
        }
    }
    EXPECT_TRUE(drew[0]);
    EXPECT_TRUE(drew[1]);
    EXPECT_TRUE(drew[2]);

    render3d::RegionWallMesh const wall = render3d::buildRegionWallMesh(map);
    ASSERT_FALSE(wall.indices.empty());
    for (render3d::TerrainVertex const& v : wall.vertices) {
        double const r = std::hypot(v.position[0], v.position[1]);
        EXPECT_GE(r, k_radius_mm * 0.99);
        EXPECT_LE(r, k_radius_mm + 1.0);
        EXPECT_GE(v.position[2], k_ceiling_mm - 1.0f);
        EXPECT_LE(v.position[2], k_top_mm + 1.0f);
    }
}

}  // namespace
}  // namespace unbound
