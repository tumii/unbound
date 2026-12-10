/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"
#include "unbound/kinematics/flag_pose_data.hpp"

// flagPoseAt, the standing flag's FlagPose (flag_pose_data.hpp). Apart from animation/flag_pose.hpp
// because the simulation's flag hit volume (physics/flag_hit_volume.cpp) reads it, so it must not
// depend on the animation package.

namespace unbound {

/// \brief The pose of a flag standing (or lying settled) at pole base `base_mm`: pole up from
///   `base_mm`, `tbar_axis = (1, 0, 0)`. Pure.
/// \todo ISSUE 26-09-15-07 Flag pose: windup read, framing margin, grab-side latch
[[nodiscard]] inline FlagPose flagPoseAt(Vec3<double> const& base_mm) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis{1.0, 0.0, 0.0};
    Vec3<double> const pole_top = base_mm + up * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const patch_center = pole_top - up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{base_mm, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

}  // namespace unbound
