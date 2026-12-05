/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"

// A suit's human hand as integer data: a palm box in front of the wrist joint and three digit
// groups (the thumb, the index finger, the other three fingers as one block), two segments each,
// derived from the body proportions. The per-suit table is `SuitGeometry::hand`
// (suit_geometry.hpp); the posed boxes are animation/hand_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief The digit groups of a hand: the thumb, the index finger, and the other three fingers as
///   one block.
enum class Digit : U8 { k_thumb, k_index, k_mitt, k_count };

/// \brief One digit of the right hand, in the hand frame (origin at the palm centre, `forward`
///   from the wrist toward the knuckles, `up` out of the back of the hand, `right = cross(forward,
///   up)`): `knuckle` is the centre of its hinge on the palm; two segments of `proximal_length` and
///   `distal_length`; `half_width` along its hinge axis; `half_thickness` across.
struct DigitGeometry {
    FrameOffsetMm knuckle;
    MilliMeterI32 proximal_length;
    MilliMeterI32 distal_length;
    MilliMeterI32 half_width;
    MilliMeterI32 half_thickness;
    constexpr bool operator==(DigitGeometry const&) const = default;
};

/// \brief A suit's right hand; the left hand is its mirror (`mirroredAcrossRight` of every
///   knuckle). `wrist_to_palm` is the distance from the wrist joint to the palm centre along the
///   hand's `forward`. `palm_half` is the palm box's half extents `(right, forward, up)`. `digits`
///   is indexed by `Digit`. `grip_span` is how far a closed hand reaches from the palm centre
///   toward its thumb side.
/// \todo ISSUE 26-09-30-01 Fix gripper, hand and held-item art
struct HandGeometry {
    MilliMeterI32 wrist_to_palm;
    FrameOffsetMm palm_half;
    std::array<DigitGeometry, 3> digits;
    MilliMeterI32 grip_span;
    constexpr bool operator==(HandGeometry const&) const = default;
};

/// \brief The hand of proportions `p`. Pure, constexpr, integer arithmetic (`/` truncates).
/// \detail With `Lh = forearm_length * 18 / 25` (the hand's length, palm plus fingers), `a = Lh *
///   11 / 50`, `b = Lh / 4`, `c = Lh / 12`, `t = Lh / 16`: `palm_half = (a, b, c)`;
///   `wrist_to_palm = b + forearm_radius.end` (the palm's rear edge on the far end of the forearm
///   capsule's round cap); `grip_span = a + t`; thumb: knuckle `(-a, 0, 0)`, lengths `Lh / 4` and
///   `Lh / 5`, half width `t`; index: knuckle `(-(a * 3 / 4), b, 0)`, lengths `Lh * 3 / 10` and
///   `Lh / 5`, half width `a / 4`; mitt: knuckle `(a / 4, b, 0)`, the index's lengths, half width
///   `a * 3 / 4`; every half thickness `t`.
///   Relations that follow: the index and the mitt sit side by side on the palm's front edge
///   (`forward == b`) within its width (the index spans `right` from `-a` to `-(a / 2)` and the
///   mitt from `-(a / 2)` to `a`, up to truncation); `t < c`; the thumb's knuckle is on the palm's
///   thumb-side edge (`right == -a`), the thumb on the right hand's `-right` side.
[[nodiscard]] constexpr HandGeometry buildHand(BodyProportions const& p) {
    MilliMeterI32 const hand_length = p.forearm_length * 18 / 25;
    MilliMeterI32 const a = hand_length * 11 / 50;
    MilliMeterI32 const b = hand_length / 4;
    MilliMeterI32 const c = hand_length / 12;
    MilliMeterI32 const t = hand_length / 16;
    MilliMeterI32 const finger_proximal = hand_length * 3 / 10;
    MilliMeterI32 const distal = hand_length / 5;
    return HandGeometry{
        .wrist_to_palm = b + p.forearm_radius.end,
        .palm_half = {.right = a, .forward = b, .up = c},
        .digits = {{
            DigitGeometry{.knuckle = {.right = -a, .forward = 0 * mm, .up = 0 * mm},
                          .proximal_length = hand_length / 4,
                          .distal_length = distal,
                          .half_width = t,
                          .half_thickness = t},
            DigitGeometry{.knuckle = {.right = -(a * 3 / 4), .forward = b, .up = 0 * mm},
                          .proximal_length = finger_proximal,
                          .distal_length = distal,
                          .half_width = a / 4,
                          .half_thickness = t},
            DigitGeometry{.knuckle = {.right = a / 4, .forward = b, .up = 0 * mm},
                          .proximal_length = finger_proximal,
                          .distal_length = distal,
                          .half_width = a * 3 / 4,
                          .half_thickness = t},
        }},
        .grip_span = a + t,
    };
}

}  // namespace modelling
}  // namespace unbound
