#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_ready_pose.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/forearm_mount.hpp"
#include "src/unbound/animation/grip_point.hpp"
#include "src/unbound/animation/hand_carry.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/animation/speed_lance_pose.hpp"
#include "src/unbound/animation/tube_switch.hpp"
#include "src/unbound/animation/weapon_blend.hpp"
#include "src/unbound/animation/weapon_parts.hpp"
#include "src/unbound/animation/weapon_progress.hpp"
#include "unbound/common/angle.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/melee_table.hpp"
#include "unbound/common/weapon/weapon_category_type.hpp"
#include "unbound/common/weapon/weapons.hpp"
#include "unbound/game/loadout.hpp"
#include "unbound/kinematics/buckler.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/kinematics/wrist_laser.hpp"
#include "unbound/modelling/suit/body.hpp"
#include "unbound/modelling/suit/forearm_hull.hpp"
#include "unbound/modelling/suit/forearm_mounts.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/steady_pitch.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// The suit's own two human arms, posed to hold what the current carrier holds: the right hand on
// a held weapon's grip, the left hand steadying it, the left arm stretched along the aim (the
// wrist laser) or taking the melee grip off its forearm rail, swinging it and putting it back; the
// static ready pose otherwise. Each arm places its palm on a hand target and solves the wrist
// behind it (the hand's boxes are hand_pose.hpp).
// Presentation only; no simulation code reads it. Pure, a function of state (plus a
// caller-supplied aim and time) alone.
namespace unbound {

/// \brief What a human arm does: `k_ready` the static ready pose of `suitBody` (or a left arm less
///   than halfway eased off a steady toward it, `settledHoldArms`); `k_grip` a hand
///   on the held weapon's grip (the right hand; the left hand while it holds an outgoing gun on
///   its way back to the left hip); `k_steady` left hand under the held weapon's left edge;
///   `k_laser` left arm stretched along the aim (the wrist laser); `k_melee` the left hand takes,
///   swings and puts back the melee weapon; `k_reload` left hand working a reload (the pistol's
///   magazine, the shotgun's breech); `k_lance` a hand on the held-out speed lance (both arms);
///   `k_buckler` the left fist holding the raised buckler's projector out along the aim.
enum class HandHold : std::uint8_t {
    k_ready,
    k_grip,
    k_steady,
    k_laser,
    k_melee,
    k_reload,
    k_lance,
    k_buckler
};

/// \brief How a hand is closed: `k_open` flat; `k_relaxed` slightly curled (the ready hand);
///   `k_fist` closed; `k_trigger` closed with the index finger half curled; `k_cradle` the fingers
///   flat and the thumb raised at a right angle toward the palm side (the steadying hand: palm
///   under the gun, thumb along its side).
enum class HandGrip : std::uint8_t { k_open, k_relaxed, k_fist, k_trigger, k_cradle };

/// \brief The curl of one digit's two segments, in radians: `proximal` about the knuckle,
///   `distal` about the joint between the segments, relative to the proximal segment.
struct DigitCurl {
    double proximal;
    double distal;
};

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
[[nodiscard]] inline Length fingerForwardReach(DigitGeometry const& finger, DigitCurl curl) {
    double const k = finger.knuckle.forward.numerical_value_in(mm);
    double const l1 = finger.proximal_length.numerical_value_in(mm);
    double const l2 = finger.distal_length.numerical_value_in(mm);
    double const t = finger.half_thickness.numerical_value_in(mm);
    double const bent = curl.proximal + curl.distal;
    double const knuckle_to_joint = l1 * std::cos(curl.proximal);
    double const proximal = k + knuckle_to_joint + (t * std::sin(curl.proximal));
    double const distal =
        k + knuckle_to_joint + std::max(0.0, l2 * std::cos(bent)) + (t * std::abs(std::sin(bent)));
    return std::max(proximal, distal) * mm;
}

/// \brief How far ahead of its palm centre, along the hand's `forward`, `suit`'s hand closed as
///   `grip` reaches (`handPose`'s boxes): the largest of the palm's `palm_half.forward`, the
///   thumb's half thickness (its boxes' extent along `forward`) and `fingerForwardReach` of the
///   index and the mitt with `digitCurl(grip, .)`.
/// \pre `suit` valid.
[[nodiscard]] inline Length handForwardReach(suit::SuitType suit, HandGrip grip) {
    HandGeometry const& g = suitHand(suit);
    Length reach = MilliMeterF64{
        std::max(g.palm_half.forward, g.digits[toUnderlying(Digit::k_thumb)].half_thickness)};
    for (Digit const digit : {Digit::k_index, Digit::k_mitt}) {
        reach = std::max(reach,
                         fingerForwardReach(g.digits[toUnderlying(digit)], digitCurl(grip, digit)));
    }
    return reach;
}

}  // namespace detail

/// \brief One posed human arm in world space: shoulder joint centre, elbow, wrist joint; the
///   hand's axes `hand_forward` (wrist toward knuckles) and `hand_up` (out of the back of the
///   hand), unit and orthogonal; what it holds and how the hand is closed. The palm centre is
///   `wrist + hand_forward * suitHand(suit).wrist_to_palm` (`palmCenter`). `open_share` in [0, 1]:
///   how far the hand is opened from its `grip`'s curl toward `k_open`'s (`blendedDigitCurl`); 0
///   for every arm except the right arm during a side-arm draw or put-away and the left arm in the
///   melee grab and put-back (`humanArmPoses`).
struct HumanArmPose {
    Vec3<Length> shoulder;
    Vec3<Length> elbow;
    Vec3<Length> wrist;
    Vec3<double> hand_forward{};
    Vec3<double> hand_up{};
    HandHold hold = HandHold::k_ready;
    HandGrip grip = HandGrip::k_relaxed;
    double open_share = 0.0;
};

/// \brief Both human arms.
struct HumanArmPoses {
    HumanArmPose left;
    HumanArmPose right;
};

/// \brief Fraction of the arm's reach inside which the left hand may steady a weapon.
inline constexpr double k_steady_reach_fraction = 19.0 / 20.0;

/// \brief Fraction of the arm's reach the laser arm stretches to.
inline constexpr double k_laser_reach_fraction = 49.0 / 50.0;

/// \brief The share of the arm's reach (`upper_arm_length + forearm_length`) within which a
///   gripping or steadying hand's wrist target must lie for a settled hold: the steadying hand's
///   own `k_steady_reach_fraction`, so neither arm locks straight. The laser
///   and buckler arms (`k_laser_reach_fraction`) are exempt: they point by design.
inline constexpr double k_hold_reach_fraction = 19.0 / 20.0;

/// \brief The reach margin over which the left hand's steady eases out (engineering: about 5
///   degrees of pitch at a 0.6 m reach, so the release reads as a deliberate let-go, not a pop).
inline constexpr MilliMeterF64 k_steady_release_band = 50.0 * mm;

/// \brief The view-pitch band (degrees) over which the left hand's steady eases in from the ends of
///   its steady interval (`steadyPitchWeight`): about the pitch the reach band
///   `k_steady_release_band` spans at a 0.6 m reach. Engineering.
inline constexpr double k_steady_release_pitch_band = 5.0;

/// \brief The left hand's steady weight at view pitch `pitch_deg` (degrees) for the steady interval
///   `steady` (`steadyPitchInterval`): 0 when `steady` is empty; else `e(s)` with `e(s) = 3 s^2 - 2
///   s^3` and `s = clamp(min(pitch_deg - steady.min_deg, steady.max_deg - pitch_deg) /
///   k_steady_release_pitch_band, 0, 1)`. So 0 at and outside the interval's ends, 1 from
///   `k_steady_release_pitch_band` inside both ends on, continuous in `pitch_deg`, `C^1`. Pure.
[[nodiscard]] constexpr double steadyPitchWeight(SteadyPitchInterval steady, double pitch_deg) {
    if (steady.min_deg > steady.max_deg) return 0.0;
    double const inside = std::min(pitch_deg - static_cast<double>(steady.min_deg),
                                   static_cast<double>(steady.max_deg) - pitch_deg);
    double const s = std::clamp(inside / k_steady_release_pitch_band, 0.0, 1.0);
    return s * s * (3.0 - (2.0 * s));
}

/// \brief `state`'s view pitch in degrees (`pitchFromQuantum(state.live.look.view_pitch)`), the
///   pitch the steady interval is read at. Pure.
[[nodiscard]] inline double steadyViewPitchDeg(PlayerState const& state) {
    return pitchFromQuantum(state.live.look.view_pitch) * (180.0 / std::numbers::pi);
}

/// \brief How far the core forearm's wrist end stays below the held grip box's bottom face while
///   the left hand steadies (`detail::steadyWristDepth`). Engineering.
inline constexpr MilliMeterF64 k_steady_wrist_clearance = 2.0 * mm;

/// \brief The left hand's steady weight for the reach margin `margin` (`steadyMargin`): `e(s)` with
///   `s = clamp(margin / k_steady_release_band, 0, 1)` and `e(s) = 3 s^2 - 2 s^3`. So 0 for `margin
///   <= 0`, 1 for `margin >= k_steady_release_band`, 1/2 at half the band, strictly increasing in
///   between, with zero slope at both ends of the band (`C^1` in `margin`). Pure.
[[nodiscard]] constexpr double steadyWeight(MilliMeterF64 margin) {
    double const s = std::clamp(
        margin.numerical_value_in(mm) / k_steady_release_band.numerical_value_in(mm), 0.0, 1.0);
    return s * s * (3.0 - (2.0 * s));
}

/// \brief How far (mm, along the segment) beyond either end of the steadying edge a reachable
///   point still counts as that end (`leftSteadyPoint`), absorbing floating-point rounding.
/// \todo ISSUE 26-09-28-19 Human arm and hand pose test/doc nits
inline constexpr double k_steady_end_tolerance_mm = 1e-6;

/// \brief `arm.wrist + arm.hand_forward * suitHand(suit).wrist_to_palm`: the palm centre of `arm`.
/// \pre `suit` valid.
[[nodiscard]] inline Vec3<Length> palmCenter(suit::SuitType suit, HumanArmPose const& arm) {
    return arm.wrist + arm.hand_forward * MilliMeterF64{suitHand(suit).wrist_to_palm};
}

/// \brief The posed forearm bone of `arm` (that `side`'s arm) over the torso skeleton `torso`:
///   `detail::limbFrames(U, {U.origin, E.origin, W.origin}, {arm.shoulder, arm.elbow,
///   arm.wrist}).second` with `U`, `E`, `W` that side's upper-arm, forearm and hand bones of
///   `torso`. With `torso = torsoSkeletonPose(state, aim.frame, motion)` and `arm` that side of
///   `humanArmPoses(state, aim, now, motion, presentation)` it equals `posedSkeleton(state, aim,
///   now, motion, presentation).bones[k_<side>_forearm]` bit for bit (`detail::poseArm` builds the
///   forearm through it). Depends only on the three joints, never on the hand axes. Pure.
/// \pre as `detail::poseArm` (`torso`'s rest elbow differs from its shoulder and wrist and the
///   rest arm is bent); `side` is `k_left` or `k_right`.
[[nodiscard]] inline BoneFrame forearmBone(SkeletonPose const& torso, HumanArmPose const& arm,
                                           BodySide side) {
    bool const left = side == BodySide::k_left;
    BoneFrame const& upper_arm =
        torso.bones[toUnderlying(left ? Bone::k_left_upper_arm : Bone::k_right_upper_arm)];
    BoneFrame const& forearm =
        torso.bones[toUnderlying(left ? Bone::k_left_forearm : Bone::k_right_forearm)];
    BoneFrame const& hand =
        torso.bones[toUnderlying(left ? Bone::k_left_hand : Bone::k_right_hand)];
    return detail::limbFrames(upper_arm, {upper_arm.origin, forearm.origin, hand.origin},
                              {arm.shoulder, arm.elbow, arm.wrist})
        .second;
}

namespace detail {

/// \brief Where a hand goes: its palm centre `palm`, its axes `forward` and `up` (unit,
///   orthogonal) and its `grip`.
struct HandTarget {
    Vec3<Length> palm;
    Vec3<double> forward;
    Vec3<double> up;
    HandGrip grip = HandGrip::k_relaxed;
};

/// \brief `up` (world up unless given) made orthogonal to `forward` and normalised; when that is
///   shorter than 1e-6, `side` made orthogonal to `forward` and normalised.
/// \pre `forward` and `up` unit; `side` not parallel to `forward` when `forward` is parallel to
///   `up`.
[[nodiscard]] inline Vec3<double> levelUp(Vec3<double> const& forward, Vec3<double> const& side,
                                          Vec3<double> const& up = {0.0, 0.0, 1.0}) {
    Vec3<double> const across = up - forward * dot(up, forward);
    if (magnitude(across) >= 1e-6) return normalized(across);
    return normalized(side - forward * dot(side, forward));
}

/// \brief `suitHand(suit).wrist_to_palm` as a length.
[[nodiscard]] inline Length wristToPalm(suit::SuitType suit) {
    return MilliMeterF64{suitHand(suit).wrist_to_palm};
}

/// \brief The hand target whose wrist is `wrist`: palm `wrist + forward * wristToPalm(suit)`,
///   axes `forward` and `up`, `grip`.
/// \pre `forward` and `up` unit and orthogonal.
[[nodiscard]] inline HandTarget handFromWrist(suit::SuitType suit, Vec3<Length> const& wrist,
                                              Vec3<double> const& forward, Vec3<double> const& up,
                                              HandGrip grip) {
    return HandTarget{
        .palm = wrist + forward * wristToPalm(suit), .forward = forward, .up = up, .grip = grip};
}

/// \brief The blend of two hand targets by `s` (`humanArmPoses`' blend rule): `palm = a.palm +
///   (b.palm - a.palm) * s`; `forward = a.forward + (b.forward - a.forward) * s` normalised
///   (`a.forward` when shorter than 1e-6); `up = a.up + (b.up - a.up) * s` made orthogonal to
///   `forward` and normalised (`levelUp(forward, side)` when shorter than 1e-6); `grip` is `b`'s
///   when `s >= 1/2`, else `a`'s.
[[nodiscard]] inline HandTarget blendedHand(HandTarget const& a, HandTarget const& b, double s,
                                            Vec3<double> const& side) {
    Vec3<double> const mixed_forward = a.forward + (b.forward - a.forward) * s;
    Vec3<double> const forward =
        magnitude(mixed_forward) < 1e-6 ? a.forward : normalized(mixed_forward);
    Vec3<double> const mixed_up = a.up + (b.up - a.up) * s;
    Vec3<double> const across = mixed_up - forward * dot(mixed_up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    return HandTarget{.palm = a.palm + (b.palm - a.palm) * s,
                      .forward = forward,
                      .up = up,
                      .grip = s >= 0.5 ? b.grip : a.grip};
}

/// \brief `a` turned toward `b` by `s` in [0, 1]: palm `a.palm + (b.palm - a.palm) * s`;
///   `forward = slerpUnit(a.forward, b.forward, s, side)`; `up` = `slerpUnit(a.up, b.up, s, side)`
///   made orthogonal to `forward`, normalised (`levelUp(forward, side)` when shorter than 1e-6);
///   grip `b.grip` from `s >= 1/2`, else `a.grip`. Unit, orthogonal axes for every `s`; `a`'s palm
///   and forward at 0, `b`'s palm and forward at 1. Unlike `blendedHand` it never passes a
///   near-zero forward between opposite forwards. Pure.
/// \pre `a`, `b` axes unit; `side` non-zero.
[[nodiscard]] inline HandTarget slerpedHand(HandTarget const& a, HandTarget const& b, double s,
                                            Vec3<double> const& side) {
    Vec3<double> const forward = slerpUnit(a.forward, b.forward, s, side);
    Vec3<double> const turned_up = slerpUnit(a.up, b.up, s, side);
    Vec3<double> const across = turned_up - forward * dot(turned_up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    return HandTarget{.palm = a.palm + (b.palm - a.palm) * s,
                      .forward = forward,
                      .up = up,
                      .grip = s >= 0.5 ? b.grip : a.grip};
}

/// \brief The ready pose of the arm on `side` carried by `torso` (a `torsoSkeletonPose`): the
///   origins of that side's upper arm, forearm and hand bones as shoulder, elbow and wrist (the
///   `suitBody` `k_shoulder_joint` and `k_elbow_joint` centres and the forearm capsule's end, which
///   sit on those joints), hold `k_ready`, grip `k_relaxed`, `hand_forward = unit(wrist - elbow)`,
///   `hand_up = levelUp(hand_forward, chest.right, chest.up)` with `chest` the torso's chest bone.
/// \pre `side` is `k_left` or `k_right`.
[[nodiscard]] inline HumanArmPose readyArmPose(SkeletonPose const& torso, BodySide side) {
    bool const left = side == BodySide::k_left;
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    Vec3<Length> const shoulder =
        torso.bones[toUnderlying(left ? Bone::k_left_upper_arm : Bone::k_right_upper_arm)].origin;
    Vec3<Length> const elbow =
        torso.bones[toUnderlying(left ? Bone::k_left_forearm : Bone::k_right_forearm)].origin;
    Vec3<Length> const wrist =
        torso.bones[toUnderlying(left ? Bone::k_left_hand : Bone::k_right_hand)].origin;
    Vec3<double> const forward = normalized(wrist - elbow);
    return HumanArmPose{.shoulder = shoulder,
                        .elbow = elbow,
                        .wrist = wrist,
                        .hand_forward = forward,
                        .hand_up = levelUp(forward, chest.right, chest.up),
                        .hold = HandHold::k_ready,
                        .grip = HandGrip::k_relaxed};
}

/// \brief The hand target of the ready arm `ready`: its palm centre, its hand axes, its grip.
[[nodiscard]] inline HandTarget readyHand(suit::SuitType suit, HumanArmPose const& ready) {
    return handFromWrist(suit, ready.wrist, ready.hand_forward, ready.hand_up, ready.grip);
}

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
[[nodiscard]] inline Vec3<double> innerReachForward(Vec3<Length> const& shoulder,
                                                    Vec3<Length> const& palm,
                                                    Vec3<double> const& forward, Length to_palm,
                                                    Length inner_reach) {
    Vec3<Length> const v = palm - shoulder;
    if (magnitude(v - forward * to_palm) >= inner_reach) return forward;
    double const v_mm = magnitude(v).numerical_value_in(mm);
    if (v_mm < 1e-9) return forward;
    Vec3<double> const along = normalized(v);
    Vec3<double> const across = forward - along * dot(forward, along);
    if (magnitude(across) < 1e-9) return forward;
    double const o = to_palm.numerical_value_in(mm);
    double const r = inner_reach.numerical_value_in(mm);
    double const c = std::clamp(((v_mm * v_mm) + (o * o) - (r * r)) / (2.0 * o * v_mm), -1.0, 1.0);
    return along * c + normalized(across) * std::sqrt(1.0 - (c * c));
}

/// \brief The arm from `ready.shoulder` with `state`'s arm segment lengths, holding `hold` with
///   `target`'s grip: its hand forward `f = innerReachForward(ready.shoulder, target.palm,
///   target.forward, wristToPalm, |upper_arm_length - forearm_length|)`, its hand up `target.up`
///   made orthogonal to `f` and normalised (`levelUp(f, side)` when that is shorter than 1e-6),
///   and its wrist solved (`solveTwoBone`, elbow bent toward `hint`) for `target.palm - f *
///   wristToPalm`.
/// \pre `target.forward` unit.
[[nodiscard]] inline HumanArmPose solvedArmPose(PlayerState const& state, HumanArmPose const& ready,
                                                HandTarget const& target, Vec3<double> const& hint,
                                                HandHold hold, Vec3<double> const& side) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    Length const upper = MilliMeterF64{p.upper_arm_length};
    Length const lower = MilliMeterF64{p.forearm_length};
    Length const to_palm = wristToPalm(state.spawn.suit_type);
    Vec3<double> const forward =
        innerReachForward(ready.shoulder, target.palm, target.forward, to_palm,
                          upper > lower ? upper - lower : lower - upper);
    Vec3<double> const across = target.up - forward * dot(target.up, forward);
    Vec3<double> const up = magnitude(across) < 1e-6 ? levelUp(forward, side) : normalized(across);
    TwoBonePosture const posture =
        solveTwoBone(ready.shoulder, target.palm - forward * to_palm, upper, lower, hint);
    return HumanArmPose{.shoulder = posture.root,
                        .elbow = posture.joint,
                        .wrist = posture.effector,
                        .hand_forward = forward,
                        .hand_up = up,
                        .hold = hold,
                        .grip = target.grip};
}

/// \brief `target` pulled toward `shoulder` onto the sphere of radius `reach` when it lies farther
///   than `reach`: `shoulder + unit(target - shoulder) * min(|target - shoulder|, reach)`;
///   `target` itself when within reach.
/// \pre `reach > 0`.
[[nodiscard]] inline Vec3<Length> clampedToReach(Vec3<Length> const& shoulder,
                                                 Vec3<Length> const& target, Length reach) {
    Vec3<Length> const offset = target - shoulder;
    Length const distance = magnitude(offset);
    if (distance <= reach) return target;
    return shoulder + offset * (reach.numerical_value_in(mm) / distance.numerical_value_in(mm));
}

/// \brief The elbow bend hint that makes a two-bone solve to `ready.wrist` reproduce the ready
///   elbow's side: `ready.elbow` minus the midpoint of `ready.shoulder` and `ready.wrist`, as a
///   unit vector; `fallback` when that is shorter than 1e-9 mm.
[[nodiscard]] inline Vec3<double> readyElbowHint(HumanArmPose const& ready,
                                                 Vec3<double> const& fallback) {
    Vec3<Length> const bend = ready.elbow - (ready.shoulder + ready.wrist) * 0.5;
    if (magnitude(bend) < 1e-9 * mm) return fallback;
    return normalized(bend);
}

}  // namespace detail

/// \brief The side arm `w` closed in the right hand of `arm`: `forward = arm.hand_forward`,
///   `right = arm.hand_up`, `up = cross(right, forward)`, half extents
///   `weaponFrameVec(weaponFoldedHalfExtents(w))`, centred so that `gripPalmPoint(box, w, suit,
///   k_right) == palmCenter(suit, arm)`. Reads only `arm`'s wrist and hand axes. Pure.
///   On a settled side-arm hold it is the held gun: with `arm = humanArmPoses(state, aim, now,
///   motion, presentation).right`, `slotSwitchProgress(state, now) == 1`, the current slot on the
///   side-arm carrier and `w` its weapon, it equals `heldWeaponPose(state, aim)` (centre within
///   1e-6 mm, axes within 1e-9, half extents exactly) whenever the right wrist target lies within
///   the arm's reach and is not turned at the inner reach (`settledHoldArms`' grip: the hand's
///   axes are then `B.forward` and `B.right` and its palm `gripPalmPoint(B, w, suit, k_right)`), so
///   `weaponBoxPoses`' switch from the snap pose's gun to `heldWeaponPose` at `t = 1` is seamless.
/// \pre `arm`'s hand axes unit and orthogonal; `weapon::describe(w).category == k_side_arm`;
///   `suit` valid.
/// \todo ISSUE 26-10-26-11 sidearmInHandBox held-pose equality tested loosely
[[nodiscard]] inline WeaponBoxPose sidearmInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                                    HumanArmPose const& arm) {
    WeaponBoxPose box{.center = palmCenter(suit, arm),
                      .forward = arm.hand_forward,
                      .right = arm.hand_up,
                      .up = cross(arm.hand_up, arm.hand_forward),
                      .half_extents = weaponFrameVec(weaponFoldedHalfExtents(w))};
    box.center = box.center + (box.center - gripPalmPoint(box, w, suit, BodySide::k_right));
    return box;
}

/// \brief Where the side arm's link holds `w` posed as `box`: the centre of the bottom face's
///   rear edge of `w`'s trigger box (the grip's lower back): `box.center + box.right * o.x +
///   box.up * (o.y - k_weapon_trigger_half_extents.up) + box.forward * (o.z -
///   k_weapon_trigger_half_extents.forward)`, `o = weaponFrameVec(weaponTriggerBox(w,
///   k_side_arm)->offset)`. Reads only `box`'s centre and axes; moves rigidly with `box`. Pure.
/// \pre `weapon::describe(w).category == k_side_arm`; `box`'s axes orthonormal.
[[nodiscard]] inline Vec3<Length> sidearmAttachPoint(WeaponBoxPose const& box,
                                                     weapon::WeaponType w) {
    Vec3<Length> const o =
        weaponFrameVec(weaponTriggerBox(w, weapon::WeaponCategoryType::k_side_arm)->offset);
    Length const up = o.y - MilliMeterF64{k_weapon_trigger_half_extents.up};
    Length const forward = o.z - MilliMeterF64{k_weapon_trigger_half_extents.forward};
    return box.center + box.right * o.x + box.up * up + box.forward * forward;
}

/// \brief The link's pin on the right forearm armour, carried by `right_forearm`: the ridge point
///   equidistant from `w`'s attach point at rest and in a straight-wristed hand.
/// \pre `suit` valid; `weapon::describe(w).category == k_side_arm`; `right_forearm` orthonormal.
/// \detail In the rest frame of `H = forearmHull(suit, k_right)` with the rest bone `I` (`origin
///   = H.elbow`, unit body axes): `A_r = sidearmAttachPoint(sidearmRestBox(suit, w, I), w)`; the
///   reference arm `shoulder = joint[k_right_upper_arm]`, `elbow = H.elbow`, `wrist =
///   joint[k_right_hand]` (`joint = suitSkeleton(suit).joint`), `hand_forward = H.axis`, `hand_up`
///   = `(0, 0, 1)` made orthogonal to `H.axis` and normalised (`(0, 0, 1)` itself: the rest
///   forearm is level); `A_h = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w)`; `F =
///   forearmRidgePoint(H, H.front_along)`, `v = forearmRidgeDirection(H)`, `d = A_h - A_r`, `M =
///   (A_r + A_h) / 2`; `P0 = F + v * dot(M - F, d) / dot(v, d)`. Returns
///   `forearmMountPoint(right_forearm, H, P0)`. Relations: `|P0 - A_r| == |P0 - A_h|` (1e-6 mm);
///   `P0` on the ridge line; for every suit and every side-arm weapon `dot(v, d) > 0` and `0 <=
///   dot(P0 - H.elbow, H.axis) <= H.front_along` (the pin lies between the elbow and the hull's
///   front edge). Pure.
/// \todo ISSUE 26-10-26-07 Side-arm holding position and mechanism rework
[[nodiscard]] inline Vec3<Length> sidearmPivot(suit::SuitType suit, weapon::WeaponType w,
                                               BoneFrame const& right_forearm) {
    ForearmHull const hull = forearmHull(suit, BodySide::k_right);
    BoneFrame const rest_bone{.origin = hull.elbow,
                              .right = Vec3<double>{1.0, 0.0, 0.0},
                              .forward = Vec3<double>{0.0, 1.0, 0.0},
                              .up = Vec3<double>{0.0, 0.0, 1.0}};
    auto const& joint = suitSkeleton(suit).joint;
    auto const body_point = [](FrameOffsetMm offset) {
        return Vec3<Length>{offset.right, offset.forward, offset.up};
    };
    HumanArmPose const reference{
        .shoulder = body_point(joint[toUnderlying(Bone::k_right_upper_arm)]),
        .elbow = hull.elbow,
        .wrist = body_point(joint[toUnderlying(Bone::k_right_hand)]),
        .hand_forward = hull.axis,
        .hand_up = detail::levelUp(hull.axis, hull.side)};
    Vec3<Length> const rest_attach = sidearmAttachPoint(sidearmRestBox(suit, w, rest_bone), w);
    Vec3<Length> const hand_attach = sidearmAttachPoint(sidearmInHandBox(suit, w, reference), w);
    Vec3<Length> const front = forearmRidgePoint(hull, hull.front_along);
    Vec3<double> const along = forearmRidgeDirection(hull);
    Vec3<Length> const chord = hand_attach - rest_attach;
    Vec3<Length> const mid = rest_attach + chord * 0.5;
    double const t = dot(mid - front, chord).numerical_value_in(mm * mm) /
                     dot(along, chord).numerical_value_in(mm);
    return forearmMountPoint(right_forearm, hull, front + along * (t * mm));
}

/// \brief The side arm on its link: the gun's box, the strap's box and the pin.
struct SidearmSnapPose {
    WeaponBoxPose gun;
    WeaponBoxPose strap;
    Vec3<Length> pivot;
};

/// \brief The side arm `w` at `hand_share` between its rest on `right_forearm` (0) and the right
///   hand of `right_arm` (1), turned about the link's pin.
/// \pre as `sidearmPivot`; `right_arm`'s hand axes unit and orthogonal; `hand_share` finite
///   (clamped to [0, 1]); `|A_r - P| >= 1 mm` and `|A_h - P| >= 1 mm` (below; true on every pose
///   the game makes, otherwise undefined).
/// \detail `R = sidearmRestBox(suit, w, right_forearm)`, `B = sidearmInHandBox(suit, w,
///   right_arm)`, `P = sidearmPivot(suit, w, right_forearm)`, `A_r = sidearmAttachPoint(R, w)`,
///   `A_h = sidearmAttachPoint(B, w)`, `r0 = A_r - P`, `r1 = A_h - P`, `s = clamp(hand_share, 0,
///   1)`, `n'`, `v'` the ridge normal and direction of `forearmHull(suit, k_right)` carried by
///   `boneDirection(right_forearm, .)`.
///   - `k = unit(cross(r0, r1))`; when `|cross(r0, r1)| < 1e-9 * |r0| * |r1|`: `k =
///     unit(cross(r0, n'))`, or `unit(cross(r0, v'))` when that is shorter than `1e-9 * |r0|`;
///     `phi = atan2(|cross(r0, r1)|, dot(r0, r1))` in [0, pi].
///   - `A = P + Rot(k, s * phi)(r0 / |r0|) * ((1 - s) * |r0| + s * |r1|)`, `Rot(k, a)(x) = x cos a
///     + cross(k, x) sin a + k dot(k, x) (1 - cos a)`.
///   - `gun`: the axes of `blendWeaponPose(R, B, s)`, `R`'s half extents, the centre for which
///     `sidearmAttachPoint(gun, w) == A`.
///   - `strap`: `forward = unit(A - P)`, `up` = `k` minus its `forward` component, normalised,
///     `right = cross(forward, up)`, `center = (P + A) / 2`, half extents
///     `(k_sidearm_strap_section.width / 2, k_sidearm_strap_section.thickness / 2, |A - P| / 2)`.
///   - `pivot = P`.
///   Consequences: `s = 0` gives `gun == R` and `s = 1` gives `gun == B` (centres 1e-6 mm, axes
///   1e-9); `|A - P| == (1 - s) * |r0| + s * |r1|`; `dot(A - P, k) == 0` for every `s` (the
///   attach point moves in one plane through the pin); when `|r0| == |r1|` it moves on a circle
///   about the pin; one rigid motion applied to both `right_forearm` and `right_arm` moves `gun`,
///   `strap` and `pivot` by it. Pure, deterministic.
/// \todo ISSUE 26-10-26-08 Side-arm and melee snap clearance unmeasured
[[nodiscard]] inline SidearmSnapPose sidearmSnapPose(suit::SuitType suit, weapon::WeaponType w,
                                                     BoneFrame const& right_forearm,
                                                     HumanArmPose const& right_arm,
                                                     double hand_share) {
    auto const in_mm = [](Vec3<Length> const& v) {
        return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                            v.z.numerical_value_in(mm)};
    };
    WeaponBoxPose const rest = sidearmRestBox(suit, w, right_forearm);
    WeaponBoxPose const in_hand = sidearmInHandBox(suit, w, right_arm);
    Vec3<Length> const pivot = sidearmPivot(suit, w, right_forearm);
    Vec3<double> const r0 = in_mm(sidearmAttachPoint(rest, w) - pivot);
    Vec3<double> const r1 = in_mm(sidearmAttachPoint(in_hand, w) - pivot);
    double const s = std::clamp(hand_share, 0.0, 1.0);
    double const l0 = magnitude(r0);
    double const l1 = magnitude(r1);
    Vec3<double> const normal = cross(r0, r1);
    double const sine = magnitude(normal);
    Vec3<double> k = normal * (1.0 / sine);
    if (sine < 1e-9 * l0 * l1) {
        ForearmHull const hull = forearmHull(suit, BodySide::k_right);
        Vec3<double> fallback = cross(r0, boneDirection(right_forearm, forearmRidgeNormal(hull)));
        if (magnitude(fallback) < 1e-9 * l0) {
            fallback = cross(r0, boneDirection(right_forearm, forearmRidgeDirection(hull)));
        }
        k = normalized(fallback);
    }
    double const angle = s * std::atan2(sine, dot(r0, r1));
    Vec3<double> const x = r0 * (1.0 / l0);
    Vec3<double> const turned = x * std::cos(angle) + cross(k, x) * std::sin(angle) +
                                k * (dot(k, x) * (1.0 - std::cos(angle)));
    Vec3<Length> const attach = pivot + turned * ((((1.0 - s) * l0) + (s * l1)) * mm);
    WeaponBoxPose gun = blendWeaponPose(rest, in_hand, s);
    gun.half_extents = rest.half_extents;
    gun.center = gun.center + (attach - sidearmAttachPoint(gun, w));
    Vec3<double> const strap_forward = normalized(attach - pivot);
    Vec3<double> const strap_up = normalized(k - strap_forward * dot(k, strap_forward));
    WeaponBoxPose const strap{
        .center = pivot + (attach - pivot) * 0.5,
        .forward = strap_forward,
        .right = cross(strap_forward, strap_up),
        .up = strap_up,
        .half_extents = Vec3<Length>{MilliMeterF64{k_sidearm_strap_section.width} * 0.5,
                                     MilliMeterF64{k_sidearm_strap_section.thickness} * 0.5,
                                     magnitude(attach - pivot) * 0.5}};
    return SidearmSnapPose{.gun = gun, .strap = strap, .pivot = pivot};
}

/// \brief The side-arm draw's progress (fraction of `slotSwitchProgress`) at which the right hand
///   reaches the grip, fully open, and the gun starts its arc about the pin ("reach" ends): 1/2
///   (10 ms).
inline constexpr double k_sidearm_reach_end = 1.0 / 2.0;

/// \brief The draw's progress at which the side arm is in the hand and the hand starts to close:
///   9/10 (18 ms of 20).
inline constexpr double k_sidearm_swing_end = 9.0 / 10.0;

/// \brief The put-away's progress (fraction of `slotStowProgress`) at which the hand is fully
///   open and the gun starts its arc back: 1/15 (10 ms of 150); also when the hand leaves the grip.
inline constexpr double k_sidearm_open_end = 1.0 / 15.0;

/// \brief The put-away's progress at which the gun is back at rest: `k_tube_in_end` (1/3), so it
///   is down before the hand takes an incoming tube gun at the right hand-over key.
inline constexpr double k_sidearm_swing_back_end = k_tube_in_end;

/// \brief The side arm's hand share in the draw at progress `t` (`ease = armReadyEase`): 0 for
///   `t <= k_sidearm_reach_end`; `ease((t - k_sidearm_reach_end) / (k_sidearm_swing_end -
///   k_sidearm_reach_end))` below `k_sidearm_swing_end`; 1 from there. Continuous,
///   non-decreasing, zero slope at both bounds. Pure.
[[nodiscard]] inline double sidearmDrawHandShare(double t) {
    if (t <= k_sidearm_reach_end) return 0.0;
    if (t >= k_sidearm_swing_end) return 1.0;
    return armReadyEase((t - k_sidearm_reach_end) / (k_sidearm_swing_end - k_sidearm_reach_end));
}

/// \brief The side arm's hand share in the put-away at progress `t`: 1 for `t <=
///   k_sidearm_open_end`; `1 - ease((t - k_sidearm_open_end) / (k_sidearm_swing_back_end -
///   k_sidearm_open_end))` below `k_sidearm_swing_back_end`; 0 from there. Continuous,
///   non-increasing, zero slope at both bounds. Pure.
[[nodiscard]] inline double sidearmPutAwayHandShare(double t) {
    if (t <= k_sidearm_open_end) return 1.0;
    if (t >= k_sidearm_swing_back_end) return 0.0;
    return 1.0 -
           armReadyEase((t - k_sidearm_open_end) / (k_sidearm_swing_back_end - k_sidearm_open_end));
}

/// \brief The right hand's open share in the draw at progress `t`: `armReadyEase(t / (1/2))` below
///   1/2 (`k_sidearm_reach_end`), 1 on [1/2, 9/10), `1 - armReadyEase((t - 9/10) / (1/10))` on
///   [9/10, 1) (`k_sidearm_swing_end`), 0 from 1. In [0, 1]; continuous on [0, 1]; 0 at 0 and 1.
///   Pure.
[[nodiscard]] inline double sidearmDrawOpenShare(double t) {
    if (t >= 1.0) return 0.0;
    if (t < k_sidearm_reach_end) return armReadyEase(t / k_sidearm_reach_end);
    if (t < k_sidearm_swing_end) return 1.0;
    return 1.0 - armReadyEase((t - k_sidearm_swing_end) / (1.0 - k_sidearm_swing_end));
}

/// \brief The right hand's open share in the put-away at progress `t`, its blend ending at `e`:
///   with `r = k_sidearm_open_end` (1/15) and `c = e - (e - r) / 5`: `armReadyEase(t / r)` below
///   `r`, 1 on [r, c), `1 - armReadyEase((t - c) / (e - c))` on [c, e), 0 from `e`. In [0, 1];
///   continuous; 0 at 0 and `e`. Pure.
/// \pre `e > k_sidearm_open_end`.
[[nodiscard]] inline double sidearmPutAwayOpenShare(double t, double e) {
    if (t >= e) return 0.0;
    if (t < k_sidearm_open_end) return armReadyEase(t / k_sidearm_open_end);
    double const close_from = e - ((e - k_sidearm_open_end) / 5.0);
    if (t < close_from) return 1.0;
    return 1.0 - armReadyEase((t - close_from) / (e - close_from));
}

/// \brief How far the pistol's magazine slides out of the grip, along the pistol's `-up`: twice
///   the magazine's `k_pistol_magazine_half_extents.up` plus 20 mm, so the out magazine is wholly
///   below the grip. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_out_mm =
    (2.0 * MilliMeterF64{k_pistol_magazine_half_extents.up}) + (20.0 * mm);

/// \brief How far the left hand drops (world `-z`) with the old magazine and brings the new one up
///   from. Engineering.
inline constexpr MilliMeterF64 k_pistol_magazine_drop_mm = 150.0 * mm;

/// \brief The reload progress by which the left hand has reached its reload target (both
///   reloads), and the length of each fifth of the pistol's magazine schedule.
inline constexpr double k_reload_hand_in = 0.2;

/// \brief The reload progress from which the left hand returns to its normal hold (both reloads).
inline constexpr double k_reload_hand_out = 0.8;

/// \brief The magazine reload progress from which the magazine is seated again (not drawn
///   separately): `k_reload_hand_out`.
inline constexpr double k_pistol_magazine_seated_from = k_reload_hand_out;

/// \brief The shotgun break progress by which the barrels are fully open.
inline constexpr double k_shotgun_break_open_at = 0.25;

/// \brief The shotgun break progress from which the barrels close again.
inline constexpr double k_shotgun_break_close_from = 0.75;

namespace detail {

/// \brief The shotgun break's open share at progress `p`, with `a =
///   k_shotgun_break_open_at` (0.25) and `c = k_shotgun_break_close_from` (0.75): `p / a` on
///   `[0, a)`, `1` on `[a, c)`, `(1 - p) / (1 - c)` on `[c, 1]`; `p` is clamped to `[0, 1]`
///   first. In `[0, 1]`.
[[nodiscard]] inline double shotgunBreakShare(double p) {
    double const q = std::clamp(p, 0.0, 1.0);
    if (q < k_shotgun_break_open_at) return q / k_shotgun_break_open_at;
    if (q < k_shotgun_break_close_from) return 1.0;
    return (1.0 - q) / (1.0 - k_shotgun_break_close_from);
}

/// \brief `k_shotgun_break_deg` in radians.
[[nodiscard]] inline double shotgunBreakMaxRad() {
    return mp_units::value_cast<double>(k_shotgun_break_deg)
        .numerical_value_in(mp_units::si::radian);
}

/// \brief The centre of the loose pistol magazine on the held pistol `box` at magazine reload
///   progress `p`, or `nullopt` from `k_pistol_magazine_seated_from` (0.8) on (seated, part of the
///   gun). With `S = triggerGripPoint(box, k_pistol)` (seated), `O = S - box.up *
///   k_pistol_magazine_out_mm` (out) and `D = O - (0, 0, k_pistol_magazine_drop_mm)` (dropped,
///   world `-z`), linear within each fifth: `[0, 0.2)` S to O; `[0.2, 0.4)` O to D (the old
///   magazine, gone at 0.4); `[0.4, 0.6)` D to O (the new one); `[0.6, 0.8)` O to S. `p` below 0
///   counts as 0.
/// \pre `box` a pose of the pistol's envelope with unit orthogonal axes.
[[nodiscard]] inline std::optional<Vec3<Length>> pistolMagazineCenter(WeaponBoxPose const& box,
                                                                      double p) {
    double const q = std::max(p, 0.0);
    if (q >= k_pistol_magazine_seated_from) return std::nullopt;
    Vec3<Length> const seated = triggerGripPoint(box, weapon::WeaponType::k_pistol);
    Vec3<Length> const out = seated - box.up * k_pistol_magazine_out_mm;
    Vec3<Length> const dropped = out - Vec3<Length>{0.0 * mm, 0.0 * mm, k_pistol_magazine_drop_mm};
    auto const lerp = [](Vec3<Length> const& a, Vec3<Length> const& b, double t) {
        return a + (b - a) * t;
    };
    double const fifth = k_reload_hand_in;
    if (q < fifth) return lerp(seated, out, q / fifth);
    if (q < 2.0 * fifth) return lerp(out, dropped, (q - fifth) / fifth);
    if (q < 3.0 * fifth) return lerp(dropped, out, (q - (2.0 * fifth)) / fifth);
    return lerp(out, seated, (q - (3.0 * fifth)) / fifth);
}

/// \brief The shotgun's breech on the held shotgun `box` broken by `break_rad`: the mean of the
///   centres of the rear faces (`centre - forward * half_extents.forward`) of the `breaks` parts
///   of `weaponPartPoses(box, k_shotgun, 0, 0, break_rad)`, computed here from the modelling data
///   (the envelope half extents `(x, y, z) = box.half_extents`, hinge `(0, -y, -z)`) as `box.center
///   + box.up * (-y + y cos b) + box.forward * (-z + y sin b)` with `b = break_rad` (the barrels
///   fill the envelope's height and length, centred on its `up`/`forward` axes).
/// \pre `box` a pose of the shotgun's envelope (`half_extents` the envelope's) with unit
///   orthogonal axes.
[[nodiscard]] inline Vec3<Length> shotgunBreechPoint(WeaponBoxPose const& box, double break_rad) {
    Length const y = box.half_extents.y;
    Length const z = box.half_extents.z;
    return box.center + box.up * (y * std::cos(break_rad) - y) +
           box.forward * (y * std::sin(break_rad) - z);
}

}  // namespace detail

/// \brief Where the left hand steadies `box` (`humanArmPoses` passes the held grip box moved down
///   by the palm's half thickness and back by `wrist_to_palm`, so the returned point is the
///   steadying wrist, the palm centre `wrist_to_palm` ahead of it under the edge): the most forward
///   point of the bottom-left edge segment from `A = box.center - forward*(2/3 z) - right*x - up*y`
///   to `F = box.center + forward*(2/3 z) - right*x - up*y` (x, y, z = `box.half_extents`) whose
///   distance to `left_shoulder` is at most `max_reach`; `nullopt` if no point of the segment is
///   that close.
/// \pre `box`'s axes unit and orthogonal; `max_reach > 0`.
/// \detail `F` itself when `|F - left_shoulder| <= max_reach`; otherwise the point of the
///   segment's reachable interval nearest `F` (exactly at distance `max_reach`, within 1e-6 mm);
///   `nullopt` when the interval is empty. The interval's ends are taken with a tolerance of 1e-6
///   mm along the segment: a reachable point up to that far beyond `A` (or `F`) counts as `A` (or
///   `F`), so `A` at exactly `max_reach` gives `A` despite rounding. A box of zero length (`A ==
///   F`) gives `F` when it is within reach, else `nullopt`.
[[nodiscard]] inline std::optional<Vec3<Length>> leftSteadyPoint(WeaponBoxPose const& box,
                                                                 Vec3<Length> const& left_shoulder,
                                                                 Length max_reach) {
    Vec3<Length> const edge_center =
        box.center - box.right * box.half_extents.x - box.up * box.half_extents.y;
    Vec3<Length> const along = box.forward * (box.half_extents.z * (2.0 / 3.0));
    Vec3<Length> const rear = edge_center - along;
    Vec3<Length> const front = edge_center + along;
    double const reach_mm = max_reach.numerical_value_in(mm);
    double const front_distance_mm = magnitude(front - left_shoulder).numerical_value_in(mm);
    if (front_distance_mm <= reach_mm) return front;
    Vec3<Length> const segment = front - rear;
    Vec3<Length> const from_shoulder = rear - left_shoulder;
    double const a = dot(segment, segment).numerical_value_in(mm * mm);
    if (a <= 0.0) return std::nullopt;
    double const b = dot(segment, from_shoulder).numerical_value_in(mm * mm);
    double const c =
        dot(from_shoulder, from_shoulder).numerical_value_in(mm * mm) - reach_mm * reach_mm;
    double const discriminant = b * b - a * c;
    if (discriminant < 0.0) return std::nullopt;
    double const far_root = (-b + std::sqrt(discriminant)) / a;
    double const near_root = (-b - std::sqrt(discriminant)) / a;
    double const end_tolerance = k_steady_end_tolerance_mm / std::sqrt(a);
    if (far_root < -end_tolerance || near_root > 1.0 + end_tolerance) return std::nullopt;
    return rear + segment * std::clamp(far_root, 0.0, 1.0);
}

namespace detail {

/// \brief The direction of `state`'s latched melee swing at the arc's progress `arc_progress`
///   (`meleeArcProgress`): `meleeSwingDirection(yaw, pitch, h - 2*h*arc_progress)` with
///   `yaw`/`pitch` the latched swing angles (`state.live.melee.swing_yaw`,
///   `state.live.melee.swing_pitch`) and `h` the melee half angle (as `meleeBladePose`: `acos` of
///   `meleeOf(w).half_angle_cos`, clamped to [-1, 1], of the melee slot's occupant). Unit.
/// \pre `arc_progress` in [0, 1]; the melee slot's occupant is a melee weapon.
[[nodiscard]] inline Vec3<double> meleeHandDirection(PlayerState const& state,
                                                     double arc_progress) {
    weapon::WeaponType const melee_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(InventorySlot::k_melee)];
    weapon::Melee const& spec = meleeOf(melee_weapon);
    double const half_angle = std::acos(std::clamp(spec.half_angle_cos, -1.0, 1.0));
    double const sweep = half_angle - 2.0 * half_angle * arc_progress;
    return meleeSwingDirection(yawFromQuantum(state.live.melee.swing_yaw),
                               pitchFromQuantum(state.live.melee.swing_pitch), sweep);
}

}  // namespace detail

/// \brief The left wrist at the arc's progress `arc_progress` (`meleeArcProgress`) of `state`'s
///   latched melee swing, in the swing's own frame (heading from `state.live.melee.swing_yaw`,
///   pitch 0).
/// \pre `arc_progress` in [0, 1]; `state.spawn.suit_type` valid; every field of `motion` finite.
/// \detail Target `pivot + detail::meleeHandDirection(state, arc_progress) * forearm_length` with
///   `pivot = eyePoint(state) - (0, 0, k_melee_pivot_below_eye_mm)` (the direction is
///   `meleeSwingDirection(yaw, pitch, h - 2*h*arc_progress)`, `h` the melee half angle as
///   `meleeBladePose`, `yaw`/`pitch` the latched swing angles); the result is the `solveTwoBone`
///   effector from the left shoulder joint centre of `T = torsoSkeletonPose(state, s, motion)`, `s
///   = aimDirFromYawPitch(swing_yaw, 0)` (its left upper-arm origin; with the zero motion `feet -
///   heading.right * shoulder_half_width + up * shoulder_up` at that heading), with
///   `upper_arm_length`, `forearm_length` and hint `-C.right - C.up` (`C` the chest bone of `T`;
///   `-right - up` of that heading with the zero motion). Its distance to that shoulder never
///   exceeds `upper_arm_length + forearm_length`; it equals the target whenever the target is
///   within reach.
///   `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, s, motion)` (chest, or pelvis for the hip keys), world-referenced
///   ones do not (the target is world-referenced). With the zero motion the result is the unmoved
///   pose;
///   every reach and clearance statement above
///   is for the zero motion.
[[nodiscard]] inline Vec3<Length> meleeHandPoint(PlayerState const& state, double arc_progress,
                                                 BodyMotion const& motion = {}) {
    BodyProportions const& p = suitGeometry(state.spawn.suit_type).body_proportions;
    double const swing_yaw = yawFromQuantum(state.live.melee.swing_yaw);
    SkeletonPose const torso = torsoSkeletonPose(state, aimDirFromYawPitch(swing_yaw, 0.0), motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    HumanArmPose const ready = detail::readyArmPose(torso, BodySide::k_left);
    Vec3<Length> const pivot =
        eyePoint(state) - Vec3<Length>{0.0 * mm, 0.0 * mm, k_melee_pivot_below_eye_mm};
    Vec3<Length> const target =
        pivot + detail::meleeHandDirection(state, arc_progress) * MilliMeterF64{p.forearm_length};
    TwoBonePosture const posture =
        solveTwoBone(ready.shoulder, target, MilliMeterF64{p.upper_arm_length},
                     MilliMeterF64{p.forearm_length}, -chest.right - chest.up);
    return posture.effector;
}

/// \brief The melee grip of `w` closed in the left hand of `left_arm` (`f = hand_forward`, `u =
///   hand_up`): `forward = cross(f, u)` (the left hand's thumb side), `up = -f`, `right =
///   cross(forward, up)` (`== -u`), `center = palmCenter(suit, left_arm) - u *
///   (suitHand(suit).palm_half.up + h.x)`, half extents `h =
///   weaponFrameVec(weaponFoldedHalfExtents(w))`. Its face toward the palm lies on the palm's
///   inner face. Moves rigidly with the hand. Pure.
/// \pre `left_arm`'s hand axes unit and orthogonal; `suit` valid; `w` is a melee-category
///   weapon.
[[nodiscard]] inline WeaponBoxPose meleeGripInHandBox(suit::SuitType suit, weapon::WeaponType w,
                                                      HumanArmPose const& left_arm) {
    Vec3<double> const f = left_arm.hand_forward;
    Vec3<double> const u = left_arm.hand_up;
    Vec3<Length> const half = weaponFrameVec(weaponFoldedHalfExtents(w));
    Vec3<double> const forward = cross(f, u);
    Vec3<double> const up = f * -1.0;
    return WeaponBoxPose{.center = palmCenter(suit, left_arm) -
                                   u * (MilliMeterF64{suitHand(suit).palm_half.up} + half.x),
                         .forward = forward,
                         .right = cross(forward, up),
                         .up = up,
                         .half_extents = half};
}

/// \brief The put-back's progress at which the closed left hand is back at the grab pose: 1/2.
inline constexpr double k_melee_stow_return_end = 1.0 / 2.0;
/// \brief The put-back's progress at which the left hand is open: 3/5.
inline constexpr double k_melee_stow_open_end = 3.0 / 5.0;
/// \brief The put-back's progress at which the grip is back on its rail: 9/10.
inline constexpr double k_melee_stow_slide_end = 9.0 / 10.0;

/// \brief The grip's hand share in the put-back at progress `p` (`ease = armReadyEase`): 1 for `p
///   <= 3/5` (`k_melee_stow_open_end`); `1 - ease((p - 3/5) / (9/10 - 3/5))` below 9/10
///   (`k_melee_stow_slide_end`); 0 from 9/10. Continuous, non-increasing. Pure.
[[nodiscard]] inline double meleeStowGripShare(double p) {
    if (p <= k_melee_stow_open_end) return 1.0;
    if (p >= k_melee_stow_slide_end) return 0.0;
    return 1.0 - armReadyEase((p - k_melee_stow_open_end) /
                              (k_melee_stow_slide_end - k_melee_stow_open_end));
}

/// \brief The left hand's open share in the put-back at `p` (`ease = armReadyEase`): 0 below 1/2
///   (`k_melee_stow_return_end`); `ease((p - 1/2) / (3/5 - 1/2))` below 3/5
///   (`k_melee_stow_open_end`); 1 below 9/10 (`k_melee_stow_slide_end`); `1 - ease((p - 9/10) / (1
///   - 9/10))` below 1; 0 from 1. In [0, 1], continuous, 0 at 0 and 1. Pure.
[[nodiscard]] inline double meleeStowOpenShare(double p) {
    if (p < k_melee_stow_return_end || p >= 1.0) return 0.0;
    if (p < k_melee_stow_open_end) {
        return armReadyEase((p - k_melee_stow_return_end) /
                            (k_melee_stow_open_end - k_melee_stow_return_end));
    }
    if (p < k_melee_stow_slide_end) return 1.0;
    return 1.0 - armReadyEase((p - k_melee_stow_slide_end) / (1.0 - k_melee_stow_slide_end));
}

namespace detail {

/// \brief The hand targets of a hold before the arms are solved: the grip box `grip_box` (`B` of
///   `humanArmPoses`; default for a carrier that is not hand-held), each arm's hold and target,
///   `left_eased`: the left target is off the ready target although its hold is `k_ready` (a
///   steady easing out with weight below 1/2, `settledHoldArms`), so the arm is solved toward it,
///   and `left_hint` / `right_hint`: an elbow hint replacing that arm's default one
///   (`solvedHoldArms`; the right arm's is the hold's elbow pole whenever it grips a settled
///   hand-held gun, and the switch frames that hold a gun at or toward a swing key set either);
///   `right_open_share` the right arm's `open_share` (`humanArmPoses`' side-arm rules; 0
///   otherwise).
struct HoldTargets {
    WeaponBoxPose grip_box{};
    HandHold left_hold = HandHold::k_ready;
    HandTarget left;
    bool left_eased = false;
    HandHold right_hold = HandHold::k_ready;
    HandTarget right;
    std::optional<Vec3<double>> left_hint;
    std::optional<Vec3<double>> right_hint;
    double right_open_share = 0.0;
};

/// \brief The default elbow hint of the arm on `side` (`k_left` or `k_right`) on the chest `chest`:
///   `unit(chest.right - chest.up)` for the right arm, `unit(-chest.right - chest.up)` for the left
///   (elbow out and down; every settled hold).
[[nodiscard]] inline Vec3<double> defaultElbowHint(BoneFrame const& chest, BodySide side) {
    double const s = side == BodySide::k_right ? 1.0 : -1.0;
    return normalized(chest.right * s - chest.up);
}

/// \brief The elbow hint of the right arm taking a tube-stowed gun at the right hand-over key
///   (muzzle down beside the right hip, grip back) on the chest `chest`: `-chest.forward` (elbow
///   straight back). The default hint `defaultElbowHint` (elbow out and down) twists the forearm
///   about 105 degrees off the joint-limit table's rest roll for a gun held muzzle down there.
[[nodiscard]] inline Vec3<double> keyElbowHint(BoneFrame const& chest) {
    return chest.forward * -1.0;
}

/// \brief The hint `from` turned toward `to` by `s` (clamped to [0, 1]): `unit((1 - s) from + s
///   to)`, `to` when that is shorter than 1e-9. `from` at `s == 0`, `to` at `s == 1`.
/// \pre `from`, `to` unit.
[[nodiscard]] inline Vec3<double> blendedHint(Vec3<double> const& from, Vec3<double> const& to,
                                              double s) {
    double const c = std::clamp(s, 0.0, 1.0);
    if (c <= 0.0) return from;
    if (c >= 1.0) return to;
    Vec3<double> const mix = from * (1.0 - c) + to * c;
    return magnitude(mix) < 1e-9 ? to : normalized(mix);
}

/// \brief The `k_grip` target of the hand on `side` on `type` posed as `box` (`humanArmPoses`'
///   `grip(X, w, side)`): palm `gripPalmPoint(box, type, suit, side)`, `forward = box.forward`, `up
///   = box.right * s` (`s = +1` right, `-1` left), `k_trigger` for the right hand and `k_fist` for
///   the left.
/// \pre as `gripPalmPoint`.
[[nodiscard]] inline HandTarget gripTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                                           suit::SuitType suit, BodySide side) {
    bool const left_side = side == BodySide::k_left;
    return HandTarget{.palm = gripPalmPoint(box, type, suit, side),
                      .forward = box.forward,
                      .up = left_side ? -box.right : box.right,
                      .grip = left_side ? HandGrip::k_fist : HandGrip::k_trigger};
}

/// \brief The left hand's target on `type` posed as `box` while it carries a tube-stowed gun
///   between the take-over and the left hand-over key: the hand on the gun's front attach
///   (`tubeAttachPoint(box, type, k_left)`, the barrel's top behind the muzzle), palm down on it:
///   `palm = attach + box.up * suitHand(suit).palm_half.up` (the palm's inner face on the top
///   face), `forward = box.forward`, `up = box.up` (the back of the hand up), grip `k_fist`. Moves
///   with `box` under translation and rotation. Pure.
/// \pre `box`'s axes unit and orthogonal.
[[nodiscard]] inline HandTarget frontAttachTarget(WeaponBoxPose const& box, weapon::WeaponType type,
                                                  suit::SuitType suit) {
    return HandTarget{.palm = tubeAttachPoint(box, type, TubeSide::k_left) +
                              box.up * MilliMeterF64{suitHand(suit).palm_half.up},
                      .forward = box.forward,
                      .up = box.up,
                      .grip = HandGrip::k_fist};
}

/// \brief How deep below the held grip box's bottom face the steadying wrist sits (`humanArmPoses`'
///   `k_steady` row, `d`): `max(c, r_e + k_steady_wrist_clearance)` with `c =
///   suitHand(suit).palm_half.up` and `r_e` the suit's `forearm_radius.end` (the core forearm's
///   radius at the wrist), so the forearm's wrist end stays out of the gun. Pure.
/// \pre `suit` valid.
[[nodiscard]] inline Length steadyWristDepth(suit::SuitType suit) {
    Length const palm = MilliMeterF64{suitHand(suit).palm_half.up};
    Length const wrist_end = MilliMeterF64{suitGeometry(suit).body_proportions.forearm_radius.end} +
                             k_steady_wrist_clearance;
    return std::max(palm, wrist_end);
}

/// \brief The angle (radians) the steadying hand is turned forward-up about its own side axis
///   (`humanArmPoses`' `k_steady` row, `theta`): with `x = wristToPalm(suit) +
///   handForwardReach(suit, k_cradle)` (the open hand's reach ahead of the wrist), `c =
///   palm_half.up` and `d = steadyWristDepth(suit)`, `max(0, asin(min(1, d / sqrt(x^2 + c^2))) -
///   atan2(c, x))`: the turn that lifts the hand's top face, a distance `x` ahead of the wrist,
///   from `d - c` below the bottom face plane onto it (`x sin(theta) + c cos(theta) == d`). 0 when
///   `d == c`. Pure.
/// \pre `suit` valid.
[[nodiscard]] inline double steadyTilt(suit::SuitType suit) {
    double const x =
        (wristToPalm(suit) + handForwardReach(suit, HandGrip::k_cradle)).numerical_value_in(mm);
    double const c = static_cast<double>(suitHand(suit).palm_half.up.numerical_value_in(mm));
    double const d = steadyWristDepth(suit).numerical_value_in(mm);
    double const turn =
        std::asin(std::min(1.0, d / std::sqrt((x * x) + (c * c)))) - std::atan2(c, x);
    return std::max(0.0, turn);
}

/// \brief The `k_steady` row's moved box `B'` of `humanArmPoses` for the grip box `grip_box` (`B`,
///   its half extents the grip envelope) of `weapon` on `carrier`: `B` with `center - B.up * d -
///   B.forward * (o + 2/3 z - m) + B.right * (a - t)` in that row's symbols (`d =
///   steadyWristDepth(suit)`). `leftSteadyPoint` searches its bottom-left edge for the steadying
///   wrist.
/// \pre `grip_box`'s axes unit and orthogonal; `suit` valid; `weaponTriggerBox(weapon, carrier)`
///   engaged.
[[nodiscard]] inline WeaponBoxPose steadyBox(suit::SuitType suit, WeaponBoxPose const& grip_box,
                                             weapon::WeaponType weapon,
                                             weapon::WeaponCategoryType carrier) {
    HandGeometry const& hand = suitHand(suit);
    Length const to_palm = MilliMeterF64{hand.wrist_to_palm};
    WeaponBoxPose steady_box = grip_box;
    Length const half_length = grip_box.half_extents.z;
    Length const edge_front = half_length * (2.0 / 3.0);
    Length const before_muzzle =
        std::min(edge_front, half_length - handForwardReach(suit, HandGrip::k_cradle));
    Length const after_right_hand =
        MilliMeterF64{weaponTriggerBox(weapon, carrier)->offset.forward} +
        handForwardReach(suit, HandGrip::k_trigger) + MilliMeterF64{hand.palm_half.forward};
    Length const palm_ahead = std::max(before_muzzle, after_right_hand);
    Length const inward = MilliMeterF64{hand.palm_half.right -
                                        hand.digits[toUnderlying(Digit::k_thumb)].half_thickness};
    steady_box.center = grip_box.center - grip_box.up * steadyWristDepth(suit) -
                        grip_box.forward * (to_palm + edge_front - palm_ahead) +
                        grip_box.right * inward;
    return steady_box;
}

/// \brief The distance from `point` to the steadying segment of `steady_box`: the segment from
///   `A = c - forward*(2/3 z) - right*x - up*y` to `F = c + forward*(2/3 z) - right*x - up*y` (`c`
///   its centre, `(x, y, z)` its half extents) that `leftSteadyPoint` searches; the distance to `A`
///   when `A == F`. Pure.
/// \pre `steady_box`'s axes unit and orthogonal.
[[nodiscard]] inline Length steadySegmentDistance(WeaponBoxPose const& steady_box,
                                                  Vec3<Length> const& point) {
    Vec3<Length> const edge_center = steady_box.center -
                                     steady_box.right * steady_box.half_extents.x -
                                     steady_box.up * steady_box.half_extents.y;
    Vec3<Length> const along = steady_box.forward * (steady_box.half_extents.z * (2.0 / 3.0));
    Vec3<Length> const rear = edge_center - along;
    Vec3<Length> const segment = along * 2.0;
    double const length_squared = dot(segment, segment).numerical_value_in(mm * mm);
    double const t =
        length_squared <= 0.0
            ? 0.0
            : std::clamp(dot(point - rear, segment).numerical_value_in(mm * mm) / length_squared,
                         0.0, 1.0);
    return magnitude(rear + segment * t - point);
}

}  // namespace detail

/// \brief The reach margin of the left hand on the held box `held` of `weapon` on `carrier`:
///   `R * k_steady_reach_fraction - d_min`, with `R = upper_arm_length + forearm_length` of `suit`
///   and `d_min` the distance from `left_shoulder` to the steadying
///   segment `[A, F]` of the `k_steady` row's moved box `B'` (`humanArmPoses`; `B` is `held` with
///   its half extents replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))`, so only `held`'s
///   centre and axes are read): the segment `leftSteadyPoint` searches. Non-negative exactly when
///   `leftSteadyPoint(B', left_shoulder, R * k_steady_reach_fraction)` is not `nullopt`, up to
///   rounding at 0 and that function's 1e-6 mm end tolerance; positive when a point of the segment
///   lies strictly within that reach. Continuous in `held` and `left_shoulder` (1-Lipschitz in
///   `left_shoulder`). Pure.
/// \pre `held`'s axes unit and orthogonal; `suit` valid; `carrier` is `k_side_arm`, `k_small` or
///   `k_medium` and carries `weapon` (`weaponTriggerBox(weapon, carrier)` engaged).
[[nodiscard]] inline MilliMeterF64 steadyMargin(suit::SuitType suit, WeaponBoxPose const& held,
                                                weapon::WeaponType weapon,
                                                weapon::WeaponCategoryType carrier,
                                                Vec3<Length> const& left_shoulder) {
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    WeaponBoxPose grip_box = held;
    grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(weapon));
    return (reach * k_steady_reach_fraction) -
           detail::steadySegmentDistance(detail::steadyBox(suit, grip_box, weapon, carrier),
                                         left_shoulder);
}

namespace detail {

/// \brief The settled hold targets of `state`'s current slot with its gun posed as `held`, on the
///   torso `torso` (`torsoSkeletonPose(state, aim.frame, motion)`): the "Holds from `c_class`" and
///   laser rules of `humanArmPoses` with `B` = `held` carrying
///   `weaponFrameVec(weaponGripHalfExtents(weapon))` (`grip_box`), the right hand on the grip at
///   every pitch with `right_hint = poleBendHint(right shoulder, right_pole, K.right - K.up)`, the
///   left
///   hand's steady eased as `settledHoldArms` states (`left_eased` set exactly when the eased left
///   target has hold `k_ready`, `0 < w < 1/2`). `held` and `right_pole` are read only for a
///   `k_side_arm`, `k_small` or `k_medium` carrier. `settledHoldArms` solves these targets;
///   `humanArmPoses` starts its switch, reload and melee rules from them. The steady interval is
///   `steady_pitch`.
/// \pre as `settledHoldArms`; `torso` is `torsoSkeletonPose(state, aim.frame, motion)`.
[[nodiscard]] inline HoldTargets settledHoldTargets(PlayerState const& state, WeaponAim const& aim,
                                                    WeaponBoxPose const& held,
                                                    SkeletonPose const& torso,
                                                    SteadyPitchInterval steady_pitch,
                                                    Vec3<Length> const& right_pole) {
    using Category = weapon::WeaponCategoryType;
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    HumanArmPose const ready_left = readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = readyArmPose(torso, BodySide::k_right);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const held_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(current)];
    Category const carrier = carrierClass(suit, state.spawn.loadout.weapons, current);
    HoldTargets targets{.left = readyHand(suit, ready_left), .right = readyHand(suit, ready_right)};
    switch (carrier) {
        case Category::k_side_arm:
        case Category::k_small:
        case Category::k_medium: {
            targets.grip_box = held;
            targets.grip_box.half_extents = weaponFrameVec(weaponGripHalfExtents(held_weapon));
            targets.right_hold = HandHold::k_grip;
            targets.right = gripTarget(targets.grip_box, held_weapon, suit, BodySide::k_right);
            targets.right_hint = poleBendHint(ready_right.shoulder, right_pole,
                                              defaultElbowHint(chest, BodySide::k_right));
            if (carrier == Category::k_side_arm) break;
            double const weight = std::min(
                steadyWeight(steadyMargin(suit, held, held_weapon, carrier, ready_left.shoulder)),
                steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)));
            if (weight <= 0.0) break;
            std::optional<Vec3<Length>> const steady =
                leftSteadyPoint(steadyBox(suit, targets.grip_box, held_weapon, carrier),
                                ready_left.shoulder, reach * k_steady_reach_fraction);
            if (!steady.has_value()) break;
            double const tilt = steadyTilt(suit);
            Vec3<double> const steady_forward =
                targets.grip_box.forward * std::cos(tilt) + targets.grip_box.up * std::sin(tilt);
            Vec3<double> const steady_up =
                targets.grip_box.forward * std::sin(tilt) - targets.grip_box.up * std::cos(tilt);
            HandTarget const steady_target =
                handFromWrist(suit, *steady, steady_forward, steady_up, HandGrip::k_cradle);
            if (weight >= 1.0) {
                targets.left_hold = HandHold::k_steady;
                targets.left = steady_target;
                break;
            }
            targets.left = blendedHand(targets.left, steady_target, weight, chest.right);
            targets.left_hold = weight >= 0.5 ? HandHold::k_steady : HandHold::k_ready;
            targets.left_eased = weight < 0.5;
            break;
        }
        case Category::k_large:
        case Category::k_arm:
        case Category::k_melee:
        case Category::k_none:
        case Category::k_count:
            break;
    }
    if (laserShown(state) || carrier == Category::k_arm) {
        targets.left_hold = HandHold::k_laser;
        targets.left_eased = false;
        targets.left =
            handFromWrist(suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction),
                          aim.frame, levelUp(aim.frame, chest.right), HandGrip::k_fist);
    }
    return targets;
}

/// \brief Both arms solved from `targets` on `torso` (the last step of `humanArmPoses`): the left
///   arm is the ready pose when its hold is `k_ready` and it is not `left_eased`, else
///   `solvedArmPose` toward `targets.left` with hint `left_hint` for a `k_reload` hold and
///   `targets.left_hint`, or when that is empty `-K.right - K.up`, otherwise (`K` the torso's
///   chest), its elbow then moved toward the ready elbow by `ready_elbow_share` for a `k_reload`
///   hold; the right arm is the ready pose when its hold is `k_ready`, else `solvedArmPose`
///   toward `targets.right` with hint `targets.right_hint`, or when that is empty `K.right -
///   K.up`, and `open_share` `targets.right_open_share`. Every other `open_share` is 0.
/// \pre `torso` is `torsoSkeletonPose(state, aim.frame, motion)`; the targets' forwards unit.
[[nodiscard]] inline HumanArmPoses solvedHoldArms(PlayerState const& state,
                                                  SkeletonPose const& torso,
                                                  HoldTargets const& targets,
                                                  Vec3<double> const& left_hint,
                                                  double ready_elbow_share) {
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    HumanArmPose const ready_left = readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = readyArmPose(torso, BodySide::k_right);
    HumanArmPoses poses{.left = ready_left, .right = ready_right};
    if (targets.left_hold != HandHold::k_ready || targets.left_eased) {
        Vec3<double> const hint = targets.left_hold == HandHold::k_reload
                                      ? left_hint
                                      : targets.left_hint.value_or(-chest.right - chest.up);
        poses.left =
            solvedArmPose(state, ready_left, targets.left, hint, targets.left_hold, chest.right);
        if (targets.left_hold == HandHold::k_reload && ready_elbow_share > 0.0) {
            poses.left.elbow =
                poses.left.elbow + (ready_left.elbow - poses.left.elbow) * ready_elbow_share;
        }
    }
    if (targets.right_hold != HandHold::k_ready) {
        poses.right = solvedArmPose(state, ready_right, targets.right,
                                    targets.right_hint.value_or(chest.right - chest.up),
                                    targets.right_hold, chest.right);
        poses.right.open_share = targets.right_open_share;
    }
    return poses;
}

}  // namespace detail

/// \brief Both human arms of a settled hold of `state`'s current slot with its gun posed as `held`
///   (no switch in progress, no reload, no melee swing or put-back), on the body moved by `motion`:
///   the "Holds from `c_class`" rules of `humanArmPoses` with `B = held` (its half extents replaced
///   by `weaponFrameVec(weaponGripHalfExtents(weapon))`, the grip envelope), the right elbow bent
///   toward `right_pole`, then its laser rule, each arm solved as `humanArmPoses` solves it. For a
///   `k_large`, `k_arm`, `k_melee` or `k_none` carrier `held` and `right_pole` are ignored (both
///   arms ready, or the laser arm). With `held = firingWeaponPose(state, aim, current)` and
///   `right_pole = holdElbowPole(state, aim.frame, holdClassForSlot(...))` (the overloads below)
///   this is `humanArmPoses(state, aim, now, motion)` bit for bit at every `now` with
///   `slotSwitchProgress(state, now) == 1`, no reload engaged, no melee swing in flight and no
///   put-back running (`meleeStowProgress(state)` a value `< 1`), except the right arm while
///   `carriedHandSlot(state, {})` is engaged (`humanArmPoses`' Carry rule: the right
///   hand keeps the hand gun in its carry while a robot-carried slot is current). Every
///   "Consequences" statement of `humanArmPoses` holds for the result. Pure.
/// \detail The grip. For a `k_side_arm`, `k_small` or `k_medium` carrier the right arm holds the
///   `k_grip` target `G = grip(B, weapon, right)` at every pitch (the palm `gripPalmPoint`, a fixed
///   offset in the gun's frame from its holder contact point `weaponGripPoint`, which the hold
///   table puts on its grip), its elbow bent toward `right_pole`: the hint `poleBendHint(right
///   shoulder, right_pole, K.right - K.up)`. The palm is on `G` wherever the wrist target lies
///   within the arm's reach; how far within it the hold rows keep it is the hold search's and
///   tests' (unbound/modelling/suit/hold_table.hpp).
///
///   The eased steady. For a `k_small` or `k_medium`
///   carrier with the laser not shown (`laserShown(state)` false), with `w =
///   min(steadyWeight(steadyMargin(suit, held, weapon, carrier, left shoulder)),
///   steadyPitchWeight(steady_pitch, steadyViewPitchDeg(state)))` (the left shoulder `T`'s left
///   upper-arm origin; outside the steady interval, and with an empty one, `w == 0`), `ready_T` the
///   left `k_ready` target and `steady_T` the `k_steady` target of `humanArmPoses`' table (`W =
///   leftSteadyPoint(B', left shoulder, R * k_steady_reach_fraction)`; it exists whenever `w > 0`):
///   - `w == 0` (the margin `<= 0`, or the view pitch at or outside the interval): the left arm is
///     the ready pose exactly, hold `k_ready`;
///   - `w == 1` (the margin `>= k_steady_release_band` and the view pitch at least
///     `k_steady_release_pitch_band` inside the interval): the left target is exactly `steady_T`,
///     hold `k_steady`;
///   - `0 < w < 1`: the left target is `detail::blendedHand(ready_T, steady_T, w, K.right)` (its
///     grip `k_cradle` from `w >= 1/2`, `k_relaxed` below), solved like every non-ready arm (wrist
///     on `P - f' * o` within reach, the left hint), hold `k_steady` when `w >= 1/2` and `k_ready`
///     below. Such a `k_ready` arm is not the ready pose: its palm is on the blend.
///   Should rounding make `leftSteadyPoint` give `nullopt` at a margin just above 0, the arm is the
///   ready pose. `w` is continuous in the aim, the view pitch and the body motion, so the left hand
///   eases out of the steady over about 50 mm of margin or 5 degrees of pitch instead of snapping;
///   the interval is compile-time data (`k_steady_pitch_intervals`), nothing is checked at run
///   time.
/// \pre as `humanArmPoses`; `held`'s axes unit and orthogonal.
[[nodiscard]] inline HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                                   WeaponBoxPose const& held,
                                                   SteadyPitchInterval steady_pitch,
                                                   Vec3<Length> const& right_pole,
                                                   BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    return detail::solvedHoldArms(
        state, torso, detail::settledHoldTargets(state, aim, held, torso, steady_pitch, right_pole),
        -chest.right - chest.up, 0.0);
}

/// \brief `settledHoldArms(state, aim, held, steady_pitch, holdElbowPole(state, aim.frame,
///   holdClassForSlot(suit, current, weapons)), motion)`: the hold table's own elbow pole for the
///   current slot. Pure.
/// \pre as the overload above.
[[nodiscard]] inline HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                                   WeaponBoxPose const& held,
                                                   SteadyPitchInterval steady_pitch,
                                                   BodyMotion const& motion = {}) {
    return settledHoldArms(
        state, aim, held, steady_pitch,
        holdElbowPole(state, aim.frame,
                      holdClassForSlot(state.spawn.suit_type,
                                       static_cast<InventorySlot>(state.live.slots.current),
                                       state.spawn.loadout.weapons)),
        motion);
}

/// \brief `settledHoldArms(state, aim, held, steadyPitchInterval(state.spawn.suit_type, weapon),
///   motion)` with `weapon` the current slot's: the settled hold with the suit's own steady
///   interval of the held gun and the hold table's elbow pole, as `humanArmPoses` holds it. Pure.
/// \pre as the overload above.
[[nodiscard]] inline HumanArmPoses settledHoldArms(PlayerState const& state, WeaponAim const& aim,
                                                   WeaponBoxPose const& held,
                                                   BodyMotion const& motion = {}) {
    return settledHoldArms(
        state, aim, held,
        steadyPitchInterval(
            state.spawn.suit_type,
            state.spawn.loadout.weapons[static_cast<std::size_t>(state.live.slots.current)]),
        motion);
}

/// \brief Both human arms of `state` for `aim` at `now`, on the body moved by `motion`.
/// \pre `aim.frame` unit; `state.live.slots.current`, `presentation.previous_slot` and
///   `*presentation.hand_slot` (when engaged) < `k_inventory_slot_count`;
///   `state.spawn.suit_type` valid; every field of `motion` finite.
/// \detail Symbols. `R = upper_arm_length + forearm_length` of the suit; `(a, b, c) =
///   suitHand(suit).palm_half`, `o = suitHand(suit).wrist_to_palm`; `T = torsoSkeletonPose(state,
///   aim.frame, motion)` and `K` its chest bone; the shoulders are `T`'s upper-arm origins (with
///   the zero motion the `suitBody` `k_shoulder_joint` centres placed by `detail::bodyPoint` at
///   `heading = detail::headingBasis(aim.frame)`, the points `bodyPartPoses(state, aim.frame)`
///   yields); below, `heading.right` stands for `K.right` and `up` in a hint for `K.up` (the
///   heading's `right` and world up with the zero motion); the ready pose is `T`'s arm bones
///   (`k_ready` below); "left shoulder" in the `k_steady`, `k_laser` and `k_reload` targets is the
///   left upper-arm origin of `T`, the posed shoulder the arm reaches from
///   (with the zero motion the rest shoulder); `levelUp(f, side)` is world
///   up made orthogonal to `f` and normalised, or, when that is shorter than 1e-6, `side` made
///   orthogonal to `f` and normalised; `s = +1` for the right hand and `-1` for the left. `c_class
///   = carrierClass(state.spawn.suit_type, state.spawn.loadout.weapons, current)`, `weapon =
///   state.spawn.loadout.weapons[current]`, `B = firingWeaponPose(state, aim, current)` with its
///   `half_extents` replaced by `weaponFrameVec(weaponGripHalfExtents(weapon))` (same centre and
///   axes: the impaler's spine, every other weapon's own envelope).
///
///   Hand targets. Each arm is computed from a hand target: a palm point `P`, the hand's `f`
///   (`hand_forward`) and `u` (`hand_up`), unit and orthogonal, and a grip. The arm's wrist target
///   is `P - f' * o`; a non-ready arm is `solveTwoBone(shoulder, P - f' * o, upper_arm_length,
///   forearm_length, hint)` with hint `heading.right - up` (right arm) or `-heading.right - up`
///   (left arm), its `hand_forward = f'`, `hand_up` = `u` made orthogonal to `f'` and normalised
///   (`levelUp(f', heading.right)` when that is shorter than 1e-6) and `grip` the target's, where
///   `f'` is `f` except at the inner reach:
///   Inner reach. With `r_in = |upper_arm_length -
///   forearm_length|`: when `|P - f * o - shoulder| < r_in` (the wrist would fall inside the
///   arm's inner reach, where the two-bone solve folds), `f' =
///   detail::innerReachForward(shoulder, P, f, o, r_in)`: `f` turned in the plane of `f` and `P -
///   shoulder`, away from the shoulder, by the least angle that puts the wrist `P - f' * o` at
///   exactly `r_in` from the shoulder. The palm stays on `P` (on the grip). Everywhere else `f' =
///   f`, so every table value below stands. Promise: for the light and the heavy suit, every
///   carrier and pitch in [-45, 45] degrees the angle between `f'` and `f` is at most 15.5
///   degrees; on the medium it is measured, not promised (up to 18.6
///   degrees, a hand holding the default loadout's outgoing slot-3 gun during the switch to slot
///   2 at pitch 45).
///   Measurement, not a promise (on the current suit and hand tables,
///   which are first values to be retuned; every suit, its default loadout plus the railgun in the
///   arm slot, every pair of outgoing and incoming slots, pitch -45..45 in 5-degree steps, switch
///   progress in steps of 1/96, laser on and off, every reload and melee progress of the settled
///   slots): the turn happens only on a `k_grip` hand during a switch (`0 < t < 1`) at pitches of
///   30 degrees and more, never at a settled hold, in a reload or in a melee swing; the largest
///   angle is 15.49 degrees (the heavy's right hand holding its outgoing disc launcher M at pitch
///   45, `t` about 0.094), 2.94 on the medium and 0 on the light. Per hold:
///   - `k_ready`: `P = ready wrist + f * o`, `f = unit(ready wrist - ready elbow)`, `u` = `K.up`
///     made orthogonal to `f` and normalised (`K.right` when shorter than 1e-6; `levelUp(f,
///     heading.right)` with the zero motion), `k_relaxed`. A `k_ready` arm is exactly the ready
///     pose: `shoulder`/`elbow`/`wrist` equal the origins of `T`'s upper arm, forearm and hand
///     bones (with the zero motion the `k_elbow_joint` centres and forearm ends of
///     `bodyPartPoses(state, aim.frame)`), with those axes and grip -- except a left arm whose
///     steady is easing out with weight `0 < w < 1/2` (`settledHoldArms`), which keeps hold
///     `k_ready` but is solved toward its blended target.
///   - `k_grip` on a gun pose `X` of weapon `w` (the firing pose `B`, a hand-over key, a blend, an
///     unequip pose): `grip(X, w, side)` = `P = gripPalmPoint(X, w, suit, side)`, `f = X.forward`,
///     `u = X.right * s`, `k_trigger` for the right hand and `k_fist` for the left. The back of
///     the hand faces outward and the thumb is on top.
///   - `k_steady` on `B` (the whole hand under the fore-end
///     and behind the muzzle, the thumb along the gun's side): `P = W + f * o` with `W =
///     leftSteadyPoint(B', left shoulder, R * k_steady_reach_fraction)` and `B'` = `B` with
///     `center - B.up * d - B.forward * (o + 2/3 z - m) + B.right * (a - t)`, where `d =
///     detail::steadyWristDepth(suit)` (`max(c, r_e + k_steady_wrist_clearance)`, `r_e` the core
///     forearm's radius at the wrist), `z =
///     B.half_extents.z`, `t` the thumb's half thickness and `m = max(min(2/3 z, z - e), k_t +
///     e_t + b)` the palm centre's largest distance ahead of `B`'s centre: `e =
///     detail::handForwardReach(suit, k_cradle)` (the open fingers' reach ahead of the palm centre,
///     `b` plus the mitt's two lengths), `k_t = weaponTriggerBox(weapon, c_class)->offset.forward`
///     (the right hand's palm centre, `gripPalmPoint`, along `B.forward`) and `e_t =
///     detail::handForwardReach(suit, k_trigger)` (the gripping right hand's reach ahead of it). So
///     the reach test is a test on the wrist `W`; with `theta = detail::steadyTilt(suit)`, `f =
///     B.forward cos(theta) + B.up sin(theta)`, `u = B.forward sin(theta) - B.up cos(theta)`,
///     `k_cradle`. The wrist lies `d` below `B`'s bottom face plane, so the core forearm's wrist
///     end stays `k_steady_wrist_clearance` out of the gun, and the hand is turned forward-up by
///     `theta` so that its top face (`c` above its centre line) rises onto that plane at `x = o +
///     e` ahead of the wrist (`x sin(theta) + c cos(theta) == d`): no point of the palm or the
///     fingers lies above the plane, the fingertips' top at most touches it; its thumb-side edge
///     `t` outside `B`'s left face (`P` is `a - t` inward of the bottom-left edge line), the thumb
///     raised along that face. At the edge's front end (`W` within reach there) the palm centre is
///     `m - o (1 - cos(theta))` ahead of `B`'s centre: the fingertips at or behind `B`'s front face
///     (up to the tilt's `c sin(theta)`) when `min(2/3 z, z - e) >= k_t + e_t + b`, and the
///     steadying hand's rearmost plane at or ahead of the settled right hand's foremost plane (`k_t
///     + e_t`) up to the tilt's `(o + b) (1
///     - cos(theta))`; when the two limits conflict (the heavy's 200 mm guns on the current tables)
///     the second wins and the fingertips pass the front face by about `k_t + e_t + b + e - z`.
///   - `k_laser`: `P = W + f * o` with `W = left shoulder + aim.frame * R *
///     k_laser_reach_fraction`; `f = aim.frame`, `u = levelUp(f, heading.right)`, `k_fist`.
///   - `k_melee` in the arc at the arc's progress `a` (`meleeArcProgress`): `P = W + f * o` with
///     `W = meleeHandPoint(state, a, motion)`; `f = detail::meleeHandDirection(state, a)` (the
///     swing direction of that progress); `u = levelUp(f, heading.right)`, `k_fist`. The grab and
///     the put-back are the "Melee" rule below.
///   - `k_reload` at reload progress `p` on `G = firingWeaponPose(state, aim, current)`: the
///   planned
///     point `X(p)`, `f = G.forward`, `u = -G.up` for `k_pistol_magazine` and `u = G.up` for
///     `k_shotgun_break`, `k_fist`; the wrist `X(p) - f * o` is clamped
///     to reach (`detail::clampedToReach(left shoulder, ., R)`) and `P` is that clamped wrist plus
///     `f * o`.
///
///   Blends. `blend(A, B, s)` of two hand targets: `P = P_A + (P_B - P_A) * s`; `f = f_A + (f_B -
///   f_A) * s` normalised (`f_A` when shorter than 1e-6); `u = u_A + (u_B - u_A) * s` made
///   orthogonal to `f` and normalised (`levelUp(f, heading.right)` when shorter than 1e-6); the
///   grip is `B`'s when `s >= 1/2`, else `A`'s. `ready_T` below is that side's `k_ready` target.
///
///   Holds from `c_class`: `k_side_arm` -> right `k_grip` on `grip(B, weapon, right)` at every
///   pitch, its elbow bent toward the hold's pole (`settledHoldArms`' grip, `holdElbowPole`), left
///   `k_ready`; `k_small`/`k_medium` -> right the same `k_grip` on `grip(B, weapon, right)`, left
///   the
///   eased steady of `settledHoldArms` with the gun's steady interval `steadyPitchInterval(suit,
///   weapon)` (with `w = min(steadyWeight(steadyMargin(...)), steadyPitchWeight(...))`, the
///   `k_steady` target on `B` at `w == 1`, the ready pose at
///   `w == 0`, `blend(ready_T, steady target, w)` between, hold `k_steady` from `w >= 1/2`);
///   `k_large`/`k_arm` -> left `k_ready` (the laser rule makes it `k_laser` for `k_arm`), right
///   `k_ready`, except the Carry rule's right hand; `k_melee`/`k_none` -> both `k_ready`. Then,
///   whenever `laserShown(state)` or `c_class == k_arm`, the left arm instead holds `k_laser` for
///   every carrier; the right arm
///   keeps its carrier's rule (a side-arm, small or medium gun keeps its right grip while the left
///   arm points).
///   Settled hold. These two rules are `settledHoldArms`: whenever
///   `slotSwitchProgress(state, now) == 1`, no reload is engaged, no melee swing is in flight and
///   no put-back runs (`meleeStowProgress(state)` a value `< 1`), the result equals
///   `settledHoldArms(state, aim, firingWeaponPose(state, aim, current), motion)` bit for bit,
///   except the right arm while `carriedHandSlot(state, presentation)` is engaged (the Carry
///   rule). The
///   switch, reload and melee rules below start from its targets, so a switch's incoming left
///   target `T` is `settledHoldArms`' left target.
///
///   Switch. With `t = slotSwitchProgress(state, now)`, `t_out = tubeOutgoingProgress(state,
///   now)` and `P = tubeSwitchPoses(state, aim, now, motion, presentation)` (animation/
///   tube_switch.hpp; a small- or medium-carrier gun runs its tube path, `k_tube_in_end` 1/3,
///   `k_take_over_end` 2/15, `k_hand_back_end` 2/3 of the switch), and `share(x, a, b) =
///   clamp((x - a) / (b - a), 0, 1)`:
///   - Incoming tube gun (`P.incoming` engaged): the right hand `k_grip`; for `t < k_tube_in_end`
///     its target is `blend(ready_T, grip(H, weapon, right), t / k_tube_in_end)` with `H` the
///     incoming box at the right hand-over key (`tubeSwitchPosesAt` at `p_in = k_tube_in_end`), so
///     the hand arrives on the grip exactly when the right tube brings the gun there; from
///     `k_tube_in_end` on `grip(P.incoming.box, weapon, right)`. A left target `T` that is not the
///     ready pose (`k_steady`, `k_laser`, or an easing steady whose hold is `k_ready`) is the ready
///     target while `t < k_tube_in_end` (an easing steady is then the ready pose itself) and
///     `blend(ready_T, T, share(t, k_tube_in_end, 1))` after, keeping its hold.
///   - Any other switch in progress (`t < 1`, the current slot not tube-stowed): such a left target
///     blends as `blend(ready_T, T, t)`, a non-ready right target as `blend(ready_T, T, t)`, except
///     the side-arm draw's right hand below.
///   - Side-arm draw (`c_class == k_side_arm`, `t < 1`, not `drawnFromCarry(state,
///     presentation)`; `ease = armReadyEase`): the right hand
///     `k_grip`, its target `detail::slerpedHand(R0, grip(B, weapon, right), ease(t /
///     k_sidearm_reach_end), K.right)` (the hand turns, it does not lerp) for
///     `t < k_sidearm_reach_end` (1/2) and `grip(B, weapon, right)` from there on, with `R0 =
///     grip(O(0), w', right)` (where the right hand was, `O(0)` the outgoing box at `p_out = 0`,
///     the previous slot's `firingWeaponPose`, or the carry when the outgoing gun is put away from
///     the hand carry; `w'` the outgoing slot's weapon) when a tube gun is outgoing and the ready
///     target `ready_T` otherwise; its grip is `R0`'s for `t < k_sidearm_reach_end` and `k_trigger`
///     from there on (the grip changes only where the hand is fully open, so the curl is
///     continuous); its `open_share` is `sidearmDrawOpenShare(t)` (opening while it reaches, open
///     while the gun arcs in about its pin, closing over the last 1/10); its elbow hint the settled
///     hold's (the side-arm pole) throughout. Whenever the current slot is on the side-arm carrier
///     (during the draw and after it) the outgoing tube rule's right-hand part below is skipped
///     (the right hand lets go of the outgoing gun at once; its left-hand part stands).
///   - Outgoing tube gun (`P.outgoing` engaged, box `O`, its weapon `w'` the weapon of
///     `P.outgoing.slot`, which is the previous slot or the gun put away from the hand carry,
///     `carryPutAwaySlot`; it overrides the rules
///     above for the hand it needs): the right hand `k_grip` on `grip(O, w', right)` for `t_out <
///     k_take_over_end`; then it moves from `grip(O(k_take_over_end), w', right)` to its target
///     `T_right` of the rules above, `blend(that, T_right, share(t_out, k_take_over_end,
///     k_tube_in_end))`, holding `k_grip` while its own hold is `k_ready` (so with an incoming tube
///     gun it is on the right hand-over grip at `k_tube_in_end`); never with the side-arm carrier
///     current (above).
///     The left hand (`k_grip`) moves
///     from its target `T_left` of the rules above onto the gun's front attach,
///     `blend(T_left, F(O), t_out / k_take_over_end)` for `t_out < k_take_over_end` with `F =
///     detail::frontAttachTarget(., w', suit)`, holds `F(O)` until `k_hand_back_end`, then returns:
///     `blend(F(O(k_hand_back_end)), T_left, share(t_out, k_hand_back_end, 1))` (`k_grip` while
///     its own hold is `k_ready`). `O(p)` is the outgoing box at `p_out = p`
///     (`tubeSwitchPosesAt`). The left hand's part applies whatever the incoming slot (the side
///     arm, a large or an arm-slot gun included).
///   - Side-arm put-away (the just-left previous slot `presentation.previous_slot`, differing from
///     `current` and occupied, on the side-arm carrier, not `carriedHandSlot(state,
///     presentation)`, `t_s = slotStowProgress(state, presentation, now) < 1`; or the side arm
///     put away from the hand carry, `carryPutAwaySlot(state, presentation)` on the side-arm
///     carrier with `t_s = handPutAwayProgress(state, now) < 1`), overriding the rules above for
///     the right hand: with `r =
///     k_sidearm_open_end` (1/15, where the hand is fully open and the gun starts its arc back), `e
///     = k_tube_in_end` when a tube gun is incoming (`P.incoming` engaged) and 1 otherwise, `B' =
///     firingWeaponPose(state, aim, previous)` (for the carry case `handCarryPose(state, aim, X,
///     motion)` with `X` that slot, `w_prev` its weapon) and `T_in` the right hand-over grip
///     `grip(H, weapon, right)` (as the incoming rule) for an incoming tube gun, else the ready
///     target `ready_T`: for `t_s < e` the right hand holds `k_grip` with target `grip(B', w_prev,
///     right)` for `t_s < r` and `detail::slerpedHand(grip(B', w_prev, right), T_in, ease((t_s - r)
///     / (e - r)), K.right)` after (the hand turns, it does not lerp, so it never flips between
///     opposite forwards), and `open_share` `sidearmPutAwayOpenShare(t_s, e)` (opening on the grip,
///     open on the way, closing over the last fifth of the blend; the blend's grip switch at its
///     share 1/2 falls where the hand is fully open, so the curl is continuous); from `t_s >= e`
///     the rules above stand (the incoming tube gun's grip `grip(P.incoming.box, ...)`, equal to
///     `T_in` at `e`). Its elbow hint turns by the same eased share from the side-arm hold's pole
///     hint
///     (`poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(suit,
///     previous, weapons)), K.right - K.up)`) to the incoming one: the hint the incoming tube rule
///     gives for an incoming tube gun, else `detail::readyElbowHint(ready right arm, K.right -
///     K.up)` (the elbow toward the ready elbow's side, so the arm meets the ready pose). For the
///     carry case the hint starts from the carry's hint `detail::defaultElbowHint(K, k_right)`
///     instead of the side-arm hold's pole hint.
///   Open share: every arm's `open_share` is 0 except the right arm in the two side-arm rules and
///   the left arm in the melee grab and put-back; it is in [0, 1]. At `t == 1` (the side arm
///   settled) the right arm is `settledHoldArms`' right arm with `open_share` 0. Elbow: every arm
///   is solved with its default hint (`detail::defaultElbowHint`, elbow out and down; for the right
///   arm holding a hand-held gun on its settled hold the settled hold's pole hint
///   `poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(...)), K.right
///   - K.up)` stands in for the right default), except the right arm of an incoming tube gun, whose
///   hint turns from the default to `detail::keyElbowHint` (elbow straight back) by `t /
///   k_tube_in_end` and back to the default by `share(t, k_tube_in_end, 1)`
///   (`detail::blendedHint`), and the Carry rule's right arm (below). Whether a wrist reaches its
///   target on a switch leg is measured, not promised (animation/tube_layout.hpp's reach at the
///   keys).
///
///   Carry. With `C = handCarryBox(state, aim, now, motion, presentation)` engaged
///   (hand_carry.hpp: the gun the right hand keeps in a low carry while a robot-carried slot is
///   selected, lowering into it or raised out of it), `w_c` the weapon of `C.slot`:
///   - Right hand: it overrides every switch and hold rule above for the right hand (the lance
///     rule, which replaces both arms, still runs first): `k_grip` on `grip(C.box, w_c, right)`,
///     `open_share` 0. Its elbow hint, with `carry_hint = detail::defaultElbowHint(K, k_right)`:
///     while lowering (`carriedHandSlot(state, presentation) == previous_slot` and `t_out' =
///     slotStowProgress(state, presentation, now) < 1`) `detail::blendedHint(H_X, carry_hint,
///     t_out')`, with `H_X` the right elbow hint of the kept gun's own settled hold (the hold
///     `settledHoldArms` gives for the same state with `live.slots.current = previous_slot` and
///     `held = firingWeaponPose(state, aim, previous_slot)`: the hold table's pole hint
///     `poleBendHint(right shoulder, holdElbowPole(state, aim.frame, holdClassForSlot(suit,
///     previous_slot, weapons)), K.right - K.up)`); `carry_hint` while carried (`carriedHandSlot`
///     engaged, otherwise); and while raised out of the carry (`drawnFromCarry`, `t < 1`)
///     `detail::blendedHint(carry_hint, right_default, t)` with `right_default` the settled hold's
///     pole hint of the current slot. So at the lowering's first tick (`t_out' = 0`, the box
///     `firingWeaponPose` of the kept slot) the right arm's target, grip and hint are those of the
///     kept gun's settled hold, and the right arm is continuous there.
///   - Left hand while lowering (`carriedHandSlot(state, presentation) == previous_slot` and
///     `t_out' = slotStowProgress(state, presentation, now) < 1`): its target is `blend(S, T,
///     t_out')`, where `S` is the left target `settledHoldArms` gives for the same state with
///     `live.slots.current = previous_slot` and `held = firingWeaponPose(state, aim,
///     previous_slot)` (the hand gun's own settled left: eased steady, ready, or laser) and `T` is
///     the left target of the rules above; its hold (and elbow hint) is `S`'s for `t_out' < 1/2`
///     and `T`'s from there; the arm is solved toward the blend, not set to the ready pose,
///     whenever `S` or `T` is off the ready pose (a `k_steady`, `k_laser` or easing target).
///   - Otherwise the left hand keeps the rules above: settled on a robot-carried slot `k_laser`
///     for the arm slot and `k_ready` for the large slot (`k_laser` while the laser shows); raised
///     out of the carry the "any other switch" left blend from the ready target.
///   - Gating: the side-arm draw rule does not run while `drawnFromCarry`; the side-arm put-away
///     rule does not run while `previous_slot == carriedHandSlot`; the outgoing and incoming tube
///     rules follow `tubeSwitchPoses`, which engages neither for the kept or raised gun. A gun put
///     away from the carry (`carryPutAwaySlot`) runs the outgoing tube rule (its path starts at
///     the carry) or the side-arm put-away rule's carry case.
///   Nothing engages with the hands' slot the melee slot, with the lance out, or with an in-hand
///   slot current that was not raised out of the carry; then this rule changes nothing.

///   Reload. While `reloadMotion(state, now)` is engaged with progress `p` (only after a complete
///   switch), the left arm holds `k_reload` with target `blend(N, K(p), p / 0.2)` for `p < 0.2`,
///   `K(p)` for `0.2 <= p < 0.8` and `blend(K(p), N, (p - 0.8) / 0.2)` for `p >= 0.8`, where `N`
///   is the left target the rules above give (the ready target for the side-arm pistol), `K(p)`
///   the `k_reload` target of the planned point `X(p)` with `forward = G.forward` and grip
///   `k_fist`, `up = -G.up` (palm up) for `k_pistol_magazine` and `up = +G.up` (back of the hand
///   up) for `k_shotgun_break`: for `k_pistol_magazine` `X(p) = detail::pistolMagazineCenter(G, p)`
///   (the magazine's centre, `pistolMagazinePose`), or `triggerGripPoint(G, k_pistol)` (seated)
///   from `p = 0.8` on; for `k_shotgun_break` `X(p) = detail::shotgunBreechPoint(G,
///   detail::shotgunBreakShare(p) * detail::shotgunBreakMaxRad())` (the centre of the broken
///   barrels' rear faces, `shotgunBreakRad`). The palm is on the planned point where its wrist is
///   within reach, else the wrist is at the arm's full reach toward `X(p) - f * o` (the magazine
///   sticks out of that fist, `pistolMagazinePose`). When `N`'s hold was `k_ready`, the reload arm
///   bends toward `detail::readyElbowHint(ready left arm)` instead of the usual left hint, and its
///   elbow is blended toward the ready elbow by `1 - p / 0.2` for `p < 0.2` and `(p - 0.8) / 0.2`
///   for `p >= 0.8` (`elbow = E + (ready_elbow - E) * share`, `E` the solved elbow), so the arm
///   equals the ready pose at `p = 0` and returns to it continuously: no elbow jump. In those blend
///   windows the two segment lengths may differ from the suit's by the ready pose's own offset from
///   a two-bone solve (no numeric bound is promised); the wrist is still the solved one. For
///   `k_shotgun_break` the left grip is `k_fist` for every `p` (also in the blend windows, where
///   the blend alone would show `N`'s grip for the first and last share); for `k_pistol_magazine`
///   the grip follows the blend. The right arm is unchanged by a reload.
///
///   Melee. The arms are first solved by every rule above with no melee rule; the left arm is
///   then overridden. Let `L_h` be that left arm (the hold arm, with its hold and grip), `Fb =
///   forearmBone(T, L_h, k_left)`, `X = meleeGrabHandAxes(suit, Fb)`, `q =
///   meleeSwingProgress(state)`, `p = meleeStowProgress(state)`, `ease = armReadyEase` and the
///   grab target `G_t`: palm `L_h.wrist + X.forward * o`, axes `X`, `k_fist`.
///   - Grab, `q < k_melee_grab_end`, `g = q / k_melee_grab_end`: the left arm has `L_h`'s
///     shoulder, elbow and wrist exactly; its hand axes are those of
///     `detail::slerpedHand({palmCenter(suit, L_h), L_h.hand_forward, L_h.hand_up, L_h.grip}, G_t,
///     ease(min(1, g / k_sidearm_reach_end)), K.right)` (the hand bends 90 degrees to the pinky
///     side over the first half of the grab), so the palm is `wrist + forward * o`; hold
///     `k_melee`; grip `L_h.grip` for `g < k_sidearm_reach_end`, `k_fist` from there;
///     `open_share = sidearmDrawOpenShare(g)`.
///   - Arc, `k_melee_grab_end <= q < 1`, `a = meleeArcProgress(q)`: the `k_melee` target above
///     (`fist_along(meleeHandPoint(state, a, motion), detail::meleeHandDirection(state, a))`),
///     solved with the default left hint `-K.right - K.up`, `k_fist`, `open_share` 0.
///   - Put-back, `p < 1` (the swing over, `q == 1`): for `p < k_melee_stow_return_end` the target
///     is `detail::blendedHand(E, G_t, ease(p / k_melee_stow_return_end), K.right)` with `E` the
///     arc's target at `a = 1`, solved with the default left hint, `k_melee`, `k_fist`,
///     `open_share` 0; on `[k_melee_stow_return_end, k_melee_stow_slide_end)` `L_h`'s shoulder,
///     elbow and wrist with axes `X`, `k_melee`, `k_fist`, `open_share = meleeStowOpenShare(p)`;
///     on `[k_melee_stow_slide_end, 1)` `L_h`'s joints with the hand axes of
///     `detail::slerpedHand(G_t, {palmCenter(suit, L_h), L_h.hand_forward, L_h.hand_up, L_h.grip},
///     ease((p - k_melee_stow_slide_end) / (1 - k_melee_stow_slide_end)), K.right)`, `k_melee`,
///     grip `L_h.grip`, `open_share = meleeStowOpenShare(p)`.
///   Once the put-back ends (`p == 1`, or `meleeStowProgress` `nullopt`) the left arm is `L_h`.
///   The melee rules override a reload's, a laser's or an outgoing gun's left hand. The left arm
///   is continuous in time except at `q = k_melee_grab_end` (the hand cuts from the grab pose to
///   the arc start) and at `p = k_melee_stow_return_end` (the solved elbow may step onto
///   `L_h`'s); neither is promised otherwise. While the grab runs, and from `p >=
///   k_melee_stow_return_end`, `forearmBone(T, left, k_left) == Fb` exactly. Outside the lance
///   rule below the right arm never depends on the melee state.
///
///   Lance. While `speedLanceOut(state)` both arms are replaced and no rule above applies
///   (switch, tube, side arm, reload, laser, melee): with `H = speedLanceHands(state,
///   L_r.shoulder)` (animation/speed_lance_pose.hpp; the lance of the committed look, the sim's
///   hit zone; `L_r`/`R_r` the ready arms of `T`), the left arm is `detail::solvedArmPose(state,
///   L_r, {H.left.palm, H.left.forward, H.left.up, k_fist}, -K.right - K.up, k_lance, K.right)`
///   and the right arm `detail::solvedArmPose(state, R_r, {H.right.palm, H.right.forward,
///   H.right.up, k_cradle}, detail::defaultElbowHint(K, k_right), k_lance, K.right)`, both
///   `open_share` 0. So each palm centre is on its `H` palm and its axes are `H`'s whenever that
///   wrist target is within reach (the Consequences paragraph), at every heading. `aim` moves
///   the hands only through the torso (the shoulder); the lance itself never follows `aim`. The
///   arms snap onto the lance on the deploy tick and back to the rules above on the retract
///   tick. Not out: this rule changes nothing.
///
///   Buckler. While `bucklerUp(state)` (kinematics/buckler.hpp) the left arm is replaced once every
///   rule above has run (no melee rule runs: a hold-to-deploy weapon never swings). With `L_r` the
///   ready left arm of `T` and `R = upper_arm_length + forearm_length` it is
///   `detail::solvedArmPose(state, L_r, detail::handFromWrist(suit, L_r.shoulder + aim.frame * (R *
///   k_laser_reach_fraction), aim.frame, detail::levelUp(aim.frame, K.right), k_fist), -K.right -
///   K.up, k_buckler, K.right)`, `open_share` 0: the laser arm's own target, the fist pointed
///   along `aim.frame` with the back of the hand up. So its palm centre is `L_r.shoulder +
///   aim.frame * (R * k_laser_reach_fraction + wrist_to_palm)` and its `hand_forward` is
///   `aim.frame` (the wrist target is always within reach). For a settled state (no switch, no
///   reload) the left arm equals, in every joint and axis, the left arm of the same state with the
///   buckler down and the laser shown; only `hold` differs. The right arm is exactly the right arm
///   of the same state with the buckler down (`live.melee.deployed` false): the gun stays in the
///   right hand through every switch, side-arm and tube rule, and no hand steadies it. The left
///   arm snaps onto the target on the deploy tick and back on the retract tick. Not up: this rule
///   changes nothing.
///
///   Consequences. Every arm: `hand_forward` and `hand_up` unit and orthogonal (within 1e-9) and
///   `palmCenter(suit, arm) == wrist + hand_forward * o`; the wrist is on `P - f' * o` whenever
///   that point is within reach (`|P - f' * o - shoulder| <= R`), so the palm centre is then on
///   `P`; `|P - f' * o - shoulder| >= r_in` whenever some direction allows it (`|P - shoulder| +
///   o >= r_in`), except when `|P - shoulder|` is below 1e-9 mm or `f` is parallel to `P -
///   shoulder` within 1e-9, where `f' = f` and the wrist may lie inside `r_in`. Every non-ready arm
///   outside the reload's elbow-blend windows: `|elbow - shoulder|
///   == upper_arm_length`, `|wrist - elbow| == forearm_length`. With the hand's boxes
///   (`humanHandPoses`, animation/hand_pose.hpp), for an arm whose wrist is on its target and not
///   turned at the inner reach (`f' == f`): a `k_grip` hand whose target is `grip(X, w, side)`
///   itself (not a blend toward or away from it) has no point above the plane of the top face of
///   `w`'s trigger box on `X` (the grip box's bottom face; `X`'s own bottom face when `X` carries
///   `weaponGripHalfExtents(w)`, as `B` does; for the impalers at a
///   hand-over key or an unequip pose, which carry the taller envelope, the plane lies inside
///   `X`), since its thumb side reaches exactly `grip_span` from the palm centre and
///   `gripPalmPoint` puts the palm centre that far under that face; and in the hand's
///   own coordinates about the palm centre (`up` along `hand_up`) the trigger box centre of `w`
///   on `X` has `up` strictly between the mitt's distal segment's nearer face (`-(l1 - t_d)`,
///   `l1` the mitt's proximal length, `t_d` its half thickness) and the palm's inner face (`-c`);
///   a `k_steady` hand whose target is the steady target itself has its wrist `d` below `B`'s
///   bottom face plane, no point of its palm or fingers above that plane, its raised thumb's inner
///   face in `B`'s left face plane, and, when `W` is the edge's front end, the placement along
///   `B.forward` of the `k_steady` row. Heading
///   covariance: turning `aim.frame`, `aim.target` (about the vertical line through the feet),
///   `state.live.look.view_yaw` and `state.live.melee.swing_yaw` by the same angle about world up
///   turns every point and axis about the vertical through the feet (the left hand in the melee
///   arc and in the put-back's first half follows the latched `swing_yaw`, not `aim.frame`);
///   translating `state.live.body.position` and `aim.target` translates every point.
///
///   Motion. `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. For every `motion`: the shoulders are `T`'s upper-arm origins; a `k_ready` arm is
///   `T`'s arm bones (shoulder, elbow and wrist on the upper-arm, forearm and hand origins), except
///   an easing steady (`0 < w < 1/2`), solved toward its blend; every
///   `grip` palm target on `B` or on a blend toward it is unchanged by `motion`; the steady margin
///   and weight, the point `leftSteadyPoint` picks on the steadying edge, the reload clamp and the
///   laser wrist target `W` are measured from `T`'s left shoulder and so follow it; the switch
///   boxes the hands grip are `tubeSwitchPoses` with `motion`.
///
///   Steady. The left hand steadies a gun only inside the gun's steady interval
///   (`steadyPitchInterval(suit, weapon)`, the compile-time `k_steady_pitch_intervals` that
///   `tools/arm_layout` searches so the left arm has no violation of animation/held_arm_model.hpp's
///   `heldArmReport` on its full set, the eased band inside its ends included), eased in over
///   `k_steady_release_pitch_band` at the interval's ends and by the reach margin, so it never
///   snaps between the gun and the side. A non-empty interval is the clean run of 5-degree pitches
///   that contains level aim, with the full steady at level aim; a gun without one has the empty
///   interval and is held one-handed at every pitch. The left hand never steadies while
///   `bucklerUp(state)`. With
///   the standing motion `bodyMotionTarget(state, aim)`, a settled hold, the laser not shown, the
///   target 10 m out on the view ray and view yaw 0, on the suit's own mounts, between view pitches
///   0.1 degrees apart within [-85, 85] the left palm centre moves at most 25 mm (asserted by
///   held_arm_model_test), and on the suits' own mounts no upper arm, elbow or forearm enters the
///   held gun at any whole-degree view pitch, between the model's 5-degree samples too (asserted by
///   held_arm_report_test).
///   Pure.
///   `presentation`: the agent's presentation (kinematics/presentation_fold.hpp); its
///   `previous_slot` (the outgoing slot of a swap) and `hand_slot` (the hands' slot, through the
///   Carry rule) are read, through the swap and carry rules above. The default is the
///   presentation of an agent that never switched (`previous_slot` 0, `hand_slot` empty).
/// \todo ISSUE 26-09-30-10 Movable body rig: measure from posed body, tests
/// \todo ISSUE 26-09-20-11 Melee blade art and hand/latch issues
/// \todo ISSUE 26-09-30-11 Laser arm pops in first person
/// \todo ISSUE 26-09-30-12 Heavy's right elbow sweeps ~70 degrees while unequipping disc launcher M
/// \todo ISSUE 26-09-30-13 Promises with thin margins (reach, proportions, body motion)
/// \todo ISSUE 26-10-12-08 Left-hand steady release is brisk
/// \todo ISSUE 26-09-27-00 Remove repeated pose/beam work per frame
[[nodiscard]] inline HumanArmPoses humanArmPoses(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now, BodyMotion const& motion = {},
                                                 AgentPresentation const& presentation = {}) {
    using Category = weapon::WeaponCategoryType;
    using detail::HandTarget;
    SkeletonPose const torso = torsoSkeletonPose(state, aim.frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    suit::SuitType const suit = state.spawn.suit_type;
    BodyProportions const& p = suitGeometry(suit).body_proportions;
    HandGeometry const& hand = suitHand(suit);
    Length const reach = MilliMeterF64{p.upper_arm_length + p.forearm_length};
    Length const to_palm = MilliMeterF64{hand.wrist_to_palm};
    HumanArmPose const ready_left = detail::readyArmPose(torso, BodySide::k_left);
    HumanArmPose const ready_right = detail::readyArmPose(torso, BodySide::k_right);
    if (speedLanceOut(state)) {
        SpeedLanceHands const lance = speedLanceHands(state, ready_left.shoulder);
        HumanArmPoses const held{
            .left = detail::solvedArmPose(
                state, ready_left,
                HandTarget{lance.left.palm, lance.left.forward, lance.left.up, HandGrip::k_fist},
                -chest.right - chest.up, HandHold::k_lance, chest.right),
            .right = detail::solvedArmPose(state, ready_right,
                                           HandTarget{lance.right.palm, lance.right.forward,
                                                      lance.right.up, HandGrip::k_cradle},
                                           detail::defaultElbowHint(chest, BodySide::k_right),
                                           HandHold::k_lance, chest.right)};
        return held;
    }
    HandTarget const ready_left_hand = detail::readyHand(suit, ready_left);
    HandTarget const ready_right_hand = detail::readyHand(suit, ready_right);
    auto const current = static_cast<InventorySlot>(state.live.slots.current);
    weapon::WeaponType const held_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(current)];
    Category const carrier = carrierClass(suit, state.spawn.loadout.weapons, current);
    auto const blend = [&](HandTarget const& from, HandTarget const& to, double s) {
        return detail::blendedHand(from, to, s, chest.right);
    };
    auto const grip_on = [&](WeaponBoxPose const& box, weapon::WeaponType type, BodySide side) {
        return detail::gripTarget(box, type, suit, side);
    };
    auto const fist_along = [&](Vec3<Length> const& wrist, Vec3<double> const& forward) {
        return detail::handFromWrist(suit, wrist, forward, detail::levelUp(forward, chest.right),
                                     HandGrip::k_fist);
    };
    WeaponBoxPose held{};
    if (carrier == Category::k_side_arm || carrier == Category::k_small ||
        carrier == Category::k_medium) {
        held = firingWeaponPose(state, aim, current);
    }
    detail::HoldTargets targets = detail::settledHoldTargets(
        state, aim, held, torso, steadyPitchInterval(suit, held_weapon),
        holdElbowPole(state, aim.frame,
                      holdClassForSlot(suit, current, state.spawn.loadout.weapons)));
    Vec3<double> const right_default =
        targets.right_hint.value_or(detail::defaultElbowHint(chest, BodySide::k_right));
    HandHold& left_hold = targets.left_hold;
    HandHold& right_hold = targets.right_hold;
    HandTarget& left = targets.left;
    HandTarget& right = targets.right;
    bool const left_off_ready = left_hold != HandHold::k_ready || targets.left_eased;

    double const switch_progress = slotSwitchProgress(state, now);
    double const outgoing_progress = tubeOutgoingProgress(state, now);
    double const stow_progress = slotStowProgress(state, presentation, now);
    auto const previous = static_cast<InventorySlot>(presentation.previous_slot);
    weapon::WeaponType const previous_weapon =
        state.spawn.loadout.weapons[static_cast<std::size_t>(previous)];
    std::optional<InventorySlot> const kept = carriedHandSlot(state, presentation);
    bool const raised = drawnFromCarry(state, presentation);
    bool const drawing_sidearm =
        carrier == Category::k_side_arm && switch_progress < 1.0 && !raised;
    bool const putting_away_sidearm =
        presentation.previous_slot != state.live.slots.current &&
        previous_weapon != weapon::WeaponType::k_none && stow_progress < 1.0 &&
        carrierClass(suit, state.spawn.loadout.weapons, previous) == Category::k_side_arm &&
        kept != previous;
    std::optional<InventorySlot> const carry_put_away = carryPutAwaySlot(state, presentation);
    double const carry_put_away_progress = handPutAwayProgress(state, now);
    bool const putting_away_carried_sidearm =
        carry_put_away.has_value() && carry_put_away_progress < 1.0 &&
        carrierClass(suit, state.spawn.loadout.weapons, *carry_put_away) == Category::k_side_arm;
    TubeSwitchPoses const tube = tubeSwitchPoses(state, aim, now, motion, presentation);
    auto const share_of = [](double p, double from, double to) {
        return std::clamp((p - from) / (to - from), 0.0, 1.0);
    };
    if (tube.incoming.has_value()) {
        right_hold = HandHold::k_grip;
        Vec3<double> const key_hint = detail::keyElbowHint(chest);
        targets.right_hint =
            switch_progress < k_tube_in_end
                ? detail::blendedHint(right_default, key_hint, switch_progress / k_tube_in_end)
                : detail::blendedHint(key_hint, right_default,
                                      share_of(switch_progress, k_tube_in_end, 1.0));
        if (switch_progress < k_tube_in_end) {
            WeaponBoxPose const hand_over =
                tubeSwitchPosesAt(state, aim, k_tube_in_end, 1.0, motion, presentation)
                    .incoming->box;
            right = blend(ready_right_hand, grip_on(hand_over, held_weapon, BodySide::k_right),
                          switch_progress / k_tube_in_end);
            if (left_off_ready) left = ready_left_hand;
            if (left_hold == HandHold::k_ready) targets.left_eased = false;
        } else {
            right = grip_on(tube.incoming->box, held_weapon, BodySide::k_right);
            if (left_off_ready) {
                left = blend(ready_left_hand, left, share_of(switch_progress, k_tube_in_end, 1.0));
            }
        }
    } else if (switch_progress < 1.0) {
        if (left_off_ready) left = blend(ready_left_hand, left, switch_progress);
        if (drawing_sidearm) {
            HandTarget const start =
                tube.outgoing.has_value()
                    ? grip_on(tubeSwitchPosesAt(state, aim, 1.0, 0.0, motion, presentation)
                                  .outgoing->box,
                              state.spawn.loadout
                                  .weapons[static_cast<std::size_t>(tube.outgoing->slot)],
                              BodySide::k_right)
                    : ready_right_hand;
            if (switch_progress < k_sidearm_reach_end) {
                right = detail::slerpedHand(
                    start, right, armReadyEase(switch_progress / k_sidearm_reach_end), chest.right);
                right.grip = start.grip;
            }
            targets.right_open_share = sidearmDrawOpenShare(switch_progress);
        } else if (right_hold != HandHold::k_ready) {
            right = blend(ready_right_hand, right, switch_progress);
        }
    }
    if (tube.outgoing.has_value()) {
        weapon::WeaponType const outgoing_weapon =
            state.spawn.loadout.weapons[static_cast<std::size_t>(tube.outgoing->slot)];
        auto const outgoing_at = [&](double p) {
            return tubeSwitchPosesAt(state, aim, 1.0, p, motion, presentation).outgoing->box;
        };
        WeaponBoxPose const& box = tube.outgoing->box;
        if (carrier != Category::k_side_arm && outgoing_progress < k_take_over_end) {
            right_hold = HandHold::k_grip;
            right = grip_on(box, outgoing_weapon, BodySide::k_right);
        } else if (carrier != Category::k_side_arm && outgoing_progress < k_tube_in_end) {
            right = blend(grip_on(outgoing_at(k_take_over_end), outgoing_weapon, BodySide::k_right),
                          right, share_of(outgoing_progress, k_take_over_end, k_tube_in_end));
            if (right_hold == HandHold::k_ready) right_hold = HandHold::k_grip;
        }
        if (outgoing_progress < k_take_over_end) {
            left = blend(left, detail::frontAttachTarget(box, outgoing_weapon, suit),
                         outgoing_progress / k_take_over_end);
            left_hold = HandHold::k_grip;
        } else if (outgoing_progress < k_hand_back_end) {
            left = detail::frontAttachTarget(box, outgoing_weapon, suit);
            left_hold = HandHold::k_grip;
        } else {
            left = blend(
                detail::frontAttachTarget(outgoing_at(k_hand_back_end), outgoing_weapon, suit),
                left, share_of(outgoing_progress, k_hand_back_end, 1.0));
            if (left_hold == HandHold::k_ready) left_hold = HandHold::k_grip;
        }
        targets.left_hint.reset();
    }
    if (putting_away_sidearm || putting_away_carried_sidearm) {
        InventorySlot const leaving = putting_away_sidearm ? previous : *carry_put_away;
        weapon::WeaponType const leaving_weapon =
            state.spawn.loadout.weapons[static_cast<std::size_t>(leaving)];
        double const leaving_progress =
            putting_away_sidearm ? stow_progress : carry_put_away_progress;
        double const end = tube.incoming.has_value() ? k_tube_in_end : 1.0;
        if (leaving_progress < end) {
            HandTarget const from =
                grip_on(putting_away_sidearm ? firingWeaponPose(state, aim, leaving)
                                             : handCarryPose(state, aim, leaving, motion),
                        leaving_weapon, BodySide::k_right);
            HandTarget const to = tube.incoming.has_value()
                                      ? grip_on(tubeSwitchPosesAt(state, aim, k_tube_in_end, 1.0,
                                                                  motion, presentation)
                                                    .incoming->box,
                                                held_weapon, BodySide::k_right)
                                      : ready_right_hand;
            double const share = leaving_progress < k_sidearm_open_end
                                     ? 0.0
                                     : armReadyEase((leaving_progress - k_sidearm_open_end) /
                                                    (end - k_sidearm_open_end));
            Vec3<double> const sidearm_hint =
                putting_away_sidearm
                    ? poleBendHint(ready_right.shoulder,
                                   holdElbowPole(state, aim.frame,
                                                 holdClassForSlot(suit, previous,
                                                                  state.spawn.loadout.weapons)),
                                   detail::defaultElbowHint(chest, BodySide::k_right))
                    : detail::defaultElbowHint(chest, BodySide::k_right);
            Vec3<double> const incoming_hint =
                tube.incoming.has_value()
                    ? targets.right_hint.value_or(right_default)
                    : detail::readyElbowHint(ready_right,
                                             detail::defaultElbowHint(chest, BodySide::k_right));
            targets.right_hint = detail::blendedHint(sidearm_hint, incoming_hint, share);
            right_hold = HandHold::k_grip;
            right = share <= 0.0 ? from : detail::slerpedHand(from, to, share, chest.right);
            targets.right_open_share = sidearmPutAwayOpenShare(leaving_progress, end);
        }
    }
    if (std::optional<HandCarryBox> const carry =
            handCarryBox(state, aim, now, motion, presentation)) {
        weapon::WeaponType const carry_weapon =
            state.spawn.loadout.weapons[static_cast<std::size_t>(carry->slot)];
        Vec3<double> const carry_hint = detail::defaultElbowHint(chest, BodySide::k_right);
        right_hold = HandHold::k_grip;
        right = grip_on(carry->box, carry_weapon, BodySide::k_right);
        targets.right_open_share = 0.0;
        targets.right_hint = kept.has_value()
                                 ? carry_hint
                                 : detail::blendedHint(carry_hint, right_default, switch_progress);
        if (kept == previous && stow_progress < 1.0) {
            PlayerState as_held = state;
            as_held.live.slots.current = presentation.previous_slot;
            detail::HoldTargets const own = detail::settledHoldTargets(
                as_held, aim, firingWeaponPose(state, aim, previous), torso,
                steadyPitchInterval(suit, previous_weapon),
                holdElbowPole(as_held, aim.frame,
                              holdClassForSlot(suit, previous, state.spawn.loadout.weapons)));
            targets.right_hint =
                detail::blendedHint(own.right_hint.value_or(carry_hint), carry_hint, stow_progress);
            bool const own_off_ready = own.left_hold != HandHold::k_ready || own.left_eased;
            bool const rules_off_ready = left_hold != HandHold::k_ready || targets.left_eased;
            left = blend(own.left, left, stow_progress);
            if (stow_progress < 0.5) {
                left_hold = own.left_hold;
                targets.left_hint = own.left_hint;
            }
            targets.left_eased =
                (own_off_ready || rules_off_ready) && left_hold == HandHold::k_ready;
        }
    }
    std::optional<ReloadMotion> const reload = reloadMotion(state, now);
    Vec3<double> left_hint = -chest.right - chest.up;
    double ready_elbow_share = 0.0;
    if (reload.has_value()) {
        WeaponBoxPose const reload_held = firingWeaponPose(state, aim, current);
        double const progress = reload->progress;
        HandTarget const normal = left;
        Vec3<Length> point{};
        if (reload->kind == ReloadKind::k_pistol_magazine) {
            point = detail::pistolMagazineCenter(reload_held, progress)
                        .value_or(triggerGripPoint(reload_held, weapon::WeaponType::k_pistol));
        } else {
            point = detail::shotgunBreechPoint(
                reload_held, detail::shotgunBreakShare(progress) * detail::shotgunBreakMaxRad());
        }
        Vec3<Length> const wrist = detail::clampedToReach(
            ready_left.shoulder, point - reload_held.forward * to_palm, reach);
        bool const shotgun = reload->kind == ReloadKind::k_shotgun_break;
        HandTarget const on =
            detail::handFromWrist(suit, wrist, reload_held.forward,
                                  shotgun ? reload_held.up : -reload_held.up, HandGrip::k_fist);
        if (left_hold == HandHold::k_ready) {
            left_hint = detail::readyElbowHint(ready_left, left_hint);
            ready_elbow_share = progress < k_reload_hand_in ? 1.0 - (progress / k_reload_hand_in)
                                : progress >= k_reload_hand_out
                                    ? (progress - k_reload_hand_out) / (1.0 - k_reload_hand_out)
                                    : 0.0;
        }
        left_hold = HandHold::k_reload;
        if (progress < k_reload_hand_in) {
            left = blend(normal, on, progress / k_reload_hand_in);
        } else if (progress < k_reload_hand_out) {
            left = on;
        } else {
            left = blend(on, normal, (progress - k_reload_hand_out) / (1.0 - k_reload_hand_out));
        }
        if (shotgun) {
            left.grip = HandGrip::k_fist;
        }
    }
    HumanArmPoses arms =
        detail::solvedHoldArms(state, torso, targets, left_hint, ready_elbow_share);
    if (bucklerUp(state)) {
        arms.left = detail::solvedArmPose(
            state, ready_left,
            detail::handFromWrist(
                suit, ready_left.shoulder + aim.frame * (reach * k_laser_reach_fraction), aim.frame,
                detail::levelUp(aim.frame, chest.right), HandGrip::k_fist),
            -chest.right - chest.up, HandHold::k_buckler, chest.right);
        return arms;
    }
    std::optional<double> const swing = meleeSwingProgress(state);
    std::optional<double> const stow = meleeStowProgress(state);
    bool const swinging = swing.has_value() && *swing < 1.0;
    bool const stowing = stow.has_value() && *stow < 1.0;
    if (!swinging && !stowing) return arms;
    HumanArmPose const hold = arms.left;
    HandAxes const grab_axes = meleeGrabHandAxes(suit, forearmBone(torso, hold, BodySide::k_left));
    HandTarget const grab{.palm = hold.wrist + grab_axes.forward * to_palm,
                          .forward = grab_axes.forward,
                          .up = grab_axes.up,
                          .grip = HandGrip::k_fist};
    HandTarget const hold_hand{.palm = palmCenter(suit, hold),
                               .forward = hold.hand_forward,
                               .up = hold.hand_up,
                               .grip = hold.grip};
    auto const on_hold_joints = [&](HandTarget const& hand, HandGrip grip, double open_share) {
        HumanArmPose arm = hold;
        arm.hand_forward = hand.forward;
        arm.hand_up = hand.up;
        arm.hold = HandHold::k_melee;
        arm.grip = grip;
        arm.open_share = open_share;
        return arm;
    };
    auto const solved_toward = [&](HandTarget const& target) {
        return detail::solvedArmPose(state, ready_left, target, -chest.right - chest.up,
                                     HandHold::k_melee, chest.right);
    };
    auto const arc_target = [&](double arc_progress) {
        return fist_along(meleeHandPoint(state, arc_progress, motion),
                          detail::meleeHandDirection(state, arc_progress));
    };
    if (swinging && *swing < k_melee_grab_end) {
        double const g = *swing / k_melee_grab_end;
        HandTarget const turned = detail::slerpedHand(
            hold_hand, grab, armReadyEase(std::min(1.0, g / k_sidearm_reach_end)), chest.right);
        arms.left = on_hold_joints(turned, g < k_sidearm_reach_end ? hold.grip : HandGrip::k_fist,
                                   sidearmDrawOpenShare(g));
    } else if (swinging) {
        arms.left = solved_toward(arc_target(meleeArcProgress(*swing)));
    } else if (*stow < k_melee_stow_return_end) {
        arms.left = solved_toward(detail::blendedHand(
            arc_target(1.0), grab, armReadyEase(*stow / k_melee_stow_return_end), chest.right));
    } else if (*stow < k_melee_stow_slide_end) {
        arms.left = on_hold_joints(grab, HandGrip::k_fist, meleeStowOpenShare(*stow));
    } else {
        HandTarget const back = detail::slerpedHand(
            grab, hold_hand,
            armReadyEase((*stow - k_melee_stow_slide_end) / (1.0 - k_melee_stow_slide_end)),
            chest.right);
        arms.left = on_hold_joints(back, hold.grip, meleeStowOpenShare(*stow));
    }
    return arms;
}

/// \brief Half extents (right, up, forward) of the wrist laser stud on the back of the left hand:
///   20 mm wide, 10 mm high, 30 mm long.
inline constexpr Vec3<Length> k_wrist_laser_half_extents{10.0 * mm, 5.0 * mm, 15.0 * mm};

/// \brief The laser stud on the back of `state`'s left hand, built into the suit and drawn for
///   every agent.
/// \pre as `humanArmPoses`.
/// \detail With `L = humanArmPoses(state, aim, now, motion).left`,
///   `P = palmCenter(state.spawn.suit_type, L)`, `f = L.hand_forward`, `u = L.hand_up`, `(a, b, c)
///   = suitHand(suit).palm_half`, `t` the hand's digit half thickness (every digit's) and `h =
///   k_wrist_laser_half_extents`: `forward = f`, `up = u`, `right = cross(f, u)` (so `up ==
///   cross(right, forward)`, orthonormal within 1e-9); half extents `h` (right, up, forward);
///   centre `P + u * (c + h.y) + f * (b + t - h.z)`. So its bottom face centre is `P + u * c + f *
///   (b + t - h.z)`, on the palm's top face (the back of the hand: the bottom face lies in the
///   plane `u = c` about `P`), and its front face centre is `P + u * (c + h.y) + f * (b + t)`, in
///   the plane `b + t` ahead of the palm centre, the closed hand's foremost plane. Clearance
///   promise: while the left arm is the pointed laser arm (hold `k_laser` at its final target:
///   `slotSwitchProgress(state, now) == 1`, `meleeSwingProgress(state)` not a value `< 1` and
///   `meleeStowProgress(state)` not a value `< 1`) and `aim.target` is at least 0.5 m from
///   `eyePoint(state)`, the segment from `wristLaserPoint` to `aim.target` enters no box of the
///   left hand (`humanHandPoses`), for every suit, every carrier and every pitch in [-45, 45]
///   degrees. Why: the pointed hand is `k_fist` with `f = aim.frame`, so every hand box lies at or
///   below `u = c` and at or behind `f = b + t` about `P`; the beam starts `h.y` above `u = c` on
///   that front plane, and a target ahead of it (positive `f` component of the beam) never comes
///   back behind the plane, while a close target behind it lies above the hand (the eye sits above
///   the left shoulder the arm points from, so the beam's `u` stays above `c`). No promise in the
///   transient states (a switch in progress, a melee swing or put-back), for a closer target, or
///   with the laser not shown. Heading covariance: rotating `aim.frame` (and with it the heading)
///   about the world vertical by an angle, all else equal, rotates the box (centre and axes) about
///   the vertical line through `state.live.body.position` by the same angle (except in the melee
///   arc and the put-back's first half, when the left hand follows the latched
///   `state.live.melee.swing_yaw`); translating `state.live.body.position` translates it. `motion`:
///   the body's motion; body-attached points and directions follow `torsoSkeletonPose(state,
///   aim.frame, motion)` (chest, or pelvis for the hip keys), world-referenced ones do not. With
///   the zero motion the result is the unmoved pose; every reach and clearance statement above is
///   for the zero motion. The box follows the left hand of `humanArmPoses` with `motion`. Pure.
/// \todo ISSUE 26-09-30-00 Fix wrist laser and turret beam glow, lag and nits
/// \todo ISSUE 26-09-30-09 Wrist laser box mount, clearance and nits
[[nodiscard]] inline WeaponBoxPose wristLaserBox(PlayerState const& state, WeaponAim const& aim,
                                                 TickPoint now, BodyMotion const& motion = {},
                                                 AgentPresentation const& presentation = {}) {
    HumanArmPose const left = humanArmPoses(state, aim, now, motion, presentation).left;
    HandGeometry const& hand = suitHand(state.spawn.suit_type);
    Vec3<double> const forward = left.hand_forward;
    Vec3<double> const up = left.hand_up;
    Vec3<Length> const h = k_wrist_laser_half_extents;
    Length const palm_top = MilliMeterF64{hand.palm_half.up};
    Length const front = MilliMeterF64{hand.palm_half.forward +
                                       hand.digits[toUnderlying(Digit::k_index)].half_thickness};
    return WeaponBoxPose{.center = palmCenter(state.spawn.suit_type, left) + up * (palm_top + h.y) +
                                   forward * (front - h.z),
                         .forward = forward,
                         .right = cross(forward, up),
                         .up = up,
                         .half_extents = h};
}

/// \brief Where the laser beam leaves: the front face centre of `wristLaserBox(state, aim, now,
///   motion)`, `center + forward * half_extents.z`, i.e. `P + u * (c + h.y) + f * (b + t)` in
///   `wristLaserBox`'s symbols. While the left arm is the pointed laser arm (not mid-switch, not
///   mid-swing, no put-back running) and `aim.target` is at least 0.5 m from `eyePoint(state)`, the
///   segment from here to `aim.target` enters no box of the left hand for every suit, carrier and
///   pitch in [-45, 45] degrees; the transient states make no promise (see `wristLaserBox`).
///   Heading covariant like `wristLaserBox` (rotates about the vertical through
///   `state.live.body.position` with the heading). Pure.
/// \pre as `humanArmPoses`.
/// \detail `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion.
[[nodiscard]] inline Vec3<Length> wristLaserPoint(PlayerState const& state, WeaponAim const& aim,
                                                  TickPoint now, BodyMotion const& motion = {},
                                                  AgentPresentation const& presentation = {}) {
    WeaponBoxPose const box = wristLaserBox(state, aim, now, motion, presentation);
    return box.center + box.forward * box.half_extents.z;
}

}  // namespace unbound
