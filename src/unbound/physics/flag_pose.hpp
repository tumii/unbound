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

/// \brief The pose of a flag standing (or lying settled) at pole base `base_mm`: pole up from
///   `base_mm`, `tbar_axis = (1, 0, 0)`. Pure.
[[nodiscard]] inline FlagPose flagPoseAt(Vec3<double> const& base_mm) {
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis{1.0, 0.0, 0.0};
    Vec3<double> const pole_top = base_mm + up * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const patch_center = pole_top - up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{base_mm, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

/// \brief The pose of the flag `holder` carries at aim `aim_dir`, slung over the RIGHT shoulder and
///   held by the arm (developer finding 2026-09-13): `pole_bottom = eyePoint(holder) -
///   suitOffsetScale(holder.suit_type) * (forward * k_flag_held_anchor_behind_mm - right *
///   k_flag_held_anchor_right_mm + up * k_flag_held_anchor_down_mm)` in the aim frame (the
///   shoulder/back mount, suit-scaled since it is attached to the body -- see
///   `k_flag_held_anchor_behind_mm`'s own doc), `pole_top = pole_bottom + k_flag_pole_height_mm *
///   normalize(forward * k_flag_held_lean_forward_weight + right * k_flag_held_lean_right_weight +
///   up * k_flag_held_lean_up_weight)` (leaning up and forward from the shoulder, NOT suit-scaled
///   -- the pole's own length and lean are the same prop on every suit), `tbar_axis` = the aim
///   frame's horizontal `right` (so the patch plane faces the camera, clear of the crosshair). See
///   `k_flag_held_lean_forward_weight`'s own doc for the projection argument that fixed these
///   numbers: the patch's near corner stays barely, but always, inside the frame's upper-right
///   quadrant at a 90 degree horizontal FOV, on every suit.
/// \pre `aim_dir` is a unit vector.
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, Vec3<double> const& aim_dir) {
    detail::AimBasis const basis = detail::aimBasis(aim_dir);
    Vec3<Length> const eye = eyePoint(holder);
    double const suit_scale = suitOffsetScale(holder.suit_type);
    Vec3<Length> const anchor = eye - suit_scale * (basis.forward * k_flag_held_anchor_behind_mm -
                                                    basis.right * k_flag_held_anchor_right_mm +
                                                    basis.up * k_flag_held_anchor_down_mm);
    Vec3<double> const pole_bottom{anchor.x.numerical_value_in(mm), anchor.y.numerical_value_in(mm),
                                   anchor.z.numerical_value_in(mm)};
    Vec3<double> const lean_dir = normalized(basis.forward * k_flag_held_lean_forward_weight +
                                             basis.right * k_flag_held_lean_right_weight +
                                             basis.up * k_flag_held_lean_up_weight);
    Vec3<double> const pole_top = pole_bottom + lean_dir * toMillimetersF64(k_flag_pole_height_mm);
    Vec3<double> const up{0.0, 0.0, 1.0};
    Vec3<double> const tbar_axis = basis.right;
    Vec3<double> const patch_center = pole_top - up * (toMillimetersF64(k_flag_patch_mm) / 2.0);
    return FlagPose{pole_bottom, pole_top, tbar_axis, patch_center, cross(up, tbar_axis)};
}

}  // namespace unbound
