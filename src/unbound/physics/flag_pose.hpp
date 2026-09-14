#pragma once

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/arm_pose.hpp"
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

/// \brief The pose of the flag `holder` carries: the pole's foot is the throwing arm's hand
///   (`armPose(holder, aim_dir).hand`, `physics/arm_pose.hpp` -- so the pole starts where the
///   drawn arm ends, through idle, windup, throw and return), pulled straight back against the
///   holder's horizontal heading by `k_flag_charge_pullback_mm * progress` while
///   `armMotion(holder).phase == ArmPhase::k_windup` (`progress` its own 0..1 windup progress; 0
///   in every other phase); the pole leans from there along `normalize(forward *
///   k_flag_held_lean_forward_weight + right * k_flag_held_lean_right_weight + up *
///   k_flag_held_lean_up_weight)` in the YAW-ONLY frame (`detail::aimBasis(aimDirFromYawPitch(
///   yawFromQuantum(holder.view_yaw), 0))`) -- the lean never follows view pitch, so looking
///   down-left takes the patch out of the first-person frame and looking up-right brings more of
///   it in (draft ctf-stuff: "decouple from view port"); `tbar_axis` is that yaw-only frame's
///   `right`, `patch_center` hangs `k_flag_patch_mm / 2` below `pole_top`, `patch_normal =
///   cross(up, tbar_axis)`.
/// \pre `aim_dir` is a unit vector (`armPose`'s own precondition).
/// \detail Pure. `|pole_top - pole_bottom| == k_flag_pole_height_mm` always. With
///   `arm_charge_ns == 0` and `arm_cooldown_remaining == 0` the foot is the idle hand exactly.
[[nodiscard]] inline FlagPose heldFlagPose(PlayerState const& holder, Vec3<double> const& aim_dir) {
    Vec3<Length> const hand = armPose(holder, aim_dir).hand;
    Vec3<double> const yaw_forward = aimDirFromYawPitch(yawFromQuantum(holder.view_yaw), 0.0);
    detail::AimBasis const basis = detail::aimBasis(yaw_forward);
    ArmMotion const motion = armMotion(holder);
    double const pullback = motion.phase == ArmPhase::k_windup ? motion.progress : 0.0;
    Vec3<Length> const pole_bottom_len =
        hand - basis.forward * (k_flag_charge_pullback_mm * pullback);
    Vec3<double> const pole_bottom{pole_bottom_len.x.numerical_value_in(mm),
                                   pole_bottom_len.y.numerical_value_in(mm),
                                   pole_bottom_len.z.numerical_value_in(mm)};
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
