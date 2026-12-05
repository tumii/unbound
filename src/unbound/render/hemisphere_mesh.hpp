/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/render/entity_vertex.hpp"

// The open unit hemisphere with four tone bands from the pole to the rim, for translucent shells
// whose alpha changes with the polar angle. Pure; no SDL.
namespace unbound::render3d {

/// \brief Polar step between consecutive rings of the hemisphere mesh: 5 degrees (18 rings, the
///   last one the rim).
inline constexpr int k_hemisphere_ring_step_deg = 5;
/// \brief Points per ring: 64.
inline constexpr int k_hemisphere_segments = 64;
/// \brief Ring bands of the hemisphere mesh: band `k` lies between ring `k` and ring `k + 1`
///   (band 0 the fan around the pole, between the pole and ring 1): 18.
inline constexpr int k_hemisphere_ring_bands = 90 / k_hemisphere_ring_step_deg;
/// \brief Polar angles (degrees from the pole) where the tone band changes: tone 0 on [0, 15),
///   tone 1 on [15, 30), tone 2 on [30, 45), tone 3 on [45, 90]. Each is a multiple of
///   `k_hemisphere_ring_step_deg`, so every band edge is a ring.
inline constexpr std::array<int, 3> k_hemisphere_band_edges_deg{15, 30, 45};

/// \brief The tone band of polar angle `theta_deg`: how many entries of
///   `k_hemisphere_band_edges_deg` are `<= theta_deg` (0..3). Pure, constexpr.
/// \detail 0 for every angle below 15 (negative included), 3 for every angle from 45 on.
[[nodiscard]] constexpr std::uint32_t hemisphereBand(double theta_deg) {
    std::uint32_t band = 0;
    for (int const edge : k_hemisphere_band_edges_deg) {
        if (static_cast<double>(edge) <= theta_deg) ++band;
    }
    return band;
}

/// \brief A range of `buildHemisphereMesh()`'s index list: `count` indices from `first`.
struct HemisphereIndexRange {
    std::uint32_t first = 0;
    std::uint32_t count = 0;
};

/// \brief The indices of ring band `band` in `buildHemisphereMesh()`: the fan's
///   `3 * k_hemisphere_segments` indices from 0 for band 0, else `6 * k_hemisphere_segments`
///   indices from `3 * k_hemisphere_segments * (2 * band - 1)`. Pure, constexpr.
/// \pre `0 <= band < k_hemisphere_ring_bands`.
[[nodiscard]] constexpr HemisphereIndexRange hemisphereRingBand(int band) {
    auto const seg = static_cast<std::uint32_t>(k_hemisphere_segments);
    if (band == 0) return {.first = 0, .count = 3 * seg};
    return {.first = 3 * seg * ((2 * static_cast<std::uint32_t>(band)) - 1), .count = 6 * seg};
}

/// \brief The unit hemisphere about the origin, pole `(0, 0, 1)`, open at the rim `z = 0`: the
///   curved surface only (no lid), for `EntityRenderer::addTranslucentHemisphere`.
/// \detail Ring `k = 1 .. 18` lies at polar angle `5k` degrees, point `j = 0 .. 63` at azimuth
///   `2 pi j / 64`: `(sin t cos a, sin t sin a, cos t)`. A fan joins the pole to ring 1, and two
///   triangles per segment join ring `k` to ring `k + 1`. Each triangle's tone is
///   `hemisphereBand` of the mid angle of its ring pair (2.5 degrees for the fan), and all three of
///   its vertices carry that tone (a ring on a band edge is stored once per adjacent band). Every
///   vertex's normal equals its position (unit, outward). Every triangle is wound
///   counter-clockwise seen from outside. The skin fields are zero. `64 * (2 * 18 - 1)` triangles,
///   listed band by band from the pole (`hemisphereRingBand`). Deterministic.
[[nodiscard]] EntityMeshData buildHemisphereMesh();

}  // namespace unbound::render3d
