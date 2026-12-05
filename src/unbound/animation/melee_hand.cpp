/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/melee_hand.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "unbound/common/weapon/melee_table.hpp"

namespace unbound {

namespace detail {

Vec3<double> meleeHandDirection(PlayerState const& state, double arc_progress) {
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * arc_progress;
    return meleeSwingDirection(yawFromQuantum(state.live.melee.swing_yaw),
                               pitchFromQuantum(state.live.melee.swing_pitch), sweep);
}

}  // namespace detail

Vec3<Length> meleeHandPoint(PlayerState const& state, double arc_progress,
                            BodyMotion const& motion) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    double const swing_yaw = yawFromQuantum(state.live.melee.swing_yaw);
    SkeletonPose const torso = torsoSkeletonPose(state, aimDirFromYawPitch(swing_yaw, 0.0), motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    HumanArmPose const ready = detail::readyArmPose(torso, BodySide::k_left);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const target =
        pivot + detail::meleeHandDirection(state, arc_progress) * MilliMeterF64{p.forearm_length};
    TwoBonePosture const posture =
        solveTwoBone(ready.shoulder, target, MilliMeterF64{p.upper_arm_length},
                     MilliMeterF64{p.forearm_length}, -chest.right - chest.up);
    return posture.effector;
}

WeaponBoxPose meleeGripInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                 HumanArmPose const& left_arm) {
    Vec3<double> const f = left_arm.hand_forward;
    Vec3<double> const u = left_arm.hand_up;
    Vec3<Length> const half = weaponFrameVec(weaponFoldedHalfExtents(w));
    Vec3<double> const forward = cross(f, u);
    Vec3<double> const up = f * -1.0;
    return WeaponBoxPose{.center = palmCenter(suit, left_arm) -
                                   u * (MilliMeterF64{suitHand(suit).palm_half.up} + half.x),
                         .forward = forward,
                         .right = cross(forward, up),
                         .up = up,
                         .half_extents = half};
}

double meleeStowGripShare(double p) {
    if (p <= k_melee_stow_open_end) return 1.0;
    if (p >= k_melee_stow_slide_end) return 0.0;
    return 1.0 - armReadyEase((p - k_melee_stow_open_end) /
                              (k_melee_stow_slide_end - k_melee_stow_open_end));
}

double meleeStowOpenShare(double p) {
    if (p < k_melee_stow_return_end || p >= 1.0) return 0.0;
    if (p < k_melee_stow_open_end) {
        return armReadyEase((p - k_melee_stow_return_end) /
                            (k_melee_stow_open_end - k_melee_stow_return_end));
    }
    if (p < k_melee_stow_slide_end) return 1.0;
    return 1.0 - armReadyEase((p - k_melee_stow_slide_end) / (1.0 - k_melee_stow_slide_end));
}

}  // namespace unbound
