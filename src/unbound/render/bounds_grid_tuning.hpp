#pragma once

#include <algorithm>

// Shared tuning for the play-area boundary grid (PLAN-out-of-bounds-grid), read by both render
// backends and packed into the 3D fragment shader's uniforms so the 2D side view and the 3D faces
// fade identically. Header-only, no deps: a leaf both backends and the host-side uniform packer
// can name without pulling in either one.

namespace unbound::render {

/// \brief Distance at which the boundary grid starts fading in, in world millimetres (the
///   developer's draft: "fading in at like 20m").
inline constexpr double k_bounds_fade_start_mm = 20000.0;

/// \brief Distance at which the boundary grid is fully solid/glowing, in world millimetres (the
///   developer's draft: "fully solid ... at like 10m").
inline constexpr double k_bounds_fade_full_mm = 10000.0;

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

/// \brief Half-length of a 2D side-view tick mark, in world millimetres (engineering choice).
inline constexpr double k_bounds_2d_tick_mm = 400.0;

/// \brief Distance fade of the boundary grid: 1 at or inside `k_bounds_fade_full_mm`, 0 at or
///   beyond `k_bounds_fade_start_mm`, smoothstep between (the exact curve the shader applies, so
///   the 2D side view and the 3D faces agree).
/// \pre `distance_mm >= 0`; a negative distance is treated as 0.
[[nodiscard]] constexpr float boundsGridFade(double distance_mm) {
    double const clamped_distance_mm = std::max(0.0, distance_mm);
    double const span_mm = k_bounds_fade_start_mm - k_bounds_fade_full_mm;
    double const t = std::clamp(
        (clamped_distance_mm - k_bounds_fade_full_mm) / (span_mm != 0.0 ? span_mm : 1.0), 0.0, 1.0);
    double const smooth = t * t * (3.0 - 2.0 * t);
    return static_cast<float>(1.0 - smooth);
}

}  // namespace unbound::render
