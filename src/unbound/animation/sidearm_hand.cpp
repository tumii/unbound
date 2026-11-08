#include "src/unbound/animation/sidearm_hand.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"

namespace unbound {

WeaponBoxPose sidearmInHandBox(suit::SuitType suit, weapon::WeaponType w, HumanArmPose const& arm) {
    WeaponBoxPose box{.center = palmCenter(suit, arm),
                      .forward = arm.hand_forward,
                      .right = arm.hand_up,
                      .up = cross(arm.hand_up, arm.hand_forward),
                      .half_extents = weaponFrameVec(weaponFoldedHalfExtents(w))};
    box.center = box.center + (box.center - gripPalmPoint(box, w, suit, BodySide::k_right));
    return box;
}

Vec3<Length> sidearmAttachPoint(WeaponBoxPose const& box, weapon::WeaponType w) {
    Vec3<Length> const o =
        weaponFrameVec(weaponTriggerBox(w, weapon::WeaponCategoryType::k_side_arm)->offset);
    Length const up = o.y - MilliMeterF64{k_weapon_trigger_half_extents.up};
    Length const forward = o.z - MilliMeterF64{k_weapon_trigger_half_extents.forward};
    return box.center + box.right * o.x + box.up * up + box.forward * forward;
}

Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                          BoneFrame const& right_forearm) {
    ForearmHull const hull = forearmHull(suit, BodySide::k_right);
    BoneFrame const rest_bone{.origin = hull.elbow,
                              .right = Vec3<double>{1.0, 0.0, 0.0},
                              .forward = Vec3<double>{0.0, 1.0, 0.0},
                              .up = Vec3<double>{0.0, 0.0, 1.0}};
    auto const& joint = suitSkeleton(suit).joint;
    auto const body_point = [](FrameOffsetMm offset) {
        return Vec3<Length>{offset.right, offset.forward, offset.up};
    };
    HumanArmPose const reference{
        .shoulder = body_point(joint[toUnderlying(Bone::k_right_upper_arm)]),
        .elbow = hull.elbow,
        .wrist = body_point(joint[toUnderlying(Bone::k_right_hand)]),
        .hand_forward = hull.axis,
        .hand_up = detail::levelUp(hull.axis, hull.side)};
    Vec3<Length> const rest_attach = sidearmAttachPoint(sidearmRestBox(suit, w, rest_bone), w);
    Vec3<Length> const hand_attach = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w);
    Vec3<Length> const front = forearmRidgePoint(hull, hull.front_along);
    Vec3<double> const along = forearmRidgeDirection(hull);
    Vec3<Length> const chord = hand_attach - rest_attach;
    Vec3<Length> const mid = rest_attach + chord * 0.5;
    double const t = dot(mid - front, chord).numerical_value_in(mm * mm) /
                     dot(along, chord).numerical_value_in(mm);
    return forearmMountPoint(right_forearm, hull, front + along * (t * mm));
}

SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                BoneFrame const& right_forearm, HumanArmPose const& right_arm,
                                double hand_share) {
    auto const in_mm = [](Vec3<Length> const& v) {
        return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                            v.z.numerical_value_in(mm)};
    };
    WeaponBoxPose const rest = sidearmRestBox(suit, w, right_forearm);
    WeaponBoxPose const in_hand = sidearmInHandBox(suit, w, right_arm);
    Vec3<Length> const pivot = sidearmPivot(suit, w, right_forearm);
    Vec3<double> const r0 = in_mm(sidearmAttachPoint(rest, w) - pivot);
    Vec3<double> const r1 = in_mm(sidearmAttachPoint(in_hand, w) - pivot);
    double const s = std::clamp(hand_share, 0.0, 1.0);
    double const l0 = magnitude(r0);
    double const l1 = magnitude(r1);
    Vec3<double> const normal = cross(r0, r1);
    double const sine = magnitude(normal);
    Vec3<double> k = normal * (1.0 / sine);
    if (sine < 1e-9 * l0 * l1) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        Vec3<double> fallback = cross(r0, boneDirection(right_forearm, forearmRidgeNormal(hull)));
        if (magnitude(fallback) < 1e-9 * l0) {
            fallback = cross(r0, boneDirection(right_forearm, forearmRidgeDirection(hull)));
        }
        k = normalized(fallback);
    }
    double const angle = s * std::atan2(sine, dot(r0, r1));
    Vec3<double> const x = r0 * (1.0 / l0);
    Vec3<double> const turned = x * std::cos(angle) + cross(k, x) * std::sin(angle) +
                                k * (dot(k, x) * (1.0 - std::cos(angle)));
    Vec3<Length> const attach = pivot + turned * ((((1.0 - s) * l0) + (s * l1)) * mm);
    WeaponBoxPose gun = blendWeaponPose(rest, in_hand, s);
    gun.half_extents = rest.half_extents;
    gun.center = gun.center + (attach - sidearmAttachPoint(gun, w));
    Vec3<double> const strap_forward = normalized(attach - pivot);
    Vec3<double> const strap_up = normalized(k - strap_forward * dot(k, strap_forward));
    WeaponBoxPose const strap{
        .center = pivot + (attach - pivot) * 0.5,
        .forward = strap_forward,
        .right = cross(strap_forward, strap_up),
        .up = strap_up,
        .half_extents = Vec3<Length>{MilliMeterF64{k_sidearm_strap_section.width} * 0.5,
                                     MilliMeterF64{k_sidearm_strap_section.thickness} * 0.5,
                                     magnitude(attach - pivot) * 0.5}};
    return SidearmSnapPose{.gun = gun, .strap = strap, .pivot = pivot};
}

double sidearmDrawHandShare(double t) {
    if (t <= k_sidearm_reach_end) return 0.0;
    if (t >= k_sidearm_swing_end) return 1.0;
    return armReadyEase((t - k_sidearm_reach_end) / (k_sidearm_swing_end - k_sidearm_reach_end));
}

double sidearmPutAwayHandShare(double t) {
    if (t <= k_sidearm_open_end) return 1.0;
    if (t >= k_sidearm_swing_back_end) return 0.0;
    return 1.0 -
           armReadyEase((t - k_sidearm_open_end) / (k_sidearm_swing_back_end - k_sidearm_open_end));
}

double sidearmDrawOpenShare(double t) {
    if (t >= 1.0) return 0.0;
    if (t < k_sidearm_reach_end) return armReadyEase(t / k_sidearm_reach_end);
    if (t < k_sidearm_swing_end) return 1.0;
    return 1.0 - armReadyEase((t - k_sidearm_swing_end) / (1.0 - k_sidearm_swing_end));
}

double sidearmPutAwayOpenShare(double t, double e) {
    if (t >= e) return 0.0;
    if (t < k_sidearm_open_end) return armReadyEase(t / k_sidearm_open_end);
    double const close_from = e - ((e - k_sidearm_open_end) / 5.0);
    if (t < close_from) return 1.0;
    return 1.0 - armReadyEase((t - close_from) / (e - close_from));
}

}  // namespace unbound
