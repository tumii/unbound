#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/body_frame.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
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

/// \brief The length (as a plain number: mm for a segment, 1 for a unit vector's part) below
///   which a vector has no usable direction.
inline constexpr double k_degenerate_direction_length = 1e-9;

/// \brief The length below which the part of an axis orthogonal to a direction is too short to
///   serve as a half-turn axis.
inline constexpr double k_half_turn_axis_min_length = 1e-6;

/// \brief `v` mirrored through the plane whose unit normal is `normal`: `v - 2 * normal *
///   dot(normal, v)`.
/// \pre `normal` unit.
[[nodiscard]] inline Vec3<double> reflected(Vec3<double> const& v, Vec3<double> const& normal) {
    return v - normal * (2.0 * dot(normal, v));
}

/// \brief `v` turned by the shortest rotation that takes the unit direction `from` onto the unit
///   direction `to`.
/// \pre `from` and `to` unit and not opposite (`|from + to| > 1e-6`).
/// \detail Two mirrorings: through the plane normal to `from`, then through the plane normal to
///   `unit(from + to)`. Their product is the rotation about `cross(from, to)` by the angle
///   between them; it is orthogonal to rounding for every such pair, and the identity when `from
///   == to`.
[[nodiscard]] inline Vec3<double> shortestTurned(Vec3<double> const& v, Vec3<double> const& from,
                                                 Vec3<double> const& to) {
    return reflected(reflected(v, from), normalized(from + to));
}

/// \brief The unit axis of the half turn `posedSkeleton` documents for opposite directions: the
///   part of `rest.right` orthogonal to `from`, normalized; when that part is shorter than 1e-6,
///   the part of `rest.forward` orthogonal to `from`, normalized.
/// \pre `from` unit; `rest` orthonormal.
[[nodiscard]] inline Vec3<double> halfTurnAxis(BoneFrame const& rest, Vec3<double> const& from) {
    Vec3<double> const across_right = rest.right - from * dot(from, rest.right);
    if (dot(across_right, across_right) >=
        k_half_turn_axis_min_length * k_half_turn_axis_min_length) {
        return normalized(across_right);
    }
    return normalized(rest.forward - from * dot(from, rest.forward));
}

/// \brief `rest` with `origin` as its origin and its three axes turned by the rotation
///   `posedSkeleton` documents for the rest segment `rest_segment` and the posed segment
///   `posed_segment`.
/// \pre `rest` orthonormal; `rest_segment` longer than 1e-9 mm.
/// \detail A `posed_segment` shorter than 1e-9 mm keeps `rest`'s axes. Otherwise, with `d0 =
///   unit(rest_segment)` and `d1 = unit(posed_segment)`: `|d1 - d0| < 1e-12` keeps `rest`'s axes
///   exactly; `dot(d0, d1) < -1 + 1e-12` is a half turn about `halfTurnAxis(rest, d0)` (`v -> 2 *
///   k * dot(k, v) - v`, which takes `d0` onto `-d0`) followed by `shortestTurned(., -d0, d1)`;
///   every other pair is `shortestTurned(., d0, d1)`.
[[nodiscard]] inline BoneFrame turnedFrame(BoneFrame const& rest, Vec3<Length> const& origin,
                                           Vec3<Length> const& rest_segment,
                                           Vec3<Length> const& posed_segment) {
    BoneFrame frame = rest;
    frame.origin = origin;
    if (magnitude(posed_segment) < k_degenerate_direction_length * mm) return frame;
    Vec3<double> const from = normalized(rest_segment);
    Vec3<double> const to = normalized(posed_segment);
    Vec3<double> const difference = to - from;
    if (dot(difference, difference) < k_same_direction_distance * k_same_direction_distance) {
        return frame;
    }
    if (dot(from, to) < -1.0 + k_opposite_direction_margin) {
        Vec3<double> const axis = halfTurnAxis(rest, from);
        auto const turned = [&](Vec3<double> const& v) {
            return shortestTurned(axis * (2.0 * dot(axis, v)) - v, -from, to);
        };
        frame.right = turned(rest.right);
        frame.forward = turned(rest.forward);
        frame.up = turned(rest.up);
        return frame;
    }
    frame.right = shortestTurned(rest.right, from, to);
    frame.forward = shortestTurned(rest.forward, from, to);
    frame.up = shortestTurned(rest.up, from, to);
    return frame;
}

/// \brief Writes one arm of `pose` from `arm`: the bones `upper_arm`, `forearm`, `hand` get the
///   origins `arm.shoulder`, `arm.elbow`, `arm.wrist` and the axes documented on `posedSkeleton`,
///   with `rest` the rest pose; the hand takes `arm`'s hand axes.
/// \pre `upper_arm`, `forearm`, `hand` are one side's arm bones; `rest`'s elbow differs from its
///   shoulder and wrist.
inline void poseArm(SkeletonPose& pose, SkeletonPose const& rest, HumanArmPose const& arm,
                    Bone upper_arm, Bone forearm, Bone hand) {
    BoneFrame const& rest_upper_arm = rest.bones[toUnderlying(upper_arm)];
    BoneFrame const& rest_forearm = rest.bones[toUnderlying(forearm)];
    BoneFrame const& rest_hand = rest.bones[toUnderlying(hand)];
    pose.bones[toUnderlying(upper_arm)] =
        turnedFrame(rest_upper_arm, arm.shoulder, rest_forearm.origin - rest_upper_arm.origin,
                    arm.elbow - arm.shoulder);
    BoneFrame const posed_forearm = turnedFrame(
        rest_forearm, arm.elbow, rest_hand.origin - rest_forearm.origin, arm.wrist - arm.elbow);
    pose.bones[toUnderlying(forearm)] = posed_forearm;
    pose.bones[toUnderlying(hand)] = BoneFrame{.origin = arm.wrist,
                                               .right = cross(arm.hand_forward, arm.hand_up),
                                               .forward = arm.hand_forward,
                                               .up = arm.hand_up};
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
///     `R`'s. When `dot(d0, d1) < -1 + 1e-12` (opposite) the rotation is a half turn about `k`,
///     followed by the shortest rotation that takes `-d0` onto `d1` (at most about 1.5e-6 rad),
///     where `k` is `R`'s `right` with its `d0` component removed, normalized (`unit(right - d0 *
///     dot(d0, right))`), or, when that part is shorter than 1e-6, `R`'s `forward` treated the
///     same way. `k` is orthogonal to `d0`, so the half turn takes `d0` onto `-d0`.
///   - Hand axes. The hand's axes are that arm's `hand_forward`, `hand_up` and `right =
///     cross(hand_forward, hand_up)` (orthonormal within 1e-9 and right-handed, `humanArmPoses`);
///     they do not depend on the forearm's.
///   - Zero-length segments. `humanArmPoses` does not produce them for a `k_ready` arm (the ready
///     pose's segment lengths are positive on every suit, static_asserted on `suitBody`) or for a
///     solved arm (`solveTwoBone` keeps `|elbow - shoulder| == upper_arm_length` and `|wrist -
///     elbow| == forearm_length`, both positive); only the reload blend windows carry no length
///     bound. Should a posed upper arm or forearm be shorter than 1e-9 mm, its bone keeps `R`'s
///     axes (origins still exactly `arm`'s), so the result is always finite.
///   Consequences: every frame is orthonormal and right-handed within 1e-9 for every posed
///   direction, the opposite one included; an arm whose hold is `k_ready` has its upper arm and
///   forearm equal to `R`'s (origins within 1e-9 mm, axes exactly) and its hand at `R`'s hand
///   origin (within 1e-9 mm) with the ready hand's axes (`hand_forward` the unit rest forearm
///   direction, `hand_up` world up since the rest forearm is level); for every arm whose segments
///   are longer than 1e-9 mm, the upper arm's rotation applied to its rest direction `d0` is its
///   posed direction `d1` within 1e-9, and likewise for the forearm, in every branch. The roll of
///   an arm bone about its own segment is whatever the rotation above gives; no other roll is
///   promised.
///   Translation: translating `state.body.position` and `aim.target` by the same vector
///   translates every origin by it and leaves every axis unchanged (within floating-point
///   rounding). Heading: turning `aim.frame`, `aim.target` (about the vertical line through the
///   feet), `state.look.view_yaw` and `state.melee.swing_yaw` by the same angle about world up
///   rotates every origin about the vertical line through the feet and every axis by that angle
///   (within floating-point rounding). The exception inherited from `humanArmPoses`: while a
///   melee swing is in flight the left hand follows the latched `state.melee.swing_yaw`, not
///   `aim.frame`, so turning the aim alone leaves the left hand's world point where the latched
///   yaw puts it and the left arm's bones do not turn with the heading. Pure.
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
