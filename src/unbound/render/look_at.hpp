/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cmath>
#include <optional>

#include "src/unbound/render/camera_pose.hpp"
#include "unbound/common/types.hpp"

// Pure look-at math for placed cameras: a point in an agent's (right, forward, up) frame and the
// CameraPose that looks from one point at another. Double math, no state.
namespace unbound::render {

/// \brief The point `offset_rfu_mm` expressed in a body frame: origin `origin_mm`, heading
///   `yaw_rad` (CameraPose's convention: 0 along +x, positive toward +y).
/// \detail offset.x is along right = (sin yaw, -cos yaw, 0), offset.y along forward =
///   (cos yaw, sin yaw, 0), offset.z along world up (0, 0, 1); the result is
///   origin + right*x + forward*y + up*z. Exact up to floating-point rounding for any finite input;
///   yaw is not normalised. A zero offset returns `origin_mm`.
[[nodiscard]] inline Vec3d bodyFramePoint(Vec3d origin_mm, double yaw_rad, Vec3d offset_rfu_mm) {
    double const c = std::cos(yaw_rad);
    double const s = std::sin(yaw_rad);
    Vec3d const right{s, -c, 0.0};
    Vec3d const forward{c, s, 0.0};
    Vec3d const up{0.0, 0.0, 1.0};
    return origin_mm + right * offset_rfu_mm.x + forward * offset_rfu_mm.y + up * offset_rfu_mm.z;
}

/// \brief The CameraPose at `eye_mm` that looks at `target_mm`.
/// \detail With d = target - eye: position = eye, yaw = atan2(dy, dx), pitch = atan2(dz,
///   hypot(dx, dy)), the pitch clamped to [-k_camera_pitch_limit_rad, k_camera_pitch_limit_rad].
///   Straight up or down (dx = dy = 0, dz != 0) gives yaw 0 and the clamped pitch. Returns nullopt
///   when |d| < 1 mm (no direction); |d| of exactly 1 mm gives a pose.
[[nodiscard]] inline std::optional<CameraPose> lookAtCameraPose(Vec3d eye_mm, Vec3d target_mm) {
    Vec3d const d = target_mm - eye_mm;
    if (std::sqrt(dot(d, d)) < 1.0) {
        return std::nullopt;
    }
    double const horizontal = std::hypot(d.x, d.y);
    double const yaw = horizontal > 0.0 ? std::atan2(d.y, d.x) : 0.0;
    double pitch = std::atan2(d.z, horizontal);
    if (pitch > k_camera_pitch_limit_rad) {
        pitch = k_camera_pitch_limit_rad;
    } else if (pitch < -k_camera_pitch_limit_rad) {
        pitch = -k_camera_pitch_limit_rad;
    }
    return CameraPose{.position_mm = eye_mm, .yaw_rad = yaw, .pitch_rad = pitch};
}

}  // namespace unbound::render
