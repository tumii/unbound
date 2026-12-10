/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// A suit's skeleton (//unbound/modelling:suit `suitSkeleton`) in world space with the arms posed by
// `humanArmPoses` (the frame data and the rest pose are skeleton_frame.hpp). Presentation only; no
// simulation code reads it.
namespace unbound {

namespace detail {

/// \brief Writes one arm of `pose` from `arm`: the bones `upper_arm`, `forearm`, `hand` get the
///   origins `arm.shoulder`, `arm.elbow`, `arm.wrist` and the axes documented on `posedSkeleton`,
///   with `rest` the rest pose; the forearm is `forearmBone(rest, arm, side)` of that side; the
///   hand takes `arm`'s hand axes.
/// \pre `upper_arm`, `forearm`, `hand` are one side's arm bones; `rest`'s elbow differs from its
///   shoulder and wrist and the rest arm is bent (`detail::limbFrames`).
inline void poseArm(SkeletonPose& pose, SkeletonPose const& rest, HumanArmPose const& arm,
                    Bone upper_arm, Bone forearm, Bone hand) {
    BoneFrame const& rest_upper_arm = rest.bones[toUnderlying(upper_arm)];
    BoneFrame const& rest_forearm = rest.bones[toUnderlying(forearm)];
    BoneFrame const& rest_hand = rest.bones[toUnderlying(hand)];
    LimbFrames const limb =
        limbFrames(rest_upper_arm, {rest_upper_arm.origin, rest_forearm.origin, rest_hand.origin},
                   {arm.shoulder, arm.elbow, arm.wrist});
    pose.bones[toUnderlying(upper_arm)] = limb.first;
    pose.bones[toUnderlying(forearm)] = forearmBone(
        rest, arm, upper_arm == Bone::k_left_upper_arm ? BodySide::k_left : BodySide::k_right);
    pose.bones[toUnderlying(hand)] = BoneFrame{.origin = arm.wrist,
                                               .right = cross(arm.hand_forward, arm.hand_up),
                                               .forward = arm.hand_forward,
                                               .up = arm.hand_up};
}

}  // namespace detail

namespace detail {

/// \brief `posedSkeleton(state, aim, now, motion)` with its arm bones built from `arms` instead of
///   `humanArmPoses(state, aim, now, motion)`: the torso skeleton of `motion` with each side's arm
///   bones written by `poseArm` from that side's `HumanArmPose` of `arms`, by the rules of
///   `posedSkeleton`'s \detail. `posedSkeleton` calls it, so `posedSkeleton(state, aim, now,
///   motion) == skeletonWithArms(state, aim, humanArmPoses(state, aim, now, motion), motion)` bit
///   for bit. Pure.
/// \pre as `posedSkeleton`; each arm of `arms` as `humanArmPoses` builds them (shoulder on the
///   torso's upper-arm origin, segments of the suit's lengths or the ready pose's, unit orthogonal
///   hand axes).
[[nodiscard]] inline SkeletonPose skeletonWithArms(PlayerState const& state, WeaponAim const& aim,
                                                   HumanArmPoses const& arms,
                                                   BodyMotion const& motion = {}) {
    SkeletonPose const rest = torsoSkeletonPose(state, aim.frame, motion);
    SkeletonPose pose = rest;
    poseArm(pose, rest, arms.left, Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand);
    poseArm(pose, rest, arms.right, Bone::k_right_upper_arm, Bone::k_right_forearm,
            Bone::k_right_hand);
    return pose;
}

}  // namespace detail

/// \brief `state`'s skeleton for `aim` at `now`: the torso skeleton of `motion` with both arms
///   posed by `humanArmPoses(state, aim, now, motion)`.
/// \pre as `humanArmPoses` (`aim.frame` unit; `state.live.slots.current < k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; every field of `motion` finite).
/// \detail Let `R = torsoSkeletonPose(state, aim.frame, motion)` (with the zero motion exactly
///   `restSkeletonPose(state, aim.frame)`) and `A = humanArmPoses(state, aim, now, motion)`.
///   - `k_pelvis`, `k_abdomen`, `k_chest`, `k_neck`, `k_head` and the six leg bones equal `R`'s
///     (origin and axes, exactly).
///   - Per side, with `arm` that side's `HumanArmPose`: the upper arm's `origin` is
///     `arm.shoulder`, the forearm's `arm.elbow`, the hand's `arm.wrist`, each exactly.
///   - Limb axes. For a limb with joints `J0`, `J1`, `J2` (shoulder, elbow, wrist; hip, knee,
///     ankle), `d_a = unit(J1 - J0)`, `d_b = unit(J2 - J1)`, and the same from the rest joints
///     (`d_a0`, `d_b0`, `n0 = unit(cross(d_a0, d_b0))`, all expressed in the parent's axes: the
///     chest's for an arm, the root transform's for a leg): the hinge `n = unit(cross(d_a, d_b))`,
///     with `r` the world direction of `n0` (no per-pose sign flip: `n0` is built the same way);
///     when `|cross(d_a, d_b)| < k_limb_straight_sine`, `n = r`. The first bone's axes are the
///     parent's turned by the rotation that takes `d_a0` onto `d_a` and `n0` (made orthogonal to
///     `d_a0`) onto `n` (made orthogonal to `d_a`); the second bone's likewise with `d_b0`, `d_b`.
///     Here the rest joints are `R`'s upper arm, forearm and hand origins and the parent's axes
///     `R`'s upper arm axes (the chest's); the exact rule, with its rest shortcut and its fallback
///     for a straight limb whose hinge lies along a segment, is `detail::limbFrames`. Consequences:
///     every limb frame is orthonormal and right-handed; a limb whose three joints are at rest
///     relative to its parent has exactly the parent's axes; each bone maps its rest direction onto
///     its posed direction; for a bent limb both bones map the rest hinge onto the same world hinge
///     `n`, which is perpendicular to both segments; the frames are continuous in the joints while
///     the limb stays bent, whatever its direction relative to the body; the roll may jump at the
///     straight threshold (`n` switches between the bend's own normal and `r`, by up to about 45
///     degrees for an arm reaching forward) and where the limb passes through straight with its
///     bend reversing; while bent, a bone's rest outside (`right` of a right limb, `-right` of a
///     left one) stays on the same side of the geometric bend plane `cross(d_a, d_b)` as at rest
///     (`detail::limbFrames`).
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
///   direction; an arm whose hold is `k_ready` has its upper arm and
///   forearm equal to `R`'s (origins within 1e-9 mm, axes exactly) and its hand at `R`'s hand
///   origin (within 1e-9 mm) with the ready hand's axes (`hand_forward` the unit rest forearm
///   direction, `hand_up` world up since the rest forearm is level); for every arm whose segments
///   are longer than 1e-9 mm, the upper arm's rotation applied to its rest direction `d_a0` is its
///   posed direction `d_a` within 1e-9, and likewise for the forearm. Translation: translating
///   `state.live.body.position` and `aim.target` by the same vector translates every origin by it
///   and leaves every axis unchanged (origins within 1e-6 mm, axes within 1e-9). Heading: turning
///   `aim.frame`, `aim.target` (about the vertical line through the feet),
///   `state.live.look.view_yaw` and `state.live.melee.swing_yaw` by the same angle about world up
///   rotates every origin about the vertical line through the feet and every axis by that angle
///   (origins within 1e-6 mm, axes within 1e-9). The exception inherited from `humanArmPoses`: in
///   the melee arc and the put-back's first half the left hand follows the latched
///   `state.live.melee.swing_yaw`, not `aim.frame`, so turning the aim alone leaves the left hand's
///   world point where the latched yaw puts it and the left arm's bones do not turn with the
///   heading. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose; every reach
///   and clearance statement above is for the zero motion. Every non-arm bone is
///   `torsoSkeletonPose(state, aim.frame, motion)`'s; the arm rules above are unchanged. Pure.
/// \todo ISSUE 26-09-28-18 State human arm pose promises and re-measure rig numbers
[[nodiscard]] inline SkeletonPose posedSkeleton(PlayerState const& state, WeaponAim const& aim,
                                                TickPoint now, BodyMotion const& motion = {},
                                                AgentPresentation const& presentation = {}) {
    return detail::skeletonWithArms(state, aim,
                                    humanArmPoses(state, aim, now, motion, presentation), motion);
}

/// \brief `posedSkeleton` on already solved arms: `detail::skeletonWithArms(state, aim, arms,
///   motion)`, so with `arms == humanArmPoses(state, aim, now, motion, presentation)` it equals
///   `posedSkeleton(state, aim, now, motion, presentation)` bit for bit and solves no arm. Pure.
/// \pre as `detail::skeletonWithArms`.
[[nodiscard]] inline SkeletonPose posedSkeleton(PlayerState const& state, WeaponAim const& aim,
                                                HumanArmPoses const& arms,
                                                BodyMotion const& motion = {}) {
    return detail::skeletonWithArms(state, aim, arms, motion);
}

}  // namespace unbound
