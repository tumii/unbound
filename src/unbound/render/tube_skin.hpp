/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <limits>
#include <numbers>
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

/// \brief The arc one stripe covers, in radians: `2π k_tube_skin_stripe_sides /
///   k_tube_skin_sides` (π/6).
inline constexpr double k_tube_stripe_width_rad = 2.0 * std::numbers::pi *
                                                  static_cast<double>(k_tube_skin_stripe_sides) /
                                                  static_cast<double>(k_tube_skin_sides);

/// \brief The projected stripe width, in pixels, at and below which a stripe draws as the tube's
///   body (engineering: a narrower band misses most pixel centres and rasterizes as a broken
///   bright line).
inline constexpr double k_tube_stripe_fade_start_px = 0.75;
/// \brief The projected stripe width, in pixels, at and above which a stripe draws in full
///   (engineering: a band this wide covers a pixel centre in every column it crosses).
inline constexpr double k_tube_stripe_fade_end_px = 1.5;

/// \brief The width in pixels a stripe would project to at a fragment whose skin angle changes
///   by `footprint` radians per pixel: `k_tube_stripe_width_rad / footprint`; for `footprint <=
///   0` (no change measured), `+infinity`.
/// \pre `footprint` not NaN.
/// \detail Strictly decreasing in `footprint > 0`. `shaders/entity.frag` measures `footprint` per
///   fragment as `(|x dFdx(y) - y dFdx(x)| + |x dFdy(y) - y dFdy(x)|) / (x² + y²)` of the
///   interpolated skin ring `(x, y) = (cos θ, sin θ)` (0 where `x² + y² <= 1e-12`), so it grows
///   without bound toward the tube's outline, where the skin turns edge-on, and with distance.
///   Pure.
[[nodiscard]] constexpr double tubeStripeWidthPx(double footprint) {
    if (footprint <= 0.0) return std::numeric_limits<double>::infinity();
    return k_tube_stripe_width_rad / footprint;
}

/// \brief How much of a stripe shows at a fragment where the stripe projects `stripe_px` pixels
///   wide: 0 at and below `k_tube_stripe_fade_start_px`, 1 at and above
///   `k_tube_stripe_fade_end_px` (`+infinity` included), between them the smoothstep `t² (3 - 2 t)`
///   of the linear share `t`; monotone non-decreasing.
/// \pre `stripe_px >= 0`, not NaN.
/// \detail The fragment's colour is the body colour (`palette[0]`) mixed to the stripe colour by
///   this weight, and its emissive term is multiplied by it, so no stripe narrower than a pixel
///   draws, along the outline or at range. The CPU statement of the `k_tube_stripe` branch of
///   `shaders/entity.frag`, which applies `tubeStripeEdgeWeight(tubeStripeWidthPx(footprint))`,
///   times `tubeStripeFacingWeight`, to every stripe fragment (palette index 3) of a
///   `k_tube_stripe` draw, whatever its `view.xyz`.
///   Pure.
[[nodiscard]] constexpr double tubeStripeEdgeWeight(double stripe_px) {
    double const share = std::clamp((stripe_px - k_tube_stripe_fade_start_px) /
                                        (k_tube_stripe_fade_end_px - k_tube_stripe_fade_start_px),
                                    0.0, 1.0);
    return share * share * (3.0 - (2.0 * share));
}

/// \brief The facing below which a facet draws no stripe: sin(2π / k_tube_skin_sides) (sin 15°),
///   the most the outermost front-facing side of the tube can face the camera.
inline constexpr double k_tube_stripe_facing_start = 0.25881904510252074;
/// \brief The facing from which a facet draws its stripe by the width rule alone:
///   sin(4π / k_tube_skin_sides) (sin 30°).
inline constexpr double k_tube_stripe_facing_end = 0.5;

/// \brief How squarely a flat surface faces the camera, from the screen-space derivatives `dx`,
///   `dy` of its position (mm per pixel along screen x and y): `|dx × dy| / λmax`, `λmax` the
///   larger eigenvalue of the Gram matrix `[[dx·dx, dx·dy], [dx·dy, dy·dy]]` (that is
///   `sqrt(λmin / λmax)`); 1 when `λmax` is 0 (both zero). In [0, 1].
/// \pre Every component finite.
/// \detail Under a locally orthographic view a plane facing the camera by `c` stretches one
///   pixel's footprint by `1 / c` along its tilt only, so the result is `c`: orthogonal `dx`, `dy`
///   of equal length give 1, `|dy| = |dx| / c` orthogonal to `dx` gives `c`, parallel or one zero
///   gives 0. Symmetric in `dx` and `dy`, invariant under a common rotation, a common non-zero
///   scale and the negation of either. `shaders/entity.frag` applies it per fragment to
///   `dFdx`/`dFdy` of the model position. Pure.
[[nodiscard]] double tubeFacetFacing(std::array<double, 3> const& dx,
                                     std::array<double, 3> const& dy);

/// \brief How much of a stripe shows on a facet facing the camera by `facing`: 0 at and below
///   `k_tube_stripe_facing_start`, 1 at and above `k_tube_stripe_facing_end`, between them the
///   smoothstep `t² (3 - 2 t)` of the linear share `t`; monotone non-decreasing.
/// \pre `facing` not NaN.
/// \detail `shaders/entity.frag` weights every stripe fragment (palette index 3) of a
///   `k_tube_stripe` draw by `tubeStripeEdgeWeight(tubeStripeWidthPx(f)) *
///   tubeStripeFacingWeight(tubeFacetFacing(dFdx(p), dFdy(p)))`, `f` the change of skin angle per
///   pixel and `p` the model position: colour `mix(palette[0], stripe colour, weight)`, emissive
///   term times the weight. So no stripe draws on a facet seen nearly edge-on, and face-on stripes
///   keep the width rule's weight. Pure.
[[nodiscard]] constexpr double tubeStripeFacingWeight(double facing) {
    double const share = std::clamp((facing - k_tube_stripe_facing_start) /
                                        (k_tube_stripe_facing_end - k_tube_stripe_facing_start),
                                    0.0, 1.0);
    return share * share * (3.0 - (2.0 * share));
}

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
