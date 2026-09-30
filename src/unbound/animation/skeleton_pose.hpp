#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

// A suit's skeleton (//unbound/modelling:suit `suitSkeleton`) in world space: one frame (joint
// position plus three axes) per bone, at rest along the horizontal heading or with the arms posed
// by `humanArmPoses`. Presentation only; no simulation code reads it.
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

namespace detail {

/// \brief The distance below which two unit directions count as the same (`|d1 - d0| <
///   1e-12`).
inline constexpr double k_same_direction_distance = 1e-12;

/// \brief How far above -1 the dot product of two unit directions must stay for them not to count
///   as opposite.
inline constexpr double k_opposite_direction_margin = 1e-12;

/// \brief `bone` as an index into `SkeletonPose::bones` and `Skeleton::joint`.
/// \pre `bone != Bone::k_count`.
[[nodiscard]] constexpr std::size_t boneIndex(Bone bone) { return static_cast<std::size_t>(bone); }

/// \brief `rest` with its three axes turned by the shortest rotation that takes the unit
///   direction `from` onto the unit direction `to`, and `origin` as its origin.
/// \pre `from` and `to` unit; `rest` orthonormal.
/// \detail When `|to - from| < 1e-12` the axes are exactly `rest`'s. When `dot(from, to) < -1 +
///   1e-12` the rotation is a half turn about `rest.right` (`v -> 2 * right * dot(right, v) -
///   v`). Otherwise, with `w = cross(from, to)` and `c = dot(from, to)`, each axis `v` becomes `v
///   * c + cross(w, v) + w * (dot(w, v) / (1 + c))` (Rodrigues' formula about `w`).
[[nodiscard]] inline BoneFrame turnedFrame(BoneFrame const& rest, Vec3<Length> const& origin,
                                           Vec3<double> const& from, Vec3<double> const& to) {
    BoneFrame frame = rest;
    frame.origin = origin;
    Vec3<double> const difference = to - from;
    if (dot(difference, difference) < k_same_direction_distance * k_same_direction_distance) {
        return frame;
    }
    double const cosine = dot(from, to);
    if (cosine < -1.0 + k_opposite_direction_margin) {
        auto const half_turned = [&](Vec3<double> const& axis) {
            return rest.right * (2.0 * dot(rest.right, axis)) - axis;
        };
        frame.right = half_turned(rest.right);
        frame.forward = half_turned(rest.forward);
        frame.up = half_turned(rest.up);
        return frame;
    }
    Vec3<double> const turn = cross(from, to);
    auto const turned = [&](Vec3<double> const& axis) {
        return axis * cosine + cross(turn, axis) + turn * (dot(turn, axis) / (1.0 + cosine));
    };
    frame.right = turned(rest.right);
    frame.forward = turned(rest.forward);
    frame.up = turned(rest.up);
    return frame;
}

/// \brief Writes one arm of `pose` from `arm`: the bones `upper_arm`, `forearm`, `hand` get the
///   origins `arm.shoulder`, `arm.elbow`, `arm.wrist` and the axes documented on `posedSkeleton`,
///   with `rest` the rest pose.
/// \pre `upper_arm`, `forearm`, `hand` are one side's arm bones; `rest`'s elbow differs from its
///   shoulder and wrist, and `arm`'s likewise.
inline void poseArm(SkeletonPose& pose, SkeletonPose const& rest, HumanArmPose const& arm,
                    Bone upper_arm, Bone forearm, Bone hand) {
    BoneFrame const& rest_upper_arm = rest.bones[boneIndex(upper_arm)];
    BoneFrame const& rest_forearm = rest.bones[boneIndex(forearm)];
    BoneFrame const& rest_hand = rest.bones[boneIndex(hand)];
    pose.bones[boneIndex(upper_arm)] = turnedFrame(
        rest_upper_arm, arm.shoulder, normalized(rest_forearm.origin - rest_upper_arm.origin),
        normalized(arm.elbow - arm.shoulder));
    BoneFrame const posed_forearm =
        turnedFrame(rest_forearm, arm.elbow, normalized(rest_hand.origin - rest_forearm.origin),
                    normalized(arm.wrist - arm.elbow));
    pose.bones[boneIndex(forearm)] = posed_forearm;
    BoneFrame posed_hand = posed_forearm;
    posed_hand.origin = arm.wrist;
    pose.bones[boneIndex(hand)] = posed_hand;
}

}  // namespace detail

/// \brief `state`'s skeleton at rest, facing the horizontal heading of `aim_dir`.
/// \pre `aim_dir` unit; `state.suit_type` valid.
/// \detail With `h = detail::headingBasis(aim_dir)` and `j = suitSkeleton(state.suit_type).joint`,
///   every bone `b` has `origin = detail::bodyPoint(state, h, j[b])` (that is `feet + h.right *
///   j[b].right + h.horizontal * j[b].forward + (0, 0, 1) * j[b].up` with `feet =
///   state.body.position`), `right = h.right`, `forward = h.horizontal`, `up = (0, 0, 1)`. For
///   `aim_dir == (1, 0, 0)`: `right = (0, -1, 0)`, `forward = (1, 0, 0)` and `origin = feet +
///   (j[b].forward, -j[b].right, j[b].up)`. Pitch-invariant: only the heading of `aim_dir`
///   matters, and a near-vertical `aim_dir` takes `headingBasis`'s fallback and stays finite.
///   Translating `state.body.position` translates every origin and leaves every axis unchanged.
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

/// \brief `state`'s skeleton for `aim` at `now`: the rest skeleton with both arms posed by
///   `humanArmPoses(state, aim, now)`.
/// \pre as `humanArmPoses` (`aim.frame` unit; `state.slots.current < k_inventory_slot_count`;
///   `state.suit_type` valid).
/// \detail Let `R = restSkeletonPose(state, aim.frame)` and `A = humanArmPoses(state, aim, now)`.
///   - `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`, `k_head` and the six leg bones equal `R`'s
///     (origin and axes, exactly).
///   - Per side, with `arm` that side's `HumanArmPose`: the upper arm's `origin` is
///     `arm.shoulder`, the forearm's `arm.elbow`, the hand's `arm.wrist`, each exactly.
///   - Arm axes. For the upper arm, `d0 = unit(R.forearm.origin - R.upper_arm.origin)` (its rest
///     direction) and `d1 = unit(arm.elbow - arm.shoulder)`; for the forearm, `d0 =
///     unit(R.hand.origin - R.forearm.origin)` and `d1 = unit(arm.wrist - arm.elbow)`. The bone's
///     axes are `R`'s axes turned by the shortest rotation that takes `d0` onto `d1` (about
///     `cross(d0, d1)`, by the angle between them). When `|d1 - d0| < 1e-12` the axes are exactly
///     `R`'s. When `dot(d0, d1) < -1 + 1e-12` (opposite) the rotation is a half turn about `R`'s
///     `right`. The hand's axes equal its forearm's.
///   Consequences: every frame is orthonormal and right-handed; an arm whose hold is `k_ready`
///   has all three of its bones equal to `R`'s (origins within 1e-9 mm, axes exactly); for every
///   arm, `forearm.origin - upper_arm.origin` is parallel to the upper arm's axes applied to its
///   rest direction, and likewise for the forearm. The roll of an arm bone about its own segment
///   is whatever the shortest rotation gives; no other roll is promised.
///   Heading covariance and translation: as `humanArmPoses`. Pure.
[[nodiscard]] inline SkeletonPose posedSkeleton(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now) {
    SkeletonPose const rest = restSkeletonPose(state, aim.frame);
    HumanArmPoses const arms = humanArmPoses(state, aim, now);
    SkeletonPose pose = rest;
    detail::poseArm(pose, rest, arms.left, Bone::k_left_upper_arm, Bone::k_left_forearm,
                    Bone::k_left_hand);
    detail::poseArm(pose, rest, arms.right, Bone::k_right_upper_arm, Bone::k_right_forearm,
                    Bone::k_right_hand);
    return pose;
}

}  // namespace unbound
