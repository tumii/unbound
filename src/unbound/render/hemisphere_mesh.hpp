/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/entity_vertex.hpp"

// The open unit hemisphere for translucent shells (the buckler's projector and domes). Pure; no
// SDL.
namespace unbound::render3d {

/// \brief Polar step between consecutive rings of the hemisphere mesh: 5 degrees (18 rings, the
///   last one the rim).
inline constexpr int k_hemisphere_ring_step_deg = 5;
/// \brief Points per ring: 64.
inline constexpr int k_hemisphere_segments = 64;
/// \brief Ring bands of the hemisphere mesh: band `k` lies between ring `k` and ring `k + 1`
///   (band 0 the fan around the pole, between the pole and ring 1): 18.
inline constexpr int k_hemisphere_ring_bands = 90 / k_hemisphere_ring_step_deg;

/// \brief The unit hemisphere about the origin, pole `(0, 0, 1)`, open at the rim `z = 0`: the
///   curved surface only (no lid), for `EntityRenderer::addTranslucentHemisphere`.
/// \detail Ring `k = 1 .. 18` lies at polar angle `5k` degrees, point `j = 0 .. 63` at azimuth
///   `2 pi j / 64`: `(sin t cos a, sin t sin a, cos t)`, each stored once. A fan joins the pole to
///   ring 1, and two triangles per segment join ring `k` to ring `k + 1`. Every vertex has tone 0
///   and a normal equal to its position (unit, outward). Every triangle is wound
///   counter-clockwise seen from outside. The skin fields are zero. `64 * (2 * 18 - 1)` triangles,
///   listed band by band from the pole. Deterministic.
[[nodiscard]] EntityMeshData buildHemisphereMesh();

}  // namespace unbound::render3d
