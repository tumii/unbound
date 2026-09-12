#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/flag.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"

// The geometry both renderers draw a flag from -- pure, header-only, untyped Vec3<double> (mm
// magnitudes) like the rest of the render-facing pose layer, so neither renderer needs the typed
// mp-units state to draw a flag.

namespace unbound {

/// \brief The pole/T-bar/patch geometry both renderers draw a flag from: `pole_bottom`/`pole_top`
///   (`k_flag_pole_height_mm` apart along world up), the unit horizontal `tbar_axis`, the centre of
///   the 1 m x 1 m patch (`k_flag_patch_mm / 2` below `pole_top`, `k_flag_tbar_width_mm / 2` along
///   `tbar_axis` from the pole -- the patch hangs from the T-bar's +axis half) and its unit
///   `patch_normal` (`up x tbar_axis`).
struct FlagPose {
    Vec3<double> pole_bottom;
    Vec3<double> pole_top;
    Vec3<double> tbar_axis;
    Vec3<double> patch_center;
    Vec3<double> patch_normal;
};

/// \brief The pose of a flag standing (or lying settled) at pole base `base_mm`: pole up from
///   `base_mm`, `tbar_axis = (1, 0, 0)`. Pure.
[[nodiscard]] inline FlagPose flagPoseAt(Vec3<double> const& base_mm) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis{1.0, 0.0, 0.0};
    Vec3<double> const pole_top = base_mm + up * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const patch_center = pole_top +
                                      tbar_axis * (toMillimetersF64(k_flag_tbar_width_mm) / 2.0) -
                                      up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{base_mm, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

/// \brief The pose of the flag `holder` carries at aim `aim_dir`: `pole_top = eyePoint(holder) +
///   forward * k_flag_held_forward_mm + right * k_flag_held_right_mm + up * k_flag_held_up_mm` in
///   the aim frame, pole straight down from there, `tbar_axis` = the aim frame's horizontal
///   `right` (so the patch plane faces the camera in first person, top-right of the view, clear
///   of the crosshair). The three offsets are ABSOLUTE (not suit-scaled): the same distances for
///   every suit, so the patch's on-screen size and framing never change with the holder's suit --
///   see `k_flag_held_forward_mm`'s own doc for why.
/// \pre `aim_dir` is a unit vector.
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, Vec3<double> const& aim_dir) {
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    Vec3<Length> const eye = eyePoint(holder);
    Vec3<Length> const anchor = eye + basis.forward * k_flag_held_forward_mm +
                                basis.right * k_flag_held_right_mm + basis.up * k_flag_held_up_mm;
    Vec3<double> const pole_top{anchor.x.numerical_value_in(mm), anchor.y.numerical_value_in(mm),
                                anchor.z.numerical_value_in(mm)};
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis = basis.right;
    Vec3<double> const pole_bottom = pole_top - up * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const patch_center = pole_top +
                                      tbar_axis * (toMillimetersF64(k_flag_tbar_width_mm) / 2.0) -
                                      up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{pole_bottom, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

}  // namespace unbound
