#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>

#include "src/unbound/core/types.hpp"

// Pure screen-space geometry for the spawn-selection marker's ring, plus the pure geometry of
// the click/drag-to-face pick itself (PLAN-spawn-funnel). Kept apart from the drawing code
// (hud_overlays.cpp) as a testable data/math leaf: no SDL, no ImGui, no camera. The marker is a
// filled disc outlined by a ring; both dimensions have a pixel floor so the marker never thins
// out or vanishes when the map camera is zoomed out or the marker sits far from the camera (the
// projected world size shrinks toward zero, the floors do not).
namespace unbound::ui {

/// One resolved marker ring's on-screen dimensions.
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

}  // namespace unbound::ui
