/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// What a robotic arm ends in, as integer data derived from the arm's segment radius:
// a three-digit hand (two fingers and an opposing thumb) on the utility arm and the heavy's
// large arm. The per-suit lookups are `utilityGripper` and `largeCarrierGripper`
// (suit_geometry.hpp); the posed boxes are animation/gripper_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief What a robotic arm ends in: `k_hand` a hub with two fingers and an opposing thumb, two
///   segments each.
enum class GripperKind : U8 { k_hand };

/// \brief Most digits a gripper has.
inline constexpr std::size_t k_gripper_digit_max = 3;

/// \brief A gripper in its own frame (origin at the hub centre, `forward` out of the arm, `up`,
///   `right = cross(forward, up)`). The first `digit_count` entries of `knuckle` are the digits'
///   hinge centres on the hub, the others zero; a digit with `knuckle.up > 0` closes toward `-up`,
///   one with `knuckle.up <= 0` toward `+up`. Every digit has `segment_count` segments of
///   `segment_length`, `half_width` along `right`, `half_thickness` across. `grasp_offset` is the
///   distance from the hub centre forward to the point the gripper holds.
/// \todo ISSUE 26-09-30-01 Fix gripper, hand and held-item art
struct GripperGeometry {
    GripperKind kind;
    MilliMeterI32 hub_radius;
    MilliMeterI32 grasp_offset;
    U8 digit_count;
    U8 segment_count;
    std::array<FrameOffsetMm, k_gripper_digit_max> knuckle;
    MilliMeterI32 segment_length;
    MilliMeterI32 half_width;
    MilliMeterI32 half_thickness;
    constexpr bool operator==(GripperGeometry const&) const = default;
};

/// \brief The three-digit gripper of an arm drawn with `segment_radius` (`r`): `kind = k_hand`,
///   `hub_radius = r * 6 / 5`; 3 digits of 2 segments; `segment_length = r * 3 / 2`; `half_width
///   = r * 2 / 5`; `half_thickness = r * 3 / 10`; knuckles `(-(half_width * 6 / 5), 0, hub_radius
///   * 4 / 5)`, `(half_width * 6 / 5, 0, hub_radius * 4 / 5)` (the fingers) and `(0, 0,
///   -(hub_radius * 4 / 5))` (the thumb); `grasp_offset = hub_radius + segment_length / 2`.
///   Integer arithmetic, each quotient truncated in the order written.
///   Consequences: every knuckle lies within the hub (`|right| <= hub_radius` and `|up| <=
///   hub_radius`); for `r >= 5` mm the hub is wider than the arm (`hub_radius > r`); a knuckle's
///   `up` is 0 only for `r < 2` mm (`hub_radius * 4 / 5` truncates to 0), so every digit closes
///   toward `+up` there, otherwise the fingers' `up` is positive and the thumb's negative.
/// \pre `segment_radius > 0`.
[[nodiscard]] constexpr GripperGeometry handGripper(MilliMeterI32 segment_radius) {
    MilliMeterI32 const hub = segment_radius * 6 / 5;
    MilliMeterI32 const length = segment_radius * 3 / 2;
    MilliMeterI32 const half_width = segment_radius * 2 / 5;
    MilliMeterI32 const knuckle_right = half_width * 6 / 5;
    MilliMeterI32 const knuckle_up = hub * 4 / 5;
    return GripperGeometry{
        .kind = GripperKind::k_hand,
        .hub_radius = hub,
        .grasp_offset = hub + length / 2,
        .digit_count = 3,
        .segment_count = 2,
        .knuckle = {{{.right = -knuckle_right, .forward = 0 * mm, .up = knuckle_up},
                     {.right = knuckle_right, .forward = 0 * mm, .up = knuckle_up},
                     {.right = 0 * mm, .forward = 0 * mm, .up = -knuckle_up}}},
        .segment_length = length,
        .half_width = half_width,
        .half_thickness = segment_radius * 3 / 10};
}

}  // namespace modelling
}  // namespace unbound
