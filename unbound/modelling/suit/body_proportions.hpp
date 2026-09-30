#pragma once

#include <algorithm>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The integer-mm proportions a suit's body and skeleton are built from, and the landmarks derived
// from them. Data leaf: the skeleton (skeleton.hpp) and the body parts (body.hpp) build on it.
namespace unbound {
inline namespace modelling {

/// \brief The integer-mm proportions a suit's body is built from. Half sizes are
///   `(right, forward, up)` half extents; `*_up` are heights above the feet; `shoulder_half_width`
///   and `hip_half_width` are the joints' distance from the mirror plane; `foot_forward` is the
///   foot box centre's forward offset. `backpack_half` is the backpack's box: `right` its TOP
///   face's half width (the widest), `forward` half its depth, `up` half its height;
///   `backpack_bottom_half_right` its bottom face's half width (`<= backpack_half.right`): the
///   drawn pack is a trapezoid in the back view, narrowing linearly from top to bottom.
struct BodyProportions {
    MilliMeterI32 head_radius;
    MilliMeterI32 neck_radius;
    MilliMeterI32 shoulder_up;
    MilliMeterI32 shoulder_half_width;
    MilliMeterI32 shoulder_joint_radius;
    MilliMeterI32 upper_arm_length;
    MilliMeterI32 forearm_length;
    MilliMeterI32 arm_radius;
    FrameOffsetMm chest_half;
    FrameOffsetMm abdomen_half;
    MilliMeterI32 hip_half_width;
    MilliMeterI32 hip_joint_radius;
    MilliMeterI32 knee_up;
    MilliMeterI32 ankle_up;
    MilliMeterI32 leg_radius;
    FrameOffsetMm foot_half;
    MilliMeterI32 foot_forward;
    FrameOffsetMm backpack_half;
    MilliMeterI32 backpack_bottom_half_right;
};

/// \brief Heights and offsets derived from `BodyProportions` that both the body and the suit's
///   attachments use.
struct BodyLandmarks {
    MilliMeterI32 chest_top;
    MilliMeterI32 chest_center_up;
    MilliMeterI32 abdomen_center_up;
    MilliMeterI32 hip_up;
    MilliMeterI32 backpack_forward;
    MilliMeterI32 backpack_bottom;
    MilliMeterI32 backpack_top;
    MilliMeterI32 backpack_rear;
};

/// \brief The landmarks of `p`: `chest_top = shoulder_up + 30`; `chest_center_up = chest_top -
///   chest_half.up`; `abdomen_center_up = chest_center_up - chest_half.up - abdomen_half.up`;
///   `hip_up = abdomen_center_up - abdomen_half.up`; `backpack_forward = -(chest_half.forward +
///   backpack_half.forward - 20)` (the backpack centre, its front face 20 mm into the chest's back
///   face); `backpack_bottom`/`backpack_top = chest_center_up -/+ backpack_half.up`;
///   `backpack_rear = backpack_forward - backpack_half.forward` (the backpack's rear face plane).
///   Pure integer arithmetic.
[[nodiscard]] constexpr BodyLandmarks bodyLandmarks(BodyProportions const& p) {
    MilliMeterI32 const chest_top = p.shoulder_up + 30 * mm;
    MilliMeterI32 const chest_center_up = chest_top - p.chest_half.up;
    MilliMeterI32 const chest_bottom = chest_center_up - p.chest_half.up;
    MilliMeterI32 const abdomen_center_up = chest_bottom - p.abdomen_half.up;
    MilliMeterI32 const backpack_forward =
        -(p.chest_half.forward + p.backpack_half.forward - 20 * mm);
    return BodyLandmarks{
        .chest_top = chest_top,
        .chest_center_up = chest_center_up,
        .abdomen_center_up = abdomen_center_up,
        .hip_up = abdomen_center_up - p.abdomen_half.up,
        .backpack_forward = backpack_forward,
        .backpack_bottom = chest_center_up - p.backpack_half.up,
        .backpack_top = chest_center_up + p.backpack_half.up,
        .backpack_rear = backpack_forward - p.backpack_half.forward,
    };
}

/// \brief The drawn backpack's half width at height `up` (body frame, above the feet):
///   `bottom + (top - bottom) * (clamp(up, L.backpack_bottom, L.backpack_top) - L.backpack_bottom)
///   / (2 * backpack_half.up)` with `top = backpack_half.right`, `bottom =
///   backpack_bottom_half_right`, `L = bodyLandmarks(p)`. So `bottom` at and below the bottom face,
///   `top` at and above the top face, linear in between, never outside [bottom, top]. Pure integer
///   arithmetic (`/` truncates toward zero).
/// \pre `backpack_half.up > 0`; `backpack_bottom_half_right <= backpack_half.right`.
[[nodiscard]] constexpr MilliMeterI32 backpackHalfRightAt(BodyProportions const& p,
                                                          MilliMeterI32 up) {
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const clamped = std::clamp(up, land.backpack_bottom, land.backpack_top);
    I32 const height_above_bottom = (clamped - land.backpack_bottom).numerical_value_in(mm);
    I32 const full_height = (2 * p.backpack_half.up).numerical_value_in(mm);
    return p.backpack_bottom_half_right + (p.backpack_half.right - p.backpack_bottom_half_right) *
                                              height_above_bottom / full_height;
}

}  // namespace modelling
}  // namespace unbound
