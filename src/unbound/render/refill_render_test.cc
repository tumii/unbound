/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// A solid layer_gap refill after a shaft gives the shaft's clipped layers back: on a synthetic
// three-layer map and on the shipped cave's plaza.

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <vector>

#include "gtest/gtest.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/testing/map_fixtures.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"
#include "unbound/common/units.hpp"

namespace unbound::render3d {
namespace {

using Tri = std::array<std::array<float, 3>, 3>;

std::vector<Tri> layerTriangles(std::vector<TerrainChunk> const& chunks, std::size_t layer) {
    std::vector<Tri> out;
    for (TerrainChunk const& c : chunks) {
        if (c.layer != layer) continue;
        for (std::size_t i = 0; i + 2 < c.indices.size(); i += 3) {
            out.push_back({c.vertices[c.indices[i]].position, c.vertices[c.indices[i + 1]].position,
                           c.vertices[c.indices[i + 2]].position});
        }
    }
    return out;
}

// Height of the first triangle of `tris` covering plan point (x, y), if any.
std::optional<double> coverHeight(std::vector<Tri> const& tris, double x, double y) {
    for (Tri const& t : tris) {
        double const ax = t[0][0], ay = t[0][1], bx = t[1][0], by = t[1][1], cx = t[2][0],
                     cy = t[2][1];
        double const d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
        if (std::abs(d) < 1e-9) continue;
        double const l0 = ((by - cy) * (x - cx) + (cx - bx) * (y - cy)) / d;
        double const l1 = ((cy - ay) * (x - cx) + (ax - cx) * (y - cy)) / d;
        double const l2 = 1.0 - l0 - l1;
        constexpr double k_eps = -1e-6;
        if (l0 < k_eps || l1 < k_eps || l2 < k_eps) continue;
        return l0 * t[0][2] + l1 * t[1][2] + l2 * t[2][2];
    }
    return std::nullopt;
}

std::array<double, 2> polar(double r_mm, double deg) {
    double const a = deg * std::numbers::pi / 180.0;
    return {r_mm * std::cos(a), r_mm * std::sin(a)};
}

constexpr double k_angles_deg[] = {20.0, 70.0, 160.0, 250.0, 340.0};

// --- synthetic: shaft r 20 m, refill r 10 m on base 1 ---------------------------------------

constexpr std::uint32_t k_n = 25;  // +-24 m
constexpr double k_cell_mm = 2000.0;
constexpr double k_top_mm = 3000.0;

void addCircle(GameMap* map, RegionSign sign, double r_mm) {
    Region c;
    c.shape = RegionShape::k_circle;
    c.sign = sign;
    c.extent = RegionExtent::k_layer_gap;
    c.base_layer = 1;
    c.radius_mm = r_mm;
    map->regions.push_back(c);
}

GameMap shaftMap(bool with_refill) {
    GameMap map;
    map_fixtures_detail::initExtent(&map, k_n, k_n, k_cell_mm);
    for (double const h : {0.0, 0.0, k_top_mm}) {
        map.layers.push_back(map_fixtures_detail::buildLayer(k_n, k_n, k_cell_mm,
                                                             [h](double, double) { return h; }));
    }
    addCircle(&map, RegionSign::k_void, 20'000.0);
    if (with_refill) addCircle(&map, RegionSign::k_solid, 10'000.0);
    buildRegionIndex(&map);
    return map;
}

TEST(RefillRenderTest, TheRefillGivesTheTopLayerBackInsideItAndTheGroundStaysOutsideIt) {
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(shaftMap(/*with_refill=*/true));
    std::vector<Tri> const ground = layerTriangles(chunks, 0);
    std::vector<Tri> const top = layerTriangles(chunks, 2);
    for (double const deg : k_angles_deg) {
        for (double const r : {0.0, 5000.0, 9500.0}) {
            SCOPED_TRACE(testing::Message() << deg << " deg r " << r);
            auto const [x, y] = polar(r, deg);
            std::optional<double> const h = coverHeight(top, x, y);
            ASSERT_TRUE(h.has_value());
            EXPECT_NEAR(*h, k_top_mm, 1.0);
            // Where the refill's loop crosses the cell (r 9.5 m) the header lets layer 0 draw:
            // only a cell wholly inside the refill is promised to hide the met layers.
            if (r < 9000.0) EXPECT_FALSE(coverHeight(ground, x, y).has_value());
        }
        for (double const r : {11'000.0, 15'000.0, 19'500.0}) {
            SCOPED_TRACE(testing::Message() << deg << " deg r " << r);
            auto const [x, y] = polar(r, deg);
            EXPECT_FALSE(coverHeight(top, x, y).has_value());
            std::optional<double> const h = coverHeight(ground, x, y);
            ASSERT_TRUE(h.has_value());
            EXPECT_NEAR(*h, 0.0, 1.0);
        }
    }
}

TEST(RefillRenderTest, WithoutTheRefillTheShaftCutsTheTopLayerThroughout) {
    std::vector<Tri> const top =
        layerTriangles(buildTerrainChunks(shaftMap(/*with_refill=*/false)), 2);
    ASSERT_FALSE(top.empty());
    for (double const deg : k_angles_deg) {
        for (double const r : {0.0, 5000.0, 9500.0, 11'000.0, 15'000.0, 19'500.0}) {
            auto const [x, y] = polar(r, deg);
            EXPECT_FALSE(coverHeight(top, x, y).has_value()) << deg << " deg r " << r;
        }
    }
}

// --- shipped cave: the plaza inside the inner lip -------------------------------------------

constexpr double k_inner_lip_mm = 98'935.4;  // inner_lip_m
constexpr double k_trough_r_mm = 101'333.3;  // R, inside the trough

double surfaceMm(GameMap const& map, std::size_t layer, double x, double y) {
    return layerSurfaceAt(map, layer, x * mm, y * mm).height_mm.numerical_value_in(mm);
}

TEST(UbdCaveRenderTest, ThePlazaIsDrawnByLayerTwoAndNoLowerLayer) {
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    ASSERT_GE(map.layers.size(), 3u);
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    std::vector<Tri> const l0 = layerTriangles(chunks, 0);
    std::vector<Tri> const l1 = layerTriangles(chunks, 1);
    std::vector<Tri> const l2 = layerTriangles(chunks, 2);
    for (double const deg : k_angles_deg) {
        for (double const r : {50'000.0, 80'000.0, k_inner_lip_mm - 500.0}) {
            SCOPED_TRACE(testing::Message() << deg << " deg r " << r);
            auto const [x, y] = polar(r, deg);
            std::optional<double> const h = coverHeight(l2, x, y);
            ASSERT_TRUE(h.has_value());
            EXPECT_NEAR(*h, surfaceMm(map, 2, x, y), 1.0);
            // At the lip the cell is crossed by a loop, where the met-layer rule is not promised.
            if (r < k_inner_lip_mm - 10'000.0) {
                EXPECT_FALSE(coverHeight(l0, x, y).has_value());
                EXPECT_FALSE(coverHeight(l1, x, y).has_value());
            }
        }
    }
}

TEST(UbdCaveRenderTest, TheTroughFloorIsStillDrawnByLayerZero) {
    GameMap const map = loadMap("maps/ubd_cave.map.ubd");
    std::vector<Tri> const l0 = layerTriangles(buildTerrainChunks(map), 0);
    for (double const deg : k_angles_deg) {
        SCOPED_TRACE(deg);
        auto const [x, y] = polar(k_trough_r_mm, deg);
        std::optional<double> const h = coverHeight(l0, x, y);
        ASSERT_TRUE(h.has_value());
        EXPECT_NEAR(*h, surfaceMm(map, 0, x, y), 1.0);
    }
}

}  // namespace
}  // namespace unbound::render3d
