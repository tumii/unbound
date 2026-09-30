#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// The data of a posed skeleton (one frame per bone of //unbound/modelling:suit `suitSkeleton`) and
// its rest pose along the horizontal heading, plus the two maps every body-attached pose places
// through: a bone-frame direction to world space and a rest body-frame point carried rigidly by a
// bone. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief One posed bone in world space: `origin` is its joint; `right`, `forward`, `up` are unit,
///   mutually orthogonal, and right-handed in the body-frame sense (`cross(right, forward) ==
///   up`).
struct BoneFrame {
    Vec3<Length> origin{};
    Vec3<double> right{};
    Vec3<double> forward{};
    Vec3<double> up{};
};

/// \brief Every bone of one suit, indexed by `Bone`.
struct SkeletonPose {
    std::array<BoneFrame, k_bone_count> bones{};
};

/// \brief The world point of `local`, an offset from the bone's joint along the bone's axes:
///   `frame.origin + frame.right * local.right + frame.forward * local.forward + frame.up *
///   local.up`. `bonePoint(frame, {})` is `frame.origin` exactly.
[[nodiscard]] inline Vec3<Length> bonePoint(BoneFrame const& frame, FrameOffsetMm local) {
    return frame.origin + frame.right * MilliMeterF64{local.right} +
           frame.forward * MilliMeterF64{local.forward} + frame.up * MilliMeterF64{local.up};
}

/// \brief The world direction of `d`, a direction in a bone's own axes `(right, forward, up)`:
///   `frame.right * d.x + frame.forward * d.y + frame.up * d.z`. Unit when `d` is unit and `frame`
///   orthonormal; linear in `d`. For a frame whose axes are `h.right`, `h.horizontal` and `(0, 0,
///   1)` of a heading basis `h` (every bone of `restSkeletonPose`) this is the heading-frame
///   direction `h.right * d.x + h.horizontal * d.y + (0, 0, 1) * d.z`, bit for bit. Pure.
[[nodiscard]] inline Vec3<double> boneDirection(BoneFrame const& frame, Vec3<double> const& d) {
    return frame.right * d.x + frame.forward * d.y + frame.up * d.z;
}

/// \brief `state`'s skeleton at rest, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail With `h = detail::headingBasis(aim_dir)` and `j = suitSkeleton(state.suit_type).joint`,
///   every bone `b` has `origin = detail::bodyPoint(state, h, j[b])` (that is `feet + h.right *
///   j[b].right + h.horizontal * j[b].forward + (0, 0, 1) * j[b].up` with `feet =
///   state.body.position`), `right = h.right`, `forward = h.horizontal`, `up = (0, 0, 1)`. For
///   `aim_dir == (1, 0, 0)`: `right = (0, -1, 0)`, `forward = (1, 0, 0)` and `origin = feet +
///   (j[b].forward, -j[b].right, j[b].up)`. Pitch-invariant: only the heading of `aim_dir`
///   matters, and a near-vertical `aim_dir` takes `headingBasis`'s fallback and stays finite.
///   Two unit `aim_dir`s of the same heading and different pitch give the same pose up to the
///   rounding of normalizing their horizontal part (origins within 1e-9 mm, axes within 1e-12).
///   Translating `state.body.position` translates every origin and leaves every axis unchanged.
///   Turning the heading of `aim_dir` by an angle about world up rotates every origin about the
///   vertical line through the feet by that angle and every axis by that angle (`up` stays `(0,
///   0, 1)`).
[[nodiscard]] inline SkeletonPose restSkeletonPose(PlayerState const& state,
                                                   Vec3<double> const& aim_dir) {
    detail::HeadingBasis const heading = detail::headingBasis(aim_dir);
    Skeleton const& skeleton = suitSkeleton(state.suit_type);
    SkeletonPose pose;
    for (std::size_t i = 0; i < k_bone_count; ++i) {
        pose.bones[i] = BoneFrame{.origin = detail::bodyPoint(state, heading, skeleton.joint[i]),
                                  .right = heading.right,
                                  .forward = heading.horizontal,
                                  .up = Vec3<double>{0.0, 0.0, 1.0}};
    }
    return pose;
}

/// \brief Where the rest body-frame point `offset` is when it moves rigidly with `bone` of
///   `pose`: `bonePoint(pose.bones[bone], offset - suitSkeleton(suit).joint[bone])` (componentwise
///   difference, exact in integer mm).
/// \pre `suit` valid; `bone != Bone::k_count`.
/// \detail For `pose == restSkeletonPose(state, aim_dir)` of a `state` with that suit this is
///   `detail::bodyPoint(state, detail::headingBasis(aim_dir), offset)` within 1e-6 mm (the same
///   terms summed in a different order), for every bone; `offset == joint[bone]` gives
///   `pose.bones[bone].origin` exactly. Only `pose.bones[bone]` is read: moving any other bone
///   leaves the result unchanged, and turning or translating that bone's frame turns or translates
///   the result rigidly with it (its distance to the bone's origin is `|offset - joint[bone]|`
///   for an orthonormal frame). Pure.
[[nodiscard]] inline Vec3<Length> restPointOn(suit::SuitType suit, SkeletonPose const& pose,
                                              Bone bone, FrameOffsetMm offset) {
    FrameOffsetMm const joint = suitSkeleton(suit).joint[toUnderlying(bone)];
    return bonePoint(pose.bones[toUnderlying(bone)],
                     FrameOffsetMm{.right = offset.right - joint.right,
                                   .forward = offset.forward - joint.forward,
                                   .up = offset.up - joint.up});
}

}  // namespace unbound
