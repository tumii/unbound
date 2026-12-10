/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/vec3.hpp"

// FlagPose, the pose type of every flag (standing, dropped, flying or held): plain data, apart from
// the functions that compute it (flag_standing_pose.hpp, animation/flag_pose.hpp).

namespace unbound {

/// \brief The pole/T-bar/patch geometry both renderers draw a flag from: `pole_bottom`/`pole_top`
///   (`k_flag_pole_height_mm` apart), the unit horizontal `tbar_axis`, the centre of the 1 m x 1 m
///   patch (`k_flag_patch_mm / 2` below `pole_top`, centred ON the pole -- `patch_center.x`/`.y`
///   equal `pole_top`'s own, so the pole passes through the patch's own vertical centreline, same
///   as the T-bar itself, which both renderers already draw symmetric about `pole_top`) and its
///   unit `patch_normal` (`up x tbar_axis`).
struct FlagPose {
    Vec3<double> pole_bottom;
    Vec3<double> pole_top;
    Vec3<double> tbar_axis;
    Vec3<double> patch_center;
    Vec3<double> patch_normal;
};

}  // namespace unbound
