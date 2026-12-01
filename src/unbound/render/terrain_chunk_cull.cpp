/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_chunk_cull.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/render/camera3d.hpp"

namespace unbound::render3d {

BoundingSphere terrainChunkSphere(TerrainChunk const& chunk) {
    BoundingSphere sphere;
    if (chunk.vertices.empty()) return sphere;
    double lo[3];
    double hi[3];
    for (int i = 0; i < 3; ++i) {
        lo[i] = hi[i] = static_cast<double>(chunk.vertices.front().position[i]);
    }
    for (TerrainVertex const& v : chunk.vertices) {
        for (int i = 0; i < 3; ++i) {
            lo[i] = std::min(lo[i], static_cast<double>(v.position[i]));
            hi[i] = std::max(hi[i], static_cast<double>(v.position[i]));
        }
    }
    sphere.center_mm = Vec3{(lo[0] + hi[0]) * 0.5, (lo[1] + hi[1]) * 0.5, (lo[2] + hi[2]) * 0.5};
    double max_sq = 0.0;
    for (TerrainVertex const& v : chunk.vertices) {
        double const dx = static_cast<double>(v.position[0]) - sphere.center_mm.x;
        double const dy = static_cast<double>(v.position[1]) - sphere.center_mm.y;
        double const dz = static_cast<double>(v.position[2]) - sphere.center_mm.z;
        max_sq = std::max(max_sq, dx * dx + dy * dy + dz * dz);
    }
    sphere.radius_mm = std::sqrt(max_sq);
    return sphere;
}

}  // namespace unbound::render3d
