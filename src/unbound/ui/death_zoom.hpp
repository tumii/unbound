/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// The death cam -- after every death the camera starts behind and above the death place, rises
// to the spectator top view (ui::topViewPose), holds it, and descends to the player's own view of
// the held body so that it arrives k_death_cam_ego_ns before the body's hold ends. The timeline is
// timed against the live hold, so a reset hold moves its phases. Pure, SDL-free; angles follow
// render/camera_pose.hpp (yaw 0 along +x, positive pitch up), positions are world mm.
namespace unbound::ui {

/// \brief How far behind the death place the death cam starts, horizontally (engineering).
inline constexpr double k_death_zoom_back_mm = 6000.0;
/// \brief How far above the death place the death cam starts (engineering: ~34 degrees down).
inline constexpr double k_death_zoom_up_mm = 4000.0;

/// \brief Where the death cam starts for a death at `death_point_mm` (the body's last feet point)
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

/// \brief How long the death cam rises from its start pose to the top view.
inline constexpr std::int64_t k_death_cam_rise_ns = 2'000'000'000;
/// \brief How long the death cam descends from where it is to the player's own view.
inline constexpr std::int64_t k_death_cam_descent_ns = 2'000'000'000;
/// \brief How long before the hold ends the player's own view shows.
inline constexpr std::int64_t k_death_cam_ego_ns = 1'000'000'000;

namespace detail {

/// \brief `a + d * s` with `d` the difference `b - a` wrapped into (-pi, pi] (the short arc).
[[nodiscard]] inline double shortArcYaw(double a, double b, double s) {
    double const two_pi = 2.0 * std::numbers::pi;
    double difference = std::remainder(b - a, two_pi);
    if (difference <= -std::numbers::pi) difference += two_pi;
    return a + (difference * s);
}

/// \brief The pose `s` of the way from `from` to `to`: position and pitch linear in `s`, yaw
///   along the short arc (shortArcYaw). Pure.
[[nodiscard]] inline CameraPose blendDeathCamPose(CameraPose const& from, CameraPose const& to,
                                                  double s) {
    return CameraPose{from.position_mm + ((to.position_mm - from.position_mm) * s),
                      shortArcYaw(from.yaw_rad, to.yaw_rad, s),
                      from.pitch_rad + ((to.pitch_rad - from.pitch_rad) * s)};
}

/// \brief The smoothstep `3x^2 - 2x^3` of `x` clamped to [0, 1].
[[nodiscard]] inline double deathCamSmoothstep(double x) {
    double const c = std::clamp(x, 0.0, 1.0);
    return (3.0 * c * c) - (2.0 * c * c * c);
}

/// \brief The descent's pose `s` of the way from `src` to `ego` under the top view `top`.
/// \detail Yaw and pitch as blendDeathCamPose. The position is the quadratic Bezier
///   `(1-s)^2 src + 2s(1-s) c + s^2 ego` whose control point `c` sits above the horizontal
///   midpoint of `src` and `ego` at height max((src.z + ego.z) / 2, (top.z + ego.z) / 2). From
///   the top view (src.z = top.z) `c` is the midpoint and the path is the straight line; from
///   lower down the path lifts toward half the top view's height over the middle and comes down
///   onto `ego` from above. Pure.
[[nodiscard]] inline CameraPose descendDeathCamPose(CameraPose const& src, CameraPose const& ego,
                                                    CameraPose const& top, double s) {
    Vec3d const& a = src.position_mm;
    Vec3d const& b = ego.position_mm;
    Vec3d const control{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5,
                        std::max((a.z + b.z) * 0.5, (top.position_mm.z + b.z) * 0.5)};
    double const u = 1.0 - s;
    CameraPose pose = blendDeathCamPose(src, ego, s);
    pose.position_mm = (a * (u * u)) + (control * (2.0 * s * u)) + (b * (s * s));
    return pose;
}

}  // namespace detail

/// \brief The rise's pose `elapsed_ns` after it started, from `start` toward `top`.
/// \detail With `x = clamp(elapsed_ns / k_death_cam_rise_ns, 0, 1)` and `e = 3x^2 - 2x^3`:
///   position `start + (top - start) * e`, pitch likewise, yaw `start.yaw_rad + d * e` with `d`
///   the yaw difference `top.yaw_rad - start.yaw_rad` wrapped into (-pi, pi] (the short arc).
///   `elapsed_ns <= 0` gives `start` exactly, `elapsed_ns >= k_death_cam_rise_ns` gives `top`
///   exactly (every field, bit for bit). The distance to `top.position_mm` never increases with
///   `elapsed_ns`. Pure.
/// \todo ISSUE 26-12-20-12 Decide: should the death cam's rise keep the death site in frame?
[[nodiscard]] inline CameraPose deathCamRisePose(CameraPose const& start, CameraPose const& top,
                                                 std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return start;
    if (elapsed_ns >= k_death_cam_rise_ns) return top;
    double const x = static_cast<double>(elapsed_ns) / static_cast<double>(k_death_cam_rise_ns);
    return detail::blendDeathCamPose(start, top, detail::deathCamSmoothstep(x));
}

/// \brief The death cam's pose `elapsed_ns` after it started, or nullopt when the player's own
///   camera shows.
/// \param remaining_ns the time until the held body's hold ends; nullopt while there is no
///   spawn-held body (none yet, or a refusal is coming).
/// \param ego the player's own camera pose on the held body this frame; nullopt when there is
///   none to descend to (side view, no body).
/// \detail With e = max(elapsed_ns, 0), R = k_death_cam_rise_ns, C = k_death_cam_descent_ns,
///   D = k_death_cam_ego_ns:
///   - remaining_ns nullopt: deathCamRisePose(start, top, e) (the rise, then the top view);
///   - remaining_ns <= D: nullopt;
///   - ego nullopt: nullopt when remaining_ns <= C + D, else deathCamRisePose(start, top, e);
///   - else, with total = e + remaining_ns, d0 = max(0, total - (C + D)), d1 = total - D:
///     e < d0 gives deathCamRisePose(start, top, e); otherwise, with src =
///     deathCamRisePose(start, top, d0), x = (e - d0) / (d1 - d0) and s = 3x^2 - 2x^3, pitch
///     src.pitch + (ego.pitch - src.pitch) * s, yaw src.yaw_rad + d * s with d the yaw difference
///     ego.yaw_rad - src.yaw_rad wrapped into (-pi, pi], and position the quadratic Bezier
///     (1-s)^2 src + 2s(1-s) c + s^2 ego with c above the horizontal midpoint of src and ego at
///     height max((src.z + ego.z) / 2, (top.z + ego.z) / 2): from the top view the straight line,
///     from lower down an arc lifted toward half the top view's height that comes down onto
///     `ego` from above. At e == d0 the result equals src; it tends to `ego` as remaining_ns falls
///     to D. A total that grows (a reset hold) moves d0 past
///     e again, back to the rise-or-top branch. Pure.
/// \todo ISSUE 26-12-20-13 Decide: should the short-hold descent look down at the held body?
[[nodiscard]] inline std::optional<CameraPose> deathCamPose(
    CameraPose const& start, CameraPose const& top, std::optional<CameraPose> const& ego,
    std::int64_t elapsed_ns, std::optional<std::int64_t> remaining_ns) {
    std::int64_t const e = std::max<std::int64_t>(elapsed_ns, 0);
    if (!remaining_ns.has_value()) return deathCamRisePose(start, top, e);
    std::int64_t const remaining = *remaining_ns;
    if (remaining <= k_death_cam_ego_ns) return std::nullopt;
    if (!ego.has_value()) {
        if (remaining <= k_death_cam_descent_ns + k_death_cam_ego_ns) return std::nullopt;
        return deathCamRisePose(start, top, e);
    }
    std::int64_t const total = e + remaining;
    std::int64_t const d0 =
        std::max<std::int64_t>(0, total - (k_death_cam_descent_ns + k_death_cam_ego_ns));
    std::int64_t const d1 = total - k_death_cam_ego_ns;
    if (e < d0) return deathCamRisePose(start, top, e);
    CameraPose const src = deathCamRisePose(start, top, d0);
    double const x = static_cast<double>(e - d0) / static_cast<double>(d1 - d0);
    return detail::descendDeathCamPose(src, *ego, top, detail::deathCamSmoothstep(x));
}

}  // namespace unbound::ui
