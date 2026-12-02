/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/region_wall_mesh.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

/// \brief The clips `region`'s walls are cut by: those of its base layer when it is a k_layer_gap
///   region whose base layer is a bounded pair's ceiling, null otherwise.
std::vector<LayerClip> const* pairClipsFor(GameMap const& map, Region const& region,
                                           std::vector<std::vector<LayerClip>> const& clips) {
    if (region.extent != RegionExtent::k_layer_gap) return nullptr;
    if (boundedPairCeiling(map, region.base_layer) != region.base_layer) return nullptr;
    return &clips[region.base_layer];
}

}  // namespace

RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm) {
    RegionWallMesh mesh;
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, arc_length_mm);
    for (Region const& region : map.regions) {
        if (region.style.has_value()) continue;
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, region, arc_length_mm);
        if (loop.size() < 4) continue;

        auto const on_quad = [&](WallQuad const& q) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : q.position) {
                mesh.vertices.push_back(TerrainVertex{.position = p, .normal = {q.nx, q.ny, 0.0f}});
            }
            for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + k);
        };
        auto const on_triangle = [&](CapTriangle const& t) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : t.position) {
                mesh.vertices.push_back(TerrainVertex{.position = p, .normal = {0.0f, 0.0f, t.nz}});
            }
            for (std::uint32_t k : {0u, 1u, 2u}) mesh.indices.push_back(base + k);
        };
        RegionFaces const faces =
            emitRegionFaces(map, region, loop, pairClipsFor(map, region, clips));
        for (WallQuad const& q : faces.quads) on_quad(q);
        for (CapTriangle const& t : faces.triangles) on_triangle(t);
    }
    return mesh;
}

}  // namespace unbound::render3d
