/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// A suit's human hands in world space: the palm box and the two boxes of each digit group
// (//unbound/modelling:suit `suitHand`), placed on the hand bone of the posed skeleton and closed
// by the arm's grip. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief The boxes of one hand, in this order.
enum class HandPart : std::uint8_t {
    k_palm,
    k_thumb_proximal,
    k_thumb_distal,
    k_index_proximal,
    k_index_distal,
    k_mitt_proximal,
    k_mitt_distal,
    k_count
};

/// \brief Number of boxes per hand: `HandPart::k_count` (7).
inline constexpr std::size_t k_hand_part_count = static_cast<std::size_t>(HandPart::k_count);

/// \brief One posed hand: `parts[p]` for `HandPart p`, world space, in the `WeaponBoxPose`
///   convention (`half_extents` x = right, y = up, z = forward; axes unit, orthogonal, `up ==
///   cross(right, forward)`).
struct HandPose {
    std::array<WeaponBoxPose, k_hand_part_count> parts{};
};

/// \brief Both hands.
struct HumanHandPoses {
    HandPose left;
    HandPose right;
};

namespace detail {

/// \brief The two boxes of one digit hinged at `knuckle`: with `e` the digit's straight direction,
///   `n` the direction it curls toward and `curl`, `d1 = e cos x + n sin x` and `d2 = e cos(x + y)
///   + n sin(x + y)` (`(x, y) = curl`); the proximal box has centre `knuckle + d1 * l1/2`,
///   `forward = d1`, `right = across`, `up = cross(right, forward)`, half extents `(w, t, l1/2)`;
///   the distal box has centre `knuckle + d1 * l1 + d2 * l2/2`, `forward = d2`, the same `right`,
///   half extents `(w, t, l2/2)`.
/// \pre `e`, `n`, `across` unit and mutually orthogonal.
[[nodiscard]] inline std::array<WeaponBoxPose, 2> digitBoxes(
    Vec3<Length> const& knuckle, Vec3<double> const& e, Vec3<double> const& n,
    Vec3<double> const& across, DigitGeometry const& digit, DigitCurl curl) {
    Vec3<double> const d1 = e * std::cos(curl.proximal) + n * std::sin(curl.proximal);
    double const bent = curl.proximal + curl.distal;
    Vec3<double> const d2 = e * std::cos(bent) + n * std::sin(bent);
    Length const l1 = MilliMeterF64{digit.proximal_length};
    Length const l2 = MilliMeterF64{digit.distal_length};
    Length const w = MilliMeterF64{digit.half_width};
    Length const t = MilliMeterF64{digit.half_thickness};
    return {{
        WeaponBoxPose{.center = knuckle + d1 * (l1 * 0.5),
                      .forward = d1,
                      .right = across,
                      .up = cross(across, d1),
                      .half_extents = Vec3<Length>{w, t, l1 * 0.5}},
        WeaponBoxPose{.center = knuckle + d1 * l1 + d2 * (l2 * 0.5),
                      .forward = d2,
                      .right = across,
                      .up = cross(across, d2),
                      .half_extents = Vec3<Length>{w, t, l2 * 0.5}},
    }};
}

}  // namespace detail

/// \brief The curl of `digit` for `grip` opened by `open_share` (`s`, clamped to [0, 1]): per
///   angle `(1 - s) * digitCurl(grip, digit) + s * digitCurl(k_open, digit)`; exactly
///   `digitCurl(grip, digit)` when `s == 0` (returned unchanged, without arithmetic), exactly
///   `digitCurl(k_open, digit)` when `s == 1`. Pure.
/// \pre `digit != Digit::k_count`.
[[nodiscard]] constexpr DigitCurl blendedDigitCurl(HandGrip grip, double open_share, Digit digit) {
    double const s = std::clamp(open_share, 0.0, 1.0);
    DigitCurl const closed = digitCurl(grip, digit);
    if (s <= 0.0) return closed;
    DigitCurl const open = digitCurl(HandGrip::k_open, digit);
    if (s >= 1.0) return open;
    return DigitCurl{.proximal = ((1.0 - s) * closed.proximal) + (s * open.proximal),
                     .distal = ((1.0 - s) * closed.distal) + (s * open.distal)};
}

/// \brief The seven boxes of the hand on `side` of a `suit`, placed on the hand bone `hand` (its
///   `origin` the wrist joint, its axes the hand's) and closed as `grip`, opened by `open_share`
///   (every digit curled by `blendedDigitCurl(grip, open_share, digit)` in place of
///   `digitCurl(grip, digit)` below; so `open_share` 0, the default, gives exactly the `grip` hand
///   and 1 exactly the `k_open` hand).
/// \pre `suit` valid; `side` is `k_left` or `k_right`; `hand` orthonormal with `up ==
///   cross(right, forward)`.
/// \detail With `g = suitHand(suit)`, `(a, b, c) = g.palm_half`, `P = hand.origin + hand.forward
///   * g.wrist_to_palm`, `s = +1` right hand, `-1` left hand:
///   - palm: centre `P`, axes `hand`'s, half extents `(a, c, b)` (right, up, forward).
///   - a finger (`k_index`, `k_mitt`) with knuckle `k` (its `right` multiplied by `s`), lengths
///     `l1`, `l2`, half width `w`, half thickness `t` and curl `(x, y) = digitCurl(grip, digit)`:
///     `K = P + hand.right * k.right + hand.forward * k.forward + hand.up * k.up`; `e =
///     hand.forward`, `n = -hand.up`; `d1 = e cos x + n sin x`, `d2 = e cos(x + y) + n sin(x +
///     y)`. Proximal box: centre `K + d1 * l1/2`, `forward = d1`, `right = hand.right`, `up =
///     cross(right, forward)`, half extents `(w, t, l1/2)`. Distal box: centre `K + d1 * l1 + d2
///     * l2/2`, `forward = d2`, same `right`, half extents `(w, t, l2/2)`.
///   - the thumb: the same construction with `e = -hand.right * s` (pointing away from the palm on
///     the thumb side), `n = -hand.up` and `right = hand.forward`.
///   So every box is orthonormal with `up == cross(right, forward)`, and each digit's proximal
///   box's far end centre (`centre + forward * l1/2`) is its distal box's near end centre
///   (`centre - forward * l2/2`).
///   Consequences, for the closed grips `k_fist` and `k_trigger`, in the hand's own coordinates
///   about `P` (`right` multiplied by `s`): no corner of any part is above `up = c`; no corner is
///   beyond `right = -(g.grip_span)` on the thumb side or `right = a` on the other. For `k_fist`
///   also no corner is beyond `forward = b + t`. For `k_open` every digit lies flat: every finger
///   box has the hand's axes, every thumb box has `forward = -hand.right * s`, `right =
///   hand.forward` and `up = hand.up * s` (within 1e-12), and every digit box lies within `|up|
///   <= t` of `P`. For `k_cradle` the fingers lie as in `k_open` (the hand's axes, within `|up| <=
///   t`) and the thumb stands at a right angle toward the palm side: both thumb boxes have
///   `forward = -hand.up`, `right = hand.forward`, their centres at `right = -a` (`s`-scaled) and
///   `up` from `-l1/2` (proximal) to `-(l1 + l2/2)` (distal) about `P`.
///   The boxes move rigidly with `hand`: transforming `hand` by a rotation and a translation
///   transforms every box's centre and axes alike. The left hand on a frame is the mirror image of
///   the right hand on that frame through the plane of `hand.forward` and `hand.up` through `P`
///   (each box's centre mirrored, its half extents equal). Pure.
[[nodiscard]] inline HandPose handPose(suit::SuitType suit, BodySide side, BoneFrame const& hand,
                                       HandGrip grip, double open_share = 0.0) {
    HandGeometry const& g = suitHand(suit);
    double const s = side == BodySide::k_left ? -1.0 : 1.0;
    Vec3<Length> const palm = hand.origin + hand.forward * MilliMeterF64{g.wrist_to_palm};
    Vec3<double> const toward_palm = hand.up * -1.0;
    auto const knuckle_of = [&](DigitGeometry const& digit) {
        return palm + hand.right * (s * MilliMeterF64{digit.knuckle.right}) +
               hand.forward * MilliMeterF64{digit.knuckle.forward} +
               hand.up * MilliMeterF64{digit.knuckle.up};
    };
    HandPose pose;
    pose.parts[toUnderlying(HandPart::k_palm)] =
        WeaponBoxPose{.center = palm,
                      .forward = hand.forward,
                      .right = hand.right,
                      .up = hand.up,
                      .half_extents = Vec3<Length>{MilliMeterF64{g.palm_half.right},
                                                   MilliMeterF64{g.palm_half.up},
                                                   MilliMeterF64{g.palm_half.forward}}};
    DigitGeometry const& thumb = g.digits[toUnderlying(Digit::k_thumb)];
    std::array<WeaponBoxPose, 2> const thumb_boxes =
        detail::digitBoxes(knuckle_of(thumb), hand.right * -s, toward_palm, hand.forward, thumb,
                           blendedDigitCurl(grip, open_share, Digit::k_thumb));
    pose.parts[toUnderlying(HandPart::k_thumb_proximal)] = thumb_boxes[0];
    pose.parts[toUnderlying(HandPart::k_thumb_distal)] = thumb_boxes[1];
    for (auto const& [digit, first] : {std::pair{Digit::k_index, HandPart::k_index_proximal},
                                       std::pair{Digit::k_mitt, HandPart::k_mitt_proximal}}) {
        DigitGeometry const& finger = g.digits[toUnderlying(digit)];
        std::array<WeaponBoxPose, 2> const boxes =
            detail::digitBoxes(knuckle_of(finger), hand.forward, toward_palm, hand.right, finger,
                               blendedDigitCurl(grip, open_share, digit));
        pose.parts[toUnderlying(first)] = boxes[0];
        pose.parts[toUnderlying(first) + 1] = boxes[1];
    }
    return pose;
}

/// \brief Both hands of suit `suit` on already solved arms `arms`: with `arms ==
///   humanArmPoses(state, aim, now, motion, presentation)` and `suit == state.spawn.suit_type` it
///   equals `humanHandPoses(state, aim, now, motion, presentation)` bit for bit and solves no arm.
///   Pure.
/// \pre `suit` valid; each arm of `arms` has unit orthogonal hand axes.
[[nodiscard]] inline HumanHandPoses humanHandPoses(suit::SuitType suit, HumanArmPoses const& arms) {
    auto const bone = [](HumanArmPose const& arm) {
        return BoneFrame{.origin = arm.wrist,
                         .right = cross(arm.hand_forward, arm.hand_up),
                         .forward = arm.hand_forward,
                         .up = arm.hand_up};
    };
    return HumanHandPoses{.left = handPose(suit, BodySide::k_left, bone(arms.left), arms.left.grip,
                                           arms.left.open_share),
                          .right = handPose(suit, BodySide::k_right, bone(arms.right),
                                            arms.right.grip, arms.right.open_share)};
}

/// \brief Both hands of `state` for `aim` at `now`: `handPose(state.spawn.suit_type, side,
///   posedSkeleton(state, aim, now, motion).bones[that side's hand bone], humanArmPoses(state, aim,
///   now, motion).<side>.grip, humanArmPoses(state, aim, now, motion).<side>.open_share)`.
/// \pre as `humanArmPoses`.
/// \detail The hand bone is built from `humanArmPoses(state, aim, now, motion)` directly, exactly
///   as `posedSkeleton` builds it (origin the arm's wrist, axes `cross(hand_forward, hand_up)`,
///   `hand_forward`, `hand_up`), so the result equals the formula above bit for bit.
///   `motion`: the body's motion; body-attached points and directions follow
///   `torsoSkeletonPose(state, aim.frame, motion)` (chest, or pelvis for the hip keys),
///   world-referenced ones do not. With the zero motion the result is the unmoved pose;
///   every reach and clearance statement above is for the zero
///   motion. The hands follow the arms. Pure.
[[nodiscard]] inline HumanHandPoses humanHandPoses(PlayerState const& state, WeaponAim const& aim,
                                                   TickPoint now, BodyMotion const& motion = {},
                                                   AgentPresentation const& presentation = {}) {
    return humanHandPoses(state.spawn.suit_type,
                          humanArmPoses(state, aim, now, motion, presentation));
}

}  // namespace unbound
