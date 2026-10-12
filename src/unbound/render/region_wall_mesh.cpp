#include "src/unbound/render/region_wall_mesh.hpp"

#include <array>
#include <cstdint>
#include <vector>

#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

RegionWallMesh buildRegionWallMesh(GameMap const& map, double arc_length_mm) {
    RegionWallMesh mesh;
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
        RegionFaces const faces = emitRegionFaces(map, region, loop);
        for (WallQuad const& q : faces.quads) on_quad(q);
        for (CapTriangle const& t : faces.triangles) on_triangle(t);
    }
    return mesh;
}

}  // namespace unbound::render3d
