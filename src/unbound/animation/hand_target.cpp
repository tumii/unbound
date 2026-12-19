/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/hand_target.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

namespace unbound {

namespace {

/// \brief `v` rotated by `angle` radians about the unit `axis` (Rodrigues, right-hand rule).
Vec3<double> rotatedAbout(Vec3<double> const& v, Vec3<double> const& axis, double angle) {
    double const c = std::cos(angle);
    return v * c + cross(axis, v) * std::sin(angle) + axis * (dot(axis, v) * (1.0 - c));
}

}  // namespace

namespace detail {

Length fingerForwardReach(DigitGeometry const& finger, DigitCurl curl) {
    double const k = finger.knuckle.forward.numerical_value_in(mm);
    double const l1 = finger.proximal_length.numerical_value_in(mm);
    double const l2 = finger.distal_length.numerical_value_in(mm);
    double const t = finger.half_thickness.numerical_value_in(mm);
    double const bent = curl.proximal + curl.distal;
    double const knuckle_to_joint = l1 * std::cos(curl.proximal);
    double const proximal = k + knuckle_to_joint + (t * std::sin(curl.proximal));
    double const distal =
        k + knuckle_to_joint + std::max(0.0, l2 * std::cos(bent)) + (t * std::abs(std::sin(bent)));
    return std::max(proximal, distal) * mm;
}

Length handForwardReach(suit::SuitType suit, HandGrip grip) {
    HandGeometry const& g = suitHand(suit);
    Length reach = MilliMeterF64{
        std::max(g.palm_half.forward, g.digits[toUnderlying(Digit::k_thumb)].half_width)};
    for (Digit const digit : {Digit::k_index, Digit::k_mitt}) {
        reach = std::max(reach,
                         fingerForwardReach(g.digits[toUnderlying(digit)], digitCurl(grip, digit)));
    }
    return reach;
}

}  // namespace detail

Vec3<Length> palmCenter(suit::SuitType suit, HumanArmPose const& arm) {
    return arm.wrist + arm.hand_forward * MilliMeterF64{suitHand(suit).wrist_to_palm};
}

BoneFrame forearmBone(SkeletonPose const& torso, HumanArmPose const& arm, BodySide side) {
    bool const left = side == BodySide::k_left;
    BoneFrame const& upper_arm =
        torso.bones[toUnderlying(left ? Bone::k_left_upper_arm : Bone::k_right_upper_arm)];
    BoneFrame const& forearm =
        torso.bones[toUnderlying(left ? Bone::k_left_forearm : Bone::k_right_forearm)];
    BoneFrame const& hand =
        torso.bones[toUnderlying(left ? Bone::k_left_hand : Bone::k_right_hand)];
    return detail::limbFrames(upper_arm, {upper_arm.origin, forearm.origin, hand.origin},
                              {arm.shoulder, arm.elbow, arm.wrist})
        .second;
}

namespace detail {

Vec3<double> levelUp(Vec3<double> const& forward, Vec3<double> const& side,
                     Vec3<double> const& up) {
    Vec3<double> const across = up - forward * dot(up, forward);
    if (magnitude(across) >= 1e-6) return normalized(across);
    return normalized(side - forward * dot(side, forward));
}

Length wristToPalm(suit::SuitType suit) { return MilliMeterF64{suitHand(suit).wrist_to_palm}; }

HandTarget handFromWrist(suit::SuitType suit, Vec3<Length> const& wrist,
                         Vec3<double> const& forward, Vec3<double> const& up, HandGrip grip) {
    return HandTarget{
        .palm = wrist + forward * wristToPalm(suit), .forward = forward, .up = up, .grip = grip};
}

HandTarget blendedHand(HandTarget const& a, HandTarget const& b, double s,
                       Vec3<double> const& side) {
    Vec3<double> const mixed_forward = a.forward + (b.forward - a.forward) * s;
    Vec3<double> const forward =
        magnitude(mixed_forward) < 1e-6 ? a.forward : normalized(mixed_forward);
    Vec3<double> const mixed_up = a.up + (b.up - a.up) * s;
    Vec3<double> const across = mixed_up - forward * dot(mixed_up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    return HandTarget{.palm = a.palm + (b.palm - a.palm) * s,
                      .forward = forward,
                      .up = up,
                      .grip = s >= 0.5 ? b.grip : a.grip};
}

HandTarget slerpedHand(HandTarget const& a, HandTarget const& b, double s,
                       Vec3<double> const& side) {
    Vec3<double> const forward = slerpUnit(a.forward, b.forward, s, side);
    Vec3<double> const turned_up = slerpUnit(a.up, b.up, s, side);
    Vec3<double> const across = turned_up - forward * dot(turned_up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    return HandTarget{.palm = a.palm + (b.palm - a.palm) * s,
                      .forward = forward,
                      .up = up,
                      .grip = s >= 0.5 ? b.grip : a.grip};
}

HandTarget turnedHand(HandTarget const& a, HandTarget const& b, double s, Vec3<double> const& side,
                      Vec3<double> const& outward) {
    if (s <= 0.0) return a;
    if (s >= 1.0) return b;
    double const swing = std::acos(std::clamp(dot(a.forward, b.forward), -1.0, 1.0));
    Vec3<double> const normal = cross(a.forward, b.forward);
    Vec3<double> const axis = magnitude(normal) < 1e-9
                                  ? normalized(side - a.forward * dot(side, a.forward))
                                  : normalized(normal);
    Vec3<double> const carried_end = rotatedAbout(a.up, axis, swing);
    double roll = std::atan2(dot(cross(carried_end, b.up), b.forward), dot(carried_end, b.up));
    if (std::abs(roll) > k_hand_turn_long_way &&
        dot(rotatedAbout(carried_end, b.forward, roll / 2.0), outward) < 0.0) {
        roll -= std::copysign(2.0 * std::numbers::pi, roll);
    }
    Vec3<double> const forward = rotatedAbout(a.forward, axis, s * swing);
    Vec3<double> const carried = rotatedAbout(a.up, axis, s * swing);
    return HandTarget{.palm = a.palm + (b.palm - a.palm) * s,
                      .forward = forward,
                      .up = rotatedAbout(carried, forward, s * roll),
                      .grip = s >= 0.5 ? b.grip : a.grip};
}

HumanArmPose readyArmPose(SkeletonPose const& torso, BodySide side) {
    bool const left = side == BodySide::k_left;
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const shoulder =
        torso.bones[toUnderlying(left ? Bone::k_left_upper_arm : Bone::k_right_upper_arm)].origin;
    Vec3<Length> const elbow =
        torso.bones[toUnderlying(left ? Bone::k_left_forearm : Bone::k_right_forearm)].origin;
    Vec3<Length> const wrist =
        torso.bones[toUnderlying(left ? Bone::k_left_hand : Bone::k_right_hand)].origin;
    Vec3<double> const forward = normalized(wrist - elbow);
    return HumanArmPose{.shoulder = shoulder,
                        .elbow = elbow,
                        .wrist = wrist,
                        .hand_forward = forward,
                        .hand_up = levelUp(forward, chest.right, chest.up),
                        .hold = HandHold::k_ready,
                        .grip = HandGrip::k_relaxed};
}

HandTarget readyHand(suit::SuitType suit, HumanArmPose const& ready) {
    return handFromWrist(suit, ready.wrist, ready.hand_forward, ready.hand_up, ready.grip);
}

Vec3<double> innerReachForward(Vec3<Length> const& shoulder, Vec3<Length> const& palm,
                               Vec3<double> const& forward, Length to_palm, Length inner_reach) {
    Vec3<Length> const v = palm - shoulder;
    if (magnitude(v - forward * to_palm) >= inner_reach) return forward;
    double const v_mm = magnitude(v).numerical_value_in(mm);
    if (v_mm < 1e-9) return forward;
    Vec3<double> const along = normalized(v);
    Vec3<double> const across = forward - along * dot(forward, along);
    if (magnitude(across) < 1e-9) return forward;
    double const o = to_palm.numerical_value_in(mm);
    double const r = inner_reach.numerical_value_in(mm);
    double const c = std::clamp(((v_mm * v_mm) + (o * o) - (r * r)) / (2.0 * o * v_mm), -1.0, 1.0);
    return along * c + normalized(across) * std::sqrt(1.0 - (c * c));
}

HumanArmPose solvedArmPose(PlayerState const& state, HumanArmPose const& ready,
                           HandTarget const& target, Vec3<double> const& hint, HandHold hold,
                           Vec3<double> const& side) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    Length const upper = MilliMeterF64{p.upper_arm_length};
    Length const lower = MilliMeterF64{p.forearm_length};
    Length const to_palm = wristToPalm(state.spawn.suit_type);
    Vec3<double> const forward =
        innerReachForward(ready.shoulder, target.palm, target.forward, to_palm,
                          upper > lower ? upper - lower : lower - upper);
    Vec3<double> const across = target.up - forward * dot(target.up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    TwoBonePosture const posture =
        solveTwoBone(ready.shoulder, target.palm - forward * to_palm, upper, lower, hint);
    return HumanArmPose{.shoulder = posture.root,
                        .elbow = posture.joint,
                        .wrist = posture.effector,
                        .hand_forward = forward,
                        .hand_up = up,
                        .hold = hold,
                        .grip = target.grip};
}

Vec3<Length> clampedToReach(Vec3<Length> const& shoulder, Vec3<Length> const& target,
                            Length reach) {
    Vec3<Length> const offset = target - shoulder;
    Length const distance = magnitude(offset);
    if (distance <= reach) return target;
    return shoulder + offset * (reach.numerical_value_in(mm) / distance.numerical_value_in(mm));
}

Vec3<double> readyElbowHint(HumanArmPose const& ready, Vec3<double> const& fallback) {
    Vec3<Length> const bend = ready.elbow - (ready.shoulder + ready.wrist) * 0.5;
    if (magnitude(bend) < 1e-9 * mm) return fallback;
    return normalized(bend);
}

Vec3<double> defaultElbowHint(BoneFrame const& chest, BodySide side) {
    double const s = side == BodySide::k_right ? 1.0 : -1.0;
    return normalized(chest.right * s - chest.up);
}

Vec3<double> keyElbowHint(BoneFrame const& chest) { return chest.forward * -1.0; }

Vec3<double> liftElbowHint(BoneFrame const& chest) { return chest.right; }

Vec3<double> supportElbowHint(BoneFrame const& chest) {
    double const d = k_support_elbow_down_deg * std::numbers::pi / 180.0;
    double const f = k_support_elbow_forward_deg * std::numbers::pi / 180.0;
    return chest.right * (-std::cos(d) * std::cos(f)) - chest.up * std::sin(d) +
           chest.forward * (std::cos(d) * std::sin(f));
}

Vec3<double> blendedHint(Vec3<double> const& from, Vec3<double> const& to, double s) {
    double const c = std::clamp(s, 0.0, 1.0);
    if (c <= 0.0) return from;
    if (c >= 1.0) return to;
    Vec3<double> const mix = from * (1.0 - c) + to * c;
    return magnitude(mix) < 1e-9 ? to : normalized(mix);
}

HandTarget gripTarget(WeaponBoxPose const& box, weapon::WeaponType type, suit::SuitType suit,
                      BodySide side) {
    bool const left_side = side == BodySide::k_left;
    return HandTarget{.palm = gripPalmPoint(box, type, suit, side),
                      .forward = box.forward,
                      .up = left_side ? -box.right : box.right,
                      .grip = left_side ? HandGrip::k_fist : HandGrip::k_trigger};
}

HandTarget frontAttachTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                             suit::SuitType suit) {
    return HandTarget{.palm = tubeAttachPoint(box, type, TubeSide::k_left) +
                              box.up * MilliMeterF64{suitHand(suit).palm_half.up},
                      .forward = box.forward * -1.0,
                      .up = box.up,
                      .grip = HandGrip::k_fist};
}

}  // namespace detail

}  // namespace unbound
