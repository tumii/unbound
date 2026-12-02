/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/sidearm_hand.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "src/unbound/animation/arm_ready_pose.hpp"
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
    Vec3<double> const outward{1.0, 0.0, 0.0};
    Vec3<double> const dorsal = normalized(outward - hull.axis * dot(outward, hull.axis));
    Length const depth = (hull.elbow_outer_radius - hull.thickness) * k_sidearm_pin_depth_share;
    Vec3<Length> const line = hull.elbow + dorsal * depth;
    Vec3<Length> const chord = hand_attach - rest_attach;
    Vec3<Length> const mid = rest_attach + chord * 0.5;
    double const t = dot(mid - line, chord).numerical_value_in(mm * mm) /
                     dot(hull.axis, chord).numerical_value_in(mm);
    return forearmMountPoint(right_forearm, hull, line + hull.axis * (t * mm));
}

HandAxes sidearmLinkHandAxes(suit::SuitType suit, BoneFrame const& right_forearm) {
    ForearmHull const hull = forearmHull(suit, BodySide::k_right);
    return HandAxes{.forward = boneDirection(right_forearm, hull.axis),
                    .up = boneDirection(right_forearm, detail::levelUp(hull.axis, hull.side))};
}

Length sidearmArmourExit(suit::SuitType suit, BoneFrame const& right_forearm,
                         Vec3<Length> const& from, Vec3<double> const& dir) {
    ForearmHull const hull = forearmHull(suit, BodySide::k_right);
    Vec3<Length> const rel = from - right_forearm.origin;
    Vec3<double> const x0{dot(rel, right_forearm.right).numerical_value_in(mm),
                          dot(rel, right_forearm.forward).numerical_value_in(mm),
                          dot(rel, right_forearm.up).numerical_value_in(mm)};
    Vec3<double> const v{dot(dir, right_forearm.right), dot(dir, right_forearm.forward),
                         dot(dir, right_forearm.up)};
    double const r0 = hull.elbow_outer_radius.numerical_value_in(mm);
    double const slope =
        (hull.front_outer_radius - hull.elbow_outer_radius).numerical_value_in(mm) /
        hull.front_along.numerical_value_in(mm);
    double const t0 = dot(x0, hull.axis);
    double const tv = dot(v, hull.axis);
    Vec3<double> const p0 = x0 - hull.axis * t0;
    Vec3<double> const pv = v - hull.axis * tv;
    double const c0 = r0 + slope * t0;
    double const cv = slope * tv;
    double const a = dot(pv, pv) - cv * cv;
    double const b = 2.0 * (dot(p0, pv) - c0 * cv);
    double const c = dot(p0, p0) - c0 * c0;
    double const disc = std::sqrt(std::max(0.0, b * b - 4.0 * a * c));
    double const d = std::max((-b + disc) / (2.0 * a), (-b - disc) / (2.0 * a));
    return d * mm;
}

SidearmForkWidths sidearmForkWidths(suit::SuitType suit, BoneFrame const& right_forearm,
                                    Vec3<Length> const& pivot, Vec3<double> const& q) {
    Length const extra =
        MilliMeterF64{k_sidearm_ring_bar_radius} + MilliMeterF64{k_sidearm_fork_joint_gap};
    Length const least = MilliMeterF64{k_sidearm_fork_half_width_min};
    return SidearmForkWidths{
        .plus = std::max(sidearmArmourExit(suit, right_forearm, pivot, q) + extra, least),
        .minus = std::max(sidearmArmourExit(suit, right_forearm, pivot, q * -1.0) + extra, least)};
}

SidearmRing sidearmRing(Vec3<Length> const& pivot, Vec3<Length> const& attach,
                        Vec3<double> const& axle, SidearmForkWidths const& widths) {
    Vec3<double> const u = normalized(attach - pivot);
    Vec3<double> const q = normalized(axle - u * dot(axle, u));
    Length const h = MilliMeterF64{k_sidearm_ring_width} * 0.5;
    Length const r =
        std::max(Length{magnitude(attach - pivot) - MilliMeterF64{k_sidearm_fork_knee}}, Length{});
    Vec3<Length> const front_centre = attach - u * h;
    constexpr std::size_t k_n = k_sidearm_ring_arc_segments;
    SidearmRing ring{};
    ring.points[0] = pivot - q * widths.minus;
    ring.points[1] = pivot + q * widths.plus;
    ring.points[2] = ring.points[1] + u * r;
    for (std::size_t j = 0; j <= k_n; ++j) {
        double const a = std::numbers::pi * static_cast<double>(j) / static_cast<double>(k_n);
        ring.points[3 + j] = front_centre + (q * std::cos(a) + u * std::sin(a)) * h;
    }
    ring.points[4 + k_n] = ring.points[0] + u * r;
    return ring;
}

SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                BoneFrame const& right_forearm, HumanArmPose const& right_arm,
                                double hand_share) {
    auto const in_mm = [](Vec3<Length> const& v) {
        return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                            v.z.numerical_value_in(mm)};
    };
    WeaponBoxPose const rest = sidearmRestBox(suit, w, right_forearm);
    HandAxes const link_axes = sidearmLinkHandAxes(suit, right_forearm);
    HumanArmPose link_arm = right_arm;
    link_arm.hand_forward = link_axes.forward;
    link_arm.hand_up = link_axes.up;
    WeaponBoxPose const in_link = sidearmInHandBox(suit, w, link_arm);
    Vec3<Length> const pivot = sidearmPivot(suit, w, right_forearm);
    Vec3<double> const r0 = in_mm(sidearmAttachPoint(rest, w) - pivot);
    Vec3<double> const r1 = in_mm(sidearmAttachPoint(in_link, w) - pivot);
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
    WeaponBoxPose gun = sidearmInHandBox(suit, w, right_arm);
    if (s < 1.0) {
        double const angle = s * std::atan2(sine, dot(r0, r1));
        Vec3<double> const x = r0 * (1.0 / l0);
        Vec3<double> const turned = x * std::cos(angle) + cross(k, x) * std::sin(angle) +
                                    k * (dot(k, x) * (1.0 - std::cos(angle)));
        Vec3<Length> const attach = pivot + turned * ((((1.0 - s) * l0) + (s * l1)) * mm);
        gun = blendWeaponPose(rest, in_link, s);
        gun.half_extents = rest.half_extents;
        gun.center = gun.center + (attach - sidearmAttachPoint(gun, w));
    }
    Vec3<Length> const attach = sidearmAttachPoint(gun, w);
    Vec3<double> const u = normalized(attach - pivot);
    Vec3<double> const q = normalized(k - u * dot(k, u));
    return SidearmSnapPose{
        .gun = gun,
        .ring = sidearmRing(pivot, attach, k, sidearmForkWidths(suit, right_forearm, pivot, q)),
        .pivot = pivot};
}

double sidearmDrawHandShare(double t) {
    if (t <= k_sidearm_reach_end) return 0.0;
    if (t >= k_sidearm_swing_end) return 1.0;
    return armReadyEase((t - k_sidearm_reach_end) / (k_sidearm_swing_end - k_sidearm_reach_end));
}

double sidearmDrawArcShare(double t) {
    if (t <= k_sidearm_draw_arc_start) return 0.0;
    if (t >= k_sidearm_draw_arc_end) return 1.0;
    return armReadyEase((t - k_sidearm_draw_arc_start) /
                        (k_sidearm_draw_arc_end - k_sidearm_draw_arc_start));
}

double sidearmDrawSettleShare(double t) {
    if (t < k_sidearm_draw_arc_end) return 0.0;
    if (t >= 1.0) return 1.0;
    return armReadyEase((t - k_sidearm_draw_arc_end) / (1.0 - k_sidearm_draw_arc_end));
}

double sidearmDrawGripOpenShare(double t) {
    if (t >= 1.0) return 0.0;
    if (t < k_sidearm_reach_end) return armReadyEase(t / k_sidearm_reach_end);
    return 1.0 - sidearmDrawSettleShare(t);
}

double sidearmPutAwayStraightenShare(double t) {
    if (t <= 0.0) return 0.0;
    if (t >= k_sidearm_straighten_end) return 1.0;
    return armReadyEase(t / k_sidearm_straighten_end);
}

double sidearmPutAwayHandShare(double t) {
    if (t <= k_sidearm_open_end) return 1.0;
    if (t >= k_sidearm_arc_back_end) return 0.0;
    return 1.0 -
           armReadyEase((t - k_sidearm_open_end) / (k_sidearm_arc_back_end - k_sidearm_open_end));
}

double sidearmDrawOpenShare(double t) {
    if (t >= 1.0) return 0.0;
    if (t < k_sidearm_reach_end) return armReadyEase(t / k_sidearm_reach_end);
    if (t < k_sidearm_swing_end) return 1.0;
    return 1.0 - armReadyEase((t - k_sidearm_swing_end) / (1.0 - k_sidearm_swing_end));
}

double sidearmPutAwayOpenShare(double t, double e) {
    if (t >= e) return 0.0;
    if (t < k_sidearm_straighten_end) return 0.0;
    if (t < k_sidearm_open_end) {
        return armReadyEase((t - k_sidearm_straighten_end) /
                            (k_sidearm_open_end - k_sidearm_straighten_end));
    }
    double const close_from = e - ((e - k_sidearm_open_end) / 5.0);
    if (t < close_from) return 1.0;
    return 1.0 - armReadyEase((t - close_from) / (e - close_from));
}

namespace detail {

HandTarget sidearmLinkTarget(PlayerState const& state, SkeletonPose const& torso,
                             HandTarget const& held, Vec3<double> const& hint,
                             Vec3<double> const& side) {
    suit::SuitType const suit = state.spawn.suit_type;
    HumanArmPose const arm = solvedArmPose(state, readyArmPose(torso, BodySide::k_right), held,
                                           hint, HandHold::k_grip, side);
    HandAxes const link = sidearmLinkHandAxes(suit, forearmBone(torso, arm, BodySide::k_right));
    return handFromWrist(suit, arm.wrist, link.forward, link.up, held.grip);
}

}  // namespace detail

}  // namespace unbound
