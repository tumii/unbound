#pragma once

#include <array>
#include <cstddef>
#include <span>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// A suit's static body (//unbound/modelling:suit `suitBody`) placed in world space through the
// frames of its skeleton (skeleton_pose.hpp): at rest at a player's feet along the horizontal
// heading, or with the arms posed. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief One body part in world space. Sphere: centre `a`. Capsule/cylinder: axis `a` to `b`.
///   Box: `box` (centre, heading-frame basis, `half_extents` in the `WeaponBoxPose` convention
///   x = right, y = up, z = forward). `radius` is zero for a box. A sphere's or box's `b` is the
///   feet (`bodyPoint` of the zero offset, see `bodyPartPoses`); `box` is default (zero) for every
///   shape but a box. `taper_bottom_half_right`: the part's own (`BodyPart`), as a length, for a
///   box; zero otherwise. `frame_*`: the posed frame of the part's bone (PLAN-suit-mesh-pipeline),
///   in which the part's generated mesh is rigid.
struct BodyPartPose {
    BodyPartKind kind = BodyPartKind::k_head;
    BodySide side = BodySide::k_center;
    BodyPartShape shape = BodyPartShape::k_sphere;
    Vec3<Length> a{};
    Vec3<Length> b{};
    Length radius{};
    Length end_radius{};
    WeaponBoxPose box{};
    Length taper_bottom_half_right{};
    Length rounding{};
    /// The posed frame of the part's bone (`bodyPartBones(kind, side).bone`): its joint and its
    /// unit, orthogonal axes. A part's mesh is rigid in this frame.
    Vec3<Length> frame_origin{};
    Vec3<double> frame_right{};
    Vec3<double> frame_forward{};
    Vec3<double> frame_up{};
};

/// \brief `count` valid entries of `parts`, in `suitBody` order.
struct BodyPartPoses {
    std::array<BodyPartPose, k_body_part_max> parts{};
    std::size_t count = 0;
};

namespace detail {

/// \brief `point - origin`, componentwise.
[[nodiscard]] constexpr FrameOffsetMm offsetFrom(FrameOffsetMm point, FrameOffsetMm origin) {
    return FrameOffsetMm{.right = point.right - origin.right,
                         .forward = point.forward - origin.forward,
                         .up = point.up - origin.up};
}

}  // namespace detail

/// \brief The body parts of `state`'s suit placed on `pose`, in `suitBody` order.
/// \pre `state.suit_type` valid.
/// \detail For each part of `suitBody(state.suit_type)`, with `bones = bodyPartBones(part.kind,
///   part.side)`, `j = suitSkeleton(state.suit_type).joint`, `F = pose.bones[bones.bone]` and `E =
///   pose.bones[bones.end_bone]` (`x - y` of two `FrameOffsetMm` is componentwise):
///   - `kind`, `side`, `shape` and `radius` are the part's.
///   - `a = bonePoint(F, part.a - j[bones.bone])`.
///   - capsule or cylinder: `b = bonePoint(E, part.b - j[bones.end_bone])`, which is `E.origin`
///     for every part of `suitBody` (a segment ends on its end bone's joint).
///   - sphere or box: `b` is the feet, `state.body.position` (unchanged legacy field).
///   - box: `box.center = a`, `box.right = F.right`, `box.forward = F.forward`, `box.up = F.up`,
///     `box.half_extents = weaponFrameVec(part.half_extents)`, `taper_bottom_half_right` the
///     part's; every other shape leaves `box` default and `taper_bottom_half_right` zero.
///   - every shape: `frame_origin = F.origin`, `frame_right = F.right`, `frame_forward =
///     F.forward`, `frame_up = F.up`.
///   `count == k_body_part_max`. The frames of `pose` are used as given and not checked: a frame
///   that is not orthonormal gives points and box axes that follow its axes as they are (a
///   sheared or scaled body), never an error.
[[nodiscard]] inline BodyPartPoses bodyPartPosesOn(PlayerState const& state,
                                                   SkeletonPose const& pose) {
    std::span<BodyPart const> const body = suitBody(state.suit_type);
    Skeleton const& skeleton = suitSkeleton(state.suit_type);
    Vec3<Length> const feet{state.body.position.x, state.body.position.y, state.body.position.z};
    BodyPartPoses poses;
    for (BodyPart const& part : body) {
        BodyPartBones const bones = bodyPartBones(part.kind, part.side);
        std::size_t const bone = toUnderlying(bones.bone);
        std::size_t const end_bone = toUnderlying(bones.end_bone);
        BoneFrame const& frame = pose.bones[bone];
        bool const segment =
            part.shape == BodyPartShape::k_capsule || part.shape == BodyPartShape::k_cylinder;
        BodyPartPose& placed = poses.parts[poses.count];
        placed.kind = part.kind;
        placed.side = part.side;
        placed.shape = part.shape;
        placed.a = bonePoint(frame, detail::offsetFrom(part.a, skeleton.joint[bone]));
        placed.b = segment ? bonePoint(pose.bones[end_bone],
                                       detail::offsetFrom(part.b, skeleton.joint[end_bone]))
                           : feet;
        placed.radius = MilliMeterF64{part.radius};
        placed.end_radius = MilliMeterF64{part.end_radius};
        if (part.shape == BodyPartShape::k_box || part.shape == BodyPartShape::k_ellipsoid) {
            placed.box = WeaponBoxPose{placed.a, frame.forward, frame.right, frame.up,
                                       weaponFrameVec(part.half_extents)};
        }
        if (part.shape == BodyPartShape::k_box) {
            placed.taper_bottom_half_right = MilliMeterF64{part.taper_bottom_half_right};
            placed.rounding = MilliMeterF64{part.rounding};
        }
        placed.frame_origin = frame.origin;
        placed.frame_right = frame.right;
        placed.frame_forward = frame.forward;
        placed.frame_up = frame.up;
        ++poses.count;
    }
    return poses;
}

/// \brief `state`'s static body in world space, facing the horizontal heading of `aim_dir`:
///   `bodyPartPosesOn(state, restSkeletonPose(state, aim_dir))`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail For each `suitBody(state.suit_type)` part, with `heading =
///   detail::headingBasis(aim_dir)`: every point (`a`, and `b` of a capsule or cylinder) is
///   the point `detail::bodyPoint` places at `heading` for the part's body-frame offset (`part.a` /
///   `part.b`), within 1e-6 mm; for a sphere or box `b` is the feet (`bodyPoint` of the zero
///   offset, `state.body.position`, exactly). `radius` is the part's own, `kind`/`side`/`shape`
///   are copied. A box gets `box.center = a`, `box.forward = heading.horizontal`, `box.right =
///   heading.right`, `box.up = world up (0, 0, 1)`, `box.half_extents =
///   weaponFrameVec(part.half_extents)` and copies `taper_bottom_half_right`; every other shape
///   leaves `box` default and `taper_bottom_half_right` zero. `count == k_body_part_max`, in
///   `suitBody` order. Pitch-invariant (only the heading matters; a near-vertical `aim_dir` takes
///   `headingBasis`'s fallback and stays finite). Rigid: rotating the heading by an angle rotates
///   every point about the vertical line through the feet by that angle; translating
///   `body.position` translates every point.
[[nodiscard]] inline BodyPartPoses bodyPartPoses(PlayerState const& state,
                                                 Vec3<double> const& aim_dir) {
    return bodyPartPosesOn(state, restSkeletonPose(state, aim_dir));
}

/// \brief The body moved by `motion` with the human arms posed by `humanArmPoses(state, aim, now,
///   motion)`: `bodyPartPosesOn(state, posedSkeleton(state, aim, now, motion))`. Per side,
///   `k_shoulder_joint` is the sphere at the shoulder, `k_upper_arm` the capsule shoulder -> elbow,
///   `k_elbow_joint` the sphere at the elbow, `k_forearm` the capsule elbow -> wrist,
///   `k_wrist_joint` the sphere at the wrist, each exactly `humanArmPoses`' points. Radii, kinds,
///   sides, order and every other part equal `bodyPartPoses(state, aim.frame)`'s.
/// \pre as `bodyPartPoses` and `humanArmPoses` (every field of `motion` finite).
/// \detail When both arms are `k_ready` and `motion` is zero the result equals
///   `bodyPartPoses(state, aim.frame)` within 1e-6 mm. A sphere's `b` stays the feet, as in
///   `bodyPartPoses`. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is what the function returned
///   before this parameter existed; every reach and clearance statement above is for the zero
///   motion. Every part that is not an arm part (`k_shoulder_joint` .. `k_wrist_joint` of either
///   side) is `bodyPartPosesOn(state, torsoSkeletonPose(state, aim.frame, motion))`'s; so
///   `head_pitch` moves only the parts on the head bone.
[[nodiscard]] inline BodyPartPoses posedBodyPartPoses(PlayerState const& state,
                                                      WeaponAim const& aim, TickPoint now,
                                                      BodyMotion const& motion = {}) {
    return bodyPartPosesOn(state, posedSkeleton(state, aim, now, motion));
}

}  // namespace unbound
