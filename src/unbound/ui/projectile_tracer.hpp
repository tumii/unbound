#ifndef UNBOUND_UI_PROJECTILE_TRACER_HPP
#define UNBOUND_UI_PROJECTILE_TRACER_HPP

#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/render/camera3d.hpp"

// Pure geometry for the 3D projectile/ego tracer: a continuous streak behind a
// smoothly-interpolated head, spanning a fixed TIME window. Kept out of
// main.cpp so it can be unit-tested without a renderer -- the render loop feeds
// it a timestamped path and draws the samples.
namespace unbound::ui {

/// \brief Linear interpolation of a point along the segment a->b at parameter t.
/// \detail t is used unclamped; callers clamp to [0, 1] to avoid overshoot.
[[nodiscard]] render3d::Vec3 lerpVec3(render3d::Vec3 const& a, render3d::Vec3 const& b, double t);

/// One drawable dot of the translucent streak, radius/alpha already faded.
struct TracerSample {
    render3d::Vec3 center;
    double radius_mm = 0.0;
    float alpha = 0.0f;
};

/// \brief One point of the head-first path with the time it was recorded, so the
///   fade can key on age rather than distance (a slow round and a fast one fade
///   over the same wall-clock window, not the same length).
struct TracerPathPoint {
    render3d::Vec3 position;
    std::int64_t timestamp_ns = 0;
};

struct TracerParams {
    double base_radius_mm = 0.0;     // head radius; the streak tapers from this
    double fill_step_mm = 0.0;       // target spacing so the tube reads gap-free
    int max_fill_per_segment = 1;    // cap per path segment so a fast round can't explode the count
    float head_alpha = 0.0f;         // streak alpha just behind the head
    double tail_radius_scale = 1.0;  // radius factor at the window's old edge (subtle taper)
};

/// \brief Builds the translucent streak from a head-first path (path[0] is the
///   interpolated head at now_ns, later entries go backward in time).
/// \detail Samples run from just behind the head to the point that is window_ns
///   old, gap-filled between consecutive path points (spacing by fill_step_mm)
///   and faded to zero by age within the window. The head itself is not emitted
///   -- the caller draws it as a crisp opaque sphere on top.
[[nodiscard]] std::vector<TracerSample> buildTracerStreak(
    std::span<TracerPathPoint const> path_head_first, TracerParams const& params,
    std::int64_t window_ns, std::int64_t now_ns);

}  // namespace unbound::ui

#endif  // UNBOUND_UI_PROJECTILE_TRACER_HPP
