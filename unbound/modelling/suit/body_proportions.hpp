/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// The integer-mm proportions a suit's skeleton and mannequin are built from, and the landmarks
// derived from them. Data leaf: the skeleton (skeleton.hpp) and the body
// parts (body.hpp) build on it.
namespace unbound {
inline namespace modelling {

/// \brief A conic segment's radii: `start` at its first joint, `end` at its second.
struct TaperedRadius {
    MilliMeterI32 start;
    MilliMeterI32 end;
    constexpr bool operator==(TaperedRadius const&) const = default;
};

/// \brief A torso block's horizontal sizes and edge radius. Its vertical span comes from two joint
///   heights and, for the abdomen and the pelvis, the roundings: the abdomen reaches
///   `chest.rounding + abdomen.rounding` and the pelvis `abdomen.rounding + pelvis.rounding` above
///   their upper joint into the block above (the telescoping torso, `buildCoreBody`).
///   `top_half_right`/`bottom_half_right`: half widths at the top/bottom face; `half_forward` /
///   `bottom_half_forward`: half depths at the top / bottom face (`bottom_half_forward` 0: equal to
///   `half_forward`); `rounding`: edge radius.
///   As for every rounded box (`bodyPartOutsideMm`), the sizes are reached where the straight wall
///   ends, `rounding` inside the top and bottom faces.
struct TorsoBlock {
    MilliMeterI32 top_half_right;
    MilliMeterI32 bottom_half_right;
    MilliMeterI32 half_forward;
    MilliMeterI32 rounding;
    MilliMeterI32 bottom_half_forward{};
    constexpr bool operator==(TorsoBlock const&) const = default;
};

/// \brief The integer-mm proportions a suit's skeleton and mannequin are built from. Every `*_up`
///   is a height in the body frame (above the ground, the drawn sole); the core (un-inflated) sole
///   is at `inflation` and the core vertex at `inflation + stature`. Sizes are core sizes; the
///   drawn body adds `drawnInflation` (body.hpp: the full `inflation` on the helmet and the feet,
///   half of it on every other part but the backpack), while clearance rules (`bodyLandmarks`
///   and the attachments) add the full `inflation` everywhere. Half sizes are `(right, forward,
///   up)`.
///   `shoulder_half_width` and `hip_half_width` are the joints' distance from the mirror plane.
///   `helmet_half` are the helmet ellipsoid's semi-axes and `helmet_forward` its centre's forward
///   offset; `jaw_*` the jaw guard box (`jaw_half` with the top face's half width, the bottom
///   face's `jaw_bottom_half_right`, its centre `jaw_forward` forward); `yoke_*` the trapezius box
///   (`yoke_half` with the top face's half width, the bottom face's `yoke_bottom_half_right`, its
///   bottom face at `yoke_bottom_up`, its centre `yoke_forward` forward); `chest`, `abdomen`,
///   `pelvis` the torso blocks; `*_joint_radius` the joint balls; `upper_arm_radius` ..
///   `shin_radius` the limb capsules; `hand_half` the hand ellipsoid's semi-axes; `foot_half` the
///   foot box (centre `foot_forward` forward, edges rounded by `foot_rounding`).
///   The backpack is a slim rounded slab, a trapezoid in the back view,
///   never inflated: its bottom face at `backpack_bottom_up` (the stow floor on every shipped row:
///   nothing of the pack reaches below the stowed guns), its top face at `yoke_bottom_up`;
///   `backpack_top_half_right` its top face's half width (the widest), `backpack_bottom_half_right`
///   its bottom face's (narrower), `backpack_half_forward` half its depth and `backpack_rounding`
///   its edge radius (`< backpack_half_forward`).
struct BodyProportions {
    MilliMeterI32 inflation;
    MilliMeterI32 stature;
    MilliMeterI32 eye_up;
    MilliMeterI32 chin_up;
    MilliMeterI32 head_joint_up;
    MilliMeterI32 neck_up;
    MilliMeterI32 shoulder_up;
    MilliMeterI32 chest_joint_up;
    MilliMeterI32 abdomen_joint_up;
    MilliMeterI32 hip_up;
    MilliMeterI32 crotch_up;
    MilliMeterI32 knee_up;
    MilliMeterI32 ankle_up;
    MilliMeterI32 shoulder_half_width;
    MilliMeterI32 hip_half_width;
    MilliMeterI32 upper_arm_length;
    MilliMeterI32 forearm_length;
    FrameOffsetMm helmet_half;
    MilliMeterI32 helmet_forward;
    FrameOffsetMm jaw_half;
    MilliMeterI32 jaw_bottom_half_right;
    MilliMeterI32 jaw_forward;
    MilliMeterI32 jaw_rounding;
    MilliMeterI32 neck_radius;
    FrameOffsetMm yoke_half;
    MilliMeterI32 yoke_bottom_half_right;
    MilliMeterI32 yoke_bottom_up;
    MilliMeterI32 yoke_forward;
    MilliMeterI32 yoke_rounding;
    TorsoBlock chest;
    TorsoBlock abdomen;
    TorsoBlock pelvis;
    MilliMeterI32 shoulder_joint_radius;
    /// The core elbow ball: the widest capsule end on the elbow plus 6 mm,
    /// `max(upper_arm_radius.end, forearm_radius.start) + 6` (static_asserted on the suit table).
    MilliMeterI32 elbow_joint_radius;
    TaperedRadius upper_arm_radius;
    TaperedRadius forearm_radius;
    FrameOffsetMm hand_half;
    MilliMeterI32 hip_joint_radius;
    MilliMeterI32 knee_joint_radius;
    MilliMeterI32 ankle_joint_radius;
    TaperedRadius thigh_radius;
    TaperedRadius shin_radius;
    FrameOffsetMm foot_half;
    MilliMeterI32 foot_forward;
    MilliMeterI32 foot_rounding;
    MilliMeterI32 backpack_bottom_up;
    MilliMeterI32 backpack_bottom_half_right;
    MilliMeterI32 backpack_half_forward;
    MilliMeterI32 backpack_top_half_right;
    MilliMeterI32 backpack_rounding;
};

/// \brief The torso's side-profile line at height `up` (body frame, mm): the half depth the front
///   and back of the torso blocks follow. With `u0 = crotch_up + pelvis.rounding`, `u1 =
///   shoulder_up - chest.rounding`, `f0 = pelvis.bottom_half_forward`, `f1 = chest.half_forward`:
///   `f0 + (f1 - f0) * (clamp(up, u0, u1) - u0) / (u1 - u0)`. So `f0` at and below `u0`, `f1` at
///   and above `u1`, and between them never outside `[min(f0, f1), max(f0, f1)]`, non-decreasing
///   in `up` when `f1 >= f0`. Pure integer arithmetic (`/` truncates toward zero). Reads no other
///   field.
/// \pre `u0 < u1`.
[[nodiscard]] constexpr MilliMeterI32 torsoHalfForwardAt(BodyProportions const& p,
                                                         MilliMeterI32 up) {
    MilliMeterI32 const bottom_up = p.crotch_up + p.pelvis.rounding;
    MilliMeterI32 const top_up = p.shoulder_up - p.chest.rounding;
    I32 const height_above_bottom =
        (std::clamp(up, bottom_up, top_up) - bottom_up).numerical_value_in(mm);
    I32 const full_height = (top_up - bottom_up).numerical_value_in(mm);
    return p.pelvis.bottom_half_forward + (p.chest.half_forward - p.pelvis.bottom_half_forward) *
                                              height_above_bottom / full_height;
}

/// \brief Heights and offsets derived from `BodyProportions` that the body and its attachments
///   use (body frame, mm).
struct BodyLandmarks {
    MilliMeterI32 chest_center_up;
    MilliMeterI32 hip_up;
    MilliMeterI32 chest_front;
    FrameOffsetMm head_center;
    MilliMeterI32 head_reach;
    MilliMeterI32 head_front;
    /// The pack's front plane: `-(max(abdomen.half_forward, pelvis.half_forward) + inflation /
    /// 2)`. Unlike the envelope landmarks it adds half the `inflation`, as the drawn torso does
    /// (`drawnInflation`). On the shipped rows the drawn back follows the side-profile line
    /// (`torsoHalfForwardAt`), so the pack's vertical front face meets it near `chest_joint_up +
    /// chest.rounding`, stands off the body below that (about 14 / 23 / 26 mm at the pack's
    /// bottom edge, light / medium / heavy) and sinks into the chest above it (up to 15 / 16 / 21
    /// mm at the pack's top).
    MilliMeterI32 waist_back;
    MilliMeterI32 backpack_forward;
    MilliMeterI32 backpack_bottom;
    MilliMeterI32 backpack_top;
    MilliMeterI32 backpack_center_up;
    MilliMeterI32 backpack_rear;
    /// The stowed guns' seat plane (body frame `forward`, mm): `-(torsoHalfForwardAt(p,
    /// yoke_bottom_up) + inflation / 2)`, the drawn back on the centre plane at the pack's top.
    /// Where the side-profile line is non-decreasing over the pack's height (every shipped row),
    /// that is the drawn back's deepest point there. On every shipped row it lies strictly in front
    /// of `backpack_rear` (static_asserted in suit_geometry.hpp); the stows themselves seat behind
    /// `backpack_rear`, their pack-side face `k_stow_gap` behind it (`tubeStowKeyWith`).
    MilliMeterI32 stow_seat;
};

/// \brief The landmarks of `p`, each exactly this expression: `chest_center_up = (chest_joint_up +
///   shoulder_up) / 2`; `hip_up = p.hip_up`; `chest_front = chest.half_forward + inflation` (the
///   chest's front grown by the full `inflation`: the clearance envelope, at or in front of the
///   drawn chest's front, which grows by half of it, `drawnInflation`); `head_center = (0,
///   helmet_forward, inflation + stature - helmet_half.up)`; `head_reach = max(helmet_half.right,
///   helmet_half.forward, helmet_half.up) + inflation`; `head_front = helmet_forward +
///   helmet_half.forward + inflation` (the drawn helmet, fully inflated); `waist_back =
///   -(max(abdomen.half_forward, pelvis.half_forward) + inflation / 2)` (the drawn back at the
///   abdomen's top depth, the torso growing by half the `inflation`, `drawnInflation`: the pack's
///   vertical front face meets the slanted drawn back near `chest_joint_up + chest.rounding`,
///   stands off it below and sinks into the chest above, see the field); `backpack_bottom =
///   backpack_bottom_up`; `backpack_top = yoke_bottom_up`; `backpack_center_up = backpack_bottom +
///   (backpack_top - backpack_bottom) / 2`; `backpack_forward = waist_back -
///   backpack_half_forward` (the backpack's depth centre, its front face on `waist_back`);
///   `backpack_rear = backpack_forward - backpack_half_forward` (the backpack's rear face plane);
///   `stow_seat = -(torsoHalfForwardAt(p, p.yoke_bottom_up) + inflation / 2)` (the drawn back at
///   the pack's top, the stows' seat). Pure integer arithmetic (`/` truncates toward zero).
/// \pre as `torsoHalfForwardAt`: `crotch_up + pelvis.rounding < shoulder_up - chest.rounding`.
[[nodiscard]] constexpr BodyLandmarks bodyLandmarks(BodyProportions const& p) {
    MilliMeterI32 const chest_center_up = (p.chest_joint_up + p.shoulder_up) / 2;
    MilliMeterI32 const chest_front = p.chest.half_forward + p.inflation;
    MilliMeterI32 const waist_back =
        -(std::max(p.abdomen.half_forward, p.pelvis.half_forward) + (p.inflation / 2));
    MilliMeterI32 const backpack_bottom = p.backpack_bottom_up;
    MilliMeterI32 const backpack_top = p.yoke_bottom_up;
    MilliMeterI32 const backpack_forward = waist_back - p.backpack_half_forward;
    return BodyLandmarks{
        .chest_center_up = chest_center_up,
        .hip_up = p.hip_up,
        .chest_front = chest_front,
        .head_center = {.right = 0 * mm,
                        .forward = p.helmet_forward,
                        .up = p.inflation + p.stature - p.helmet_half.up},
        .head_reach =
            std::max({p.helmet_half.right, p.helmet_half.forward, p.helmet_half.up}) + p.inflation,
        .head_front = p.helmet_forward + p.helmet_half.forward + p.inflation,
        .waist_back = waist_back,
        .backpack_forward = backpack_forward,
        .backpack_bottom = backpack_bottom,
        .backpack_top = backpack_top,
        .backpack_center_up = backpack_bottom + ((backpack_top - backpack_bottom) / 2),
        .backpack_rear = backpack_forward - p.backpack_half_forward,
        .stow_seat = -(torsoHalfForwardAt(p, p.yoke_bottom_up) + (p.inflation / 2)),
    };
}

/// \brief The drawn half widths a viewer sees from the front (body frame, mm, from the mirror
///   plane): the outer edge at the shoulders, the chest's top face, the waist (the abdomen's bottom
///   face) and the outer edge of the legs at the hip joints.
struct BodySilhouette {
    MilliMeterI32 shoulder;
    MilliMeterI32 chest;
    MilliMeterI32 waist;
    MilliMeterI32 hip;
    constexpr bool operator==(BodySilhouette const&) const = default;
};

/// \brief The silhouette of `p`'s drawn mannequin, each exactly this expression with
///   `h = p.inflation / 2` (the `drawnInflation` of every part involved):
///   `shoulder = shoulder_half_width + max(shoulder_joint_radius, upper_arm_radius.start) + h`;
///   `chest = chest.top_half_right + h`; `waist = abdomen.bottom_half_right + h`;
///   `hip = hip_half_width + max(hip_joint_radius, thigh_radius.start) + h`.
///   Pure integer arithmetic (`/` truncates toward zero). Reads no other field.
/// \pre `p.inflation >= 0`.
[[nodiscard]] constexpr BodySilhouette bodySilhouette(BodyProportions const& p) {
    MilliMeterI32 const h = p.inflation / 2;
    return BodySilhouette{
        .shoulder =
            p.shoulder_half_width + std::max(p.shoulder_joint_radius, p.upper_arm_radius.start) + h,
        .chest = p.chest.top_half_right + h,
        .waist = p.abdomen.bottom_half_right + h,
        .hip = p.hip_half_width + std::max(p.hip_joint_radius, p.thigh_radius.start) + h,
    };
}

/// \brief The drawn backpack's half width at height `up` (body frame, above the feet):
///   `backpack_bottom_half_right` at `L.backpack_bottom`, `backpack_top_half_right` at
///   `L.backpack_top` (`L = bodyLandmarks(p)`), linear between: `bottom + (top - bottom) *
///   (clamp(up, L.backpack_bottom, L.backpack_top) - L.backpack_bottom) / (L.backpack_top -
///   L.backpack_bottom)` with `top = backpack_top_half_right`, `bottom =
///   backpack_bottom_half_right`. So `bottom` at and below the bottom face, `top` at and above the
///   top face, never outside [bottom, top]. Pure integer arithmetic (`/` truncates toward zero).
/// \pre `L.backpack_bottom < L.backpack_top`.
[[nodiscard]] constexpr MilliMeterI32 backpackHalfRightAt(BodyProportions const& p,
                                                          MilliMeterI32 up) {
    BodyLandmarks const land = bodyLandmarks(p);
    MilliMeterI32 const clamped = std::clamp(up, land.backpack_bottom, land.backpack_top);
    I32 const height_above_bottom = (clamped - land.backpack_bottom).numerical_value_in(mm);
    I32 const full_height = (land.backpack_top - land.backpack_bottom).numerical_value_in(mm);
    return p.backpack_bottom_half_right +
           (p.backpack_top_half_right - p.backpack_bottom_half_right) * height_above_bottom /
               full_height;
}

}  // namespace modelling
}  // namespace unbound
