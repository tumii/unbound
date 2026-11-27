#include "src/unbound/render/styled_region_wall_mesh.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "src/unbound/render/layer_clip.hpp"
#include "src/unbound/render/region_wall_faces.hpp"
#include "src/unbound/world/layer_pair.hpp"
#include "src/unbound/world/region.hpp"
#include "src/unbound/world/volume_sample.hpp"

namespace unbound::render3d {

namespace {

// Perpendicular distance (mm) from `p` to the line through `a` and `b`.
float distanceToLine(std::array<float, 3> const& p, std::array<float, 3> const& a,
                     std::array<float, 3> const& b) {
    double const ux = b[0] - a[0], uy = b[1] - a[1], uz = b[2] - a[2];
    double const wx = p[0] - a[0], wy = p[1] - a[1], wz = p[2] - a[2];
    double const cx = uy * wz - uz * wy;
    double const cy = uz * wx - ux * wz;
    double const cz = ux * wy - uy * wx;
    double const len = std::sqrt(ux * ux + uy * uy + uz * uz);
    if (!(len > 0.0)) return static_cast<float>(std::sqrt(wx * wx + wy * wy + wz * wz));
    return static_cast<float>(std::sqrt(cx * cx + cy * cy + cz * cz) / len);
}

/// \brief The clips `region`'s walls are cut by: those of its base layer when it is a k_layer_gap
///   region whose base layer is a bounded pair's ceiling, null otherwise.
std::vector<LayerClip> const* pairClipsFor(GameMap const& map, Region const& region,
                                           std::vector<std::vector<LayerClip>> const& clips) {
    if (region.extent != RegionExtent::k_layer_gap) return nullptr;
    if (boundedPairCeiling(map, region.base_layer) != region.base_layer) return nullptr;
    return &clips[region.base_layer];
}

}  // namespace

StructureMesh buildStyledRegionWallMesh(GameMap const& map, double arc_length_mm) {
    StructureMesh mesh;
    std::vector<std::vector<LayerClip>> const clips = buildLayerClips(map, arc_length_mm);
    for (Region const& region : map.regions) {
        if (!region.style.has_value()) continue;
        std::vector<BoundaryLoopVertex> const loop = regionBoundaryLoop(map, region, arc_length_mm);
        if (loop.size() < 4) continue;

        double lowest_z = std::numeric_limits<double>::infinity();
        double cx = 0.0, cy = 0.0;
        std::size_t const n = loop.size() - 1;
        for (std::size_t i = 0; i < n; ++i) {
            lowest_z = std::min(lowest_z, loop[i].z_bottom_mm.numerical_value_in(mm));
            cx += loop[i].x_mm.numerical_value_in(mm);
            cy += loop[i].y_mm.numerical_value_in(mm);
        }
        cx /= static_cast<double>(n);
        cy /= static_cast<double>(n);

        std::uint32_t const first_index = static_cast<std::uint32_t>(mesh.indices.size());
        auto const on_quad = [&](WallQuad const& q) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::size_t k = 0; k < 4; ++k) {
                std::array<float, 3> const& p = q.position[k];
                StructureVertex v;
                v.position = p;
                v.normal = {q.nx, q.ny, 0.0f};
                // ISSUE 26-11-10-11 the grid shows a sliver line where along_mm restarts
                v.local_position = {static_cast<float>(q.along_mm[k]), 0.0f,
                                    static_cast<float>(p[2] - lowest_z)};
                v.edge_mm = {distanceToLine(p, q.position[0], q.position[1]),
                             distanceToLine(p, q.position[3], q.position[2]), k_no_edge_mm,
                             k_no_edge_mm};
                v.smooth_normal = v.normal;
                mesh.vertices.push_back(v);
            }
            for (std::uint32_t k : {0u, 1u, 2u, 0u, 2u, 3u}) mesh.indices.push_back(base + k);
        };
        // ISSUE 26-11-10-17 void z-span caps crease along every edge 1-2, not only the loop
        auto const on_triangle = [&](CapTriangle const& t) {
            std::uint32_t const base = static_cast<std::uint32_t>(mesh.vertices.size());
            for (std::array<float, 3> const& p : t.position) {
                StructureVertex v;
                v.position = p;
                v.normal = {0.0f, 0.0f, t.nz};
                v.local_position = {static_cast<float>(p[0] - cx), static_cast<float>(p[1] - cy),
                                    static_cast<float>(p[2] - lowest_z)};
                v.edge_mm = {distanceToLine(p, t.position[1], t.position[2]), k_no_edge_mm,
                             k_no_edge_mm, k_no_edge_mm};
                v.smooth_normal = v.normal;
                mesh.vertices.push_back(v);
            }
            for (std::uint32_t k : {0u, 1u, 2u}) mesh.indices.push_back(base + k);
        };
        RegionFaces const faces =
            emitRegionFaces(map, region, loop, pairClipsFor(map, region, clips));
        for (WallQuad const& q : faces.quads) on_quad(q);
        for (CapTriangle const& t : faces.triangles) on_triangle(t);
        mesh.batches.push_back(StructureBatch{
            .first_index = first_index,
            .index_count = static_cast<std::uint32_t>(mesh.indices.size()) - first_index,
            .style = *region.style,
        });
    }
    return mesh;
}

}  // namespace unbound::render3d
