/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/animation/arm_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/flag_grip.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/flag_standing_pose.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/flag.hpp"

// The geometry both renderers draw a flag from -- pure, header-only, untyped Vec3<double> (mm
// magnitudes) like the rest of the render-facing pose layer, so neither renderer needs the typed
// mp-units state to draw a flag.

namespace unbound {

/// \brief The flag `holder` carries, hanging from the utility arm's hand. With `aim =
///   WeaponAim{aim_dir, eyePoint(holder) + aim_dir * k_view_aim_distance_mm}`, `arm =
///   armPose(holder, aim, now, {&flag, 1}, motion, {}, {&flag_presentation, 1})`, `h =
///   detail::headingBasis(aim_dir)` and `up = (0, 0, 1)`: `grip` is `flagPullInGrip(holder, aim,
///   now, flag, flag_presentation, motion)` while that is set (the
///   pull-in after a grab), else the hand `arm.joint[arm.segment_count]`; the pole is vertical,
///   `pole_top = grip + up * (k_flag_patch_mm + k_flag_grip_below_patch_mm)`, `pole_bottom =
///   pole_top - up * k_flag_pole_height_mm`; `tbar_axis = h.right`, during the pull-in
///   `slerpUnit((1, 0, 0), h.right, s, up)` with `s = clamp((now - flag_presentation.grabbed_at) /
///   k_flag_pull_in_ns, 0, 1)`; `patch_center = pole_top - up * k_flag_patch_mm / 2`; `patch_normal
///   = cross(up, tbar_axis)`. So `flagGripPoint(result) == grip` (1e-9 mm) and the patch hangs
///   above the grip; at the start of the pull-in the pose is
///   `flagPoseAt(flag_presentation.grabbed_from)` (1e-9 mm, the flag where it stood), and it then
///   travels to the carry pose, which it reaches without a jump; outside the pull-in the pole
///   follows the arm through the carry and a throw's windup, swing and return. Pure.
/// \pre `aim_dir` unit; `flag.live.phase == k_carried && flag.live.holder == holder.spawn.agent_id`
///   and `holder.live.arm.item == ArmItem::k_flag` for the carried pose (any other pair still gives
///   a finite pose hanging from the holder's current arm); every field of `motion` finite.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(holder, aim_dir, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The pole (vertical) and the bar (`h.right`) are world-referenced, so the result
///   differs from its zero-motion result only through the hand of `armPose` it reads and the end
///   of the pull-in path (`flagPullInGrip` with `motion`).
/// \todo ISSUE 26-09-15-00 Fix flag banner, patch and wall clipping
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, FlagState const& flag,
                                           FlagPresentation const& flag_presentation,
                                           Vec3<double> const& aim_dir, TickPoint now,
                                           BodyMotion const& motion = {}) {
    WeaponAim const aim{aim_dir, eyePoint(holder) + aim_dir * k_view_aim_distance_mm};
    std::optional<Vec3<Length>> const pull_in =
        flagPullInGrip(holder, aim, now, flag, flag_presentation, motion);
    Vec3<Length> hand{};
    if (pull_in.has_value()) {
        hand = *pull_in;
    } else {
        ArmPose const arm = armPose(holder, aim, now, std::span<FlagState const>(&flag, 1), motion,
                                    {}, std::span<FlagPresentation const>(&flag_presentation, 1));
        hand = arm.joint[arm.segment_count];
    }
    Vec3<double> const grip{hand.x.numerical_value_in(mm), hand.y.numerical_value_in(mm),
                            hand.z.numerical_value_in(mm)};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const pole_top = grip + up * (toMillimetersF64(k_flag_patch_mm) +
                                               toMillimetersF64(k_flag_grip_below_patch_mm));
    Vec3<double> const pole_bottom = pole_top - up * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> tbar_axis = detail::headingBasis(aim_dir).right;
    if (pull_in.has_value()) {
        double const share =
            std::clamp(static_cast<double>(toNanos(now - *flag_presentation.grabbed_at)) /
                           static_cast<double>(toNanos(k_flag_pull_in_ns)),
                       0.0, 1.0);
        tbar_axis = slerpUnit(Vec3<double>{1.0, 0.0, 0.0}, tbar_axis, share, up);
    }
    Vec3<double> const patch_center = pole_top - up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{pole_bottom, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

// unbound::detail rather than a nested pose detail: the helpers keep their `unbound::detail`
// names, which headers outside the animation package already use.
namespace detail {

/// \brief A point carried through the flag patch's own projection pipeline: camera-space (right,
///   up, forward) before the perspective divide, or normalized-device-space (x, y) after it.
struct FlagProjectionPoint {
    double a;
    double b;
};

/// \brief `points` (a convex polygon, in order) clipped to the half-plane `signed_distance(p) >=
///   0`, cutting each edge that crosses it at the zero of the linear interpolation between its
///   two endpoints' own distances -- one Sutherland-Hodgman pass. Empty in, empty out.
/// \pre `points` is convex and ordered (either winding); `signed_distance` is affine in the
///   point, so the half-plane boundary is a line.
template <typename DistanceFn>
[[nodiscard]] inline std::vector<FlagProjectionPoint> clipConvexPolygon(
    std::vector<FlagProjectionPoint> const& points, DistanceFn signed_distance) {
    std::vector<FlagProjectionPoint> result;
    std::size_t const n = points.size();
    if (n == 0) return result;
    for (std::size_t i = 0; i < n; ++i) {
        FlagProjectionPoint const& cur = points[i];
        FlagProjectionPoint const& prev = points[(i + n - 1) % n];
        double const cur_d = signed_distance(cur);
        double const prev_d = signed_distance(prev);
        bool const cur_in = cur_d >= 0.0;
        bool const prev_in = prev_d >= 0.0;
        if (cur_in != prev_in) {
            double const t = prev_d / (prev_d - cur_d);
            result.push_back({prev.a + (cur.a - prev.a) * t, prev.b + (cur.b - prev.b) * t});
        }
        if (cur_in) result.push_back(cur);
    }
    return result;
}

/// \brief The shoelace area of `points` (a simple polygon, in order); 0 for fewer than 3 points.
/// \pre `points` is a simple (non-self-intersecting) polygon, ordered (either winding).
[[nodiscard]] inline double convexPolygonArea(std::vector<FlagProjectionPoint> const& points) {
    if (points.size() < 3) return 0.0;
    double area = 0.0;
    for (std::size_t i = 0; i < points.size(); ++i) {
        FlagProjectionPoint const& a = points[i];
        FlagProjectionPoint const& b = points[(i + 1) % points.size()];
        area += a.a * b.b - b.a * a.b;
    }
    return std::abs(area) * 0.5;
}

/// \brief Below this camera-space forward distance (mm) a patch corner is clipped as being at or
///   behind the eye -- avoids a division by (near) zero in the perspective divide.
inline constexpr double k_patch_projection_near_mm = 1.0;

}  // namespace detail

/// \brief The fraction of a `fov_h_deg`-horizontal-FOV, `aspect` (width/height) frame the flag
///   `pose`'s own 1m x 1m patch covers, viewed from `eye_mm` looking `(yaw_rad, pitch_rad)`:
///   pinhole-project the four patch corners (`patch_center` +/- half a patch along `tbar_axis`
///   and world up), clip to the camera's own near plane and then to the frame's own normalized
///   device square, and divide the clipped polygon's own area by the frame's (4 in normalized
///   device units, [-1, 1] on each axis). 0 when the clip leaves fewer than 3 points (e.g. the
///   whole patch behind the camera). In [0, 1]. Allocates scratch polygons on every call: a
///   metric for tests and tools, not for a per-frame render path.
/// \pre `fov_h_deg` in (0, 180); `aspect > 0`.
/// \detail `pose` is given, so sweeping `pitch_rad` here moves the camera over a fixed patch (the
///   carried idle flag's pose depends on the holder's heading only, not on pitch).
/// \detail To reproduce the first-person render's own number: `pose = heldFlagPose(holder, flag,
///   aim_dir, now)` with `holder.live.arm.item == ArmItem::k_flag` (`heldFlagPose`'s own `\pre` --
///   any other `arm_item` gives a DIFFERENT, equally well-defined pose, not the flag's own carry
///   posture, and this function has no way to tell the difference); `eye_mm` =
///   `kinematics/weapon_pose.hpp`'s `eyePoint(holder)` (the eye both
///   renderers place the first-person camera at while it is clear of the map volume, else the
///   camera stands pulled back towards the body's axis, `render/view_cameras.hpp`'s
///   `firstPersonCameraPositionMm`; its `firstPersonEyeOffsetMm` shares `eyePoint`'s
///   `lookEyeOffset` source); `yaw_rad`/`pitch_rad` =
///   the holder's own view angles (`yawFromQuantum(holder.view_yaw)` /
///   `pitchFromQuantum(holder.view_pitch)`), NOT `aim_dir` itself (`aim_dir` only drives
///   `heldFlagPose`'s own arm/heading placement -- see that function's own doc -- it need not be
///   the SAME direction the camera looks); `fov_h_deg`/`aspect` are the frame's own HORIZONTAL
///   FOV and width/height ratio (90 and 16/9 for the first-person view) -- passing the vertical
///   FOV instead, or `aspect` inverted, changes the result.
/// \detail Implementation: each patch corner's own camera-space (right, up, forward) triple
///   relative to `eye_mm` is clipped against the camera's own near plane first (`std::array<double,
///   3>`, not `detail::FlagProjectionPoint`, since the near-plane clip needs all three fields to
///   interpolate consistently at a clipped edge, unlike the later, post-perspective-divide clips
///   against the frame, which only need the two normalized-device fields `FlagProjectionPoint`
///   carries).
[[nodiscard]] inline double projectedPatchFraction(FlagPose const& pose, Vec3<double> const& eye_mm,
                                                   double yaw_rad, double pitch_rad,
                                                   double fov_h_deg, double aspect) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    double const half_patch = toMillimetersF64(k_flag_patch_mm) / 2.0;
    std::array<Vec3<double>, 4> const corners = {
        pose.patch_center + pose.tbar_axis * half_patch + up * half_patch,
        pose.patch_center - pose.tbar_axis * half_patch + up * half_patch,
        pose.patch_center - pose.tbar_axis * half_patch - up * half_patch,
        pose.patch_center + pose.tbar_axis * half_patch - up * half_patch,
    };

    Vec3<double> const forward = aimDirFromYawPitch(yaw_rad, pitch_rad);
    detail::AimBasis const camera = detail::aimBasis(forward);

    std::vector<std::array<double, 3>> camera_space;
    camera_space.reserve(corners.size());
    for (Vec3<double> const& corner : corners) {
        Vec3<double> const relative = corner - eye_mm;
        camera_space.push_back(
            {dot(relative, camera.right), dot(relative, camera.up), dot(relative, camera.forward)});
    }

    std::vector<std::array<double, 3>> near_clipped;
    std::size_t const n = camera_space.size();
    for (std::size_t i = 0; i < n; ++i) {
        std::array<double, 3> const& cur = camera_space[i];
        std::array<double, 3> const& prev = camera_space[(i + n - 1) % n];
        bool const cur_in = cur[2] > detail::k_patch_projection_near_mm;
        bool const prev_in = prev[2] > detail::k_patch_projection_near_mm;
        if (cur_in != prev_in) {
            double const t = (detail::k_patch_projection_near_mm - prev[2]) / (cur[2] - prev[2]);
            near_clipped.push_back({prev[0] + (cur[0] - prev[0]) * t,
                                    prev[1] + (cur[1] - prev[1]) * t,
                                    detail::k_patch_projection_near_mm});
        }
        if (cur_in) near_clipped.push_back(cur);
    }
    if (near_clipped.size() < 3) return 0.0;

    double const tan_half_h = std::tan(fov_h_deg * std::numbers::pi_v<double> / 180.0 / 2.0);
    double const tan_half_v = tan_half_h / aspect;
    std::vector<detail::FlagProjectionPoint> ndc;
    ndc.reserve(near_clipped.size());
    for (std::array<double, 3> const& p : near_clipped) {
        ndc.push_back({p[0] / p[2] / tan_half_h, p[1] / p[2] / tan_half_v});
    }

    std::vector<detail::FlagProjectionPoint> clipped = detail::clipConvexPolygon(
        ndc, [](detail::FlagProjectionPoint const& p) { return p.a + 1.0; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return 1.0 - p.a; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return p.b + 1.0; });
    clipped = detail::clipConvexPolygon(
        clipped, [](detail::FlagProjectionPoint const& p) { return 1.0 - p.b; });
    if (clipped.size() < 3) return 0.0;

    return std::clamp(detail::convexPolygonArea(clipped) / 4.0, 0.0, 1.0);
}

}  // namespace unbound
