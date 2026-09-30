#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"

// A suit's static body as integer primitives in the body frame (origin at the feet,
// `right`/`forward` along the horizontal heading, `up` world up): the part data types, the
// per-suit proportions and the constexpr builder that turns proportions into parts. The per-suit
// table is in suit_geometry.hpp; the world-space pose is animation/body_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief A body primitive's solid. `k_sphere`: centre `a`, `radius`. `k_capsule`: segment
///   `a`-`b` swept by `radius` (hemispherical ends). `k_cylinder`: segment `a`-`b`, `radius`, flat
///   ends. `k_box`: centre `a`, `half_extents` along the body frame's axes.
enum class BodyPartShape : U8 { k_sphere, k_capsule, k_cylinder, k_box };

/// \brief What a body part is; renderers pick its tone by kind. `k_visor` sits on the head's
///   `+forward` side (it faces the heading).
enum class BodyPartKind : U8 {
    k_head,
    k_visor,
    k_neck,
    k_chest,
    k_abdomen,
    k_backpack,
    k_shoulder_joint,
    k_upper_arm,
    k_elbow_joint,
    k_forearm,
    k_hand,
    k_hip_joint,
    k_thigh,
    k_knee_joint,
    k_shin,
    k_foot
};

/// \brief Which half of the body a part belongs to; `k_center` parts lie on the mirror plane.
enum class BodySide : U8 { k_center, k_left, k_right };

/// \brief One static primitive of a suit's body, in the body frame (origin at the feet,
///   `right`/`forward` along the horizontal heading, `up` world up). `a`: sphere/box centre, or
///   capsule/cylinder axis start. `b`: capsule/cylinder axis end. `radius`: sphere, capsule,
///   cylinder. `half_extents`: box, axis-aligned in the body frame. `taper_bottom_half_right`: box
///   only; 0 for a plain box; when positive, the drawn solid narrows linearly along `up` from
///   `half_extents.right` at the top face to this half width at the bottom face (symmetric about
///   the part's own `right == 0` plane, extruded along `forward`); it always lies inside the box,
///   which every clearance and collision consumer keeps using. Fields a shape does not use are
///   zero.
struct BodyPart {
    BodyPartKind kind;
    BodySide side;
    BodyPartShape shape;
    FrameOffsetMm a;
    FrameOffsetMm b;
    MilliMeterI32 radius;
    FrameOffsetMm half_extents;
    MilliMeterI32 taper_bottom_half_right{};
    constexpr bool operator==(BodyPart const&) const = default;
};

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

/// \brief Number of parts every suit's body has: 6 centre parts (head, visor, neck, chest,
///   abdomen, backpack), then 10 per side (shoulder joint, upper arm, elbow joint, forearm, hand,
///   hip joint, thigh, knee joint, shin, foot), left before right.
inline constexpr std::size_t k_body_part_max = 26;

/// \brief Number of parts per side (`k_shoulder_joint` .. `k_foot`).
inline constexpr std::size_t k_body_side_part_count = 10;

/// \brief Number of centre parts (`k_head` .. `k_backpack`).
inline constexpr std::size_t k_body_center_part_count = 6;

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

namespace detail {

/// \brief A sphere part.
[[nodiscard]] constexpr BodyPart bodySphere(BodyPartKind kind, BodySide side, FrameOffsetMm center,
                                            MilliMeterI32 radius) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = BodyPartShape::k_sphere,
                    .a = center,
                    .b = {},
                    .radius = radius,
                    .half_extents = {},
                    .taper_bottom_half_right = 0 * mm};
}

/// \brief A capsule or cylinder part (`shape`) along `a`-`b`.
[[nodiscard]] constexpr BodyPart bodySegment(BodyPartKind kind, BodySide side, BodyPartShape shape,
                                             FrameOffsetMm a, FrameOffsetMm b,
                                             MilliMeterI32 radius) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = shape,
                    .a = a,
                    .b = b,
                    .radius = radius,
                    .half_extents = {},
                    .taper_bottom_half_right = 0 * mm};
}

/// \brief A box part.
[[nodiscard]] constexpr BodyPart bodyBox(BodyPartKind kind, BodySide side, FrameOffsetMm center,
                                         FrameOffsetMm half_extents) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = BodyPartShape::k_box,
                    .a = center,
                    .b = {},
                    .radius = 0 * mm,
                    .half_extents = half_extents,
                    .taper_bottom_half_right = 0 * mm};
}

/// \brief `part` moved to the left side: `side = k_left`, `a` and `b` `mirroredAcrossRight`,
///   everything else unchanged.
[[nodiscard]] constexpr BodyPart mirroredToLeft(BodyPart part) {
    part.side = BodySide::k_left;
    part.a = mirroredAcrossRight(part.a);
    part.b = mirroredAcrossRight(part.b);
    return part;
}

/// \brief The ten right-side parts of `p`, in `k_shoulder_joint` .. `k_foot` order.
[[nodiscard]] constexpr std::array<BodyPart, k_body_side_part_count> rightSideParts(
    BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    BodySide const r = BodySide::k_right;
    FrameOffsetMm const shoulder{
        .right = p.shoulder_half_width, .forward = 0 * mm, .up = p.shoulder_up};
    FrameOffsetMm const elbow{.right = p.shoulder_half_width,
                              .forward = p.upper_arm_length / 5,
                              .up = p.shoulder_up - p.upper_arm_length * 49 / 50};
    FrameOffsetMm const wrist{.right = p.shoulder_half_width - p.forearm_length / 10,
                              .forward = elbow.forward + p.forearm_length,
                              .up = elbow.up};
    FrameOffsetMm const hip{.right = p.hip_half_width, .forward = 0 * mm, .up = land.hip_up};
    FrameOffsetMm const knee{.right = p.hip_half_width, .forward = 20 * mm, .up = p.knee_up};
    FrameOffsetMm const ankle{.right = p.hip_half_width, .forward = 0 * mm, .up = p.ankle_up};
    FrameOffsetMm const foot{
        .right = p.hip_half_width, .forward = p.foot_forward, .up = p.foot_half.up};
    return {{
        bodySphere(BodyPartKind::k_shoulder_joint, r, shoulder, p.shoulder_joint_radius),
        bodySegment(BodyPartKind::k_upper_arm, r, BodyPartShape::k_capsule, shoulder, elbow,
                    p.arm_radius),
        bodySphere(BodyPartKind::k_elbow_joint, r, elbow, p.arm_radius),
        bodySegment(BodyPartKind::k_forearm, r, BodyPartShape::k_capsule, elbow, wrist,
                    p.arm_radius * 9 / 10),
        bodySphere(BodyPartKind::k_hand, r, wrist, p.arm_radius * 6 / 5),
        bodySphere(BodyPartKind::k_hip_joint, r, hip, p.hip_joint_radius),
        bodySegment(BodyPartKind::k_thigh, r, BodyPartShape::k_capsule, hip, knee, p.leg_radius),
        bodySphere(BodyPartKind::k_knee_joint, r, knee, p.leg_radius),
        bodySegment(BodyPartKind::k_shin, r, BodyPartShape::k_capsule, knee, ankle,
                    p.leg_radius * 9 / 10),
        bodyBox(BodyPartKind::k_foot, r, foot, p.foot_half),
    }};
}

}  // namespace detail

inline namespace modelling {

/// \brief The body of `proportions` for a suit whose eye is `eye_height` above the feet, in the
///   documented order (see `k_body_part_max`). Pure, constexpr, integer arithmetic (`/` truncates).
/// \detail With `L = bodyLandmarks(proportions)`, `shw = shoulder_half_width`, `hhw =
///   hip_half_width`, `(right, forward, up)` and `+` for the right side (the left side is its
///   `mirroredAcrossRight`, same radius and half extents):
///   - head: sphere at `(0, 0, eye_height)`, `head_radius`.
///   - visor: box at `(0, head_radius*3/4, eye_height)`, half `(head_radius*3/5, 25,
///     head_radius/4)`.
///   - neck: cylinder `(0, 0, L.chest_top)` to `(0, 0, eye_height - head_radius/2)`,
///     `neck_radius`.
///   - chest: box at `(0, 0, L.chest_center_up)`, half `chest_half`.
///   - abdomen: box at `(0, 0, L.abdomen_center_up)`, half `abdomen_half`.
///   - backpack: box at `(0, L.backpack_forward, L.chest_center_up)`, half `backpack_half`,
///     `taper_bottom_half_right = backpack_bottom_half_right`.
///   - shoulder joint: sphere at `shoulder = (shw, 0, shoulder_up)`, `shoulder_joint_radius`.
///   - upper arm: capsule `shoulder` to `elbow = (shw, upper_arm_length/5, shoulder_up -
///     upper_arm_length*49/50)`, `arm_radius`; elbow joint: sphere at `elbow`, `arm_radius`.
///   - forearm: capsule `elbow` to `wrist = (shw - forearm_length/10, elbow.forward +
///     forearm_length, elbow.up)`, `arm_radius*9/10`; hand: sphere at `wrist`, `arm_radius*6/5`.
///   - hip joint: sphere at `hip = (hhw, 0, L.hip_up)`, `hip_joint_radius`.
///   - thigh: capsule `hip` to `knee = (hhw, 20, knee_up)`, `leg_radius`; knee joint: sphere at
///     `knee`, `leg_radius`.
///   - shin: capsule `knee` to `(hhw, 0, ankle_up)`, `leg_radius*9/10`.
///   - foot: box at `(hhw, foot_forward, foot_half.up)`, half `foot_half` (its bottom on `up ==
///     0`).
///   The arms hold a static ready pose: the upper arm hangs with the elbow below the shoulder
///   (for positive lengths), the forearm points forward, level with the elbow. Unused fields are
///   zero; every part but the backpack has `taper_bottom_half_right == 0`.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildBody(
    BodyProportions const& proportions, MilliMeterI32 eye_height) {
    BodyProportions const& p = proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    BodySide const c = BodySide::k_center;
    std::array<BodyPart, k_body_part_max> body{};
    body[0] =
        detail::bodySphere(BodyPartKind::k_head, c,
                           {.right = 0 * mm, .forward = 0 * mm, .up = eye_height}, p.head_radius);
    body[1] = detail::bodyBox(
        BodyPartKind::k_visor, c,
        {.right = 0 * mm, .forward = p.head_radius * 3 / 4, .up = eye_height},
        {.right = p.head_radius * 3 / 5, .forward = 25 * mm, .up = p.head_radius / 4});
    body[2] = detail::bodySegment(
        BodyPartKind::k_neck, c, BodyPartShape::k_cylinder,
        {.right = 0 * mm, .forward = 0 * mm, .up = land.chest_top},
        {.right = 0 * mm, .forward = 0 * mm, .up = eye_height - p.head_radius / 2}, p.neck_radius);
    body[3] = detail::bodyBox(BodyPartKind::k_chest, c,
                              {.right = 0 * mm, .forward = 0 * mm, .up = land.chest_center_up},
                              p.chest_half);
    body[4] = detail::bodyBox(BodyPartKind::k_abdomen, c,
                              {.right = 0 * mm, .forward = 0 * mm, .up = land.abdomen_center_up},
                              p.abdomen_half);
    body[5] = detail::bodyBox(
        BodyPartKind::k_backpack, c,
        {.right = 0 * mm, .forward = land.backpack_forward, .up = land.chest_center_up},
        p.backpack_half);
    body[5].taper_bottom_half_right = p.backpack_bottom_half_right;
    std::array<BodyPart, k_body_side_part_count> const right = detail::rightSideParts(p);
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        body[k_body_center_part_count + i] = detail::mirroredToLeft(right[i]);
        body[k_body_center_part_count + k_body_side_part_count + i] = right[i];
    }
    return body;
}

}  // namespace modelling
}  // namespace unbound
