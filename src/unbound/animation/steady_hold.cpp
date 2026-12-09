/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/steady_hold.hpp"

#include <algorithm>
#include <cmath>

namespace unbound {

double steadyViewPitchDeg(PlayerState const& state) {
    return pitchFromQuantum(state.live.look.view_pitch) * (180.0 / std::numbers::pi);
}

std::optional<Vec3<Length>> leftSteadyPoint(WeaponBoxPose const& box,
                                            Vec3<Length> const& left_shoulder, Length max_reach) {
    Vec3<Length> const edge_center =
        box.center - box.right * box.half_extents.x - box.up * box.half_extents.y;
    Vec3<Length> const along = box.forward * (box.half_extents.z * (2.0 / 3.0));
    Vec3<Length> const rear = edge_center - along;
    Vec3<Length> const front = edge_center + along;
    double const reach_mm = max_reach.numerical_value_in(mm);
    double const front_distance_mm = magnitude(front - left_shoulder).numerical_value_in(mm);
    if (front_distance_mm <= reach_mm) return front;
    Vec3<Length> const segment = front - rear;
    Vec3<Length> const from_shoulder = rear - left_shoulder;
    double const a = dot(segment, segment).numerical_value_in(mm * mm);
    if (a <= 0.0) return std::nullopt;
    double const b = dot(segment, from_shoulder).numerical_value_in(mm * mm);
    double const c =
        dot(from_shoulder, from_shoulder).numerical_value_in(mm * mm) - reach_mm * reach_mm;
    double const discriminant = b * b - a * c;
    if (discriminant < 0.0) return std::nullopt;
    double const far_root = (-b + std::sqrt(discriminant)) / a;
    double const near_root = (-b - std::sqrt(discriminant)) / a;
    double const end_tolerance = k_steady_end_tolerance.numerical_value_in(mm) / std::sqrt(a);
    if (far_root < -end_tolerance || near_root > 1.0 + end_tolerance) return std::nullopt;
    return rear + segment * std::clamp(far_root, 0.0, 1.0);
}

namespace detail {

Length steadyWristDepth(suit::SuitType suit) {
    Length const palm = MilliMeterF64{suitHand(suit).palm_half.up};
    Length const wrist_end = MilliMeterF64{suitGeometry(suit).body_proportions.forearm_radius.end} +
                             k_steady_wrist_clearance;
    return std::max(palm, wrist_end);
}

double steadyTilt(suit::SuitType suit) {
    double const x =
        (wristToPalm(suit) + handForwardReach(suit, HandGrip::k_cradle)).numerical_value_in(mm);
    double const c = static_cast<double>(suitHand(suit).palm_half.up.numerical_value_in(mm));
    double const d = steadyWristDepth(suit).numerical_value_in(mm);
    double const turn =
        std::asin(std::min(1.0, d / std::sqrt((x * x) + (c * c)))) - std::atan2(c, x);
    return std::max(0.0, turn);
}

WeaponBoxPose steadyBox(suit::SuitType suit, WeaponBoxPose const& grip_box,
                        weapon::WeaponType weapon, weapon::WeaponCategoryType carrier) {
    HandGeometry const& hand = suitHand(suit);
    Length const to_palm = MilliMeterF64{hand.wrist_to_palm};
    WeaponBoxPose steady_box = grip_box;
    Length const half_length = grip_box.half_extents.z;
    Length const edge_front = half_length * (2.0 / 3.0);
    Length const before_muzzle =
        std::min(edge_front, half_length - handForwardReach(suit, HandGrip::k_cradle));
    Length const after_right_hand =
        MilliMeterF64{weaponTriggerBox(weapon, carrier)->offset.forward} +
        handForwardReach(suit, HandGrip::k_trigger) + MilliMeterF64{hand.palm_half.forward};
    Length const palm_ahead = std::max(before_muzzle, after_right_hand);
    Length const inward = MilliMeterF64{hand.palm_half.right -
                                        hand.digits[toUnderlying(Digit::k_thumb)].half_thickness};
    steady_box.center = grip_box.center - grip_box.up * steadyWristDepth(suit) -
                        grip_box.forward * (to_palm + edge_front - palm_ahead) +
                        grip_box.right * inward;
    return steady_box;
}

Length steadySegmentDistance(WeaponBoxPose const& steady_box, Vec3<Length> const& point) {
    Vec3<Length> const edge_center = steady_box.center -
                                     steady_box.right * steady_box.half_extents.x -
                                     steady_box.up * steady_box.half_extents.y;
    Vec3<Length> const along = steady_box.forward * (steady_box.half_extents.z * (2.0 / 3.0));
    Vec3<Length> const rear = edge_center - along;
    Vec3<Length> const segment = along * 2.0;
    double const length_squared = dot(segment, segment).numerical_value_in(mm * mm);
    double const t =
        length_squared <= 0.0
            ? 0.0
            : std::clamp(dot(point - rear, segment).numerical_value_in(mm * mm) / length_squared,
                         0.0, 1.0);
    return magnitude(rear + segment * t - point);
}

}  // namespace detail

MilliMeterF64 steadyMargin(suit::SuitType suit, WeaponBoxPose const& held,
                           weapon::WeaponType weapon, weapon::WeaponCategoryType carrier,
                           Vec3<Length> const& left_shoulder) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    WeaponBoxPose grip_box = held;
    grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(weapon));
    return (reach * k_steady_reach_fraction) -
           detail::steadySegmentDistance(detail::steadyBox(suit, grip_box, weapon, carrier),
                                         left_shoulder);
}

detail::HandTarget supportHandTarget(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                     weapon::WeaponType weapon) {
    double const phi = k_support_tilt_deg * (std::numbers::pi / 180.0);
    Vec3<double> const forward = grip_box.forward * std::cos(phi) + grip_box.up * std::sin(phi);
    Vec3<double> const up = -grip_box.right;
    Length const finger =
        MilliMeterF64{suitHand(suit).digits[toUnderlying(Digit::k_index)].half_thickness};
    Vec3<Length> const palm = gripPalmPoint(grip_box, weapon, suit, BodySide::k_left) -
                              grip_box.right * ((2.0 * finger) + k_support_hand_gap);
    return detail::handFromWrist(suit, palm - forward * detail::wristToPalm(suit), forward, up,
                                 HandGrip::k_fist);
}

MilliMeterF64 supportMargin(suit::SuitType suit, WeaponBoxPose const& grip_box,
                            weapon::WeaponType weapon, Vec3<Length> const& left_shoulder) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    detail::HandTarget const target = supportHandTarget(suit, grip_box, weapon);
    Vec3<Length> const wrist = target.palm - target.forward * detail::wristToPalm(suit);
    return MilliMeterF64{reach * k_steady_reach_fraction - magnitude(wrist - left_shoulder)};
}

}  // namespace unbound
