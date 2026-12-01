/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>
#include <optional>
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

/// \brief The utility arm's three segment directions in the chest bone's frame (components along
///   its `right`, `forward`, `up`), root segment first; compared component for component, exactly.
struct UtilityArmDirections {
    std::array<Vec3<double>, 3> segment{};
    constexpr bool operator==(UtilityArmDirections const& other) const {
        for (std::size_t i = 0; i < segment.size(); ++i) {
            if (segment[i].x != other.segment[i].x || segment[i].y != other.segment[i].y ||
                segment[i].z != other.segment[i].z) {
                return false;
            }
        }
        return true;
    }
};

/// \brief One drawn hand's offset from its authored target, in the chest bone's frame: `palm` the
///   palm centre's displacement (mm, components along the chest's `right`, `forward`, `up`),
///   `turn` the rotation vector (axis times angle, radians, chest components) the hand's axes are
///   turned by. Zero: the hand is on its target. Compared component for component, exactly.
struct HandOffset {
    Vec3<double> palm{};
    Vec3<double> turn{};
    constexpr bool operator==(HandOffset const& other) const {
        return palm.x == other.palm.x && palm.y == other.palm.y && palm.z == other.palm.z &&
               turn.x == other.turn.x && turn.y == other.turn.y && turn.z == other.turn.z;
    }
};

/// \brief Both hands' offsets.
struct HandOffsets {
    HandOffset left{};
    HandOffset right{};
    constexpr bool operator==(HandOffsets const&) const = default;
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
///   about the head joint around the chest's `right` axis, positive looking up. `neck_pitch`: the
///   neck bone about the neck joint around the chest's `right` axis, positive up, carrying the
///   head joint. `hip_back`: everything above the legs moved back over the planted feet, as a
///   share of the leg height (`lookHipOffset`). `drop`: how far the
///   body above the legs is lowered along its own up axis, the feet staying planted and the knees
///   bending forward; zero at rest. `left_foot` and `right_foot` step the feet;
///   all zero at rest.
/// \todo ISSUE 26-10-01-12 Body motion and stride taste
struct BodyMotion {
    double root_pitch = 0.0;
    double root_roll = 0.0;
    double torso_pitch = 0.0;
    double head_pitch = 0.0;
    /// The neck bone's pitch about the neck joint around the chest's `right` axis, radians,
    /// positive up; it carries the head joint. 0 at rest.
    double neck_pitch = 0.0;
    /// How far everything above the legs is moved back over the planted feet, as a share of the
    /// leg height (`lookHipOffset`, kinematics/look_rig.hpp); in [0, k_look_hip_back_limit]. 0 at
    /// rest.
    double hip_back = 0.0;
    Length drop{};
    /// The left foot's step; zero at rest.
    FootStep left_foot{};
    /// The right foot's step; zero at rest.
    FootStep right_foot{};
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
    /// How far the feet stay on the level ground under a root lean, in [0, 1]: 0 swings the legs
    /// with the leaned body (flight, ski lock), 1 keeps each ankle target at its rest height with
    /// level soles (on foot). Without a root lean it has no effect. `torsoSkeletonPose` states
    /// the rule.
    double feet_level = 0.0;
    /// The utility arm's three segment directions (unit) when the drawn arm is off its
    /// authored pose; unset draws the authored pose. Read only by `armPose`'s three-segment
    /// branch; `torsoSkeletonPose` ignores it. Set by the renderer from `heldArmFollow`, never by
    /// `bodyMotionTarget`, `approachBodyMotion` or `resolveBodyMotion` (their results leave it
    /// unset).
    std::optional<UtilityArmDirections> utility_arm{};
    /// The hands' offsets from their authored targets while a hand is catching up after a jump
    /// of its target; unset draws the authored hands. Read only by `humanArmPoses`'s hold
    /// targets; `torsoSkeletonPose` ignores it. Set by the renderer from `heldHandFollow`, never
    /// by `bodyMotionTarget`, `approachBodyMotion` or `resolveBodyMotion` (their results leave it
    /// unset).
    std::optional<HandOffsets> hand_follow{};
    constexpr bool operator==(BodyMotion const&) const = default;
};

/// \brief The margin (mm) `levelStanceDrop` keeps inside the leg's reach (0.5 mm). Below the
///   rest leg's slack (its hip-to-ankle line is shorter than thigh plus shin by at least 0.78 mm,
///   the heavy's), so the rest stance needs no drop.
inline constexpr Length k_level_stance_reach_margin = 0.5 * mm;

/// \brief The largest drop `levelStanceDrop` returns, as a share of `restLegLength`.
inline constexpr double k_level_stance_drop_cap_share = 0.45;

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

/// \brief One leg's ankle target under `torsoSkeletonPose`'s leg rule.
/// \detail With `A = rest_place` (the foot's rest place under the root transform), `S = step`:
///   `swung = A + root.forward * S.forward + root.right * S.right + root.up * (S.lift +
///   foot_lift)`, `levelled = (A.x, A.y, rest_height) + flat.forward * S.forward + flat.right *
///   S.right + flat.up * (S.lift + foot_lift)`; the result is `swung + (levelled - swung) *
///   level_share`, exactly `swung` for `level_share == 0` and exactly `levelled` for
///   `level_share == 1`. Only `root`'s and `flat`'s axes are read. Pure.
[[nodiscard]] inline Vec3<Length> legAnkleTarget(Vec3<Length> const& rest_place, Length rest_height,
                                                 BoneFrame const& root, BoneFrame const& flat,
                                                 FootStep const& step, Length foot_lift,
                                                 double level_share) {
    Length const lift = step.lift + foot_lift;
    Vec3<Length> const swung =
        rest_place + root.forward * step.forward + root.right * step.right + root.up * lift;
    if (level_share == 0.0) return swung;
    Vec3<Length> const levelled = Vec3<Length>{rest_place.x, rest_place.y, rest_height} +
                                  flat.forward * step.forward + flat.right * step.right +
                                  flat.up * lift;
    if (level_share == 1.0) return levelled;
    return swung + (levelled - swung) * level_share;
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
///   motion.drop`, and `motion.drop` below `restLegLength(state.spawn.suit_type)`; each
///   `FootStep::lift >= 0`; `0 <= motion.feet_level <= 1`; `0 <= motion.hip_back <=
///   k_look_hip_back_limit`.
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
///   - Upper arms, forearms, hands: origin `chest.origin + boneDirection(chest, j[bone] -
///     j[k_chest])` (as lengths, `bonePoint(chest, j[bone] - j[k_chest])`), the chest's axes.
///   - `k_neck`: origin `bonePoint(chest, j[k_neck] - j[k_chest])` as the arms'; axes the chest's
///     pitched by `-neck_pitch` about the chest's `right`.
///   - `k_head`: origin `bonePoint(neck, j[k_head] - j[k_neck])` (on the pitched neck; with
///     `neck_pitch == 0` computed as `bonePoint(chest, j[k_head] - j[k_chest])`); axes the
///     chest's pitched by `-head_pitch` about the chest's `right` (so `forward` tilts toward `up`
///     for a positive `head_pitch`).
///   - Drop and hip shift: with `o = lookHipOffset(suit, hip_back)`, `d = max(motion.drop,
///     -o.up)` and `F = R.bones[k_pelvis]` (the rest pelvis), every bone but thighs, shins and
///     feet is moved by `-T.up * d + F.forward * o.forward` after the rules above; with
///     `hip_back == 0` that is `-T.up * motion.drop` (the shift is skipped).
///   - Legs, with `level = (root_pitch != 0 || root_roll != 0) && feet_level != 0`, when `drop !=
///     0`, `hip_back != 0`, `foot_lift != 0`, `level`, or a `FootStep` has a nonzero `right`,
///     `forward` or `lift` (else they stay as above): per side with `S` that side's step, `A` the
///     foot's rest place under `T` and `F = R.bones[k_pelvis]` (the rest pelvis), the ankle target
///     is
///     (`detail::legAnkleTarget`)
///     ```
///     swung    = A + T.forward * S.forward + T.right * S.right + T.up * (S.lift + foot_lift)
///     base     = (A.x, A.y, R.bones[foot].origin.z)
///     levelled = base + F.forward * S.forward + F.right * S.right + F.up * (S.lift + foot_lift)
///     target   = swung + (levelled - swung) * (level ? feet_level : 0)
///     ```
///     (exactly `swung` without `level`, exactly `levelled` at `feet_level == 1`). A leg with no
///     drop, no foot lift, no `level` and no such step of its own stays as above, so a step on one
///     foot moves only that side's thigh, shin and foot. The hip is the thigh's rest origin under
///     `T` moved by the same vector as the pelvis (`-T.up * d + F.forward * o.forward`).
///     `solveTwoBone(hip, ankle target, a, b, T.forward)` gives the knee (its joint) and, with a
///     step, a foot lift or `level`, the foot's origin (its effector: the target when it is within
///     `a + b` of the hip, else the point at `a
///     + b` from the hip toward it; without any of them the foot keeps its rest origin under `T`
///     exactly); `a`, `b` are the rest distances hip to knee and knee to ankle. The feet's base
///     axes are `T`'s without `level`; with it, for `s = feet_level`, `forward = unit(T.forward +
///     (F.forward - T.forward) * s)`, `up = unit(cross(T.right + (F.right - T.right) * s, that
///     forward mix))`, `right = cross(forward, up)`, and exactly `F`'s axes at `s == 1` (level
///     soles). The foot's axes are the base axes pitched by `foot_pitch + S.pitch` about their
///     `right`, then rolled by `foot_roll` about the pitched `forward`; the feet may differ in
///     pitch. Foot origins are unchanged by the foot angles, and so are thighs, shins and every
///     other bone; the foot angles do not take part in the "legs re-posed when" trigger above
///     (they only turn the foot axes).
///     Limb axes: for a limb with joints `J0`, `J1`, `J2` (hip, knee,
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
///   target is within `a + b` of the hip; with both steps zero and no `level` the feet are where
///   they are without the drop and the legs are the drop-only legs. With `feet_level == 0`, or
///   without a root lean, every bone is what it is without the `feet_level` rule, bit for bit.
///   With `feet_level == 1` and a root lean, a foot within reach has its origin at `(A.x, A.y,
///   rest height) + F.forward * S.forward + F.right * S.right + F.up * (S.lift + foot_lift)` and,
///   with `foot_pitch == foot_roll == S.pitch == 0`, exactly `F`'s axes. `levelStanceDrop` gives
///   the drop that brings both feet within reach. With a drop the head, chest and
///   pelvis origins are `d` lower along `T.up`; with `d == 0` and no step the leg bones are
///   exactly the rest legs under `T` and every bone is what it is without the drop rule. Exactness
///   (for `drop == 0`; a drop moves every origin above the legs and re-poses the legs as above): a
///   bone whose frame the motion does not move is `R`'s bit for bit. With `root_pitch == root_roll
///   == 0` the pelvis and leg bones are exactly `R`'s, and with `torso_pitch` also 0 the abdomen
///   and the chest origin are too; with `torso_pitch` and `neck_pitch` also 0 the neck, arm and
///   head origins and the chest, neck and arm axes are exactly `R`'s; `head_pitch == 0` gives the
///   head exactly the chest's axes. With `foot_pitch == foot_roll == 0` the feet
///   have exactly the axes they have without the foot rule. So `BodyMotion{}` gives exactly `R`.
///   With `neck_pitch == 0` and `hip_back == 0` every bone is what it is without these two
///   fields, bit for bit. `neck_pitch` changes only the neck's axes and the head's origin; with no
///   root motion and no torso pitch a negative `neck_pitch` moves the head origin forward and
///   down. `hip_back` (no root motion, no step, no drop of its own) leaves both foot origins
///   exactly at rest, keeps `|knee - hip| == a` and `|foot - knee| == b` (1e-6 mm), and moves
///   pelvis, abdomen, chest, neck, head and arm origins by one common vector, backward and down.
///   For `BodyMotion{.torso_pitch, .head_pitch, .neck_pitch, .hip_back}` with every other field
///   zero, a point rigid in the head or the chest lies where `lookPointOffset` of the same four
///   values puts it (1e-6 mm).
///   Consequences: every frame is orthonormal and right-handed (within 1e-12); the distance between
///   a bone's origin and its parent's equals the rest distance within 1e-9 mm, except the abdomen's
///   from the pelvis and the chest's from the abdomen under a nonzero `torso_pitch` (the waist
///   pivots above), and, with a drop or a step, the knee's from the hip and the ankle's from the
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
    Vec3<Length> head_origin = head.origin;
    if (motion.neck_pitch != 0.0) {
        std::size_t const neck_index = toUnderlying(Bone::k_neck);
        BoneFrame neck = detail::pitchedFrame(chest, -motion.neck_pitch);
        neck.origin = pose.bones[neck_index].origin;
        pose.bones[neck_index] = neck;
        FrameOffsetMm const neck_joint = skeleton.joint[neck_index];
        FrameOffsetMm const head_joint = skeleton.joint[toUnderlying(Bone::k_head)];
        head_origin =
            bonePoint(neck, FrameOffsetMm{.right = head_joint.right - neck_joint.right,
                                          .forward = head_joint.forward - neck_joint.forward,
                                          .up = head_joint.up - neck_joint.up});
    }
    head = detail::pitchedFrame(chest, -motion.head_pitch);
    head.origin = head_origin;
    bool const level = root_moves && motion.feet_level != 0.0;
    double const level_share = level ? motion.feet_level : 0.0;
    BoneFrame const& flat = rest.bones[toUnderlying(Bone::k_pelvis)];
    BoneFrame foot_base = root;
    if (level_share == 1.0) {
        foot_base.right = flat.right;
        foot_base.forward = flat.forward;
        foot_base.up = flat.up;
    } else if (level) {
        Vec3<double> const forward_mix = root.forward + (flat.forward - root.forward) * level_share;
        Vec3<double> const right_mix = root.right + (flat.right - root.right) * level_share;
        Vec3<double> const forward = forward_mix * (1.0 / std::sqrt(dot(forward_mix, forward_mix)));
        Vec3<double> const up_raw = cross(right_mix, forward_mix);
        Vec3<double> const up = up_raw * (1.0 / std::sqrt(dot(up_raw, up_raw)));
        foot_base.forward = forward;
        foot_base.up = up;
        foot_base.right = cross(forward, up);
    }
    auto const steps = [](FootStep const& step) {
        return step.right != Length{} || step.forward != Length{} || step.lift != Length{};
    };
    auto const turn_foot = [&](SkeletonPose& turned, Bone foot, FootStep const& step) {
        double const pitch = motion.foot_pitch + step.pitch;
        if (pitch == 0.0 && motion.foot_roll == 0.0 && !level) return;
        BoneFrame const foot_axes =
            detail::rolledFrame(detail::pitchedFrame(foot_base, pitch), motion.foot_roll);
        BoneFrame& bone = turned.bones[toUnderlying(foot)];
        bone.right = foot_axes.right;
        bone.forward = foot_axes.forward;
        bone.up = foot_axes.up;
    };
    auto const turn_feet = [&](SkeletonPose& turned) {
        turn_foot(turned, Bone::k_left_foot, motion.left_foot);
        turn_foot(turned, Bone::k_right_foot, motion.right_foot);
    };
    bool const lifts = motion.foot_lift != Length{};
    bool const hips_move = motion.hip_back != 0.0;
    if (motion.drop == Length{} && !steps(motion.left_foot) && !steps(motion.right_foot) &&
        !lifts && !level && !hips_move) {
        turn_feet(pose);
        return pose;
    }

    Length drop = motion.drop;
    Vec3<Length> shift{};
    if (hips_move) {
        LookOffset const hip_offset = lookHipOffset(state.spawn.suit_type, motion.hip_back);
        drop = std::max(motion.drop, -hip_offset.up);
        shift = flat.forward * hip_offset.forward;
    }
    Vec3<Length> const lowered = root.up * drop;
    if (drop != Length{} || hips_move) {
        for (Bone const bone :
             {Bone::k_pelvis, Bone::k_abdomen, Bone::k_chest, Bone::k_neck, Bone::k_head,
              Bone::k_left_upper_arm, Bone::k_left_forearm, Bone::k_left_hand,
              Bone::k_right_upper_arm, Bone::k_right_forearm, Bone::k_right_hand}) {
            Vec3<Length>& origin = pose.bones[toUnderlying(bone)].origin;
            origin = origin - lowered;
            if (hips_move) origin = origin + shift;
        }
    }
    auto const pose_leg = [&](Bone thigh, Bone shin, Bone foot, FootStep const& step) {
        bool const stepping = steps(step);
        if (drop == Length{} && !stepping && !lifts && !level && !hips_move) return;
        BoneFrame const rest_thigh = pose.bones[toUnderlying(thigh)];
        BoneFrame const rest_shin = pose.bones[toUnderlying(shin)];
        Vec3<Length> const ankle = pose.bones[toUnderlying(foot)].origin;
        Vec3<Length> const target =
            detail::legAnkleTarget(ankle, rest.bones[toUnderlying(foot)].origin.z, root, flat, step,
                                   motion.foot_lift, level_share);
        Vec3<Length> hip = rest_thigh.origin - lowered;
        if (hips_move) hip = hip + shift;
        TwoBonePosture const leg =
            solveTwoBone(hip, target, magnitude(rest_shin.origin - rest_thigh.origin),
                         magnitude(ankle - rest_shin.origin), root.forward);
        Vec3<Length> const placed = stepping || lifts || level ? leg.effector : ankle;
        detail::LimbFrames const limb = detail::limbFrames(
            rest_thigh, {rest_thigh.origin, rest_shin.origin, ankle}, {hip, leg.joint, placed});
        pose.bones[toUnderlying(thigh)] = limb.first;
        pose.bones[toUnderlying(shin)] = limb.second;
        pose.bones[toUnderlying(foot)].origin = placed;
    };
    pose_leg(Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot, motion.left_foot);
    pose_leg(Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot, motion.right_foot);
    turn_feet(pose);
    return pose;
}

/// \brief The smallest drop that lets both feet of `motion` reach their ankle targets.
/// \pre as `torsoSkeletonPose`.
/// \detail Per leg, with `T`, the ankle `target` and the segment lengths `a`, `b` as
///   `torsoSkeletonPose` defines them for `motion` (its `drop` is not read), `h0` the thigh's
///   rest origin under `T`, `u = T.up`, `c = target - h0`, `r = a + b -
///   k_level_stance_reach_margin`: the hip at drop `d` is `h0 - u d`, and the leg's drop is
///   `max(0, -(c . u) - sqrt((c . u)^2 - |c|^2 + r^2))` (the smallest `d >= 0` with `|c + u d| <=
///   r` when one exists; 0 when both roots are negative, a target above the hip that no lowering
///   brings within reach, where the foot then stops at full reach toward it), or the cap when the
///   term under the root is negative (no drop reaches).
///   The result is the larger of the two legs', at most `restLegLength(suit) *
///   k_level_stance_drop_cap_share` (the cap). So with `drop` set to a result below the cap,
///   `torsoSkeletonPose` puts each foot on its target (1e-6 mm); with 2 mm less (when the result
///   is above 2 mm) at least one foot is off its target. 0 for `BodyMotion{}`. Does not depend on
///   `torso_pitch`, `head_pitch`, the foot angles or `board_roll`. Pure.
/// \todo ISSUE 26-11-18-00 Look neck and hip leftovers: level stance ignores the hip shift
[[nodiscard]] inline Length levelStanceDrop(PlayerState const& state, Vec3<double> const& aim_dir,
                                            BodyMotion const& motion) {
    BodyMotion lean_only;
    lean_only.root_pitch = motion.root_pitch;
    lean_only.root_roll = motion.root_roll;
    SkeletonPose const leaned = torsoSkeletonPose(state, aim_dir, lean_only);
    SkeletonPose const rest = restSkeletonPose(state, aim_dir);
    BoneFrame const& flat = rest.bones[toUnderlying(Bone::k_pelvis)];
    BoneFrame const root =
        detail::rolledFrame(detail::pitchedFrame(flat, motion.root_pitch), motion.root_roll);
    bool const level =
        (motion.root_pitch != 0.0 || motion.root_roll != 0.0) && motion.feet_level != 0.0;
    double const level_share = level ? motion.feet_level : 0.0;
    double const cap_mm = (restLegLength(state.spawn.suit_type) * k_level_stance_drop_cap_share)
                              .numerical_value_in(mm);
    double const margin_mm = k_level_stance_reach_margin.numerical_value_in(mm);
    auto const leg_drop_mm = [&](Bone thigh, Bone shin, Bone foot, FootStep const& step) {
        Vec3<Length> const hip = leaned.bones[toUnderlying(thigh)].origin;
        Vec3<Length> const knee = leaned.bones[toUnderlying(shin)].origin;
        Vec3<Length> const ankle = leaned.bones[toUnderlying(foot)].origin;
        Vec3<Length> const target =
            detail::legAnkleTarget(ankle, rest.bones[toUnderlying(foot)].origin.z, root, flat, step,
                                   motion.foot_lift, level_share);
        double const reach_mm = magnitude(knee - hip).numerical_value_in(mm) +
                                magnitude(ankle - knee).numerical_value_in(mm) - margin_mm;
        Vec3<Length> const to_target = target - hip;
        Vec3<double> const c{to_target.x.numerical_value_in(mm), to_target.y.numerical_value_in(mm),
                             to_target.z.numerical_value_in(mm)};
        double const along = dot(c, root.up);
        double const discriminant = along * along - dot(c, c) + reach_mm * reach_mm;
        if (discriminant < 0.0) return cap_mm;
        return std::max(0.0, -along - std::sqrt(discriminant));
    };
    double const drop_mm = std::max(
        leg_drop_mm(Bone::k_left_thigh, Bone::k_left_shin, Bone::k_left_foot, motion.left_foot),
        leg_drop_mm(Bone::k_right_thigh, Bone::k_right_shin, Bone::k_right_foot,
                    motion.right_foot));
    return std::min(drop_mm, cap_mm) * mm;
}

/// \brief Where the drawn feet stand and which way their soles face: the rest feet's axes under
///   `motion`, with the origin at the rest feet point moved by
///   the root transform.
/// \pre as `torsoSkeletonPose`.
/// \detail Axes: the right foot bone's axes of `torsoSkeletonPose(state, aim_dir, motion)` when
///   `right_foot.pitch == 0` (the rest pelvis axes pitched by `root_pitch`, rolled by `root_roll`,
///   then pitched by `foot_pitch` and rolled by `foot_roll`; no `FootStep` plays a part). Origin:
///   `P0 - T.up * shoulder_up`, with `T` the root axes (pitch and roll only), `P0 =
///   state.live.body.position + (0, 0, shoulder_up)` and `shoulder_up` from
///   `suitGeometry(state.spawn.suit_type).body_proportions` -- the point `state.live.body.position`
///   maps to under the root transform. With all four angles 0 the origin is
///   `state.live.body.position` (1e-9 mm) and `up` is `(0, 0, 1)`. The origin depends on `motion`
///   only through `root_pitch` and `root_roll`; the axes only through those and `foot_pitch`,
///   `foot_roll` (not drop, torso, head, a `FootStep`, `board_roll` or `foot_lift`). Translating
///   `state.live.body.position` translates the origin. It does not read `feet_level`: under a
///   level-feet lean the drawn feet stand at `torsoSkeletonPose`'s foot bones, not here. Pure.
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
