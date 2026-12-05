/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/tube_skin.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <span>

namespace unbound::render3d {

namespace {

/// \brief The grid vertex of ring `ring` at angle step `step` around it, toned `tone`. Pure.
EntityVertex gridVertex(std::size_t ring, std::size_t step, MeshTone tone) {
    double const theta =
        2.0 * std::numbers::pi * static_cast<double>(step) / static_cast<double>(k_tube_skin_sides);
    return EntityVertex{.position = {static_cast<float>(std::cos(theta)),
                                     static_cast<float>(std::sin(theta)), static_cast<float>(ring)},
                        .tone = static_cast<std::uint32_t>(tone)};
}

/// \brief The index of the first vertex of side `side` on ring `ring`; the second follows it.
std::uint32_t sideVertex(std::size_t ring, std::size_t side) {
    return static_cast<std::uint32_t>(2 * (ring * k_tube_skin_sides + side));
}

/// \brief Stores `v` in the xyz of `out` (w stays zero).
void storeVec3(float (&out)[4], Vec3 const& v) {
    out[0] = static_cast<float>(v.x);
    out[1] = static_cast<float>(v.y);
    out[2] = static_cast<float>(v.z);
}

}  // namespace

double tubeFacetFacing(std::array<double, 3> const& dx, std::array<double, 3> const& dy) {
    double const a = (dx[0] * dx[0]) + (dx[1] * dx[1]) + (dx[2] * dx[2]);
    double const b = (dx[0] * dy[0]) + (dx[1] * dy[1]) + (dx[2] * dy[2]);
    double const c = (dy[0] * dy[0]) + (dy[1] * dy[1]) + (dy[2] * dy[2]);
    double const l_max =
        (0.5 * (a + c)) + std::sqrt(std::max((0.25 * (a - c) * (a - c)) + (b * b), 0.0));
    if (l_max <= 0.0) return 1.0;
    double const cx = (dx[1] * dy[2]) - (dx[2] * dy[1]);
    double const cy = (dx[2] * dy[0]) - (dx[0] * dy[2]);
    double const cz = (dx[0] * dy[1]) - (dx[1] * dy[0]);
    return std::clamp(std::sqrt((cx * cx) + (cy * cy) + (cz * cz)) / l_max, 0.0, 1.0);
}

EntityMeshData buildTubeSkinMesh() {
    std::size_t const stripe_spacing = k_tube_skin_sides / k_tube_skin_stripe_count;
    EntityMeshData mesh;
    mesh.vertices.reserve(2 * k_tube_skin_sides * k_tube_skin_max_rings);
    for (std::size_t ring = 0; ring < k_tube_skin_max_rings; ++ring) {
        for (std::size_t side = 0; side < k_tube_skin_sides; ++side) {
            MeshTone const tone = side % stripe_spacing < k_tube_skin_stripe_sides
                                      ? MeshTone::k_emissive
                                      : MeshTone::k_primary;
            mesh.vertices.push_back(gridVertex(ring, side, tone));
            mesh.vertices.push_back(gridVertex(ring, side + 1, tone));
        }
    }
    mesh.indices.reserve(tubeSkinIndexCount(k_tube_skin_max_rings));
    for (std::size_t ring = 0; ring + 1 < k_tube_skin_max_rings; ++ring) {
        for (std::size_t side = 0; side < k_tube_skin_sides; ++side) {
            std::uint32_t const near_first = sideVertex(ring, side);
            std::uint32_t const far_first = sideVertex(ring + 1, side);
            mesh.indices.insert(mesh.indices.end(), {near_first, far_first, near_first + 1,
                                                     near_first + 1, far_first, far_first + 1});
        }
    }
    return mesh;
}

Vec3 tubeSkinPoint(std::span<TubeRing const> rings, EntityVertex const& vertex) {
    double const last = static_cast<double>(rings.size() - 1);
    auto const ring = static_cast<std::size_t>(
        std::clamp(static_cast<double>(vertex.position[2]), 0.0, last) + 0.5);
    TubeRing const& r = rings[ring];
    return r.center_mm + r.across_mm * static_cast<double>(vertex.position[0]) +
           r.normal_mm * static_cast<double>(vertex.position[1]);
}

TubeVertUniforms tubeVertUniforms(Mat4 const& view_proj, std::span<TubeRing const> rings) {
    TubeVertUniforms uniforms{};
    Vec3 const origin_mm = rings.front().center_mm;
    Mat4 const mvp = view_proj * translation(origin_mm);
    for (std::size_t i = 0; i < 16; ++i) {
        uniforms.mvp[i] = static_cast<float>(mvp.data[i]);
    }
    uniforms.ring_count[0] = static_cast<float>(rings.size());
    for (std::size_t j = 0; j < rings.size(); ++j) {
        storeVec3(uniforms.center[j], rings[j].center_mm - origin_mm);
        storeVec3(uniforms.across[j], rings[j].across_mm);
        storeVec3(uniforms.normal[j], rings[j].normal_mm);
    }
    return uniforms;
}

}  // namespace unbound::render3d
