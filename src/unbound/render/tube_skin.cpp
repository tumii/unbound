/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/tube_skin.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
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

Vec3 tubeCameraPosition(Mat4 const& mvp) {
    Vec3 const r0{mvp.at(0, 0), mvp.at(0, 1), mvp.at(0, 2)};
    Vec3 const r1{mvp.at(1, 0), mvp.at(1, 1), mvp.at(1, 2)};
    Vec3 const r3{mvp.at(3, 0), mvp.at(3, 1), mvp.at(3, 2)};
    Vec3 const a = cross(r1, r3);
    Vec3 const b = cross(r3, r0);
    Vec3 const c = cross(r0, r1);
    Vec3 const sum = (a * mvp.at(0, 3)) + (b * mvp.at(1, 3)) + (c * mvp.at(3, 3));
    return sum * (-1.0 / dot(r0, a));
}

double tubeStripeFacing(Vec3 const& normal, Vec3 const& position, Vec3 const& camera) {
    Vec3 const to_camera = camera - position;
    double const lengths = length(normal) * length(to_camera);
    if (lengths <= 0.0) return 1.0;
    return std::clamp(std::abs(dot(normal, to_camera)) / lengths, 0.0, 1.0);
}

double tubeStripeFaceOnPx(Vec3 const& normal, Vec3 const& position, Vec3 const& camera,
                          Vec3 const& dx, Vec3 const& dy) {
    Vec3 const to_camera = camera - position;
    double const to_length = length(to_camera);
    Vec3 const v = to_length > 0.0 ? to_camera * (1.0 / to_length) : Vec3{};
    double const mm_per_px =
        std::sqrt(length(dx - (v * dot(dx, v))) * length(dy - (v * dot(dy, v))));
    double const scale = length(normal) * mm_per_px;
    if (scale <= 0.0) return std::numeric_limits<double>::infinity();
    return k_tube_stripe_face_chord / scale;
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
