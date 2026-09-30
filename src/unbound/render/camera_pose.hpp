#pragma once

#include "src/unbound/core/types.hpp"

// Renderer-agnostic camera and ray data the shell and the spectator camera controller share with
// the backends (PLAN-spectator-cameras). Plain data, SDL-free; the conventions are the ones
// render/camera3d.hpp documents for render3d::Camera3D.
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

}  // namespace unbound
