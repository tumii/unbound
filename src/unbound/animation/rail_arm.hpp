#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"
#include "unbound/state/agent.hpp"

// The two-segment weapon arm that clamps the rail of every robot-carried gun:
// the arm slot's gun and the grapple launcher on
// the utility root (side +1), any gun on the heavy's large arm (side -1). The drawn claws hold the
// gun by its grip (the hold table's), the arm eases out near full stretch instead of snapping
// straight, and the elbow bends toward the hold's pole. The rail anchor and the hang are
// arm_rig.hpp's. Presentation only; no simulation code reads it. Pure, header-only.
namespace unbound {

/// \brief The share of the weapon arm's full reach (`l1 + l2`) over which `railArmPose` eases the
///   arm out instead of snapping it straight: the claws are held exactly on the rail up to `(1 -
///   k_rail_arm_soft_reach_band) * (l1 + l2)` from the root and come off it by at most `band * (l1
///   + l2) / e` (7.4 mm for the 200/200 arm) while the claw anchor is within full reach.
///   Engineering (a soft reach near full stretch).
inline constexpr double k_rail_arm_soft_reach_band = 0.05;

/// \brief A weapon arm on a rail: the posed chain (`segment_count` 2), the slide its claws sit at,
///   and whether the effector is on the claw anchor (`reached`: the anchor lies within the
///   comfortable reach, `railArmSolve`; otherwise the effector sits short of it on the line from
///   the root).
struct RailArmPose {
    ChainPosture chain;
    Length slide{};
    bool reached = false;
};

/// \brief A closed interval `[low, high]` of slides on a rail.
struct RailReach {
    Length low;
    Length high;
};

/// \brief The comfortable reach interval of slides on `rail` of the gun posed as `box` from `root`:
///   `{g in [-L, L] : |railClawAnchor(box, rail, g) - root| <= comfort}` as `{low, high}`, `L =
///   railSlideLimit(rail)`; `nullopt` when empty. Pure.
/// \pre `comfort > 0`; `box`'s axes unit and orthogonal; `rail` a `weaponRail` result.
/// \detail Closed form: `a(g) = railClawAnchor(box, rail, g)` is affine in `g` on `[-L, L]` along
///   `box.forward`, so with `v = a(0) - root`, `s = dot(v, box.forward)` and the discriminant `D =
///   s^2 - (|v|^2 - comfort^2)`: empty when `D < 0`; else `low = max(-s - sqrt(D), -L)`, `high =
///   min(-s + sqrt(D), L)`, empty when `low > high`. A tangent line gives a single point (`low ==
///   high`).
[[nodiscard]] inline std::optional<RailReach> railReachInterval(Vec3<Length> const& root,
                                                                Length comfort,
                                                                WeaponBoxPose const& box,
                                                                WeaponPart const& rail) {
    double const limit_mm = railSlideLimit(rail).numerical_value_in(mm);
    double const comfort_mm = comfort.numerical_value_in(mm);
    Vec3<Length> const from_root = railClawAnchor(box, rail, 0.0 * mm) - root;
    double const along_mm = dot(from_root, box.forward).numerical_value_in(mm);
    double const distance_mm = magnitude(from_root).numerical_value_in(mm);
    double const discriminant =
        (along_mm * along_mm) - ((distance_mm * distance_mm) - (comfort_mm * comfort_mm));
    if (discriminant < 0.0) return std::nullopt;
    double const half_width_mm = std::sqrt(discriminant);
    double const low_mm = std::max(-along_mm - half_width_mm, -limit_mm);
    double const high_mm = std::min(-along_mm + half_width_mm, limit_mm);
    if (low_mm > high_mm) return std::nullopt;
    return RailReach{.low = Length{low_mm * mm}, .high = Length{high_mm * mm}};
}

/// \brief The two-segment weapon arm from `root` with segments `l1`, `l2` and elbow hint `hint`,
///   clamping the rail `rail` of the gun posed as `box` at the preferred slide `preferred`.
/// \pre `l1, l2 > 0`; `hint` unit; `box`'s axes unit and orthogonal; `rail` a `weaponRail` result.
///   `preferred` may be any finite length.
/// \detail With `r = l1 + l2`, the comfortable reach `c = (1 - k_rail_arm_soft_reach_band) * r`,
///   `L = railSlideLimit(rail)`, `a(g) = railClawAnchor(box, rail, g)` and `I =
///   railReachInterval(root, c, box, rail)`:
///   - `I` engaged: `slide = clamp(preferred, I.low, I.high)` (`preferred` itself whenever it lies
///     in `I`), `reached` true, the target `T = a(slide)`, and `chain.joint[2]` is on it within
///     1e-6 mm.
///   - `I` empty: `slide = clamp(dot(root - a(0), box.forward), -L, L)` (the `g` in `[-L, L]`
///     minimising `|a(g) - root|`), `reached` false, and with `d = |a(slide) - root|` (`> c`) the
///     target `T = root + unit(a(slide) - root) * s(d)`, `s(d) = c + (r - c) * (1 - exp(-(d - c) /
///     (r - c)))`: on the line from the root to the anchor, short of it by `d - s(d)`, which is at
///     most `(r - c) / e` while `d <= r` (the soft band) and grows with `d` beyond full reach; the
///     arm is never quite straight (`s(d) < r`).
///   - The joints are `solveTwoBone(root, T, l1, l2, hint)`, so the elbow lies on `hint`'s side of
///     the chord (`dot(joint[1] - root, n) >= 0`, `n` the part of `hint` orthogonal to `T - root`).
///   - `chain.segment_count == 2`, `chain.joint[0] == root`, both segments exactly `l1`, `l2`
///     (relative 1e-9); entries past `joint[2]` zero.
///   Continuous in `box`, `preferred`, `root` and `hint` wherever `hint` is not parallel to `T -
///   root` (the slide, the soft target and the hint are all continuous; the soft target meets
///   `a(slide)` where `d == c`). Pure, deterministic: two calls with the same arguments give
///   identical bits.
/// \todo ISSUE 26-10-04-00 Rail arm: gun path, no-snap, test nits
[[nodiscard]] inline RailArmPose railArmSolve(Vec3<Length> const& root, Length l1, Length l2,
                                              Vec3<double> const& hint, WeaponBoxPose const& box,
                                              WeaponPart const& rail, Length preferred) {
    double const limit_mm = railSlideLimit(rail).numerical_value_in(mm);
    double const reach_mm = (l1 + l2).numerical_value_in(mm);
    double const comfort_mm = reach_mm * (1.0 - k_rail_arm_soft_reach_band);
    std::optional<RailReach> const interval = railReachInterval(root, comfort_mm * mm, box, rail);
    RailArmPose result;
    if (interval.has_value()) {
        result.slide = std::clamp(preferred, interval->low, interval->high);
        result.reached = true;
    } else {
        double const along_mm =
            dot(railClawAnchor(box, rail, 0.0 * mm) - root, box.forward).numerical_value_in(mm);
        result.slide = std::clamp(-along_mm, -limit_mm, limit_mm) * mm;
    }
    Vec3<Length> const anchor = railClawAnchor(box, rail, result.slide);
    Vec3<Length> target = anchor;
    if (!result.reached) {
        double const span_mm = reach_mm - comfort_mm;
        double const gap_mm = magnitude(anchor - root).numerical_value_in(mm);
        double const eased_mm =
            comfort_mm + (span_mm * (1.0 - std::exp(-(gap_mm - comfort_mm) / span_mm)));
        target = root + normalized(anchor - root) * (eased_mm * mm);
    }
    TwoBonePosture const solved = solveTwoBone(root, target, l1, l2, hint);
    result.chain.segment_count = 2;
    result.chain.joint[0] = solved.root;
    result.chain.joint[1] = solved.joint;
    result.chain.joint[2] = solved.effector;
    return result;
}

/// \brief The drawn slide on `rail` of the gun posed as `box` for an arm rooted at `root` with
///   comfortable reach `comfort`: with `I = railReachInterval(root, comfort, box, rail)`, the
///   midpoint `(I.low + I.high) / 2` when `I` is engaged; else `clamp(dot(root -
///   railClawAnchor(box, rail, 0), box.forward), -L, L)` (`L = railSlideLimit(rail)`, the slide
///   nearest the root). Continuous in `box` and `root` wherever `I` stays engaged (it keeps the arm
///   off full stretch). Pure.
/// \pre as `railReachInterval`.
[[nodiscard]] inline Length railReachSlide(Vec3<Length> const& root, Length comfort,
                                           WeaponBoxPose const& box, WeaponPart const& rail) {
    std::optional<RailReach> const interval = railReachInterval(root, comfort, box, rail);
    if (interval.has_value()) return (interval->low + interval->high) * 0.5;
    Length const limit = railSlideLimit(rail);
    return std::clamp(dot(root - railClawAnchor(box, rail, 0.0 * mm), box.forward), -limit, limit);
}

/// \brief The suit's drawn elbow hint for `side`: `boneDirection(chest, (side * sin(polar) *
///   sin(azimuth), sin(polar) * cos(azimuth), cos(polar)))` with the angles of `hint` in degrees:
///   polar 0 is `chest.up`, (90, 0) `chest.forward`, (90, 90) the arm's own side (`chest.right *
///   side`). Unit. Pure.
/// \pre `chest` orthonormal; `side` +1 or -1.
[[nodiscard]] inline Vec3<double> railArmFireHint(BoneFrame const& chest, ArmFireHint hint,
                                                  double side) {
    double const polar =
        detail::armRadians(static_cast<double>(hint.polar.numerical_value_in(deg)));
    double const azimuth =
        detail::armRadians(static_cast<double>(hint.azimuth.numerical_value_in(deg)));
    return boneDirection(chest, Vec3<double>{side * std::sin(polar) * std::sin(azimuth),
                                             std::sin(polar) * std::cos(azimuth), std::cos(polar)});
}

/// \brief The hold class whose curve the weapon arm on `side` holds its gun by: `k_arm` for side
///   +1 (the utility arm), `k_large` for side -1 (the heavy's large arm). Pure.
[[nodiscard]] constexpr HoldClass railArmHoldClass(double side) {
    return side > 0.0 ? HoldClass::k_arm : HoldClass::k_large;
}

/// \brief The elbow hint of the weapon arm on `side` rooted at `root` for the aim frame
///   `aim_frame`: `poleBendHint(root, holdElbowPole(state, aim_frame, railArmHoldClass(side)),
///   chest.right * side)`: the elbow bends toward the hold's pole (`chest` the chest bone of the
///   posed torso, the fallback when the pole sits on the root). Pure.
/// \pre `aim_frame` unit; `side` +1, or -1 on a suit with a large carrier.
[[nodiscard]] inline Vec3<double> railArmHoldHint(PlayerState const& state,
                                                  Vec3<double> const& aim_frame, double side,
                                                  Vec3<Length> const& root,
                                                  BoneFrame const& chest) {
    return poleBendHint(root, holdElbowPole(state, aim_frame, railArmHoldClass(side)),
                        chest.right * side);
}

/// \brief The two-segment weapon arm on `side` holding the gun posed as `box` by its grip (the
///   claws at slide `railGripSlide(rail)`, where `weaponGripPoint` of the rail lies):
///   `railArmSolve(R, l, l, h, box, rail, railGripSlide(rail))` with `R = weaponArmRoot(state,
///   aim_frame, side, motion)`, `(l, l) = detail::weaponArmSegmentLengths(suit)` and `h =
///   railArmHoldHint(state, aim_frame, side, R, Q)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim_frame, motion)`.
/// \pre as `weaponArmRoot` (`side` +1, or -1 on a suit with a large carrier; `aim_frame` unit;
///   every field of `motion` finite); `box`'s axes unit and orthogonal; `rail` a `weaponRail`
///   result.
/// \detail Every statement of `railArmSolve` holds with these arguments: with the grip within the
///   comfortable reach of `R` the claws are on it exactly (`railClawAnchor(box, rail,
///   railGripSlide(rail))`), else
///   they sit on the comfortable interval's end nearest it or, with no comfortable interval, the
///   arm reaches toward it softly. Continuous in `box`, `aim_frame` and `motion` wherever `h` is
///   not parallel to the root-to-target chord. `motion`: the root and `Q` follow
///   `torsoSkeletonPose(state, aim_frame, motion)`; `box` is the caller's and is not moved by it.
///   Pure, deterministic.
/// \todo ISSUE 26-09-28-16 Heavy impaler holds
[[nodiscard]] inline RailArmPose railArmPose(PlayerState const& state,
                                             Vec3<double> const& aim_frame, double side,
                                             WeaponBoxPose const& box, WeaponPart const& rail,
                                             BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.spawn.suit_type);
    Vec3<Length> const root = detail::weaponArmRootOn(state, torso, side);
    return railArmSolve(root, lengths[0], lengths[1],
                        railArmHoldHint(state, aim_frame, side, root, chest), box, rail,
                        MilliMeterF64{railGripSlide(rail)});
}

}  // namespace unbound
