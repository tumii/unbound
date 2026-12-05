/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// The death zoom-out -- after a suicide or a crater the camera
// starts behind and above the death place and glides to the spectator top view
// (ui::topViewPose), then holds there until the player respawns. Pure, SDL-free; angles follow
// render/camera_pose.hpp (yaw 0 along +x, positive pitch up), positions are world mm.
namespace unbound::ui {

/// \brief How long the zoom-out glides from its start pose to the top view.
inline constexpr std::int64_t k_death_zoom_ns = 4'000'000'000;
/// \brief How far behind the death place the zoom-out starts, horizontally (engineering).
inline constexpr double k_death_zoom_back_mm = 6000.0;
/// \brief How far above the death place the zoom-out starts (engineering: ~34 degrees down).
inline constexpr double k_death_zoom_up_mm = 4000.0;

/// \brief Where the zoom-out starts for a death at `death_point_mm` (the body's last feet point)
///   with the body's last view yaw `view_yaw_rad`: `k_death_zoom_back_mm` behind the point along
///   the yaw's horizontal direction `(cos yaw, sin yaw, 0)` and `k_death_zoom_up_mm` above it,
///   with `yaw_rad = view_yaw_rad` and `pitch_rad = -atan2(k_death_zoom_up_mm,
///   k_death_zoom_back_mm)`, so the view axis passes through `death_point_mm`. Pure.
[[nodiscard]] inline CameraPose deathZoomStartPose(Vec3d const& death_point_mm,
                                                   double view_yaw_rad) {
    Vec3d const forward{std::cos(view_yaw_rad), std::sin(view_yaw_rad), 0.0};
    Vec3d const position =
        death_point_mm - (forward * k_death_zoom_back_mm) + Vec3d{0.0, 0.0, k_death_zoom_up_mm};
    return CameraPose{position, view_yaw_rad,
                      -std::atan2(k_death_zoom_up_mm, k_death_zoom_back_mm)};
}

/// \brief The zoom-out's pose `elapsed_ns` after it started, from `start` toward the top view
///   `top`.
/// \detail With `x = clamp(elapsed_ns / k_death_zoom_ns, 0, 1)` and `e = 3x^2 - 2x^3`: position
///   `start + (top - start) * e`, pitch likewise, yaw `start.yaw_rad + d * e` with `d` the yaw
///   difference `top.yaw_rad - start.yaw_rad` wrapped into (-pi, pi] (the short arc). `elapsed_ns
///   <= 0` gives `start` exactly; `elapsed_ns >= k_death_zoom_ns` gives `top` exactly (every
///   field, bit for bit). The distance to `top.position_mm` never increases with `elapsed_ns`.
///   Pure.
[[nodiscard]] inline CameraPose deathZoomPose(CameraPose const& start, CameraPose const& top,
                                              std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return start;
    if (elapsed_ns >= k_death_zoom_ns) return top;
    double const x = std::clamp(
        static_cast<double>(elapsed_ns) / static_cast<double>(k_death_zoom_ns), 0.0, 1.0);
    double const e = (3.0 * x * x) - (2.0 * x * x * x);
    double const two_pi = 2.0 * std::numbers::pi;
    double yaw_difference = std::remainder(top.yaw_rad - start.yaw_rad, two_pi);
    if (yaw_difference <= -std::numbers::pi) yaw_difference += two_pi;
    return CameraPose{start.position_mm + ((top.position_mm - start.position_mm) * e),
                      start.yaw_rad + (yaw_difference * e),
                      start.pitch_rad + ((top.pitch_rad - start.pitch_rad) * e)};
}

}  // namespace unbound::ui
