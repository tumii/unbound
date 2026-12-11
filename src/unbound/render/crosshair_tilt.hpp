/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <vector>

#include "src/unbound/render/hud_layout.hpp"

// The marks a tilted crosshair adds (the link from the moved crosshair to the viewport centre and
// the centre tick or out-of-reach X) and how far an `extend=max_range` line reaches below the
// crosshair. Pure geometry, no ImGui; render/hud.cpp draws the segments.
namespace unbound::render {

/// \brief Half length of the centre tick, px. Engineering choice.
///   Wider than the laser's end blob, so it reads as a horizontal bar.
inline constexpr float k_crosshair_centre_tick_px = 8.0f;
/// \brief Half size of the out-of-reach X and of the shaft's end chevron, px. Engineering choice.
inline constexpr float k_crosshair_out_of_reach_px = 6.0f;
/// \brief The longest an `extend=max_range` line reaches below the drawn crosshair centre, as a
///   fraction of the viewport height (180 px at 720p): it keeps the shaft above the key caps and
///   the compass. The level max-range drop exceeds it whenever the max-range elevation is a large
///   share of the half vertical FOV (the mortar's ~35.5 degrees exceed the ~29.4 degree half FOV of
///   a 90 degree horizontal FOV at 16:9, where `crosshairReachDropPx` pins at `viewport_h_px / 2`);
///   the grenade launchers' drop stays below it. Engineering choice.
inline constexpr float k_crosshair_reach_drop_max_fraction = 0.25f;

/// \brief One straight segment in HUD px (+y down).
struct CrosshairSegment {
    HudPoint from;
    HudPoint to;
};

/// \brief Where an `extend=max_range` line ends this frame, relative to the drawn crosshair centre.
struct CrosshairShaftEnd {
    /// The line's end y, px below the drawn crosshair centre.
    float to_y = 0.0f;
    /// The max-range drop was cut by the cap: the end carries `crosshairShaftChevron`.
    bool capped = false;
};

/// \brief The end of an `extend=max_range` line authored to end at `authored_to_y` when the frame's
///   max-range drop is `drop_px`, on a viewport `viewport_h_px` tall.
/// \detail With `cap = k_crosshair_reach_drop_max_fraction * viewport_h_px`: `to_y = max(
///   authored_to_y, min(drop_px, cap))` and `capped = drop_px > max(authored_to_y, cap)`. So the
///   line never ends above its authored end, never reaches below the cap by extension, and is
///   marked capped only when the drop really reaches past where it is drawn. Pure.
[[nodiscard]] CrosshairShaftEnd crosshairShaftEnd(float authored_to_y, float drop_px,
                                                  float viewport_h_px);

/// \todo ISSUE 26-12-11-02 Capped max-range shaft: the chevron reads as an arrow, not as "range
/// continues"
/// \brief A downward chevron with its tip at `tip`: `{tip.x - x, tip.y - x} -> tip` and
///   `{tip.x + x, tip.y - x} -> tip` (`x = k_crosshair_out_of_reach_px`, so the strokes are at 45
///   degrees and the chevron is as wide as the out-of-reach X). Drawn at a capped shaft's end: the
///   range continues past the stem. Pure.
[[nodiscard]] std::vector<CrosshairSegment> crosshairShaftChevron(HudPoint tip);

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
///   `viewport_h_px / 2` (at a typical 16:9 view the mortar's drop pins there; the drawn line is
///   cut shorter by `crosshairShaftEnd`). With the crosshair raised by a tilt equal to
///   `max_range_elevation_rad` it is the crosshair's own distance above the centre, so the end
///   sits on the centre. Never negative. Monotone non-decreasing in `max_range_elevation_rad`.
///   Pure.
[[nodiscard]] double crosshairReachDropPx(double crosshair_elevation_rad,
                                          double max_range_elevation_rad, double camera_pitch_rad,
                                          double vertical_fov_rad, double viewport_h_px);

}  // namespace unbound::render
