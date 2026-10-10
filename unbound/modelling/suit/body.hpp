#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/enum.hpp"
#include "unbound/common/fundamental_types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body_proportions.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/skeleton.hpp"

// A suit's mannequin as integer primitives in the body frame (origin at the feet,
// `right`/`forward` along the horizontal heading, `up` world up): the part
// data types, the bones that carry each part, the constexpr builders that turn proportions
// (body_proportions.hpp) and the rest skeleton (skeleton.hpp) into the core (un-inflated) and the
// drawn (inflated) layer, and the glowing eye orbs. The exact solids are body_solid.hpp; the
// per-suit table is in suit_geometry.hpp; the world-space pose is animation/body_pose.hpp.
namespace unbound {
inline namespace modelling {

/// \brief A body primitive's solid (exact definitions: `bodyPartOutsideMm`, body_solid.hpp).
///   `k_sphere`: centre `a`, `radius`. `k_ellipsoid`: centre `a`, semi-axes `half_extents` along
///   the frame axes. `k_capsule`: convex hull of sphere(`a`, `radius`) and sphere(`b`,
///   `end_radius`). `k_box`: rounded box centred on `a`, `half_extents.right` its top face's half
///   width, `taper_bottom_half_right` its bottom face's (0: equal to the top; may be wider),
///   `half_extents.forward` its top face's half depth, `taper_bottom_half_forward` its bottom
///   face's half depth (0: equal to the top's), edges rounded by `rounding`.
enum class BodyPartShape : U8 { k_sphere, k_ellipsoid, k_capsule, k_box };

/// \brief What a body part is: the eight centre parts (`k_head` .. `k_backpack`), then the eleven
///   parts of one side (`k_shoulder_joint` .. `k_foot`), in the order of the body-part table.
///   Renderers pick a part's tone by kind.
enum class BodyPartKind : U8 {
    k_head,
    k_jaw,
    k_neck,
    k_yoke,
    k_chest,
    k_abdomen,
    k_pelvis,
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
    k_ankle_joint,
    k_foot
};

/// \brief Which half of the body a part belongs to; `k_center` parts lie on the mirror plane.
enum class BodySide : U8 { k_center, k_left, k_right };

/// \brief One static primitive of a suit's body, in the body frame (origin at the feet,
///   `right`/`forward` along the horizontal heading, `up` world up). Unused fields are zero. `a`:
///   sphere, ellipsoid or box centre, or capsule axis start. `b`: capsule axis end. `radius`:
///   sphere; capsule at `a`. `end_radius`: capsule at `b` (equal to `radius` for a plain capsule).
///   `half_extents`: ellipsoid semi-axes; box half extents (outer sizes, axis-aligned in the body
///   frame). `taper_bottom_half_right`, `rounding`, `taper_bottom_half_forward`: box only (see
///   `BodyPartShape::k_box`).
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
    /// The bottom face's half depth of a box (0: equal to `half_extents.forward`; may differ from
    /// it either way). Box only; 0 for every other shape.
    MilliMeterI32 taper_bottom_half_forward{};
    constexpr bool operator==(BodyPart const&) const = default;
};

/// \brief Number of parts every suit's body has, in each layer: 8 centre parts (`k_head` ..
///   `k_backpack`), then 11 per side (`k_shoulder_joint` .. `k_foot`), left before right.
inline constexpr std::size_t k_body_part_max = 30;

/// \brief Number of parts per side (`k_shoulder_joint` .. `k_foot`).
inline constexpr std::size_t k_body_side_part_count = 11;

/// \brief Number of centre parts (`k_head` .. `k_backpack`).
inline constexpr std::size_t k_body_center_part_count = 8;

/// \brief The bones that carry one body part: `bone` places `a` (a sphere's, ellipsoid's or box's
///   centre, a capsule's start), `end_bone` places a capsule's `b`. For every other shape
///   `end_bone == bone`.
struct BodyPartBones {
    Bone bone;
    Bone end_bone;
    constexpr bool operator==(BodyPartBones const&) const = default;
};

/// \brief The bones of the part `kind` on `side`.
/// \pre `side == k_center` exactly for the eight centre kinds (`k_head` .. `k_backpack`), else
///   `k_left` or `k_right`; anything else is undefined.
/// \detail `k_head`, `k_jaw`: `{k_head, k_head}`. `k_neck`: `{k_neck, k_head}`. `k_yoke`,
///   `k_chest`, `k_backpack`: `{k_chest, k_chest}`. `k_abdomen`: `{k_abdomen, k_abdomen}`.
///   `k_pelvis`: `{k_pelvis, k_pelvis}`. On `side` (its upper arm, forearm, hand, thigh, shin,
///   foot): `k_shoulder_joint`: `{upper arm, upper arm}`; `k_upper_arm`: `{upper arm, forearm}`;
///   `k_elbow_joint`: `{forearm, forearm}`; `k_forearm`: `{forearm, hand}`; `k_hand`: `{hand,
///   hand}`; `k_hip_joint`: `{thigh, thigh}`; `k_thigh`: `{thigh, shin}`; `k_knee_joint`: `{shin,
///   shin}`; `k_shin`: `{shin, foot}`; `k_ankle_joint`, `k_foot`: `{foot, foot}`. The left side's
///   bones are `mirroredBone` of the right side's.
[[nodiscard]] constexpr BodyPartBones bodyPartBones(BodyPartKind kind, BodySide side) {
    BodyPartBones right_side{.bone = Bone::k_head, .end_bone = Bone::k_head};
    switch (kind) {
        case BodyPartKind::k_head:
        case BodyPartKind::k_jaw:
            break;
        case BodyPartKind::k_neck:
            right_side = {.bone = Bone::k_neck, .end_bone = Bone::k_head};
            break;
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_backpack:
            right_side = {.bone = Bone::k_chest, .end_bone = Bone::k_chest};
            break;
        case BodyPartKind::k_abdomen:
            right_side = {.bone = Bone::k_abdomen, .end_bone = Bone::k_abdomen};
            break;
        case BodyPartKind::k_pelvis:
            right_side = {.bone = Bone::k_pelvis, .end_bone = Bone::k_pelvis};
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
        case BodyPartKind::k_hand:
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
        case BodyPartKind::k_ankle_joint:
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
///   one, or the reverse; and, beyond the bone rule, for `k_chest` with `k_pelvis` (either order).
///   Symmetric; true for every part with itself. Siblings (two bones with the same parent) are not
///   adjacent: the two thighs, a thigh and the abdomen, the head and the chest are not.
/// \detail The chest-pelvis exception: the telescoped pelvis reaches `pelvis.rounding` into the
///   abdomen's span (`buildCoreBody`), so at full forward torso pitch the chest's lower edge meets
///   the
///   pelvis's rounded top; that contact is a structural relation of the torso, on every suit, not
///   a self-clip, and no bound on its depth is promised.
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
    return (first_kind == BodyPartKind::k_chest && second_kind == BodyPartKind::k_pelvis) ||
           (first_kind == BodyPartKind::k_pelvis && second_kind == BodyPartKind::k_chest);
}

/// \brief `part` grown by `delta`: sphere `radius + delta`; ellipsoid every semi-axis `+ delta`;
///   capsule `radius` and `end_radius` `+ delta`; box every half extent, `rounding` and a positive
///   `taper_bottom_half_right` and `taper_bottom_half_forward` `+ delta` (0 stays 0). `a`, `b`,
///   kind, side, shape unchanged. With `bodyPartOutsideMm` (body_solid.hpp) the grown solid is the
///   original's Minkowski sum with a ball of radius `delta` for the sphere, capsule and box.
/// \pre `delta >= 0`.
[[nodiscard]] constexpr BodyPart inflatedPart(BodyPart part, MilliMeterI32 delta) {
    switch (part.shape) {
        case BodyPartShape::k_sphere:
            part.radius += delta;
            break;
        case BodyPartShape::k_ellipsoid:
            part.half_extents = {.right = part.half_extents.right + delta,
                                 .forward = part.half_extents.forward + delta,
                                 .up = part.half_extents.up + delta};
            break;
        case BodyPartShape::k_capsule:
            part.radius += delta;
            part.end_radius += delta;
            break;
        case BodyPartShape::k_box:
            part.half_extents = {.right = part.half_extents.right + delta,
                                 .forward = part.half_extents.forward + delta,
                                 .up = part.half_extents.up + delta};
            part.rounding += delta;
            if (part.taper_bottom_half_right > 0 * mm) part.taper_bottom_half_right += delta;
            if (part.taper_bottom_half_forward > 0 * mm) part.taper_bottom_half_forward += delta;
            break;
    }
    return part;
}

/// \brief How much the drawn layer (`buildBody`) grows a core part of `kind`, for a suit whose
///   `BodyProportions::inflation` is `inflation`: the full `inflation` for `k_head` (the helmet)
///   and `k_foot`, so the drawn vertex and sole stay on the sim capsule's top and bottom; 0 for
///   `k_backpack` (never inflated); `inflation / 2` (truncated toward zero) for every other kind.
///   Pure.
/// \detail The halved parts are a look only; the clearance rules keep the full `inflation` (see
/// `buildBody`).
/// \pre `inflation >= 0`.
[[nodiscard]] constexpr MilliMeterI32 drawnInflation(BodyPartKind kind, MilliMeterI32 inflation) {
    switch (kind) {
        case BodyPartKind::k_head:
        case BodyPartKind::k_foot:
            return inflation;
        case BodyPartKind::k_backpack:
            return 0 * mm;
        case BodyPartKind::k_jaw:
        case BodyPartKind::k_neck:
        case BodyPartKind::k_yoke:
        case BodyPartKind::k_chest:
        case BodyPartKind::k_abdomen:
        case BodyPartKind::k_pelvis:
        case BodyPartKind::k_shoulder_joint:
        case BodyPartKind::k_upper_arm:
        case BodyPartKind::k_elbow_joint:
        case BodyPartKind::k_forearm:
        case BodyPartKind::k_hand:
        case BodyPartKind::k_hip_joint:
        case BodyPartKind::k_thigh:
        case BodyPartKind::k_knee_joint:
        case BodyPartKind::k_shin:
        case BodyPartKind::k_ankle_joint:
            break;
    }
    return inflation / 2;
}

/// \brief The clearance envelope of the core part `part` (a part of `buildCoreBody`) for a suit
///   whose `BodyProportions::inflation` is `inflation`: `part` itself for `k_backpack`, else
///   `inflatedPart(part, inflation)`. At or outside the drawn part (`buildBody` grows it by
///   `drawnInflation(part.kind, inflation) <= inflation`). Pure.
/// \pre `inflation >= 0`.
[[nodiscard]] constexpr BodyPart envelopePart(BodyPart const& part, MilliMeterI32 inflation) {
    return part.kind == BodyPartKind::k_backpack ? part : inflatedPart(part, inflation);
}

/// \brief One glowing eye orb in the body frame, carried by the head bone.
struct EyeOrb {
    FrameOffsetMm center;
    MilliMeterI32 radius;
    constexpr bool operator==(EyeOrb const&) const = default;
};

/// \brief The most helmet optics (eye orbs) a suit has (6 or 8 per suit,
///   `ArmorLayout::helmet_optics`).
inline constexpr std::size_t k_eye_orb_max = 8;

/// \brief Every eye orb's radius.
inline constexpr MilliMeterI32 k_eye_orb_radius = 10 * mm;

/// \brief How far the optics row spreads across the helmet's front: the outermost optic's `right`
///   is this percent of the seat ellipsoid's right semi-axis (the outer optics wrap about 45
///   degrees around the visor).
inline constexpr I32 k_eye_spread_percent = 70;

/// \brief How far forward of the helmet's centre the eye sits, in percent of the helmet's forward
///   semi-axis (the eye at its anatomical place, just behind
///   the optics row near the front of the head, not mid-head on the capsule axis). Three
///   quarters: a quarter of the semi-axis behind the helmet's front, inside the helmet.
inline constexpr I32 k_eye_forward_percent = 75;

/// \brief The eye's rest point in the body frame of proportions `p`: `(0, helmet_forward +
///   helmet_half.forward * k_eye_forward_percent / 100, eye_up)` -- on the mirror plane, at the
///   optics' height (`buildEyeOrbs` seats the optics at `up == eye_up`), behind the centre optic.
///   Pure, constexpr, integer arithmetic (`/` truncates toward zero). Reads only `helmet_forward`,
///   `helmet_half.forward` and `eye_up`.
/// \detail For every suit of the table the point lies strictly inside the helmet ellipsoid
///   (static_asserted in suit_geometry.hpp).
[[nodiscard]] constexpr FrameOffsetMm eyeRestPoint(BodyProportions const& p) {
    return FrameOffsetMm{
        .right = 0 * mm,
        .forward = p.helmet_forward + (p.helmet_half.forward * k_eye_forward_percent / 100),
        .up = p.eye_up};
}

/// \brief Up to `k_eye_orb_max` optics, the first `count` valid, left to right; the rest
///   value-initialised.
struct EyeOrbs {
    std::array<EyeOrb, k_eye_orb_max> orbs{};
    std::size_t count = 0;
    constexpr bool operator==(EyeOrbs const&) const = default;
};

}  // namespace modelling

namespace detail {

/// \brief The floor of the square root of `v` (the largest `r` with `r * r <= v`). Pure,
///   constexpr.
/// \pre `v >= 0`.
[[nodiscard]] constexpr I64 isqrtFloor(I64 v) {
    if (v <= 0) return 0;
    I64 low = 0;
    I64 high = v < 3037000499 ? v : 3037000499;
    while (low < high) {
        I64 const middle = low + ((high - low + 1) / 2);
        if (middle <= v / middle) {
            low = middle;
        } else {
            high = middle - 1;
        }
    }
    return low;
}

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
                    .rounding = 0 * mm,
                    .taper_bottom_half_forward = 0 * mm};
}

/// \brief An ellipsoid part.
[[nodiscard]] constexpr BodyPart bodyEllipsoid(BodyPartKind kind, BodySide side,
                                               FrameOffsetMm center, FrameOffsetMm semi_axes) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = BodyPartShape::k_ellipsoid,
                    .a = center,
                    .b = {},
                    .radius = 0 * mm,
                    .end_radius = 0 * mm,
                    .half_extents = semi_axes,
                    .taper_bottom_half_right = 0 * mm,
                    .rounding = 0 * mm,
                    .taper_bottom_half_forward = 0 * mm};
}

/// \brief A (conic) capsule part along `a`-`b`, `radii.start` at `a`, `radii.end` at `b`.
[[nodiscard]] constexpr BodyPart bodyCapsule(BodyPartKind kind, BodySide side, FrameOffsetMm a,
                                             FrameOffsetMm b, TaperedRadius radii) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = BodyPartShape::k_capsule,
                    .a = a,
                    .b = b,
                    .radius = radii.start,
                    .end_radius = radii.end,
                    .half_extents = {},
                    .taper_bottom_half_right = 0 * mm,
                    .rounding = 0 * mm,
                    .taper_bottom_half_forward = 0 * mm};
}

/// \brief A rounded (tapered) box part.
[[nodiscard]] constexpr BodyPart bodyBox(BodyPartKind kind, BodySide side, FrameOffsetMm center,
                                         FrameOffsetMm half_extents,
                                         MilliMeterI32 bottom_half_right, MilliMeterI32 rounding) {
    return BodyPart{.kind = kind,
                    .side = side,
                    .shape = BodyPartShape::k_box,
                    .a = center,
                    .b = {},
                    .radius = 0 * mm,
                    .end_radius = 0 * mm,
                    .half_extents = half_extents,
                    .taper_bottom_half_right = bottom_half_right,
                    .rounding = rounding,
                    .taper_bottom_half_forward = 0 * mm};
}

/// \brief The torso block `block` spanning the heights `bottom_up` .. `top_up` on the centre
///   line: centre `(0, 0, (bottom_up + top_up) / 2)`, half extents `(top_half_right,
///   half_forward, (top_up - bottom_up + 1) / 2)` (rounded up), bottom half width
///   `bottom_half_right`, bottom half depth `bottom_half_forward` (the part's
///   `taper_bottom_half_forward`), its rounding. `buildCoreBody` passes tops that reach into the
///   block above (a telescoping torso), so neighbouring blocks overlap.
[[nodiscard]] constexpr BodyPart torsoBox(BodyPartKind kind, TorsoBlock const& block,
                                          MilliMeterI32 bottom_up, MilliMeterI32 top_up) {
    BodyPart part = bodyBox(kind, BodySide::k_center,
                            {.right = 0 * mm, .forward = 0 * mm, .up = (bottom_up + top_up) / 2},
                            {.right = block.top_half_right,
                             .forward = block.half_forward,
                             .up = (top_up - bottom_up + 1 * mm) / 2},
                            block.bottom_half_right, block.rounding);
    part.taper_bottom_half_forward = block.bottom_half_forward;
    return part;
}

/// \brief `part` moved to the left side: `side = k_left`, `a` and `b` `mirroredAcrossRight`,
///   everything else unchanged.
[[nodiscard]] constexpr BodyPart mirroredToLeft(BodyPart part) {
    part.side = BodySide::k_left;
    part.a = mirroredAcrossRight(part.a);
    part.b = mirroredAcrossRight(part.b);
    return part;
}

/// \brief The eleven right-side core parts of `p`, in `k_shoulder_joint` .. `k_foot` order, with
///   their joints read from `skeleton` (`buildSkeleton` of `p`).
[[nodiscard]] constexpr std::array<BodyPart, k_body_side_part_count> rightSideParts(
    BodyProportions const& p, Skeleton const& skeleton) {
    BodySide const r = BodySide::k_right;
    FrameOffsetMm const shoulder = skeleton.joint[toUnderlying(Bone::k_right_upper_arm)];
    FrameOffsetMm const elbow = skeleton.joint[toUnderlying(Bone::k_right_forearm)];
    FrameOffsetMm const wrist = skeleton.joint[toUnderlying(Bone::k_right_hand)];
    FrameOffsetMm const hip = skeleton.joint[toUnderlying(Bone::k_right_thigh)];
    FrameOffsetMm const knee = skeleton.joint[toUnderlying(Bone::k_right_shin)];
    FrameOffsetMm const ankle = skeleton.joint[toUnderlying(Bone::k_right_foot)];
    FrameOffsetMm const palm{.right = wrist.right,
                             .forward = wrist.forward + buildHand(p).wrist_to_palm,
                             .up = wrist.up};
    FrameOffsetMm const foot{
        .right = p.hip_half_width, .forward = p.foot_forward, .up = p.inflation + p.foot_half.up};
    return {{
        bodySphere(BodyPartKind::k_shoulder_joint, r, shoulder, p.shoulder_joint_radius),
        bodyCapsule(BodyPartKind::k_upper_arm, r, shoulder, elbow, p.upper_arm_radius),
        bodySphere(BodyPartKind::k_elbow_joint, r, elbow, p.elbow_joint_radius),
        bodyCapsule(BodyPartKind::k_forearm, r, elbow, wrist, p.forearm_radius),
        bodyEllipsoid(BodyPartKind::k_hand, r, palm, p.hand_half),
        bodySphere(BodyPartKind::k_hip_joint, r, hip, p.hip_joint_radius),
        bodyCapsule(BodyPartKind::k_thigh, r, hip, knee, p.thigh_radius),
        bodySphere(BodyPartKind::k_knee_joint, r, knee, p.knee_joint_radius),
        bodyCapsule(BodyPartKind::k_shin, r, knee, ankle, p.shin_radius),
        bodySphere(BodyPartKind::k_ankle_joint, r, ankle, p.ankle_joint_radius),
        bodyBox(BodyPartKind::k_foot, r, foot, p.foot_half, 0 * mm, p.foot_rounding),
    }};
}

}  // namespace detail

inline namespace modelling {

/// \brief The un-inflated mannequin of `p`: `k_body_part_max` parts, the 8 centre parts in kind
///   order, then the 11 left parts, then the 11 right parts (each side in kind order). Pure,
///   constexpr, integer arithmetic (`/` truncates toward zero).
/// \detail With `j = buildSkeleton(p).joint`, `δ = inflation`, `S = stature`, as `(right,
///   forward, up)` and for the right side (the left is its `mirroredAcrossRight`, same sizes):
///   - head: ellipsoid at `(0, helmet_forward, δ + S - helmet_half.up)`, semi-axes `helmet_half`.
///   - jaw: box at `(0, jaw_forward, chin_up + jaw_half.up)`, half `jaw_half`, bottom half width
///     `jaw_bottom_half_right`, rounding `jaw_rounding`.
///   - neck: capsule `j[k_neck]` to `j[k_head]`, both radii `neck_radius`.
///   - yoke: box at `(0, yoke_forward, yoke_bottom_up + yoke_half.up)`, half `yoke_half`, bottom
///     half width `yoke_bottom_half_right` (wider than its top), rounding `yoke_rounding`.
///   - chest: the torso block `chest` spanning `chest_joint_up .. shoulder_up`; abdomen: `abdomen`
///     spanning `abdomen_joint_up .. chest_joint_up + abdomen.rounding`; pelvis: `pelvis` spanning
///     `crotch_up .. abdomen_joint_up + pelvis.rounding`. Each as `torsoBox`: centre `(0, 0,
///     (bottom + top) / 2)`, half `(top_half_right, half_forward, (top - bottom + 1) / 2)`, bottom
///     half width `bottom_half_right`, its rounding. So the abdomen reaches `abdomen.rounding` into
///     the chest and the pelvis `pelvis.rounding` into the abdomen (a telescoping torso). With the
///     table's clauses P1 and P3 (`k_suit_geometries`), at each seam height (`chest_joint_up`,
///     `abdomen_joint_up`) every point on the two horizontal axes, `(x, 0, seam)` with `|x| <= w -
///     1` and `(0, y, seam)` with `|y| <= d - 1`, lies inside the union of the two blocks. Here `w`
///     is the lower block's half width at the seam (its taper interpolated linearly between its
///     bottom and top faces) and `d` its `half_forward`. Off the axes the blocks' rounded vertical
///     edges cut the corners: `(w - 1, d - 1, seam)` is not promised (it lies 15 to 34 mm outside
///     on the shipped rows). The seam is not groove-free either: the lower block's straight wall
///     ends at the seam, where its own rounded top edge begins, so just above the seam the union's
///     front and back fall back by a measured residual (core 1.5 to 2.3 mm at the chest seam, 5.4
///     to 6.0 mm at the abdomen seam; drawn 0 to 0.6 and 3.7 to 4.2 mm; none across the width),
///     measured, not promised.
///   - backpack: box at `(0, L.backpack_forward, L.backpack_center_up)` (`L = bodyLandmarks(p)`),
///     half `(backpack_top_half_right, backpack_half_forward, (L.backpack_top - L.backpack_bottom)
///     / 2)`, bottom half width `backpack_bottom_half_right`, rounding `backpack_rounding`.
///   - shoulder joint: sphere at `j[upper arm]`, `shoulder_joint_radius`; upper arm: capsule
///     `j[upper arm]` to `j[forearm]`, `upper_arm_radius.start` to `.end`; elbow joint: sphere at
///     `j[forearm]`, `elbow_joint_radius`; forearm: capsule `j[forearm]` to `j[hand]`,
///     `forearm_radius.start` to `.end`; hand: ellipsoid at `j[hand] + (0,
///     buildHand(p).wrist_to_palm, 0)`, semi-axes `hand_half`.
///   - hip joint: sphere at `j[thigh]`, `hip_joint_radius`; thigh: capsule `j[thigh]` to `j[shin]`,
///     `thigh_radius`; knee joint: sphere at `j[shin]`, `knee_joint_radius`; shin: capsule
///     `j[shin]` to `j[foot]`, `shin_radius`; ankle joint: sphere at `j[foot]`,
///     `ankle_joint_radius`; foot: box at `(hip_half_width, foot_forward, δ + foot_half.up)`, half
///     `foot_half`, bottom half width 0 (untapered), rounding `foot_rounding` (its bottom on the
///     core sole, `up == δ`).
///   So every capsule has `a == j[bones.bone]` and `b == j[bones.end_bone]` and every `k_*_joint`
///   sphere `a == j[bones.bone]` (`bones = bodyPartBones(kind, side)`); unused fields are zero.
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildCoreBody(
    BodyProportions const& p) {
    BodyLandmarks const land = bodyLandmarks(p);
    Skeleton const skeleton = buildSkeleton(p);
    BodySide const c = BodySide::k_center;
    std::array<BodyPart, k_body_part_max> body{};
    body[0] = detail::bodyEllipsoid(BodyPartKind::k_head, c, land.head_center, p.helmet_half);
    body[1] = detail::bodyBox(
        BodyPartKind::k_jaw, c,
        {.right = 0 * mm, .forward = p.jaw_forward, .up = p.chin_up + p.jaw_half.up}, p.jaw_half,
        p.jaw_bottom_half_right, p.jaw_rounding);
    body[2] = detail::bodyCapsule(
        BodyPartKind::k_neck, c, skeleton.joint[toUnderlying(Bone::k_neck)],
        skeleton.joint[toUnderlying(Bone::k_head)], {.start = p.neck_radius, .end = p.neck_radius});
    body[3] = detail::bodyBox(
        BodyPartKind::k_yoke, c,
        {.right = 0 * mm, .forward = p.yoke_forward, .up = p.yoke_bottom_up + p.yoke_half.up},
        p.yoke_half, p.yoke_bottom_half_right, p.yoke_rounding);
    body[4] = detail::torsoBox(BodyPartKind::k_chest, p.chest, p.chest_joint_up, p.shoulder_up);
    body[5] = detail::torsoBox(BodyPartKind::k_abdomen, p.abdomen, p.abdomen_joint_up,
                               p.chest_joint_up + p.abdomen.rounding);
    body[6] = detail::torsoBox(BodyPartKind::k_pelvis, p.pelvis, p.crotch_up,
                               p.abdomen_joint_up + p.pelvis.rounding);
    body[7] = detail::bodyBox(
        BodyPartKind::k_backpack, c,
        {.right = 0 * mm, .forward = land.backpack_forward, .up = land.backpack_center_up},
        {.right = p.backpack_top_half_right,
         .forward = p.backpack_half_forward,
         .up = (land.backpack_top - land.backpack_bottom) / 2},
        p.backpack_bottom_half_right, p.backpack_rounding);
    std::array<BodyPart, k_body_side_part_count> const right = detail::rightSideParts(p, skeleton);
    for (std::size_t i = 0; i < k_body_side_part_count; ++i) {
        body[k_body_center_part_count + i] = detail::mirroredToLeft(right[i]);
        body[k_body_center_part_count + k_body_side_part_count + i] = right[i];
    }
    return body;
}

/// \brief The drawn mannequin: every part of `buildCoreBody(p)` passed through
///   `inflatedPart(part, drawnInflation(part.kind, p.inflation))`: the helmet and the feet by the
///   full `inflation` (the drawn vertex is at `2 * inflation + stature`, the drawn sole at `up ==
///   0`), the backpack unchanged (equal to the core's), every other part by half of it. Pure,
///   constexpr.
/// \detail The drawn body is therefore not "core + inflation" everywhere: that rule holds only for
///   the helmet and the feet. Consumers that keep something outside the body (`bodyLandmarks`'s
///   `chest_front`, `head_front`, `head_reach`, the stow plane, the wrist laser box,
///   the forearm rest offset, the swing anchor, the steep standoff) keep reading core sizes plus
///   the full `inflation`, an envelope at least as large as every drawn part (`envelopePart`).
/// \todo ISSUE 26-09-28-07 Close mesh-mode test gaps and code nits
[[nodiscard]] constexpr std::array<BodyPart, k_body_part_max> buildBody(BodyProportions const& p) {
    std::array<BodyPart, k_body_part_max> body = buildCoreBody(p);
    for (BodyPart& part : body) part = inflatedPart(part, drawnInflation(part.kind, p.inflation));
    return body;
}

/// \brief The helmet optics row of `p`: `count` optics of radius
///   `k_eye_orb_radius` at `up == eye_up`, seated on the helmet ellipsoid of semi-axes `helmet_half
///   + seat_inflation` about `(0, helmet_forward, ·)`. With `A = helmet_half.right +
///   seat_inflation`, `B = helmet_half.forward + seat_inflation`, `w = A * k_eye_spread_percent /
///   100`: for `i < count / 2`, `right_i = -(w - i * 2w / (count - 1))`; for the rest `right_i =
///   -right_{count - 1 - i}` (an exact mirror); `forward_i = helmet_forward + B * isqrt(A^2 -
///   right_i^2) / A - k_eye_orb_radius / 2` (each optic on the helmet's horizontal section through
///   its centre, half a radius in). `right` is strictly increasing exactly when `2w >= count - 1`.
///   Entries at and past `count` are value-initialised. Pure, constexpr, integer arithmetic (`/`
///   truncates toward zero, `isqrt` the floor square root, `detail::isqrtFloor`).
/// \pre `count` even, `2 <= count <= k_eye_orb_max`; `0 <= seat_inflation`.
[[nodiscard]] constexpr EyeOrbs buildEyeOrbs(BodyProportions const& p, std::size_t count,
                                             MilliMeterI32 seat_inflation) {
    I64 const a = (p.helmet_half.right + seat_inflation).numerical_value_in(mm);
    I64 const b = (p.helmet_half.forward + seat_inflation).numerical_value_in(mm);
    I64 const w = a * k_eye_spread_percent / 100;
    auto const n = static_cast<I64>(count);
    EyeOrbs row{};
    row.count = count;
    for (std::size_t i = 0; i < count / 2; ++i) {
        I64 const right = -(w - (static_cast<I64>(i) * 2 * w / (n - 1)));
        I64 const forward = b * detail::isqrtFloor((a * a) - (right * right)) / a;
        FrameOffsetMm const left_center{
            .right = static_cast<I32>(right) * mm,
            .forward = p.helmet_forward + (static_cast<I32>(forward) * mm) - (k_eye_orb_radius / 2),
            .up = p.eye_up};
        row.orbs[i] = EyeOrb{.center = left_center, .radius = k_eye_orb_radius};
        row.orbs[count - 1 - i] =
            EyeOrb{.center = mirroredAcrossRight(left_center), .radius = k_eye_orb_radius};
    }
    return row;
}

}  // namespace modelling
}  // namespace unbound
