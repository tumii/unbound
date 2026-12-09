/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/types.hpp"
#include "unbound/kinematics/tuning.hpp"

// Renderer-agnostic camera and ray data the shell and the spectator camera controller share with
// the backends. Plain data, SDL-free; the conventions are the ones render/camera3d.hpp documents
// for render3d::Camera3D.
namespace unbound {

/// \brief A free camera: world mm position, yaw about +z and pitch toward +z in radians (the
///   render3d::Camera3D conventions: yaw 0 looks along +x, positive yaw turns toward +y, positive
///   pitch looks up).
struct CameraPose {
    Vec3d position_mm{};
    double yaw_rad = 0.0;
    double pitch_rad = 0.0;
};

/// \brief A world ray: origin in mm, unit direction.
struct Ray3d {
    Vec3d origin_mm{};
    Vec3d direction{1.0, 0.0, 0.0};
};

/// \brief Free-camera and first-person pitch bound in radians (~89 degrees): the free fly, the
///   top view and first-person mouselook stop short of the forward-vector gimbal flip. Equals the
///   aim frame's elevation cap (`k_aim_frame_max_elevation`, checked below).
inline constexpr double k_camera_pitch_limit_rad = 1.5533;
static_assert(k_camera_pitch_limit_rad < k_aim_frame_max_elevation + 1e-4 &&
                  k_camera_pitch_limit_rad > k_aim_frame_max_elevation - 1e-4,
              "the free-camera and first-person pitch limit is the aim frame's elevation cap");
/// \brief Third-person (and spectator freelook) orbit pitch bound in radians (~69 degrees): keeps
///   the orbiting camera from swinging under or over the framed body.
inline constexpr double k_orbit_pitch_limit_rad = 1.2;

}  // namespace unbound

// The render-side names of the two bounds above (one source of truth, shared with the spectator
// cameras in ui, which may not depend on the SDL-linked render:view_tuning leaf).
namespace unbound::render {

inline constexpr double k_fly_pitch_limit = k_camera_pitch_limit_rad;
inline constexpr double k_first_pitch_limit = k_camera_pitch_limit_rad;
inline constexpr double k_third_pitch_limit = k_orbit_pitch_limit_rad;

}  // namespace unbound::render
