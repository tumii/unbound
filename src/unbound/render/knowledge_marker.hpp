/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <vector>

// The box-corner marker's geometry, shared by the flag marker and the knowledge marker: which
// corners a quarter count draws and the screen box around a projected segment. Pure, ImGui-free.
namespace unbound::render {

/// \brief Length of each of a corner's two lines along the box edges, in pixels.
inline constexpr float k_marker_corner_len_px = 10.0f;
/// \brief Thickness of a corner's lines, in pixels.
inline constexpr float k_marker_corner_thickness_px = 2.0f;
/// \brief The smallest half width of a marker box, in pixels.
inline constexpr float k_marker_half_width_min_px = 12.0f;
/// \brief A marker box's half width as a fraction of its projected segment's length.
inline constexpr float k_marker_half_width_frac = 0.35f;

/// \brief A box corner, in quarter fill order: top-left, bottom-left, bottom-right, top-right.
enum class BoxCorner : std::uint8_t { k_top_left, k_bottom_left, k_bottom_right, k_top_right };

/// \brief The corners a marker with `quarters` draws: the first `clamp(quarters, 0, 4)` of
///   k_top_left, k_bottom_left, k_bottom_right, k_top_right, in that order. Pure.
[[nodiscard]] std::vector<BoxCorner> knowledgeCorners(int quarters);

/// \brief A screen box: `min_x < max_x`, `min_y <= max_y` (pixels, y down).
struct MarkerBox {
    float min_x = 0.0f;
    float min_y = 0.0f;
    float max_x = 0.0f;
    float max_y = 0.0f;
};

/// \brief The marker box around the projected segment `base`..`top` (screen pixels): centred on
///   the segment's midpoint x, spanning its y range (`min_y = min(base_y, top_y)`, `max_y =
///   max(base_y, top_y)`), half width `max(k_marker_half_width_min_px, k_marker_half_width_frac *
///   |top - base|)` with `|top - base|` the 2D Euclidean length. Pure.
[[nodiscard]] MarkerBox markerBox(float base_x, float base_y, float top_x, float top_y);

}  // namespace unbound::render
