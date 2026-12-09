/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/hemisphere_mesh.hpp"

#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <vector>

namespace unbound::render3d {

namespace {

constexpr int k_rings = k_hemisphere_ring_bands;

/// \brief The unit-sphere point at polar angle `theta_deg` and azimuth index `j`, tone 0. Pure.
EntityVertex hemisphereVertex(int theta_deg, int j) {
    double const t = static_cast<double>(theta_deg) * std::numbers::pi / 180.0;
    double const a = 2.0 * std::numbers::pi * static_cast<double>(j) /
                     static_cast<double>(k_hemisphere_segments);
    std::array<float, 3> const p{static_cast<float>(std::sin(t) * std::cos(a)),
                                 static_cast<float>(std::sin(t) * std::sin(a)),
                                 static_cast<float>(std::cos(t))};
    return EntityVertex{.position = p, .normal = p, .tone = 0};
}

/// \brief Appends ring `ring` (polar angle `ring * step`) and returns its first index.
std::uint32_t appendRing(EntityMeshData& mesh, int ring) {
    auto const first = static_cast<std::uint32_t>(mesh.vertices.size());
    for (int j = 0; j < k_hemisphere_segments; ++j) {
        mesh.vertices.push_back(hemisphereVertex(ring * k_hemisphere_ring_step_deg, j));
    }
    return first;
}

}  // namespace

EntityMeshData buildHemisphereMesh() {
    EntityMeshData mesh;
    auto const seg = static_cast<std::uint32_t>(k_hemisphere_segments);
    mesh.vertices.push_back(
        EntityVertex{.position = {0.0f, 0.0f, 1.0f}, .normal = {0.0f, 0.0f, 1.0f}, .tone = 0});
    std::uint32_t const first_ring = appendRing(mesh, 1);
    for (std::uint32_t j = 0; j < seg; ++j) {
        mesh.indices.insert(mesh.indices.end(), {0u, first_ring + j, first_ring + ((j + 1) % seg)});
    }
    std::uint32_t upper = first_ring;
    for (int k = 1; k < k_rings; ++k) {
        std::uint32_t const lower = appendRing(mesh, k + 1);
        for (std::uint32_t j = 0; j < seg; ++j) {
            std::uint32_t const jn = (j + 1) % seg;
            mesh.indices.insert(mesh.indices.end(), {upper + j, lower + j, lower + jn});
            mesh.indices.insert(mesh.indices.end(), {upper + j, lower + jn, upper + jn});
        }
        upper = lower;
    }
    return mesh;
}

}  // namespace unbound::render3d
