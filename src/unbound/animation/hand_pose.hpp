#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>

#include "src/unbound/animation/human_arm_pose.hpp"
#include "src/unbound/animation/skeleton_pose.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/suit/hand.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"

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

/// \brief The curl of one digit's two segments, in radians: `proximal` about the knuckle,
///   `distal` about the joint between the segments, relative to the proximal segment.
struct DigitCurl {
    double proximal;
    double distal;
};

/// \brief The curl of `digit`'s two segments in `grip`, in radians, each in [0, pi/2].
/// \pre `digit != Digit::k_count`.
/// \detail `k_open`: 0 and 0 for every digit. `k_fist`: pi/2 and pi/2 for every digit.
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
        case HandGrip::k_trigger:
            break;
    }
    if (digit == Digit::k_index) {
        return DigitCurl{.proximal = std::numbers::pi / 4.0, .distal = std::numbers::pi / 4.0};
    }
    return DigitCurl{.proximal = closed, .distal = closed};
}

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

/// \brief The seven boxes of the hand on `side` of a `suit`, placed on the hand bone `hand` (its
///   `origin` the wrist joint, its axes the hand's) and closed as `grip`.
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
///   <= t` of `P`.
///   The boxes move rigidly with `hand`: transforming `hand` by a rotation and a translation
///   transforms every box's centre and axes alike. The left hand on a frame is the mirror image of
///   the right hand on that frame through the plane of `hand.forward` and `hand.up` through `P`
///   (each box's centre mirrored, its half extents equal). Pure.
[[nodiscard]] inline HandPose handPose(suit::SuitType suit, BodySide side, BoneFrame const& hand,
                                       HandGrip grip) {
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
                           digitCurl(grip, Digit::k_thumb));
    pose.parts[toUnderlying(HandPart::k_thumb_proximal)] = thumb_boxes[0];
    pose.parts[toUnderlying(HandPart::k_thumb_distal)] = thumb_boxes[1];
    for (auto const& [digit, first] : {std::pair{Digit::k_index, HandPart::k_index_proximal},
                                       std::pair{Digit::k_mitt, HandPart::k_mitt_proximal}}) {
        DigitGeometry const& finger = g.digits[toUnderlying(digit)];
        std::array<WeaponBoxPose, 2> const boxes =
            detail::digitBoxes(knuckle_of(finger), hand.forward, toward_palm, hand.right, finger,
                               digitCurl(grip, digit));
        pose.parts[toUnderlying(first)] = boxes[0];
        pose.parts[toUnderlying(first) + 1] = boxes[1];
    }
    return pose;
}

/// \brief Both hands of `state` for `aim` at `now`: `handPose(state.suit_type, side,
///   posedSkeleton(state, aim, now).bones[that side's hand bone], humanArmPoses(state, aim,
///   now).<side>.grip)`.
/// \pre as `humanArmPoses`.
/// \detail The hand bone is built from `humanArmPoses(state, aim, now)` directly, exactly as
///   `posedSkeleton` builds it (origin the arm's wrist, axes `cross(hand_forward, hand_up)`,
///   `hand_forward`, `hand_up`), so the result equals the formula above bit for bit. Pure.
[[nodiscard]] inline HumanHandPoses humanHandPoses(PlayerState const& state, WeaponAim const& aim,
                                                   TickPoint now) {
    HumanArmPoses const arms = humanArmPoses(state, aim, now);
    auto const bone = [](HumanArmPose const& arm) {
        return BoneFrame{.origin = arm.wrist,
                         .right = cross(arm.hand_forward, arm.hand_up),
                         .forward = arm.hand_forward,
                         .up = arm.hand_up};
    };
    return HumanHandPoses{
        .left = handPose(state.suit_type, BodySide::k_left, bone(arms.left), arms.left.grip),
        .right = handPose(state.suit_type, BodySide::k_right, bone(arms.right), arms.right.grip)};
}

}  // namespace unbound
