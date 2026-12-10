/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/render/hud_layout.hpp"

// The marks a tilted crosshair adds (the link from the moved crosshair to the viewport centre and
// the centre tick or out-of-reach X) and how far an `extend=max_range` line reaches below the
// crosshair. Pure geometry, no ImGui; render/hud.cpp draws the segments.
namespace unbound::render {

/// \brief Half length of the centre tick, px. Engineering choice.
inline constexpr float k_crosshair_centre_tick_px = 3.0f;
/// \brief Half size of the out-of-reach X, px. Engineering choice.
inline constexpr float k_crosshair_out_of_reach_px = 4.0f;

/// \brief One straight segment in HUD px (+y down).
struct CrosshairSegment {
    HudPoint from;
    HudPoint to;
};

/// \brief The tilt marks of a crosshair centred at `centre` whose shapes are moved down by
///   `offset_y_px` (negative = up), in drawing order.
/// \pre `offset_y_px` finite.
/// \detail First the link `{centre.x, centre.y + offset_y_px} -> centre` when `|offset_y_px| >=
///   1` (none below that). Then, with `out_of_reach` false, the tick `{centre.x - t, centre.y} ->
///   {centre.x + t, centre.y}` (`t = k_crosshair_centre_tick_px`); with it true, the X:
///   `{centre.x - x, centre.y - x} -> {centre.x + x, centre.y + x}` and `{centre.x - x, centre.y +
///   x} -> {centre.x + x, centre.y - x}` (`x = k_crosshair_out_of_reach_px`). So the result has 1
///   to 3 segments; the centre marks never move with `offset_y_px`. Pure.
[[nodiscard]] std::vector<CrosshairSegment> crosshairTiltMarks(HudPoint centre, float offset_y_px,
                                                               bool out_of_reach);

/// \brief How far below a crosshair drawn at elevation `crosshair_elevation_rad` a direction
///   `max_range_elevation_rad` lower projects, px: `crosshairOffsetYPx(crosshair_elevation_rad -
///   max_range_elevation_rad, camera_pitch_rad, vertical_fov_rad, viewport_h_px) -
///   crosshairOffsetYPx(crosshair_elevation_rad, camera_pitch_rad, vertical_fov_rad,
///   viewport_h_px)` (render/fov.hpp).
/// \pre as `crosshairOffsetYPx`; `max_range_elevation_rad >= 0`.
/// \detail With the crosshair on the view (`crosshair_elevation_rad == camera_pitch_rad`) this is
///   `(viewport_h_px / 2) * tan(max_range_elevation_rad) / tan(vertical_fov_rad / 2)`, clamped at
///   `viewport_h_px / 2`. With the crosshair raised by a tilt equal to
///   `max_range_elevation_rad` it is the crosshair's own distance above the centre, so the end
///   sits on the centre. Never negative. Monotone non-decreasing in `max_range_elevation_rad`.
///   Pure.
[[nodiscard]] double crosshairReachDropPx(double crosshair_elevation_rad,
                                          double max_range_elevation_rad, double camera_pitch_rad,
                                          double vertical_fov_rad, double viewport_h_px);

}  // namespace unbound::render
