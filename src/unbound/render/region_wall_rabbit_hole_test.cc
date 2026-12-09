/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Smoke on the baked maps/ubd_rabbit_hole.map.ubd: its trenches are void k_layer_gap polygons whose
// two layers meet at the trench mouths, so their boundary loops carry zero-span vertices. Every
// region still resolves a loop, every styled region a drawn wall, and the terrain over a void
// region stays carved. The skate pits are unstyled void k_z_span polygons. Layers 1 and 2 are a
// bounded pair whose unstyled footprint has no wall and bounds every triangle of the pair.
#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/render/structure_mesh.hpp"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/plan_shape.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {
namespace {

GameMap const& rabbitHole() {
    static GameMap const k_map = loadMap("maps/ubd_rabbit_hole.map.ubd");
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
        if (r.shape != RegionShape::k_polygon || r.extent != RegionExtent::k_layer_gap) continue;
        ++polygons;
        bool has_zero = false;
        for (BoundaryLoopVertex const& v : loop) has_zero |= v.z_bottom_mm == v.z_top_mm;
        EXPECT_TRUE(has_zero) << "region " << i;
    }
    EXPECT_GT(polygons, 0u);
}

/// \brief The bounded pair's footprint region. \pre The map has one.
Region const& footprint() {
    GameMap const& map = rabbitHole();
    return *std::find_if(map.regions.begin(), map.regions.end(),
                         [&](Region const& r) { return isBoundedPairFootprint(map, r); });
}

// All three layers meet along the footprint's border, so its loop has no height anywhere and,
// with the pair's clips, no wall quad.
TEST(RabbitHoleRegionWallsSmoke, TheFootprintsLoopHasZeroSpanEverywhereAndEmitsNoQuad) {
    GameMap const& map = rabbitHole();
    ASSERT_TRUE(std::ranges::any_of(
        map.regions, [&](Region const& r) { return isBoundedPairFootprint(map, r); }));
    Region const& roof = footprint();
    std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, roof, 300.0);
    ASSERT_GE(loop.size(), 4u);
    for (std::size_t i = 0; i < loop.size(); ++i) {
        EXPECT_EQ(loop[i].z_bottom_mm, loop[i].z_top_mm) << "vertex " << i;
    }
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, 300.0);
    ASSERT_GT(clips.size(), roof.base_layer);
    EXPECT_TRUE(emitRegionFaces(map, roof, loop, &clips[roof.base_layer]).quads.empty());
}

TEST(RabbitHoleRegionWallsSmoke, EveryStyledRegionGetsABatchWithIndicesAndTheFootprintNone) {
    GameMap const& map = rabbitHole();
    std::size_t styled = 0;
    std::size_t pits = 0;
    for (Region const& r : map.regions) {
        styled += r.style.has_value() ? 1 : 0;
        if (r.extent == RegionExtent::k_z_span) {
            ++pits;
            EXPECT_FALSE(r.style.has_value());
        }
    }
    EXPECT_FALSE(footprint().style.has_value());
    ASSERT_GT(styled, 0u);
    ASSERT_EQ(styled + pits + 1, map.regions.size());  // all but the footprint and the pits styled
    StructureMesh const mesh = buildStyledRegionWallMesh(map);
    ASSERT_EQ(mesh.batches.size(), styled);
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

// Inside the footprint or within 1 mm of it in an axis direction.
bool inOrOn(GameMap const& map, Region const& r, double x, double y) {
    for (std::array<double, 2> const d :
         {std::array{0.0, 0.0}, {1.0, 0.0}, {-1.0, 0.0}, {0.0, 1.0}, {0.0, -1.0}}) {
        if (pointInRegionFootprint(map, r, x + d[0], y + d[1])) return true;
    }
    return false;
}

// The bounded pair exists only inside its footprint, so its two layers draw nowhere else. A
// triangle lies inside or on the footprint when its three corners and centroid do.
TEST(RabbitHoleRegionWallsSmoke, EveryUpperLayerTriangleLiesInsideOrOnTheFootprint) {
    GameMap const& map = rabbitHole();
    Region const& roof = footprint();
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    std::size_t checked = 0;
    int faults = 0;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.layer != 1 && chunk.layer != 2) continue;
        for (std::size_t t = 0; t + 2 < chunk.indices.size(); t += 3) {
            double cx = 0.0;
            double cy = 0.0;
            bool corners_in = true;
            for (std::size_t k = 0; k < 3; ++k) {
                TerrainVertex const& v = chunk.vertices[chunk.indices[t + k]];
                cx += v.position[0] / 3.0;
                cy += v.position[1] / 3.0;
                corners_in &= inOrOn(map, roof, v.position[0], v.position[1]);
            }
            ++checked;
            if ((!corners_in || !inOrOn(map, roof, cx, cy)) && ++faults <= 5) {
                ADD_FAILURE() << "layer " << chunk.layer << " triangle at " << cx << "," << cy
                              << " outside the footprint";
            }
        }
    }
    EXPECT_GT(checked, 0u);
    EXPECT_EQ(faults, 0);
}

TEST(RabbitHoleRegionWallsSmoke, NoUpperLayerTriangleDeepInsideAVoidRegion) {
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
                // The shaft circle is clipped as its chorded loop, which leaves slivers along the
                // arc; only the void polygons (the trenches) are exact.
                if (r.sign != RegionSign::k_void || r.shape != RegionShape::k_polygon) continue;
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
