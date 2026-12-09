/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

// Shared tuning for the play-area boundary grid, read by both render backends and packed into the
// 3D fragment shader's uniforms so the 2D side view and the 3D faces fade identically. Header-only,
// no deps: a leaf both backends and the host-side uniform packer can name without pulling in either
// one.

namespace unbound::render {

/// \brief Default of the graphics key `bounds_grid_distance_m` and of
///   `FrameScene::bounds_grid_distance_m`, in metres.
inline constexpr int k_bounds_grid_distance_default_m = 50;

/// \brief Largest value of the graphics key `bounds_grid_distance_m`, in metres.
inline constexpr int k_bounds_grid_distance_max_m = 200;

/// \brief The boundary grid's draw distance in world millimetres for a `bounds_grid_distance_m`
///   setting: `clamp(distance_m, 0, k_bounds_grid_distance_max_m) * 1000`.
/// \detail Total: a negative setting gives 0, one above the maximum gives the maximum's
///   millimetres. Pure, constexpr.
[[nodiscard]] constexpr double boundsGridDrawDistanceMm(int distance_m) {
    return static_cast<double>(std::clamp(distance_m, 0, k_bounds_grid_distance_max_m)) * 1000.0;
}

/// \brief The distance within which the boundary grid is fully drawn, for draw distance
///   `draw_distance_mm`: `max(0, draw_distance_mm) / 2`.
/// \detail Pure, constexpr.
[[nodiscard]] constexpr double boundsGridFadeFullMm(double draw_distance_mm) {
    return std::max(0.0, draw_distance_mm) / 2.0;
}

/// \brief Grid line half-width in screen pixels, matching structure.frag's k_grid_line_width_px.
inline constexpr float k_bounds_line_width_px = 1.25f;

/// \brief The glowing halo's half-width in screen pixels (engineering choice).
inline constexpr float k_bounds_glow_width_px = 5.0f;

/// \brief The halo's strength relative to the line itself (engineering choice).
inline constexpr float k_bounds_glow_strength = 0.35f;

/// \brief Unfaded line strength on the map-select (overview) camera (engineering choice).
inline constexpr float k_bounds_overview_alpha = 0.6f;

/// \brief How far below the map's lowest sample the boundary faces extend, in world millimetres
///   (engineering choice).
inline constexpr double k_bounds_wall_below_mm = 10000.0;

/// \brief How far above the map's highest sample the boundary faces extend, in world millimetres
///   (engineering choice).
inline constexpr double k_bounds_wall_above_mm = 500000.0;

/// \brief How far inside the authored rectangle the boundary faces sit, in world millimetres, so a
///   structure face ending exactly on the extent never z-fights them (engineering choice).
inline constexpr double k_bounds_wall_inset_mm = 20.0;

/// \brief How many straight segments approximate a circular play area: the 3D wall's quads, the
///   overview ring's quads and the bird's-eye stroke (engineering choice: the chord sagitta is
///   7.5 mm at a 100 m radius and 15 mm at a 200 m radius).
inline constexpr int k_bounds_circle_segments = 256;

/// \brief Half-length of a 2D side-view tick mark, in world millimetres (engineering choice).
inline constexpr double k_bounds_2d_tick_mm = 400.0;

/// \brief Width of the map-select overview's flat boundary ring, in world millimetres (the in-game
///   vertical faces are exactly edge-on -- zero projected area -- under the map-select camera's
///   true top-down orthographic view (`k_map_cam_pitch`, render/view_tuning.hpp), so they never
///   rasterize there; a flat quad facing that camera does).
inline constexpr double k_bounds_overview_ring_width_mm = 1000.0;

/// \brief The narrowest the map-select overview ring may be on screen at the whole-map fit zoom,
///   in screen pixels (engineering choice: a steady border, never a broken sub-pixel line).
inline constexpr double k_bounds_overview_ring_min_px = 2.0;

/// \brief The overview ring's width in world millimetres for a map-select camera whose ortho
///   half-height is `ortho_half_height_mm` on a viewport `viewport_height_px` tall:
///   `max(k_bounds_overview_ring_width_mm, k_bounds_overview_ring_min_px * 2 *
///   ortho_half_height_mm / viewport_height_px)`.
/// \pre `ortho_half_height_mm > 0`, `viewport_height_px > 0` (undefined otherwise).
/// \detail So the ring covers at least k_bounds_overview_ring_min_px pixels at that camera and is
///   never narrower than k_bounds_overview_ring_width_mm; non-decreasing in
///   `ortho_half_height_mm`, non-increasing in `viewport_height_px`. Pure, constexpr.
[[nodiscard]] constexpr double overviewRingWidthMm(double ortho_half_height_mm,
                                                   int viewport_height_px) {
    double const pixel_width_mm = k_bounds_overview_ring_min_px * 2.0 * ortho_half_height_mm /
                                  static_cast<double>(viewport_height_px);
    return std::max(k_bounds_overview_ring_width_mm, pixel_width_mm);
}

/// \brief How far above the map's highest sample the overview ring sits, in world millimetres, so
///   it is never occluded by terrain in the map-select camera's depth test (engineering choice).
inline constexpr double k_bounds_overview_ring_height_mm = 2000.0;

/// \brief Distance from the camera within which the boundary grid fades to zero, in world
///   millimetres (a third-person camera standing at or past the boundary plane otherwise paints the
///   grid over the player's own body between the camera and the suit).
inline constexpr double k_bounds_camera_clear_mm = 1500.0;

/// \brief Distance fade of the boundary grid for draw distance D = `draw_distance_mm`.
/// \detail D <= 0: 0 for every distance (the grid is never drawn). D > 0: 1 at or inside
///   `boundsGridFadeFullMm(D)`, 0 at or beyond D, `1 - smoothstep` between (the exact curve
///   bounds_grid.frag applies, so the 2D side view and the 3D faces agree; 0.5 at the midpoint
///   3D/4). A negative `distance_mm` is treated as 0. Non-increasing in `distance_mm`,
///   non-decreasing in D. Pure, constexpr.
[[nodiscard]] constexpr float boundsGridFade(double distance_mm, double draw_distance_mm) {
    if (draw_distance_mm <= 0.0) {
        return 0.0f;
    }
    double const clamped_distance_mm = std::max(0.0, distance_mm);
    double const full_mm = boundsGridFadeFullMm(draw_distance_mm);
    double const t =
        std::clamp((clamped_distance_mm - full_mm) / (draw_distance_mm - full_mm), 0.0, 1.0);
    double const smooth = t * t * (3.0 - 2.0 * t);
    return static_cast<float>(1.0 - smooth);
}

}  // namespace unbound::render
