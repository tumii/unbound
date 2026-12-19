/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <numbers>

#include "src/unbound/animation/human_arm_types.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/state/agent.hpp"

// Where a hand goes and how an arm reaches it: digit curls, the palm, hand targets and their blends
// (blendedHand, slerpedHand, turnedHand), the ready arm, the two-bone arm solve and its elbow
// hints, the grip and front-attach targets on a gun. Presentation only; pure.
// The hold rules cited here (`humanArmPoses`, `settledHoldArms`) live in human_arm_pose.hpp;
// `detail::poseArm` and `posedSkeleton` in skeleton_pose.hpp; `torsoSkeletonPose` in
// body_motion.hpp.
namespace unbound {

/// \brief The curl of `digit`'s two segments in `grip`, in radians, each in [0, pi/2].
/// \pre `digit != Digit::k_count`.
/// \detail `k_open`: 0 and 0 for every digit. `k_fist`: pi/2 and pi/2 for every digit.
///   `k_cradle`: pi/2 and 0 for the thumb, 0 and 0 for the index and the mitt.
///   `k_trigger`: pi/2 and pi/2 for the thumb and the mitt; the index less than pi/2 on both
///   segments and more than `k_relaxed`'s. `k_relaxed`: strictly between 0 and pi/2 on both
///   segments of every digit. So on each segment `0 = k_open < k_relaxed < k_trigger's index <
///   pi/2 = k_fist`; the in-between values are engineering choices to be judged in pictures and
///   are not part of this contract.
[[nodiscard]] constexpr DigitCurl digitCurl(HandGrip grip, Digit digit) {
    double const closed = std::numbers::pi / 2.0;
    switch (grip) {
        case HandGrip::k_open:
            return DigitCurl{.proximal = 0.0, .distal = 0.0};
        case HandGrip::k_relaxed:
            return DigitCurl{.proximal = std::numbers::pi / 6.0, .distal = std::numbers::pi / 6.0};
        case HandGrip::k_fist:
            return DigitCurl{.proximal = closed, .distal = closed};
        case HandGrip::k_cradle:
            if (digit == Digit::k_thumb) return DigitCurl{.proximal = closed, .distal = 0.0};
            return DigitCurl{.proximal = 0.0, .distal = 0.0};
        case HandGrip::k_trigger:
            break;
    }
    if (digit == Digit::k_index) {
        return DigitCurl{.proximal = std::numbers::pi / 4.0, .distal = std::numbers::pi / 4.0};
    }
    return DigitCurl{.proximal = closed, .distal = closed};
}

namespace detail {

/// \brief The largest `forward` coordinate, about the palm centre, of any corner of the two boxes
///   of `finger` (`k_index` or `k_mitt` geometry) curled by `curl`, as `handPose` builds them (the
///   knuckle `forward` of `finger`, `e = forward`, `n = -up`): with `(x, y) = curl`, `l1`, `l2`,
///   `t` the finger's lengths and half thickness and `k` its knuckle's `forward`, the larger of `k
///   + l1 cos x + t sin x` (proximal) and `k + l1 cos x + max(0, l2 cos(x + y)) + t |sin(x + y)|`
///   (distal).
/// \pre each curl in [0, pi/2].
[[nodiscard]] Length fingerForwardReach(DigitGeometry const& finger, DigitCurl curl);

/// \brief How far ahead of its palm centre, along the hand's `forward`, `suit`'s hand closed as
///   `grip` reaches (`handPose`'s boxes): the largest of the palm's `palm_half.forward`, the
///   thumb's half width (its boxes' extent along `forward`) and `fingerForwardReach` of the
///   index and the mitt with `digitCurl(grip, .)`.
/// \pre `suit` valid.
[[nodiscard]] Length handForwardReach(suit::SuitType suit, HandGrip grip);

}  // namespace detail

/// \brief `arm.wrist + arm.hand_forward * suitHand(suit).wrist_to_palm`: the palm centre of `arm`.
/// \pre `suit` valid.
[[nodiscard]] Vec3<Length> palmCenter(suit::SuitType suit, HumanArmPose const& arm);

/// \brief The posed forearm bone of `arm` (that `side`'s arm) over the torso skeleton `torso`:
///   `detail::limbFrames(U, {U.origin, E.origin, W.origin}, {arm.shoulder, arm.elbow,
///   arm.wrist}).second` with `U`, `E`, `W` that side's upper-arm, forearm and hand bones of
///   `torso`. With `torso = torsoSkeletonPose(state, aim.frame, motion)` and `arm` that side of
///   `humanArmPoses(state, aim, now, motion, presentation)` it equals `posedSkeleton(state, aim,
///   now, motion, presentation).bones[k_<side>_forearm]` bit for bit (`detail::poseArm`,
///   skeleton_pose.hpp, builds the forearm through it; `torsoSkeletonPose` is in body_motion.hpp,
///   `humanArmPoses` in human_arm_pose.hpp, `posedSkeleton` in skeleton_pose.hpp). Depends only on
///   the three joints, never on the hand axes. Pure.
/// \pre as `detail::poseArm` in skeleton_pose.hpp (`torso`'s rest elbow differs from its shoulder
/// and wrist and the
///   rest arm is bent); `side` is `k_left` or `k_right`.
[[nodiscard]] BoneFrame forearmBone(SkeletonPose const& torso, HumanArmPose const& arm,
                                    BodySide side);

namespace detail {

/// \brief `up` (world up unless given) made orthogonal to `forward` and normalised; when that is
///   shorter than 1e-6, `side` made orthogonal to `forward` and normalised.
/// \pre `forward` and `up` unit; `side` not parallel to `forward` when `forward` is parallel to
///   `up`.
[[nodiscard]] Vec3<double> levelUp(Vec3<double> const& forward, Vec3<double> const& side,
                                   Vec3<double> const& up = {0.0, 0.0, 1.0});

/// \brief `suitHand(suit).wrist_to_palm` as a length.
[[nodiscard]] Length wristToPalm(suit::SuitType suit);

/// \brief The hand target whose wrist is `wrist`: palm `wrist + forward * wristToPalm(suit)`,
///   axes `forward` and `up`, `grip`.
/// \pre `forward` and `up` unit and orthogonal.
[[nodiscard]] HandTarget handFromWrist(suit::SuitType suit, Vec3<Length> const& wrist,
                                       Vec3<double> const& forward, Vec3<double> const& up,
                                       HandGrip grip);

/// \brief The blend of two hand targets by `s` (`humanArmPoses`' blend rule): `palm = a.palm +
///   (b.palm - a.palm) * s`; `forward = a.forward + (b.forward - a.forward) * s` normalised
///   (`a.forward` when shorter than 1e-6); `up = a.up + (b.up - a.up) * s` made orthogonal to
///   `forward` and normalised (`levelUp(forward, side)` when shorter than 1e-6); `grip` is `b`'s
///   when `s >= 1/2`, else `a`'s.
[[nodiscard]] HandTarget blendedHand(HandTarget const& a, HandTarget const& b, double s,
                                     Vec3<double> const& side);

/// \brief `a` turned toward `b` by `s` in [0, 1]: palm `a.palm + (b.palm - a.palm) * s`;
///   `forward = slerpUnit(a.forward, b.forward, s, side)`; `up` = `slerpUnit(a.up, b.up, s, side)`
///   made orthogonal to `forward`, normalised (`levelUp(forward, side)` when shorter than 1e-6);
///   grip `b.grip` from `s >= 1/2`, else `a.grip`. Unit, orthogonal axes for every `s`; `a`'s palm
///   and forward at 0, `b`'s palm and forward at 1. Unlike `blendedHand` it never passes a
///   near-zero forward between opposite forwards. Pure.
/// \pre `a`, `b` axes unit; `side` non-zero.
[[nodiscard]] HandTarget slerpedHand(HandTarget const& a, HandTarget const& b, double s,
                                     Vec3<double> const& side);

/// \brief The roll beyond which `turnedHand` turns the long way when the short way's half-way
///   `up` faces away from its `outward`: 120 degrees, in radians. Engineering: above the largest
///   roll of an even steady ease (about 115 degrees), below the half turns onto and off the
///   steady (about 180).
inline constexpr double k_hand_turn_long_way = 2.0 * std::numbers::pi / 3.0;

/// \brief `a` turned toward `b` by `s` as one forearm turn: the hand's `forward` swings along the
///   great circle from `a.forward` to `b.forward`, carrying `a.up` with it, and the hand rolls
///   about its `forward` at an even rate; a roll of more than `k_hand_turn_long_way` passes the
///   back of the hand (`up`) toward `outward`. Pure.
/// \pre `a.forward`, `a.up`, `b.forward`, `b.up` unit, each pair orthogonal (within 1e-9);
///   `side` and `outward` non-zero; when `a.forward` and `b.forward` are antiparallel, `side` not
///   parallel to `a.forward`.
/// \detail `s <= 0` returns `a` and `s >= 1` returns `b`, exactly. Otherwise, with `R(k, x)` the
///   rotation by angle `x` about the unit axis `k` (right-hand rule):
///   - `Θ = acos(clamp(dot(a.forward, b.forward), -1, 1))`; `n = unit(cross(a.forward,
///     b.forward))`, or `unit(side - a.forward * dot(side, a.forward))` when that cross product is
///     shorter than 1e-9;
///   - `forward = R(n, s Θ) a.forward`, equal to `slerpUnit(a.forward, b.forward, s, side)` within
///     1e-9; the carried up `c(s) = R(n, s Θ) a.up`;
///   - `φ0` in (-π, π], the signed angle about `b.forward` from `c(1)` to `b.up`:
///     `atan2(dot(cross(c(1), b.up), b.forward), dot(c(1), b.up))`;
///   - `φ = φ0`, except when `|φ0| > k_hand_turn_long_way` and `dot(R(b.forward, φ0 / 2) c(1),
///     outward) < 0`: then `φ = φ0 - 2π sign(φ0)` (the long way, whose half-way `up` faces
///     `outward`);
///   - `up = R(forward, s φ) c(s)`; `palm = a.palm + (b.palm - a.palm) * s`; `grip` is `b.grip`
///     for `s >= 1/2`, else `a.grip`.
///   So `forward` and `up` are unit and orthogonal (within 1e-9) for every `s`, continuous in `s`
///   and reach `b`'s axes as `s -> 1`; the swing angle is `s Θ` and the roll about `forward`
///   relative to `c(s)` is `s φ`, both linear in `s`. With equal forwards the result is `a.up`
///   rolled by `s φ` about `a.forward`. An exact half turn (`b.up = -c(1)`) with `outward`
///   orthogonal to `b.forward` and `c(1)` has the half-way `up` equal to `outward`, normalised.
///   The direction is chosen per pair `(a, b)`, so inputs that cross `|φ0| =
///   k_hand_turn_long_way`, or move `R(b.forward, φ0 / 2) c(1)` across the plane orthogonal to
///   `outward`, switch it.
[[nodiscard]] HandTarget turnedHand(HandTarget const& a, HandTarget const& b, double s,
                                    Vec3<double> const& side, Vec3<double> const& outward);

/// \brief The ready pose of the arm on `side` carried by `torso` (a `torsoSkeletonPose`): the
///   origins of that side's upper arm, forearm and hand bones as shoulder, elbow and wrist (the
///   `suitBody` `k_shoulder_joint` and `k_elbow_joint` centres and the forearm capsule's end, which
///   sit on those joints), hold `k_ready`, grip `k_relaxed`, `hand_forward = unit(wrist - elbow)`,
///   `hand_up = levelUp(hand_forward, chest.right, chest.up)` with `chest` the torso's chest bone.
/// \pre `side` is `k_left` or `k_right`.
[[nodiscard]] HumanArmPose readyArmPose(SkeletonPose const& torso, BodySide side);

/// \brief The hand target of the ready arm `ready`: its palm centre, its hand axes, its grip.
[[nodiscard]] HandTarget readyHand(suit::SuitType suit, HumanArmPose const& ready);

/// \brief The hand forward that keeps the wrist out of the arm's inner reach: with `v = palm -
///   shoulder`, the wrist is `palm - forward * to_palm`; when `|v - forward * to_palm| >=
///   inner_reach`, `forward` itself; otherwise `forward` turned in the plane of `forward` and `v`,
///   away from `v`, by the least angle that puts the wrist at distance `inner_reach` from
///   `shoulder`: `c * unit(v) + sqrt(1 - c^2) * w` with `c = clamp((|v|^2 + to_palm^2 -
///   inner_reach^2) / (2 * to_palm * |v|), -1, 1)` and `w` the unit part of `forward` orthogonal
///   to `v` (when `|v| + to_palm < inner_reach` no direction reaches it and the result is
///   `-unit(v)`, the farthest wrist). `forward` itself when `|v|` is below 1e-9 mm or `forward` is
///   parallel to `v` within 1e-9.
/// \pre `forward` unit; `to_palm > 0`.
[[nodiscard]] Vec3<double> innerReachForward(Vec3<Length> const& shoulder, Vec3<Length> const& palm,
                                             Vec3<double> const& forward, Length to_palm,
                                             Length inner_reach);

/// \brief The arm from `ready.shoulder` with `state`'s arm segment lengths, holding `hold` with
///   `target`'s grip: its hand forward `f = innerReachForward(ready.shoulder, target.palm,
///   target.forward, wristToPalm, |upper_arm_length - forearm_length|)`, its hand up `target.up`
///   made orthogonal to `f` and normalised (`levelUp(f, side)` when that is shorter than 1e-6),
///   and its wrist solved (`solveTwoBone`, elbow bent toward `hint`) for `target.palm - f *
///   wristToPalm`.
/// \pre `target.forward` unit.
[[nodiscard]] HumanArmPose solvedArmPose(PlayerState const& state, HumanArmPose const& ready,
                                         HandTarget const& target, Vec3<double> const& hint,
                                         HandHold hold, Vec3<double> const& side);

/// \brief `target` pulled toward `shoulder` onto the sphere of radius `reach` when it lies farther
///   than `reach`: `shoulder + unit(target - shoulder) * min(|target - shoulder|, reach)`;
///   `target` itself when within reach.
/// \pre `reach > 0`.
[[nodiscard]] Vec3<Length> clampedToReach(Vec3<Length> const& shoulder, Vec3<Length> const& target,
                                          Length reach);

/// \brief The elbow bend hint that makes a two-bone solve to `ready.wrist` reproduce the ready
///   elbow's side: `ready.elbow` minus the midpoint of `ready.shoulder` and `ready.wrist`, as a
///   unit vector; `fallback` when that is shorter than 1e-9 mm.
[[nodiscard]] Vec3<double> readyElbowHint(HumanArmPose const& ready, Vec3<double> const& fallback);

/// \brief The default elbow hint of the arm on `side` (`k_left` or `k_right`) on the chest `chest`:
///   `unit(chest.right - chest.up)` for the right arm, `unit(-chest.right - chest.up)` for the left
///   (elbow out and down; every settled hold but a steady, support or eased `k_ready`
///   left arm, which uses `supportElbowHint`).
[[nodiscard]] Vec3<double> defaultElbowHint(BoneFrame const& chest, BodySide side);

/// \brief The elbow hint of the right arm taking a tube-stowed gun at the right hand-over key
///   (muzzle down beside the right hip, grip back) on the chest `chest`: `-chest.forward` (elbow
///   straight back). The default hint `defaultElbowHint` (elbow out and down) twists the forearm
///   about 105 degrees off the joint-limit table's rest roll for a gun held muzzle down there.
[[nodiscard]] Vec3<double> keyElbowHint(BoneFrame const& chest);

/// \brief The elbow hint of the right arm while a tube brings a gun to the right hand-over key
///   (`humanArmPoses`' incoming tube rule) on the chest `chest`: `chest.right` (elbow straight
///   out, so the gun passes between the hip and the arm).
[[nodiscard]] Vec3<double> liftElbowHint(BoneFrame const& chest);

/// \brief How far (degrees) the support elbow hint points below the chest's outward axis.
inline constexpr double k_support_elbow_down_deg = 30.0;
/// \brief How far (degrees) the support elbow hint turns from outward toward the chest's forward.
inline constexpr double k_support_elbow_forward_deg = 20.0;

/// \brief The left elbow hint of a settled or easing steady or support hold on the chest `chest`:
///   `-cos d cos f * chest.right - sin d * chest.up + cos d sin f * chest.forward`, `d =
///   k_support_elbow_down_deg`, `f = k_support_elbow_forward_deg`: elbow out, down and a little
///   forward, so the upper arm passes outside a female chest's breasts. Unit when `chest`'s axes
///   are orthonormal. Pure.
/// \pre `chest`'s axes orthonormal.
[[nodiscard]] Vec3<double> supportElbowHint(BoneFrame const& chest);

/// \brief The hint `from` turned toward `to` by `s` (clamped to [0, 1]): `unit((1 - s) from + s
///   to)`, `to` when that is shorter than 1e-9. `from` at `s == 0`, `to` at `s == 1`.
/// \pre `from`, `to` unit.
[[nodiscard]] Vec3<double> blendedHint(Vec3<double> const& from, Vec3<double> const& to, double s);

/// \brief The `k_grip` target of the hand on `side` on `type` posed as `box` (`humanArmPoses`'
///   `grip(X, w, side)`): palm `gripPalmPoint(box, type, suit, side)`, `forward = box.forward`, `up
///   = box.right * s` (`s = +1` right, `-1` left), `k_trigger` for the right hand and `k_fist` for
///   the left.
/// \pre as `gripPalmPoint`.
[[nodiscard]] HandTarget gripTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                                    suit::SuitType suit, BodySide side);

/// \brief The left hand's target on `type` posed as `box` while it carries a tube-stowed gun
///   between the take-over and the left hand-over key: the hand on the gun's front attach
///   (`tubeAttachPoint(box, type, k_left)`, the barrel's top behind the muzzle), palm down on it,
///   fingers toward the gun's rear: `palm = attach + box.up * suitHand(suit).palm_half.up` (the
///   palm's inner face on the top face), `forward = -box.forward`, `up = box.up` (the back of the
///   hand up), grip `k_fist`. So the wrist (`palm - forward * wrist_to_palm`) lies on the muzzle
///   side of the palm: outboard at the take-over (barrel left), above the palm at the left
///   hand-over (barrel up). Moves with `box` under translation and rotation. Pure.
/// \pre `box`'s axes unit and orthogonal.
/// \todo ISSUE 26-11-27-01 Left hand cups the muzzle on the outgoing gun
[[nodiscard]] HandTarget frontAttachTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                                           suit::SuitType suit);

}  // namespace detail

}  // namespace unbound
