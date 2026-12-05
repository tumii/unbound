/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// The human arm's plain data: what a hand holds and how it is closed, one posed arm and both, and
// a hand target. No algorithm; the arms are posed in human_arm_pose.hpp.
namespace unbound {

/// \brief What a human arm does: `k_ready` the static ready pose of `suitBody` (or a left arm less
///   than halfway eased off a steady toward it, `settledHoldArms`); `k_grip` a hand
///   on the held weapon's grip (the right hand; the left hand while it holds an outgoing gun on
///   its way back to the left hip); `k_steady` left hand under the held weapon's left edge;
///   `k_laser` left arm stretched along the aim (the wrist laser); `k_melee` the left hand takes,
///   swings and puts back the melee weapon; `k_reload` left hand working a reload (the pistol's
///   magazine, the shotgun's breech); `k_lance` a hand on the held-out speed lance (both arms);
///   `k_buckler` the left fist holding the raised buckler's projector out along the aim;
///   `k_support` the left hand wrapped round the right hand on a side arm (two-handed pistol grip,
///   the side-arm counterpart of `k_steady`).
enum class HandHold : std::uint8_t {
    k_ready,
    k_grip,
    k_steady,
    k_laser,
    k_melee,
    k_reload,
    k_lance,
    k_buckler,
    k_support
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

namespace detail {

/// \brief Where a hand goes: its palm centre `palm`, its axes `forward` and `up` (unit,
///   orthogonal) and its `grip`.
struct HandTarget {
    Vec3<Length> palm;
    Vec3<double> forward;
    Vec3<double> up;
    HandGrip grip = HandGrip::k_relaxed;
};

}  // namespace detail

}  // namespace unbound
