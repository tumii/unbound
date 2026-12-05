/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "unbound/common/types.hpp"

// Pure screen-space geometry for the spawn-selection marker's ring, plus the pure geometry of
// the click/drag-to-face pick itself. Kept apart from the drawing code
// (hud_overlays.cpp) as a testable data/math leaf: no SDL, no ImGui, no camera. The marker is a
// filled disc outlined by a ring; both dimensions have a pixel floor so the marker never thins
// out or vanishes when the map camera is zoomed out or the marker sits far from the camera (the
// projected world size shrinks toward zero, the floors do not).
namespace unbound::ui {

/// One resolved marker ring's on-screen dimensions.
/// \todo ISSUE 26-08-04-04 Complete spawn-screen overview, markers and re-pick flow
struct SpawnMarkerRing {
    float radius_px = 0.0f;     // filled-disc / ring radius
    float thickness_px = 0.0f;  // ring stroke width
};

/// \brief `projected_radius_px` is the marker's world radius as the caller's
///   camera projects it to the screen.
/// \detail The returned radius is floored at `min_radius_px`; the ring thickness
///   is `thickness_fraction` of that radius, floored at `min_thickness_px` so the
///   outline stays visible at any distance/zoom.
[[nodiscard]] inline SpawnMarkerRing spawnMarkerRing(float projected_radius_px, float min_radius_px,
                                                     float min_thickness_px,
                                                     float thickness_fraction) {
    float const radius_px = std::max(projected_radius_px, min_radius_px);
    float const thickness_px = std::max(radius_px * thickness_fraction, min_thickness_px);
    return {radius_px, thickness_px};
}

/// \brief Drag threshold below which a mouse-up counts as a plain click (6 px).
inline constexpr float k_spawn_drag_threshold_px = 6.0f;

/// \brief The unit horizontal direction from `point` toward the map centre (world origin);
///   {1, 0, 0} when `point` is within 1 mm of the origin.
/// \detail z is always 0 (a horizontal facing) regardless of `point.z`.
[[nodiscard]] inline Vec3d directionTowardMapCentre(Vec3d const& point) {
    Vec3d const to_centre{-point.x, -point.y, 0.0};
    double const length = std::sqrt(to_centre.x * to_centre.x + to_centre.y * to_centre.y);
    if (length < 1.0) return Vec3d{1.0, 0.0, 0.0};
    return Vec3d{to_centre.x / length, to_centre.y / length, 0.0};
}

/// \brief The spawn facing for a press at `anchor_mm` released at `release_mm` after the cursor
///   moved `moved_px` pixels from the press: the unit horizontal anchor->release direction when
///   `moved_px >= k_spawn_drag_threshold_px` and the two points are at least 1 mm apart in plan
///   view, else `directionTowardMapCentre(anchor_mm)`.
/// \detail z is ignored and returned as 0. `release_mm` absent (a pick past the map edge that the
///   backend could not resolve) means the centre default.
[[nodiscard]] inline Vec3d spawnDirectionFromDrag(Vec3d const& anchor_mm,
                                                  std::optional<Vec3d> const& release_mm,
                                                  float moved_px) {
    if (moved_px < k_spawn_drag_threshold_px || !release_mm) {
        return directionTowardMapCentre(anchor_mm);
    }
    double const dx = release_mm->x - anchor_mm.x;
    double const dy = release_mm->y - anchor_mm.y;
    double const length = std::sqrt(dx * dx + dy * dy);
    if (length < 1.0) return directionTowardMapCentre(anchor_mm);
    return Vec3d{dx / length, dy / length, 0.0};
}

/// \brief The heading arrow of a live spawn pick, screen pixels:
///   a shaft from `shaft_from` to `shaft_to` and a head triangle `tip`, `left`, `right`.
struct SpawnDragArrow {
    bool show = false;
    float shaft_from_x = 0.0f;
    float shaft_from_y = 0.0f;
    float shaft_to_x = 0.0f;
    float shaft_to_y = 0.0f;
    float tip_x = 0.0f;
    float tip_y = 0.0f;
    float left_x = 0.0f;
    float left_y = 0.0f;
    float right_x = 0.0f;
    float right_y = 0.0f;
};

/// \brief The arrow head's length as a fraction of the marker radius, and its floor in pixels.
inline constexpr float k_spawn_arrow_head_length_fraction = 0.6f;
inline constexpr float k_spawn_arrow_head_min_length_px = 10.0f;
/// \brief The arrow head's half width as a fraction of the marker radius, and its floor in pixels.
inline constexpr float k_spawn_arrow_head_half_width_fraction = 0.4f;
inline constexpr float k_spawn_arrow_head_min_half_width_px = 6.0f;

/// \brief The arrow from a spawn marker at `origin` (radius `marker_radius_px`) toward the cursor.
/// \detail `d = cursor - origin`, `L = |d|`. `show` is false (every other field 0) when `L <=
///   marker_radius_px`. Otherwise, with `u = d / L`, head length `h = max(10, 0.6 *
///   marker_radius_px)` and half width `w = max(6, 0.4 * marker_radius_px)`: the tip is the
///   cursor, the head's base centre `B = tip - u * min(h, L - marker_radius_px)`, `left`/`right` =
///   `B -/+ perp(u) * w` (`perp(u) = (-u.y, u.x)`), the shaft runs from `origin + u *
///   marker_radius_px` to `B` (so a cursor just outside the ring shortens the head and the base
///   never lies behind the ring edge). Pure.
[[nodiscard]] inline SpawnDragArrow spawnDragArrow(float origin_x, float origin_y, float cursor_x,
                                                   float cursor_y, float marker_radius_px) {
    float const dx = cursor_x - origin_x;
    float const dy = cursor_y - origin_y;
    float const length = std::sqrt((dx * dx) + (dy * dy));
    if (length <= marker_radius_px) return SpawnDragArrow{};
    float const ux = dx / length;
    float const uy = dy / length;
    float const head_length = std::max(k_spawn_arrow_head_min_length_px,
                                       k_spawn_arrow_head_length_fraction * marker_radius_px);
    float const half_width = std::max(k_spawn_arrow_head_min_half_width_px,
                                      k_spawn_arrow_head_half_width_fraction * marker_radius_px);
    float const drawn_head = std::min(head_length, length - marker_radius_px);
    float const base_x = cursor_x - (ux * drawn_head);
    float const base_y = cursor_y - (uy * drawn_head);
    float const perp_x = -uy;
    float const perp_y = ux;
    SpawnDragArrow arrow;
    arrow.show = true;
    arrow.shaft_from_x = origin_x + (ux * marker_radius_px);
    arrow.shaft_from_y = origin_y + (uy * marker_radius_px);
    arrow.shaft_to_x = base_x;
    arrow.shaft_to_y = base_y;
    arrow.tip_x = cursor_x;
    arrow.tip_y = cursor_y;
    arrow.left_x = base_x - (perp_x * half_width);
    arrow.left_y = base_y - (perp_y * half_width);
    arrow.right_x = base_x + (perp_x * half_width);
    arrow.right_y = base_y + (perp_y * half_width);
    return arrow;
}

}  // namespace unbound::ui
