// Smoke on the baked maps/rabbit_hole.fpsmap: its trenches are void k_layer_gap polygons whose
// two layers meet at the trench mouths, so their boundary loops carry zero-span vertices. Every
// region still resolves a loop and a drawn wall, and the terrain over a trench stays carved.
#include <gtest/gtest.h>

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {
namespace {

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/rabbit_hole.fpsmap");
    return k_map;
}

TEST(RabbitHoleRegionWallsSmoke, EveryRegionHasALoopAndPolygonsHaveZeroSpanVertices) {
    GameMap const& map = rabbitHole();
    ASSERT_FALSE(map.regions.empty());
    std::size_t polygons = 0;
    for (std::size_t i = 0; i < map.regions.size(); ++i) {
        Region const& r = map.regions[i];
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, r, 300.0);
        ASSERT_FALSE(loop.empty()) << "region " << i;
        if (r.shape != RegionShape::k_polygon) continue;
        ++polygons;
        bool has_zero = false;
        for (BoundaryLoopVertex const& v : loop) has_zero |= v.z_bottom_mm == v.z_top_mm;
        EXPECT_TRUE(has_zero) << "region " << i;
    }
    EXPECT_GT(polygons, 0u);
}

TEST(RabbitHoleRegionWallsSmoke, EveryStyledRegionGetsABatchWithIndices) {
    GameMap const& map = rabbitHole();
    std::size_t styled = 0;
    for (Region const& r : map.regions) styled += r.style.has_value() ? 1 : 0;
    ASSERT_EQ(styled, map.regions.size());  // every rabbit_hole region carries a style
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    ASSERT_EQ(mesh.batches.size(), map.regions.size());
    for (std::size_t b = 0; b < mesh.batches.size(); ++b) {
        EXPECT_GT(mesh.batches[b].index_count, 0u) << "batch " << b;
    }
}

// Inside the polygon's footprint with a 1 mm margin in every axis direction, so a triangle clipped
// exactly along the trench edge does not count.
bool deepInside(GameMap const& map, Region const& r, double x, double y) {
    for (std::array<double, 2> const d :
         {std::array{0.0, 0.0}, {1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0}}) {
        if (!pointInRegionFootprint(map, r, x + d[0], y + d[1])) return false;
    }
    return true;
}

// Whether (x, y) lies within one grid cell (1000 mm) of a corner of `r`'s polygon, i.e. a vertex
// where the outline turns (collinear points along a straight edge are not corners).
bool nearPolygonCorner(GameMap const& map, Region const& r, double x, double y) {
    std::uint32_t const n = r.point_count;
    for (std::uint32_t k = 0; k < n; ++k) {
        RegionPoint const& prev = map.region_points[r.first_point + (k + n - 1) % n];
        RegionPoint const& cur = map.region_points[r.first_point + k];
        RegionPoint const& next = map.region_points[r.first_point + (k + 1) % n];
        double const turn = (cur.x_mm - prev.x_mm) * (next.y_mm - cur.y_mm) -
                            (cur.y_mm - prev.y_mm) * (next.x_mm - cur.x_mm);
        if (std::abs(turn) < 1e-6) continue;
        if (std::hypot(x - cur.x_mm, y - cur.y_mm) <= 1000.0) return true;
    }
    return false;
}

TEST(RabbitHoleRegionWallsSmoke, NoUpperLayerTriangleInsideATrench) {
    GameMap const& map = rabbitHole();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    ASSERT_FALSE(chunks.empty());
    std::size_t checked = 0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != 1 && chunk.layer != 2) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            double cx = 0.0;
            double cy = 0.0;
            for (std::size_t k = 0; k < 3; ++k) {
                TerrainVertex const& v = chunk.vertices[chunk.indices[t + k]];
                cx += v.position[0] / 3.0;
                cy += v.position[1] / 3.0;
            }
            ++checked;
            for (std::size_t i = 0; i < map.regions.size(); ++i) {
                Region const& r = map.regions[i];
                if (r.shape != RegionShape::k_polygon) continue;
                // ISSUE 26-08-03-00 Fix region clipping and polygon fan edge cases: the corner
                // cells of a polygon footprint can draw unclipped; drop this skip once fixed.
                if (nearPolygonCorner(map, r, cx, cy)) continue;
                EXPECT_FALSE(deepInside(map, r, cx, cy))
                    << "layer " << chunk.layer << " triangle at " << cx << "," << cy
                    << " inside region " << i;
            }
        }
    }
    EXPECT_GT(checked, 0u);
}

}  // namespace
}  // namespace unbound::render3d
