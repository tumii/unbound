#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <tuple>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/look_rig.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"

// How the drawn body moves out of its upright rest pose: a lean of the whole
// body about the shoulder point, a bend of the torso and a pitch of the head, and the torso
// skeleton that motion gives. Every body-attached pose (pack, thrusters, stowed guns, carrier and
// utility arms, the human arms' shoulders) places through this skeleton; world-referenced poses
// (the held gun, the muzzle, the throw point) do not. A drop lowers everything above the legs
// with the feet planted. Presentation only; pure, header-only.
namespace unbound {

/// \brief One foot's step, in the root frame: how far its ankle target sits from the foot's rest
///   place. `right` and `forward` along the root's axes, `lift` along its `up` (never negative),
///   `pitch` radians about the root's `right`, added to `BodyMotion::foot_pitch` for this foot
///   (positive tips the toe down, so a positive pitch raises the heel). All zero at rest.
struct FootStep {
    Length right{};
    Length forward{};
    Length lift{};
    double pitch = 0.0;
    constexpr bool operator==(FootStep const&) const = default;
};

/// \brief How the body is moved out of its upright rest pose, in radians; all zero at rest.
///   `root_pitch`: the whole body about the shoulder point (the capsule axis at `shoulder_up`)
///   around its `right` axis, positive leaning forward. `root_roll`: the whole body about the
///   shoulder point around its pitched `forward` axis, positive leaning right. `torso_pitch`: the
///   upper body bent at the waist around the body's `right` axis, positive bending forward: the
///   abdomen takes `k_waist_abdomen_share` (kinematics/look_rig.hpp) of it and the chest, with
///   everything on it, the rest on top of the abdomen, each turning about its box's bottom edge on
///   the side away from the bend (`torsoSkeletonPose`), so neither lifts off the part below it
///   there. `head_pitch`: the head
///   about the head joint around the chest's `right` axis, positive looking up. `drop`: how far the
///   body above the legs is lowered along its own up axis, the feet staying planted and the knees
///   bending forward; zero at rest. The four stride fields step the feet;
///   all zero at rest.
/// \todo ISSUE 26-10-01-12 Body motion and stride taste
struct BodyMotion {
    double root_pitch = 0.0;
    double root_roll = 0.0;
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    Length drop{};
    /// The right foot's position in its step cycle, in [0, 1); the left foot is half a cycle
    /// later. Stance is the first half of a cycle, swing the second.
    double stride_phase = 0.0;
    /// The foot's peak offset from its rest place along the body's forward axis (signed).
    Length stride_forward{};
    /// The foot's lateral swing along the body's right axis (signed): half the side step. Each
    /// foot's lateral offset is kept on its own side of its rest place (`torsoSkeletonPose`).
    Length stride_right{};
    /// The foot's peak height above its rest place during the swing. Never negative.
    Length stride_lift{};
    /// The feet's pitch relative to the root, radians, about the root's `right`, positive tipping
    /// the foot's toe down (the root pitch's sign); 0 at rest. Turns each foot bone about its own
    /// joint (`torsoSkeletonPose`).
    double foot_pitch = 0.0;
    /// The feet's roll relative to the root, radians, about the foot-pitched `forward`, positive
    /// rolling right (the root roll's sign); 0 at rest. Turns each foot bone about its own joint.
    double foot_roll = 0.0;
    /// The world roll of the drawn board (the feet's up) of a ski lock in the body's heading
    /// basis, radians, positive toward the heading basis's `right = cross(horizontal, (0, 0, 1))`
    /// (forward x up, the viewer's right); 0 when not locked. No pose reads it; the first-person
    /// tilt does (render/view_cameras.hpp `firstPersonTiltRad`). Smoothed like every other field.
    double board_roll = 0.0;
    /// How far both feet are raised along the root's `up` above where they would stand, with the
    /// hips where they are: the knees bend deeper to absorb it (the
    /// ski board lifted over a dip, the sim position unchanged). Never negative; 0 at rest.
    /// Set by the renderer from the drawn ski board (render/ski_dish.hpp `SkiDishDraw::lift_mm`),
    /// not by `bodyMotionTarget`.
    Length foot_lift{};
    constexpr bool operator==(BodyMotion const&) const = default;
};

namespace detail {

/// \brief The axes of `frame` (origin kept) pitched by `angle` about its own `right`: `forward cos
///   angle - up sin angle`, `up cos angle + forward sin angle`, `right` unchanged. Exactly `frame`
///   for `angle == 0`.
[[nodiscard]] inline BoneFrame pitchedFrame(BoneFrame const& frame, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return BoneFrame{.origin = frame.origin,
                     .right = frame.right,
                     .forward = frame.forward * c - frame.up * s,
                     .up = frame.up * c + frame.forward * s};
}

/// \brief The axes of `frame` (origin kept) rolled by `angle` about its own `forward`: `up cos
///   angle + right sin angle`, `right cos angle - up sin angle`, `forward` unchanged. Exactly
///   `frame` for `angle == 0`.
[[nodiscard]] inline BoneFrame rolledFrame(BoneFrame const& frame, double angle) {
    double const c = std::cos(angle);
    double const s = std::sin(angle);
    return BoneFrame{.origin = frame.origin,
                     .right = frame.right * c - frame.up * s,
                     .forward = frame.forward,
                     .up = frame.up * c + frame.right * s};
}

}  // namespace detail

/// \brief The rest distance from `suit`'s hip to its ankle (thigh joint to foot joint).
/// \pre `suit` valid.
[[nodiscard]] inline Length restLegLength(suit::SuitType suit) {
    Skeleton const& skeleton = suitSkeleton(suit);
    FrameOffsetMm const hip = skeleton.joint[toUnderlying(Bone::k_right_thigh)];
    FrameOffsetMm const ankle = skeleton.joint[toUnderlying(Bone::k_right_foot)];
    return magnitude(Vec3<Length>{MilliMeterF64{ankle.right - hip.right},
                                  MilliMeterF64{ankle.forward - hip.forward},
                                  MilliMeterF64{ankle.up - hip.up}});
}

/// \brief `state`'s skeleton facing the heading of `aim_dir` and moved by `motion`, the arms in
///   the ready pose carried by the chest.
/// \pre `aim_dir` unit; `state.spawn.suit_type` valid; every field of `motion` finite; `0 <=
///   motion.drop`, and `motion.drop` below `restLegLength(state.spawn.suit_type)`; `0 <=
///   motion.stride_phase < 1`; `motion.stride_lift >= 0`.
/// \detail With `R = restSkeletonPose(state, aim_dir)`, `j = suitSkeleton(suit).joint`, `P0 =
///   state.live.body.position + (0, 0, shoulder_up)` (`suitGeometry(suit).body_proportions`). A
///   pitch by `p` about `right` maps `forward` to `forward cos p - up sin p` and `up` to `up cos p
///   + forward sin p`; a roll by `q` about `forward` maps `up` to `up cos q + right sin q` and
///   `right` to `right cos q - up sin q`.
///   - Root transform `T`: the pitch by `root_pitch` of `R`'s axes, then the roll by `root_roll`
///     about the pitched `forward`; a point `x` goes to `P0 + T(x - P0)` (for a rest joint that is
///     `P0 + T.right * j[b].right + T.forward * j[b].forward + T.up * (j[b].up - shoulder_up)`).
///   - `k_pelvis`, thighs, shins, feet, and `k_abdomen` when `torso_pitch == 0`: `R`'s origin
///     under `T`, axes `T`'s.
///   - `k_chest` when `torso_pitch == 0`: origin `R.chest.origin` under `T`; axes `T`'s.
///   - Waist (`p = torso_pitch != 0`; kinematics/look_rig.hpp's
///     `lookPointOffset` restates this rule in the sagittal plane for the simulation's eye): with
///     `s = +1` for `p > 0` and `-1` for `p < 0`, `a = abdomen.half_forward` and `c =
///     chest.half_forward` (core sizes) of the suit's body proportions, `q = p *
///     k_waist_abdomen_share`:
///     - `k_abdomen`: axes `T`'s pitched by `q` about `T`'s `right`; origin `A + abdomen.forward *
///       (s a) - T.forward * (s a)` with `A` its origin under `T` (the middle of the abdomen box's
///       bottom face): the box's bottom edge on the side away from the bend (the back edge for `p >
///       0`) stays where it is on the pelvis.
///     - `k_chest`: axes `T`'s pitched by `p` about `T`'s `right`; with `J = bonePoint(abdomen,
///       j[k_chest] - j[k_abdomen])` (the middle of the bent abdomen box's top face, where the
///       chest joint sits), origin `J - abdomen.forward * (s c) + chest.forward * (s c)`. So the
///       chest box's bottom edge on the side away from the bend is the line through `E = J -
///       abdomen.forward * (s c)` along the chest's `right`, which lies in the plane of the
///       abdomen box's top face (behind that box's back face when `c > a`, as on every suit), and
///       the chest's bottom face turns from there toward the bend by `p - q` below that plane (into
///       the abdomen box): the chest meets the abdomen closed, with no gap at the back.
///   - `k_neck`, upper arms, forearms, hands: origin `chest.origin + boneDirection(chest, j[bone]
///     - j[k_chest])` (as lengths, `bonePoint(chest, j[bone] - j[k_chest])`), the chest's axes.
///   - `k_head`: origin likewise; axes the chest's pitched by `-head_pitch` about the chest's
///     `right` (so `forward` tilts toward `up` for a positive `head_pitch`).
///   - Drop: with `d = motion.drop`, every bone but thighs, shins and feet is moved by `-T.up *
///     d` after the rules above.
///   - Legs, when `drop != 0`, `foot_lift != 0` or any of `stride_forward`, `stride_right`,
///     `stride_lift` is nonzero
///     (else they stay as above): per side with cycle position `u` (`stride_phase` for the right
///     foot, `frac(stride_phase + 1/2)` for the left): `w = 1 - 4u` and `lift = 0` for `u < 1/2`;
///     `w = 4u - 3` and `lift = stride_lift * sin(2 pi (u - 1/2))` for `u >= 1/2`. The ankle
///     target is the foot's rest place under `T` plus `T.forward * stride_forward * w + T.right *
///     (stride_right * w + side * |stride_right|) + T.up * lift`, with `side = +1` for the right
///     foot and `-1` for the left, plus `T.up * foot_lift` for both feet (a side step: the foot on
///     the travel side reaches out by up to `2 |stride_right|` and the trailing foot closes up to
///     its rest place, never past it). The hip is the thigh's rest origin under `T`, lowered by
///     `drop` along `T.up` with the pelvis. `solveTwoBone(hip, ankle target, a, b, T.forward)`
///     gives the knee (its joint) and, with a stride or a foot lift, the foot's origin (its
///     effector: the target when it is within `a + b` of the hip, else the point at `a + b` from
///     the hip toward it; without either the foot keeps its rest origin under `T` exactly); `a`,
///     `b` are the rest distances hip to knee and knee to ankle. The foot's axes are `T`'s pitched
///     by `foot_pitch` about `T.right`, then rolled by `foot_roll` about the pitched `forward`
///     (both feet alike). Foot origins are unchanged by them, and so are thighs, shins and every
///     other bone; the foot angles do not take part in the "legs re-posed when" trigger above (they
///     only turn the foot axes). Limb axes: for a limb with joints `J0`, `J1`, `J2` (hip, knee,
///     ankle), `d_a = unit(J1 - J0)`, `d_b = unit(J2 - J1)`, and the same from the rest joints
///     (`d_a0`, `d_b0`, `n0 = unit(cross(d_a0, d_b0))`, all expressed in the root transform's
///     axes): the hinge `n = unit(cross(d_a, d_b))`, with `r` the world direction of `n0` (no
///     per-pose sign flip); when `|cross(d_a, d_b)| < k_limb_straight_sine`, `n = r`. The
///     thigh's axes are `T`'s turned by the rotation that takes `d_a0` onto `d_a` and `n0` (made
///     orthogonal to `d_a0`) onto `n` (made orthogonal to `d_a`); the shin's likewise with `d_b0`,
///     `d_b`. The rest joints are the thigh's, shin's and foot's rest origins under `T` (before the
///     drop), the posed ones the hip, the knee and the foot's origin; the exact rule is
///     `detail::limbFrames`. Consequences: every leg frame is orthonormal and right-handed; a leg
///     whose three joints are at rest relative to `T` has exactly `T`'s axes; each bone maps its
///     rest direction onto its posed direction; for a bent leg thigh and shin map the rest hinge
///     onto the same world hinge `n`, perpendicular to both segments;
///     the frames are continuous in the joints while the limb stays bent, whatever its direction
///     relative to the body; the roll may jump at the straight threshold (`n` switches between
///     the bend's own normal and `r`, by up to about 45 degrees for an arm reaching forward) and
///     where the limb passes through straight with its bend reversing; while bent, a bone's rest
///     outside (`right` of a right limb, `-right` of a left one) stays on the same side of the
///     geometric bend plane `cross(d_a, d_b)` as at rest (`detail::limbFrames`).
///   Consequences of the leg rule: `|knee - hip| == a`, `|foot - knee| == b` (1e-6 mm); the knee
///   is ahead of the line hip to foot along `T.forward`; the foot is on its target whenever the
///   target is within `a + b` of the hip; with all stride fields zero the feet are where they are
///   without the drop and the legs are the drop-only legs; `w` and `lift` are continuous in `u`,
///   including from just below 1 to 0; the two feet are half a cycle apart, so while one is in
///   stance the other swings; a foot lifts only in its swing; during stance a foot within reach
///   moves in the body's frame by `-(T.forward * stride_forward + T.right * stride_right) * 4` per
///   unit of phase; the right foot's lateral offset from its rest place along `T.right` is always
///   in `[0, 2 |stride_right|]` and the left foot's in `[-2 |stride_right|, 0]`, so the feet are
///   never closer across than at rest and the legs never cross. With a drop the head, chest and
///   pelvis origins are `d` lower along `T.up`; with `d == 0` and no stride the leg bones are
///   exactly the rest legs under `T` and every bone is what it is without the drop rule. Exactness
///   (for `drop == 0`; a drop moves every origin above the legs and re-poses the legs as above): a
///   bone whose frame the motion does not move is `R`'s bit for bit. With `root_pitch == root_roll
///   == 0` the pelvis and leg bones are exactly `R`'s, and with `torso_pitch` also 0 the abdomen
///   and the chest origin are too; with `torso_pitch` also 0 the neck, arm and head origins and the
///   chest, neck and arm axes are exactly `R`'s; `head_pitch == 0` gives the head exactly the
///   chest's axes. With `foot_pitch == foot_roll == 0` the feet
///   have exactly the axes they have without the foot rule. So `BodyMotion{}` gives exactly `R`.
///   Consequences: every frame is orthonormal and right-handed (within 1e-12); the distance between
///   a bone's origin and its parent's equals the rest distance within 1e-9 mm, except the abdomen's
///   from the pelvis and the chest's from the abdomen under a nonzero `torso_pitch` (the waist
///   pivots above), and, with a drop or a stride, the knee's from the hip and the ankle's from the
///   knee (within 1e-6 mm, as the leg paragraph states) and the foot's from the shin; for `drop ==
///   0`, `P0` is fixed under the root transform (the point rigid with the pelvis that rests on `P0`
///   stays on `P0`); `torso_pitch` moves only the abdomen, chest, neck, head and arm bones;
///   `head_pitch` changes only the head's axes; a forward `root_pitch` moves the head origin
///   forward and the feet origins back, a right `root_roll` moves the head right, a forward
///   `torso_pitch` moves the neck forward. Translating `state.live.body.position` translates every
///   origin and leaves every axis unchanged; turning the heading of `aim_dir` about world up
///   rotates every origin about the vertical line through the feet and every axis by that angle
///   (within floating-point rounding); only the heading of `aim_dir` matters, as
///   `restSkeletonPose`. Pure.
[[nodiscard]] inline SkeletonPose torsoSkeletonPose(PlayerState const& state,
                                                    Vec3<double> const& aim_dir,
                                                    BodyMotion const& motion) {
    SkeletonPose const rest = restSkeletonPose(state, aim_dir);
    Skeleton const& skeleton = suitSkeleton(state.spawn.suit_type);
    MilliMeterI32 const shoulder_up =
        suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up;
    bool const root_moves = motion.root_pitch != 0.0 || motion.root_roll != 0.0;
    bool const chest_moves = root_moves || motion.torso_pitch != 0.0;
    std::size_t const chest_index = toUnderlying(Bone::k_chest);

    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    BoneFrame root = detail::rolledFrame(
        detail::pitchedFrame(rest.bones[toUnderlying(Bone::k_pelvis)], motion.root_pitch),
        motion.root_roll);
    root.origin = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, MilliMeterF64{shoulder_up}};
    auto const under_root = [&](std::size_t bone) {
        FrameOffsetMm const joint = skeleton.joint[bone];
        return BoneFrame{.origin = bonePoint(root, FrameOffsetMm{.right = joint.right,
                                                                 .forward = joint.forward,
                                                                 .up = joint.up - shoulder_up}),
                         .right = root.right,
                         .forward = root.forward,
                         .up = root.up};
    };

    SkeletonPose pose = rest;
    if (root_moves) {
        for (Bone const bone :
             {Bone::k_pelvis, Bone::k_abdomen, Bone::k_left_thigh, Bone::k_left_shin,
              Bone::k_left_foot, Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot}) {
            pose.bones[toUnderlying(bone)] = under_root(toUnderlying(bone));
        }
    }
    BoneFrame chest = detail::pitchedFrame(root, motion.torso_pitch);
    chest.origin = root_moves ? under_root(chest_index).origin : rest.bones[chest_index].origin;
    if (motion.torso_pitch != 0.0) {
        BodyProportions const& proportions = suitGeometry(state.spawn.suit_type).body_proportions;
        double const side = motion.torso_pitch > 0.0 ? 1.0 : -1.0;
        Length const abdomen_away = MilliMeterF64{proportions.abdomen.half_forward} * side;
        Length const chest_away = MilliMeterF64{proportions.chest.half_forward} * side;
        std::size_t const abdomen_index = toUnderlying(Bone::k_abdomen);
        BoneFrame abdomen = detail::pitchedFrame(root, motion.torso_pitch * k_waist_abdomen_share);
        abdomen.origin = pose.bones[abdomen_index].origin + abdomen.forward * abdomen_away -
                         root.forward * abdomen_away;
        pose.bones[abdomen_index] = abdomen;
        FrameOffsetMm const abdomen_joint = skeleton.joint[abdomen_index];
        FrameOffsetMm const chest_rest_joint = skeleton.joint[chest_index];
        Vec3<Length> const abdomen_top = bonePoint(
            abdomen, FrameOffsetMm{.right = chest_rest_joint.right - abdomen_joint.right,
                                   .forward = chest_rest_joint.forward - abdomen_joint.forward,
                                   .up = chest_rest_joint.up - abdomen_joint.up});
        chest.origin = abdomen_top - abdomen.forward * chest_away + chest.forward * chest_away;
    }
    pose.bones[chest_index] = chest;
    FrameOffsetMm const chest_joint = skeleton.joint[chest_index];
    for (Bone const bone :
         {Bone::k_neck, Bone::k_head, Bone::k_left_upper_arm, Bone::k_left_forearm,
          Bone::k_left_hand, Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand}) {
        std::size_t const index = toUnderlying(bone);
        FrameOffsetMm const joint = skeleton.joint[index];
        BoneFrame carried = chest;
        carried.origin =
            chest_moves
                ? bonePoint(chest, FrameOffsetMm{.right = joint.right - chest_joint.right,
                                                 .forward = joint.forward - chest_joint.forward,
                                                 .up = joint.up - chest_joint.up})
                : rest.bones[index].origin;
        pose.bones[index] = carried;
    }
    BoneFrame& head = pose.bones[toUnderlying(Bone::k_head)];
    Vec3<Length> const head_origin = head.origin;
    head = detail::pitchedFrame(chest, -motion.head_pitch);
    head.origin = head_origin;
    bool const strides = motion.stride_forward != Length{} || motion.stride_right != Length{} ||
                         motion.stride_lift != Length{};
    auto const turn_feet = [&](SkeletonPose& turned) {
        if (motion.foot_pitch == 0.0 && motion.foot_roll == 0.0) return;
        BoneFrame const foot_axes =
            detail::rolledFrame(detail::pitchedFrame(root, motion.foot_pitch), motion.foot_roll);
        for (Bone const foot : {Bone::k_left_foot, Bone::k_right_foot}) {
            BoneFrame& bone = turned.bones[toUnderlying(foot)];
            bone.right = foot_axes.right;
            bone.forward = foot_axes.forward;
            bone.up = foot_axes.up;
        }
    };
    bool const lifts = motion.foot_lift != Length{};
    if (motion.drop == Length{} && !strides && !lifts) {
        turn_feet(pose);
        return pose;
    }

    Vec3<Length> const lowered = root.up * motion.drop;
    if (motion.drop != Length{}) {
        for (Bone const bone :
             {Bone::k_pelvis, Bone::k_abdomen, Bone::k_chest, Bone::k_neck, Bone::k_head,
              Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand,
              Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand}) {
            Vec3<Length>& origin = pose.bones[toUnderlying(bone)].origin;
            origin = origin - lowered;
        }
    }
    for (auto const [thigh, shin, foot, phase_shift, side] :
         {std::tuple{Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot, 0.5, -1.0},
          std::tuple{Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot, 0.0, 1.0}}) {
        BoneFrame const rest_thigh = pose.bones[toUnderlying(thigh)];
        BoneFrame const rest_shin = pose.bones[toUnderlying(shin)];
        Vec3<Length> const ankle = pose.bones[toUnderlying(foot)].origin;
        Vec3<Length> target = ankle + root.up * motion.foot_lift;
        if (strides) {
            double cycle = motion.stride_phase + phase_shift;
            cycle -= std::floor(cycle);
            double weight = 1.0 - 4.0 * cycle;
            Length lift{};
            if (cycle >= 0.5) {
                weight = 4.0 * cycle - 3.0;
                lift = motion.stride_lift * std::sin(2.0 * std::numbers::pi * (cycle - 0.5));
            }
            target = target + root.forward * (motion.stride_forward * weight) +
                     root.right * (motion.stride_right * weight + abs(motion.stride_right) * side) +
                     root.up * lift;
        }
        Vec3<Length> const hip = rest_thigh.origin - lowered;
        TwoBonePosture const leg =
            solveTwoBone(hip, target, magnitude(rest_shin.origin - rest_thigh.origin),
                         magnitude(ankle - rest_shin.origin), root.forward);
        Vec3<Length> const placed = strides || lifts ? leg.effector : ankle;
        detail::LimbFrames const limb = detail::limbFrames(
            rest_thigh, {rest_thigh.origin, rest_shin.origin, ankle}, {hip, leg.joint, placed});
        pose.bones[toUnderlying(thigh)] = limb.first;
        pose.bones[toUnderlying(shin)] = limb.second;
        pose.bones[toUnderlying(foot)].origin = placed;
    }
    turn_feet(pose);
    return pose;
}

/// \brief Where the drawn feet stand and which way their soles face: the right foot bone's axes of
///   `torsoSkeletonPose(state, aim_dir, motion)`, with the origin at the rest feet point moved by
///   the root transform.
/// \pre as `torsoSkeletonPose`.
/// \detail Axes: exactly the right foot bone's axes of `torsoSkeletonPose(state, aim_dir, motion)`
///   (the rest pelvis axes pitched by `root_pitch`, rolled by `root_roll`, then pitched by
///   `foot_pitch` and rolled by `foot_roll`; the left foot has the same axes). Origin: `P0 -
///   T.up * shoulder_up`, with `T` the root axes (pitch and roll only), `P0 =
///   state.live.body.position + (0, 0, shoulder_up)` and `shoulder_up` from
///   `suitGeometry(state.spawn.suit_type).body_proportions` -- the point `state.live.body.position`
///   maps to under the root transform. With all four angles 0 the origin is
///   `state.live.body.position` (1e-9 mm) and `up` is `(0, 0, 1)`. The origin depends on `motion`
///   only through `root_pitch` and `root_roll`; the axes only through those and `foot_pitch`,
///   `foot_roll` (not drop, torso, head, stride, `board_roll` or `foot_lift`). Translating
///   `state.live.body.position` translates the origin. Pure.
[[nodiscard]] inline BoneFrame bodySoleFrame(PlayerState const& state, Vec3<double> const& aim_dir,
                                             BodyMotion const& motion) {
    BodyMotion axes_only;
    axes_only.root_pitch = motion.root_pitch;
    axes_only.root_roll = motion.root_roll;
    axes_only.foot_pitch = motion.foot_pitch;
    axes_only.foot_roll = motion.foot_roll;
    BoneFrame sole =
        torsoSkeletonPose(state, aim_dir, axes_only).bones[toUnderlying(Bone::k_right_foot)];
    BoneFrame const root = detail::rolledFrame(
        detail::pitchedFrame(restSkeletonPose(state, aim_dir).bones[toUnderlying(Bone::k_pelvis)],
                             motion.root_pitch),
        motion.root_roll);
    Length const shoulder_up =
        MilliMeterF64{suitGeometry(state.spawn.suit_type).body_proportions.shoulder_up};
    Vec3<Length> const feet{state.live.body.position.x, state.live.body.position.y,
                            state.live.body.position.z};
    Vec3<Length> const shoulder = feet + Vec3<Length>{0.0 * mm, 0.0 * mm, shoulder_up};
    sole.origin = shoulder - root.up * shoulder_up;
    return sole;
}

}  // namespace unbound
