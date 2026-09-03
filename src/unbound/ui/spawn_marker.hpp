#pragma once

#include <algorithm>
#include <cstdint>

// Pure screen-space geometry for the spawn-selection marker's ring. Kept apart
// from the drawing code (hud_overlays.cpp) as a testable data/math leaf: no
// SDL, no ImGui, no camera. The marker is a filled disc outlined by a ring;
// both dimensions have a pixel floor so the marker never thins out or vanishes
// when the map camera is zoomed out or the marker sits far from the camera (the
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

/// \brief The nanosecond timestamp a respawn countdown started at `started_ns`
///   with a `delay_s`-second delay fires at.
/// \detail A non-positive delay fires immediately (returns `started_ns`). Pure so
///   the confirm->spawn timing is unit-tested without a wall clock; the render
///   loop fires do_respawn once `now_ns` reaches this instant -- the shared,
///   previewed client/server resync point.
[[nodiscard]] inline std::int64_t respawnFireNs(std::int64_t started_ns, double delay_s) {
    if (delay_s <= 0.0) return started_ns;
    return started_ns + static_cast<std::int64_t>(delay_s * 1e9);
}

}  // namespace unbound::ui
