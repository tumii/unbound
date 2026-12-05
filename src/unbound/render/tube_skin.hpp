/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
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

/// \brief A face-on stripe's projected width over the tube's radius: 2 sin(π
///   k_tube_skin_stripe_sides / k_tube_skin_sides) (2 sin 15°), the chord of its arc.
inline constexpr double k_tube_stripe_face_chord = 0.5176380902050415;

/// \brief The face-on stripe width, in pixels, at and below which a stripe draws as the tube's
///   body (engineering: a narrower band misses most pixel centres and rasterizes as a broken
///   bright line).
inline constexpr double k_tube_stripe_fade_start_px = 0.75;
/// \brief The face-on stripe width, in pixels, at and above which the width lets a stripe draw in
///   full (engineering: a band this wide covers a pixel centre in every column it crosses).
inline constexpr double k_tube_stripe_fade_end_px = 1.5;

/// \brief How much of a stripe the width rule lets show where a face-on stripe would project
///   `stripe_px` pixels wide: 0 at and below `k_tube_stripe_fade_start_px`, 1 at and above
///   `k_tube_stripe_fade_end_px` (`+infinity` included), between them the smoothstep `t² (3 - 2 t)`
///   of the linear share `t`; monotone non-decreasing.
/// \pre `stripe_px >= 0`, not NaN.
/// \detail Fades stripes out with distance. Pure.
[[nodiscard]] constexpr double tubeStripeEdgeWeight(double stripe_px) {
    double const share = std::clamp((stripe_px - k_tube_stripe_fade_start_px) /
                                        (k_tube_stripe_fade_end_px - k_tube_stripe_fade_start_px),
                                    0.0, 1.0);
    return share * share * (3.0 - (2.0 * share));
}

// ISSUE 26-12-05-05 A tube stripe cut by the facing window narrows to a hairline
/// \brief The facing (sin 50°) at and below which no stripe shows (engineering: a stripe facing
///   less lies within about a pixel of the tube's outline at the default camera distance).
inline constexpr double k_tube_stripe_facing_start = 0.766044443118978;
/// \brief The facing (sin 65°) at and above which the facing lets a stripe show in full.
inline constexpr double k_tube_stripe_facing_end = 0.9063077870366499;

/// \brief How much of a stripe shows where the tube faces the camera by `facing`: 0 at and below
///   `k_tube_stripe_facing_start`, 1 at and above `k_tube_stripe_facing_end`, between them the
///   smoothstep `t² (3 - 2 t)` of the linear share `t`; monotone non-decreasing.
/// \pre `facing` not NaN.
/// \detail `shaders/entity.frag` weights every stripe fragment (palette index 3) of a
///   `k_tube_stripe` draw by `tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx, dy)) *
///   tubeStripeFacingWeight(tubeStripeFacing(n, p, c))`: it shades as the blend, by that weight,
///   of a body (tone 0) and a stripe (tone 3) fragment at the same point, that is colour
///   `mix(palette[0], palette[3], weight)`, highlight strength `mix(tone_specular[0],
///   tone_specular[3], weight)` and emissive term `mix(body's, stripe's, weight)`, each emissive
///   term in its own palette entry's hue. At weight 0 it shades exactly as the tube's body. `n` is
///   the interpolated `shaders/tube.vert` normal, `p` the model position, `c` the camera
///   (`tubeCameraPosition` of the draw's mvp), and `dx`, `dy` the screen derivatives of `p`. So a
///   stripe turning toward the outline fades before it reaches it, and the fade is continuous over
///   the tube. Pure.
[[nodiscard]] constexpr double tubeStripeFacingWeight(double facing) {
    double const share = std::clamp((facing - k_tube_stripe_facing_start) /
                                        (k_tube_stripe_facing_end - k_tube_stripe_facing_start),
                                    0.0, 1.0);
    return share * share * (3.0 - (2.0 * share));
}

/// \brief The point `mvp` maps to clip `x = y = w = 0`, the eye of a perspective view, in the
///   frame `mvp` takes its input in: the solution `p` of `row_i(mvp) · (p, 1) = 0` for rows 0, 1
///   and 3.
/// \pre The xyz parts of rows 0, 1 and 3 of `mvp` are linearly independent (true for
///   `projectionMatrix(camera, aspect) * viewMatrix(camera)` times any invertible affine model
///   matrix).
/// \detail For `tubeVertUniforms(view_proj, rings).mvp` it is the camera position minus
///   `rings.front().center_mm`. `shaders/tube.vert` and `shaders/entity.vert` compute it per
///   vertex from their mvp (Cramer's rule over the three rows) and pass it on as `v_camera`.
///   Pure.
[[nodiscard]] Vec3 tubeCameraPosition(Mat4 const& mvp);

/// \brief How squarely a surface of normal `normal` at `position` faces a camera at `camera`:
///   `|normal · (camera - position)| / (|normal| |camera - position|)`, in [0, 1]; 1 when either
///   length is 0.
/// \pre Every component finite.
/// \detail Independent of `normal`'s length and sign. Pure.
[[nodiscard]] double tubeStripeFacing(Vec3 const& normal, Vec3 const& position, Vec3 const& camera);

/// \brief The width in pixels a stripe would project to if it faced the camera, at a fragment of
///   a round tube: `k_tube_stripe_face_chord / (|normal| · m)`, `m = sqrt(|dx⊥| |dy⊥|)`, where
///   `dx⊥`, `dy⊥` are the parts of `dx`, `dy` perpendicular to the unit direction from `position`
///   to `camera` (`dx`, `dy` themselves when `camera == position`). `+infinity` when `|normal| ·
///   m` is 0.
/// \pre Every component finite. `normal` is the interpolated tube normal, of length 1 / radius
///   (`shaders/tube.vert`: `across · x / |across|² + normal · y / |normal|²` of a round ring).
/// \detail `dx`, `dy` are the screen-space derivatives of the position (mm per pixel along screen
///   x and y). Their parts across the view ray measure the millimetres one pixel spans at the
///   fragment's distance, whatever the surface's tilt. So the result is `k_tube_stripe_face_chord
///   · radius / m`, independent of the facing and continuous over the tube. Strictly decreasing
///   in `|normal|` and in `m`. Pure.
[[nodiscard]] double tubeStripeFaceOnPx(Vec3 const& normal, Vec3 const& position,
                                        Vec3 const& camera, Vec3 const& dx, Vec3 const& dy);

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
