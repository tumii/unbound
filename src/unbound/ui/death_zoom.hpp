/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// The death cam -- after every death the camera starts behind and above the death place, backs
// away from it along its view axis for a second, travels to the spectator top view
// (ui::topViewPose), holds it, and descends to the player's own view of the held body so that it
// arrives k_death_cam_ego_ns before the body's hold ends. The timeline is timed against the live
// hold, so a reset hold moves its phases. Pure, SDL-free; angles follow render/camera_pose.hpp (yaw
// 0 along +x, positive pitch up), positions are world mm.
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

/// \brief The smoothstep `3x^2 - 2x^3` of `x` clamped to [0, 1].
[[nodiscard]] inline double deathCamSmoothstep(double x) {
    double const c = std::clamp(x, 0.0, 1.0);
    return (3.0 * c * c) - (2.0 * c * c * c);
}

}  // namespace detail

/// \brief How far ahead of the held body the descent's view target lies, along the player's own
///   view direction, when the camera is at the eye's height or below, and the least lead of the
///   view target ahead of the camera along the own heading (descendDeathCamPose pushes the target
///   to keep it).
inline constexpr double k_death_cam_view_target_mm = 10'000.0;
/// \brief How much farther ahead the view target lies per mm the camera is above the eye, up to
///   k_death_cam_view_target_max_mm.
inline constexpr double k_death_cam_view_target_per_height = 1.5;
/// \brief The farthest the view target lies ahead of the held body, so it stays on the terrain
///   near the spawn even when the own view faces a nearby map edge.
inline constexpr double k_death_cam_view_target_max_mm = 250'000.0;
/// \brief The descent fraction `s` at which the look at the view target starts to blend into the
///   own view's orientation.
inline constexpr double k_death_cam_ego_blend_from = 0.6;
/// \brief The descent fraction `s` from which the orientation is the own view's.
inline constexpr double k_death_cam_ego_blend_to = 0.95;

/// \brief The descent's pose `s` of the way from `src` to `ego` under the top view `top`.
/// \detail Position: the quadratic Bezier (1-s)^2 src + 2s(1-s) c + s^2 ego, c above the
///   horizontal midpoint of src and ego at height max((src.z + ego.z) / 2, (top.z + ego.z) / 2)
///   (from the top view the straight line; from lower down an arc that comes down onto `ego`).
///   Orientation, with P this pose's position, E = ego.position_mm, f(y, p) = (cos p cos y,
///   cos p sin y, sin p), the own heading h = (cos ego.yaw, sin ego.yaw, 0), h' = (-sin ego.yaw,
///   cos ego.yaw, 0) and along(v) = v . h:
///   - D = min(k_death_cam_view_target_mm + k_death_cam_view_target_per_height * max(0, P.z -
///     E.z), k_death_cam_view_target_max_mm) and T0 = E + f(ego) * D, so the view target slides
///     toward the held body as the camera comes down;
///   - the view target T = T0 + h * max(0, along(P - E) + k_death_cam_view_target_mm - along(T0 -
///     E)): pushed along the own heading so that along(T - P) >= k_death_cam_view_target_mm, so
///     the camera never passes over T;
///   - the look at T has the yaw offset d(P) = atan2((T - P) . h', (T - P) . h) from ego.yaw, in
///     (-pi/2, pi/2), so the look's yaw stays within pi/2 of the own heading, and the pitch lp =
///     asin((T - P).z / |T - P|);
///   - d0 = d at P = src.position_mm (D from src.z) and sigma = d0 + wrap(src.yaw - ego.yaw - d0),
///     wrap into (-pi, pi]: the source's yaw offset, chosen once for the whole descent;
///   - w1 = smoothstep(min(2s, 1)) and w2 = smoothstep((s - k_death_cam_ego_blend_from) /
///     (k_death_cam_ego_blend_to - k_death_cam_ego_blend_from));
///   - yaw = ego.yaw + (sigma + (d - sigma) * w1) * (1 - w2) and pitch = (src.pitch + (lp -
///     src.pitch) * w1) * (1 - w2) + ego.pitch * w2, clamped to +-k_camera_pitch_limit_rad.
///
///   So yaw and pitch are continuous in s on (0, 1), the yaw tending to src.yaw up to a multiple
///   of 2 pi as s tends to 0; the turn toward T is finished by s = 0.5; for s in [0.5,
///   k_death_cam_ego_blend_from] the camera looks straight at T (pitch within the clamp); then it
///   blends onto the own view, and for s >= k_death_cam_ego_blend_to yaw and pitch equal ego's.
///   s <= 0 gives `src` and s >= 1 gives `ego`, exactly (every field). Pure.
/// \pre src, ego and top finite; ego.pitch_rad within +-k_camera_pitch_limit_rad.
[[nodiscard]] inline CameraPose descendDeathCamPose(CameraPose const& src, CameraPose const& ego,
                                                    CameraPose const& top, double s) {
    if (s <= 0.0) return src;
    if (s >= 1.0) return ego;
    Vec3d const& a = src.position_mm;
    Vec3d const& b = ego.position_mm;
    Vec3d const control{(a.x + b.x) * 0.5, (a.y + b.y) * 0.5,
                        std::max((a.z + b.z) * 0.5, (top.position_mm.z + b.z) * 0.5)};
    double const u = 1.0 - s;
    Vec3d const position = (a * (u * u)) + (control * (2.0 * s * u)) + (b * (s * s));
    Vec3d const heading{std::cos(ego.yaw_rad), std::sin(ego.yaw_rad), 0.0};
    Vec3d const side{-heading.y, heading.x, 0.0};
    Vec3d const ego_forward{std::cos(ego.pitch_rad) * heading.x,
                            std::cos(ego.pitch_rad) * heading.y, std::sin(ego.pitch_rad)};
    auto const to_target = [&](Vec3d const& p) {
        double const ahead_mm =
            std::min(k_death_cam_view_target_mm +
                         (k_death_cam_view_target_per_height * std::max(0.0, p.z - b.z)),
                     k_death_cam_view_target_max_mm);
        Vec3d const ahead = ego_forward * ahead_mm;
        double const push_mm =
            std::max(0.0, dot(p - b, heading) + k_death_cam_view_target_mm - dot(ahead, heading));
        return b + ahead + (heading * push_mm) - p;
    };
    auto const offset = [&](Vec3d const& v) { return std::atan2(dot(v, side), dot(v, heading)); };
    Vec3d const look = to_target(position);
    double const look_offset = offset(look);
    double const look_pitch = std::asin(std::clamp(look.z / std::sqrt(dot(look, look)), -1.0, 1.0));
    double const src_offset =
        detail::shortArcYaw(offset(to_target(a)), src.yaw_rad - ego.yaw_rad, 1.0);
    double const w1 = detail::deathCamSmoothstep(std::min(2.0 * s, 1.0));
    double const w2 = detail::deathCamSmoothstep(
        (s - k_death_cam_ego_blend_from) / (k_death_cam_ego_blend_to - k_death_cam_ego_blend_from));
    double const yaw =
        ego.yaw_rad + ((src_offset + ((look_offset - src_offset) * w1)) * (1.0 - w2));
    double const pitch =
        ((src.pitch_rad + ((look_pitch - src.pitch_rad) * w1)) * (1.0 - w2)) + (ego.pitch_rad * w2);
    return CameraPose{position, yaw,
                      std::clamp(pitch, -k_camera_pitch_limit_rad, k_camera_pitch_limit_rad)};
}

/// \brief How long the death cam backs away from the death site before it travels to the top view.
inline constexpr std::int64_t k_death_cam_look_ns = 1'000'000'000;
/// \brief How far the death cam backs away along its start view axis when terrain allows.
inline constexpr double k_death_cam_dolly_mm = 50'000.0;

/// \brief The rise's path: the back-off from `start` to `dolly_end_mm`, then the travel from
///   `leg_from_mm` to the top view, straight or, with `arc_control_mm`, along the quadratic
///   Bezier through it. `leg_from_mm` differs from `dolly_end_mm` only after a cut.
struct DeathCamRise {
    CameraPose start;
    Vec3d dolly_end_mm;
    Vec3d leg_from_mm;
    std::optional<Vec3d> arc_control_mm;
};

/// \brief The unit vector opposite `pose`'s view direction (yaw 0 looks along +x, positive yaw
///   turns toward +y, positive pitch looks up): -(cos pitch cos yaw, cos pitch sin yaw, sin pitch).
///   For a deathZoomStartPose it points up and back. Pure.
[[nodiscard]] inline Vec3d deathCamDollyDirection(CameraPose const& pose) {
    double const c = std::cos(pose.pitch_rad);
    return Vec3d{-c * std::cos(pose.yaw_rad), -c * std::sin(pose.yaw_rad),
                 -std::sin(pose.pitch_rad)};
}

/// \brief The rise with nothing in its way: the full back-off and straight travel.
/// \detail dolly_end_mm = leg_from_mm = start.position_mm + deathCamDollyDirection(start) *
///   k_death_cam_dolly_mm; no arc. Pure.
[[nodiscard]] inline DeathCamRise openDeathCamRise(CameraPose const& start) {
    Vec3d const end = start.position_mm + (deathCamDollyDirection(start) * k_death_cam_dolly_mm);
    return DeathCamRise{start, end, end, std::nullopt};
}

/// \brief The rise of a death cam that starts at the top view: start = top, and dolly_end_mm and
///   leg_from_mm are top.position_mm; no arc, so its pose is `top` at every time. Pure.
[[nodiscard]] inline DeathCamRise topDeathCamRise(CameraPose const& top) {
    return DeathCamRise{top, top.position_mm, top.position_mm, std::nullopt};
}

/// \brief The rise's pose `elapsed_ns` after it started.
/// \detail With L = k_death_cam_look_ns, R = k_death_cam_rise_ns and sm(x) = 3x^2 - 2x^3 of x
///   clamped to [0, 1]:
///   - elapsed_ns <= 0: rise.start exactly;
///   - elapsed_ns < L: position start + (dolly_end - start) * sm(e / L), yaw and pitch start's
///     bit for bit (the back-off never turns);
///   - elapsed_ns < R, u = sm((e - L) / (R - L)): position leg_from + (top - leg_from) * u, or with
///     an arc control C, (1 - u)^2 leg_from + 2u(1 - u) C + u^2 top; pitch start + (top - start)
///     * u; yaw start + d * u with d the short-arc difference top - start wrapped into (-pi, pi];
///   - elapsed_ns >= R: `top` exactly (every field, bit for bit).
///   So at L the position jumps from dolly_end to leg_from (a cut) when they differ. Pure.
[[nodiscard]] inline CameraPose deathCamRisePose(DeathCamRise const& rise, CameraPose const& top,
                                                 std::int64_t elapsed_ns) {
    if (elapsed_ns <= 0) return rise.start;
    if (elapsed_ns >= k_death_cam_rise_ns) return top;
    CameraPose const& start = rise.start;
    if (elapsed_ns < k_death_cam_look_ns) {
        double const s = detail::deathCamSmoothstep(static_cast<double>(elapsed_ns) /
                                                    static_cast<double>(k_death_cam_look_ns));
        return CameraPose{start.position_mm + ((rise.dolly_end_mm - start.position_mm) * s),
                          start.yaw_rad, start.pitch_rad};
    }
    double const u =
        detail::deathCamSmoothstep(static_cast<double>(elapsed_ns - k_death_cam_look_ns) /
                                   static_cast<double>(k_death_cam_rise_ns - k_death_cam_look_ns));
    Vec3d const& a = rise.leg_from_mm;
    Vec3d const& b = top.position_mm;
    Vec3d const position = rise.arc_control_mm.has_value()
                               ? (a * ((1.0 - u) * (1.0 - u))) +
                                     (*rise.arc_control_mm * (2.0 * u * (1.0 - u))) + (b * (u * u))
                               : a + ((b - a) * u);
    return CameraPose{position, detail::shortArcYaw(start.yaw_rad, top.yaw_rad, u),
                      start.pitch_rad + ((top.pitch_rad - start.pitch_rad) * u)};
}

/// \brief The death cam's pose `elapsed_ns` after it started, or nullopt when the player's own
///   camera shows.
/// \param remaining_ns the time until the held body's hold ends; nullopt while there is no
///   spawn-held body (none yet, or a refusal is coming).
/// \param ego the player's own camera pose on the held body this frame; nullopt when there is
///   none to descend to (side view, no body).
/// \detail With e = max(elapsed_ns, 0), R = k_death_cam_rise_ns, C = k_death_cam_descent_ns,
///   D = k_death_cam_ego_ns:
///   - remaining_ns nullopt: deathCamRisePose(rise, top, e) (the rise, then the top view);
///   - remaining_ns <= D: nullopt;
///   - ego nullopt: nullopt when remaining_ns <= C + D, else deathCamRisePose(rise, top, e);
///   - else, with total = e + remaining_ns, d0 = max(0, total - (C + D)), d1 = total - D:
///     e < d0 gives deathCamRisePose(rise, top, e); otherwise, with src =
///     deathCamRisePose(rise, top, d0), x = (e - d0) / (d1 - d0) and s = 3x^2 - 2x^3,
///     descendDeathCamPose(src, ego, top, s). At e == d0 the result equals src; it tends to `ego`
///     as remaining_ns falls to D. A total that grows (a reset hold) moves d0 past e again, back to
///     the rise-or-top branch. Pure.
[[nodiscard]] inline std::optional<CameraPose> deathCamPose(
    DeathCamRise const& rise, CameraPose const& top, std::optional<CameraPose> const& ego,
    std::int64_t elapsed_ns, std::optional<std::int64_t> remaining_ns) {
    std::int64_t const e = std::max<std::int64_t>(elapsed_ns, 0);
    if (!remaining_ns.has_value()) return deathCamRisePose(rise, top, e);
    std::int64_t const remaining = *remaining_ns;
    if (remaining <= k_death_cam_ego_ns) return std::nullopt;
    if (!ego.has_value()) {
        if (remaining <= k_death_cam_descent_ns + k_death_cam_ego_ns) return std::nullopt;
        return deathCamRisePose(rise, top, e);
    }
    std::int64_t const total = e + remaining;
    std::int64_t const d0 =
        std::max<std::int64_t>(0, total - (k_death_cam_descent_ns + k_death_cam_ego_ns));
    std::int64_t const d1 = total - k_death_cam_ego_ns;
    if (e < d0) return deathCamRisePose(rise, top, e);
    CameraPose const src = deathCamRisePose(rise, top, d0);
    double const x = static_cast<double>(e - d0) / static_cast<double>(d1 - d0);
    return descendDeathCamPose(src, *ego, top, detail::deathCamSmoothstep(x));
}

}  // namespace unbound::ui
