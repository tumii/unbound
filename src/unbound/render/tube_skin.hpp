#pragma once

#include <cstddef>
#include <span>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/entity_vertex.hpp"

// A tube drawn as one skin: the cross-section datum, the static grid mesh every tube draw shares,
// the uniform block of shaders/tube.vert and its builder, and the CPU statement of where that
// shader places a grid vertex. Pure; no SDL.
namespace unbound::render3d {

/// \brief Sides around a tube skin (engineering): one side spans 15 degrees.
inline constexpr std::size_t k_tube_skin_sides = 24;
/// \brief Rings one tube skin draw can place (engineering).
inline constexpr std::size_t k_tube_skin_max_rings = 24;
/// \brief Stripes of the skin, evenly spaced around it: they start on sides `0, 8, 16`.
inline constexpr std::size_t k_tube_skin_stripe_count = 3;
/// \brief Adjacent sides one stripe covers (engineering): 30 degrees of arc.
inline constexpr std::size_t k_tube_skin_stripe_sides = 2;

/// \brief One cross-section of a tube: its centre (world mm) and its two half axes, each a
///   direction scaled by the section's half extent along it. A round section of radius `r` on a
///   path frame is `{centre, across * r, normal * r}`.
struct TubeRing {
    Vec3 center_mm{};
    Vec3 across_mm{};
    Vec3 normal_mm{};
};

/// \brief The static grid every tube skin draws: `k_tube_skin_max_rings` rings of
///   `k_tube_skin_sides` sides.
/// \detail Per ring `j` and side `k`, two vertices: `position = (cos θ, sin θ, j)` with `θ = 2π k
///   / k_tube_skin_sides` and with `θ = 2π (k + 1) / k_tube_skin_sides`; `tone` is
///   `MeshTone::k_emissive` when `k % (k_tube_skin_sides / k_tube_skin_stripe_count) <
///   k_tube_skin_stripe_sides` (sides `0, 1, 8, 9, 16, 17`), else `MeshTone::k_primary`; every
///   other field zero. So all three corners of a triangle carry one tone. Indices: for segment `j`
///   (rings `j` and `j + 1`) in increasing order, then side `k`: the triangles `(j, first) (j + 1,
///   first) (j, second)` and
///   `(j, second) (j + 1, first) (j + 1, second)` of that side's vertices. Segment `j` owns the
///   indices `[tubeSkinIndexCount(j + 1), tubeSkinIndexCount(j + 2))`. Placed by `tubeSkinPoint`
///   on rings whose `across_mm x normal_mm` points against the direction to the next ring (the
///   frame of `sampleTube`: `across = cross(tangent, normal)`), every triangle is
///   counter-clockwise seen from outside.
[[nodiscard]] EntityMeshData buildTubeSkinMesh();

/// \brief The number of leading indices of `buildTubeSkinMesh` that draw a tube of `ring_count`
///   rings: `6 * k_tube_skin_sides * (ring_count - 1)`; 0 for fewer than two rings.
/// \pre `ring_count <= k_tube_skin_max_rings`.
[[nodiscard]] constexpr std::size_t tubeSkinIndexCount(std::size_t ring_count) {
    return ring_count < 2 ? 0 : 6 * k_tube_skin_sides * (ring_count - 1);
}

/// \brief Where the tube shader puts grid vertex `vertex` on `rings`: with `j =
///   min(round(vertex.position[2]), rings.size() - 1)`, `rings[j].center_mm + rings[j].across_mm *
///   vertex.position[0] + rings[j].normal_mm * vertex.position[1]`. The CPU statement of
///   `shaders/tube.vert`.
/// \pre `rings` non-empty; `vertex` from `buildTubeSkinMesh`.
[[nodiscard]] Vec3 tubeSkinPoint(std::span<TubeRing const> rings, EntityVertex const& vertex);

/// \brief The tube shader's vertex uniform block, byte for byte (std140): `mvp`, `ring_count` (x:
///   the number of rings; yzw 0), then per ring `center`, `across`, `normal` (xyz; w 0).
struct TubeVertUniforms {
    float mvp[16];
    float ring_count[4];
    float center[k_tube_skin_max_rings][4];
    float across[k_tube_skin_max_rings][4];
    float normal[k_tube_skin_max_rings][4];
};
static_assert(sizeof(TubeVertUniforms) == 1232);

/// \brief The uniforms that draw `rings` under `view_proj`.
/// \pre `1 <= rings.size() <= k_tube_skin_max_rings`.
/// \detail `mvp` is `view_proj * translation(rings[0].center_mm)` composed in double and narrowed;
///   `center[j]` is `rings[j].center_mm - rings[0].center_mm` (so `center[0]` is zero), `across[j]`
///   and `normal[j]` the ring's half axes; entries from `rings.size()` on are zero; `ring_count[0]`
///   is `rings.size()`. So `mvp * (center[j] + across[j] x + normal[j] y, 1)` equals `view_proj *
///   (tubeSkinPoint(rings, vertex), 1)` up to float rounding.
[[nodiscard]] TubeVertUniforms tubeVertUniforms(Mat4 const& view_proj,
                                                std::span<TubeRing const> rings);

}  // namespace unbound::render3d
