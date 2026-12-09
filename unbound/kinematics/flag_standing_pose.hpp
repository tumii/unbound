/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/game/flag.hpp"

// FlagPose, the pose type of every flag (standing, dropped, flying or held), and flagPoseAt, the
// standing flag's pose. Split from animation/flag_pose.hpp because the simulation's flag hit volume
// (physics/flag_hit_volume.cpp) reads it, so it must not depend on the animation package.

namespace unbound {

/// \brief The pole/T-bar/patch geometry both renderers draw a flag from: `pole_bottom`/`pole_top`
///   (`k_flag_pole_height_mm` apart), the unit horizontal `tbar_axis`, the centre of the 1 m x 1 m
///   patch (`k_flag_patch_mm / 2` below `pole_top`, centred ON the pole -- `patch_center.x`/`.y`
///   equal `pole_top`'s own, so the pole passes through the patch's own vertical centreline, same
///   as the T-bar itself, which both renderers already draw symmetric about `pole_top`) and its
///   unit `patch_normal` (`up x tbar_axis`).
/// \todo ISSUE 26-09-27-03 Doxygen leftovers of the header moves into unbound/
struct FlagPose {
    Vec3<double> pole_bottom;
    Vec3<double> pole_top;
    Vec3<double> tbar_axis;
    Vec3<double> patch_center;
    Vec3<double> patch_normal;
};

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
