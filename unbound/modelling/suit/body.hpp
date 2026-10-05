#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// A suit's static body as integer primitives in the body frame (origin at the feet,
// `right`/`forward` along the horizontal heading, `up` world up): the part data types, the
// bones that carry each part, and the constexpr builder that turns proportions
// (body_proportions.hpp) and the rest skeleton (skeleton.hpp) into parts. The per-suit
// table is in suit_geometry.hpp; the world-space pose is animation/body_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief A body primitive's solid (exact definitions: `bodyPartOutsideMm`, body_solid.hpp).
///   `k_sphere`: centre `a`, `radius`. `k_ellipsoid`: centre `a`, semi-axes `half_extents` along
///   the frame axes. `k_capsule`: convex hull of sphere(`a`, `radius`) and sphere(`b`,
///   `end_radius`). `k_cylinder`: segment `a`-`b`, `radius`, flat ends. `k_box`: rounded box
///   centred on `a`, `half_extents.right` its top face's half width, `taper_bottom_half_right` its
///   bottom face's (0: equal to the top; may be wider), edges rounded by `rounding`.
enum class BodyPartShape : U8 { k_sphere, k_ellipsoid, k_capsule, k_cylinder, k_box };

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
    k_wrist_joint,
    k_hip_joint,
    k_thigh,
    k_knee_joint,
    k_shin,
    k_foot
};

/// \brief Which half of the body a part belongs to; `k_center` parts lie on the mirror plane.
enum class BodySide : U8 { k_center, k_left, k_right };

/// \brief One static primitive of a suit's body, in the body frame (origin at the feet,
///   `right`/`forward` along the horizontal heading, `up` world up). Unused fields are zero. `a`:
///   sphere, ellipsoid or box centre, or capsule/cylinder axis start. `b`: capsule/cylinder axis
///   end. `radius`: sphere; capsule at `a`; cylinder. `end_radius`: capsule at `b` (equal to
///   `radius` for a plain capsule). `half_extents`: ellipsoid semi-axes; box half extents
///   (outer sizes, axis-aligned in the body frame). `taper_bottom_half_right`, `rounding`: box
///   only (see `BodyPartShape::k_box`).
struct BodyPart {
    BodyPartKind kind;
    BodySide side;
    BodyPartShape shape;
    FrameOffsetMm a;
    FrameOffsetMm b;
    MilliMeterI32 radius;
    MilliMeterI32 end_radius{};
    FrameOffsetMm half_extents;
    MilliMeterI32 taper_bottom_half_right{};
    MilliMeterI32 rounding{};
    constexpr bool operator==(BodyPart const&) const = default;
};

/// \brief Number of parts every suit's body has: 6 centre parts (head, visor, neck, chest,
///   abdomen, backpack), then 10 per side (shoulder joint, upper arm, elbow joint, forearm, wrist
///   joint, hip joint, thigh, knee joint, shin, foot), left before right.
inline constexpr std::size_t k_body_part_max = 26;

/// \brief Number of parts per side (`k_shoulder_joint` .. `k_foot`).
inline constexpr std::size_t k_body_side_part_count = 10;

/// \brief Number of centre parts (`k_head` .. `k_backpack`).
inline constexpr std::size_t k_body_center_part_count = 6;

/// \brief The bones that carry one body part: `bone` places `a` (a sphere's or box's centre, a
///   segment's start), `end_bone` places a capsule's or cylinder's `b`. For a sphere or box
///   `end_bone == bone`.
struct BodyPartBones {
    Bone bone;
    Bone end_bone;
    constexpr bool operator==(BodyPartBones const&) const = default;
};

/// \brief The bones of the part `kind` on `side`.
/// \pre `side == k_center` exactly for `k_head`, `k_visor`, `k_neck`, `k_chest`, `k_abdomen`,
///   `k_backpack`; `k_left` or `k_right` for every other kind. Anything else is undefined.
/// \detail `k_head`, `k_visor`: `{k_head, k_head}`. `k_neck`: `{k_neck, k_head}`. `k_chest`,
///   `k_backpack`: `{k_chest, k_chest}`. `k_abdomen`: `{k_abdomen, k_abdomen}`. On `side` (its
///   upper arm, forearm, hand, thigh, shin, foot): `k_shoulder_joint`: `{upper arm, upper arm}`;
///   `k_upper_arm`: `{upper arm, forearm}`; `k_elbow_joint`: `{forearm, forearm}`; `k_forearm`:
///   `{forearm, hand}`; `k_wrist_joint`: `{hand, hand}`; `k_hip_joint`: `{thigh, thigh}`;
///   `k_thigh`: `{thigh, shin}`; `k_knee_joint`: `{shin, shin}`; `k_shin`: `{shin, foot}`;
///   `k_foot`: `{foot, foot}`. The left side's bones are `mirroredBone` of the right side's.
[[nodiscard]] constexpr BodyPartBones bodyPartBones(BodyPartKind kind, BodySide side) {
    BodyPartBones right_side{.bone = Bone::k_head, .end_bone = Bone::k_head};
    switch (kind) {
        case BodyPartKind::k_head:
        case BodyPartKind::k_visor:
            break;
        case BodyPartKind::k_neck:
            right_side = {.bone = Bone::k_neck, .end_bone = Bone::k_head};
            break;
        case BodyPartKind::k_chest:
        case BodyPartKind::k_backpack:
            right_side = {.bone = Bone::k_chest, .end_bone = Bone::k_chest};
            break;
        case BodyPartKind::k_abdomen:
            right_side = {.bone = Bone::k_abdomen, .end_bone = Bone::k_abdomen};
            break;
        case BodyPartKind::k_shoulder_joint:
            right_side = {.bone = Bone::k_right_upper_arm, .end_bone = Bone::k_right_upper_arm};
            break;
        case BodyPartKind::k_upper_arm:
            right_side = {.bone = Bone::k_right_upper_arm, .end_bone = Bone::k_right_forearm};
            break;
        case BodyPartKind::k_elbow_joint:
            right_side = {.bone = Bone::k_right_forearm, .end_bone = Bone::k_right_forearm};
            break;
        case BodyPartKind::k_forearm:
            right_side = {.bone = Bone::k_right_forearm, .end_bone = Bone::k_right_hand};
            break;
        case BodyPartKind::k_wrist_joint:
            right_side = {.bone = Bone::k_right_hand, .end_bone = Bone::k_right_hand};
            break;
        case BodyPartKind::k_hip_joint:
            right_side = {.bone = Bone::k_right_thigh, .end_bone = Bone::k_right_thigh};
            break;
        case BodyPartKind::k_thigh:
            right_side = {.bone = Bone::k_right_thigh, .end_bone = Bone::k_right_shin};
            break;
        case BodyPartKind::k_knee_joint:
            right_side = {.bone = Bone::k_right_shin, .end_bone = Bone::k_right_shin};
            break;
        case BodyPartKind::k_shin:
            right_side = {.bone = Bone::k_right_shin, .end_bone = Bone::k_right_foot};
            break;
        case BodyPartKind::k_foot:
            right_side = {.bone = Bone::k_right_foot, .end_bone = Bone::k_right_foot};
            break;
    }
    if (side != BodySide::k_left) return right_side;
    return BodyPartBones{.bone = mirroredBone(right_side.bone),
                         .end_bone = mirroredBone(right_side.end_bone)};
}

/// \brief Whether two parts may touch: true iff a bone of the first (`bone` or `end_bone` of
///   `bodyPartBones(first_kind, first_side)`) equals a bone of the second, or is `boneParent` of
///   one, or the reverse. Symmetric; true for every part with itself. Siblings (two bones with the
///   same parent) are not adjacent: the two thighs, a thigh and the abdomen, the head and the
///   chest are not.
/// \pre each `(kind, side)` valid as for `bodyPartBones`.
[[nodiscard]] constexpr bool partsAdjacent(BodyPartKind first_kind, BodySide first_side,
                                           BodyPartKind second_kind, BodySide second_side) {
    BodyPartBones const first = bodyPartBones(first_kind, first_side);
    BodyPartBones const second = bodyPartBones(second_kind, second_side);
    auto const touch = [](Bone x, Bone y) {
        return x == y || boneParent(x) == y || boneParent(y) == x;
    };
    for (Bone const x : {first.bone, first.end_bone}) {
        for (Bone const y : {second.bone, second.end_bone}) {
            if (touch(x, y)) return true;
        }
    }
    return false;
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
                    .end_radius = 0 * mm,
                    .half_extents = {},
                    .taper_bottom_half_right = 0 * mm,
                    .rounding = 0 * mm};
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
                    .end_radius = shape == BodyPartShape::k_capsule ? radius : 0 * mm,
                    .half_extents = {},
                    .taper_bottom_half_right = 0 * mm,
                    .rounding = 0 * mm};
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
                    .end_radius = 0 * mm,
                    .half_extents = half_extents,
                    .taper_bottom_half_right = 0 * mm,
                    .rounding = 0 * mm};
}

/// \brief `part` moved to the left side: `side = k_left`, `a` and `b` `mirroredAcrossRight`,
///   everything else unchanged.
[[nodiscard]] constexpr BodyPart mirroredToLeft(BodyPart part) {
    part.side = BodySide::k_left;
    part.a = mirroredAcrossRight(part.a);
    part.b = mirroredAcrossRight(part.b);
    return part;
}

/// \brief The ten right-side parts of `p`, in `k_shoulder_joint` .. `k_foot` order, with their
///   joints read from `skeleton` (`buildSkeleton` of `p`).
[[nodiscard]] constexpr std::array<BodyPart, k_body_side_part_count> rightSideParts(
    BodyProportions const& p, Skeleton const& skeleton) {
    BodySide const r = BodySide::k_right;
    FrameOffsetMm const shoulder = skeleton.joint[toUnderlying(Bone::k_right_upper_arm)];
    FrameOffsetMm const elbow = skeleton.joint[toUnderlying(Bone::k_right_forearm)];
    FrameOffsetMm const wrist = skeleton.joint[toUnderlying(Bone::k_right_hand)];
    FrameOffsetMm const hip = skeleton.joint[toUnderlying(Bone::k_right_thigh)];
    FrameOffsetMm const knee = skeleton.joint[toUnderlying(Bone::k_right_shin)];
    FrameOffsetMm const ankle = skeleton.joint[toUnderlying(Bone::k_right_foot)];
    FrameOffsetMm const foot{
        .right = p.hip_half_width, .forward = p.foot_forward, .up = p.foot_half.up};
    return {{
        bodySphere(BodyPartKind::k_shoulder_joint, r, shoulder, p.shoulder_joint_radius),
        bodySegment(BodyPartKind::k_upper_arm, r, BodyPartShape::k_capsule, shoulder, elbow,
                    p.arm_radius),
        bodySphere(BodyPartKind::k_elbow_joint, r, elbow, p.arm_radius),
        bodySegment(BodyPartKind::k_forearm, r, BodyPartShape::k_capsule, elbow, wrist,
                    p.arm_radius * 9 / 10),
        bodySphere(BodyPartKind::k_wrist_joint, r, wrist, p.arm_radius),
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
///     forearm_length, elbow.up)`, `arm_radius*9/10`; wrist joint: sphere at `wrist`,
///     `arm_radius` (the hand itself is `SuitGeometry::hand`, hand.hpp, posed by animation).
///   - hip joint: sphere at `hip = (hhw, 0, L.hip_up)`, `hip_joint_radius`.
///   - thigh: capsule `hip` to `knee = (hhw, 20, knee_up)`, `leg_radius`; knee joint: sphere at
///     `knee`, `leg_radius`.
///   - shin: capsule `knee` to `(hhw, 0, ankle_up)`, `leg_radius*9/10`.
///   - foot: box at `(hhw, foot_forward, foot_half.up)`, half `foot_half` (its bottom on `up ==
///     0`).
///   The arms hold a static ready pose: the upper arm hangs with the elbow below the shoulder
///   (for positive lengths), the forearm points forward, level with the elbow. Unused fields are
///   zero; every part but the backpack has `taper_bottom_half_right == 0`.
///   The joint positions are `buildSkeleton(proportions, eye_height)`'s: every capsule and
///   cylinder has `a == joint[bones.bone]` and `b == joint[bones.end_bone]`, and every `k_*_joint`
///   sphere (the wrist joint included) has `a == joint[bones.bone]`, with `bones =
///   bodyPartBones(kind, side)`.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildBody(
    BodyProportions const& proportions, MilliMeterI32 eye_height) {
    BodyProportions const& p = proportions;
    BodyLandmarks const land = bodyLandmarks(p);
    Skeleton const skeleton = buildSkeleton(p, eye_height);
    BodySide const c = BodySide::k_center;
    std::array<BodyPart, k_body_part_max> body{};
    body[0] =
        detail::bodySphere(BodyPartKind::k_head, c,
                           {.right = 0 * mm, .forward = 0 * mm, .up = eye_height}, p.head_radius);
    body[1] = detail::bodyBox(
        BodyPartKind::k_visor, c,
        {.right = 0 * mm, .forward = p.head_radius * 3 / 4, .up = eye_height},
        {.right = p.head_radius * 3 / 5, .forward = 25 * mm, .up = p.head_radius / 4});
    body[2] = detail::bodySegment(BodyPartKind::k_neck, c, BodyPartShape::k_cylinder,
                                  skeleton.joint[toUnderlying(Bone::k_neck)],
                                  skeleton.joint[toUnderlying(Bone::k_head)], p.neck_radius);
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
    std::array<BodyPart, k_body_side_part_count> const right = detail::rightSideParts(p, skeleton);
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        body[k_body_center_part_count + i] = detail::mirroredToLeft(right[i]);
        body[k_body_center_part_count + k_body_side_part_count + i] = right[i];
    }
    return body;
}

}  // namespace modelling
}  // namespace unbound
