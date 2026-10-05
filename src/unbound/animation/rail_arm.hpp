#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <optional>

#include "src/unbound/animation/arm_chain.hpp"
#include "src/unbound/animation/arm_rig.hpp"
#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"
#include "src/unbound/physics/state.hpp"
#include "src/unbound/physics/weapon_pose.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/suit/rail_claw.hpp"
#include "unbound/modelling/suit/suit_geometry.hpp"
#include "unbound/modelling/weapon/weapon_geometry.hpp"
#include "unbound/modelling/weapon/weapon_part.hpp"

// The rail every robot-carried gun rides and the two-segment weapon arm that clamps it
// (PLAN-weapon-arm-rails): the arm slot's gun and the grapple launcher on the utility root (side
// +1), any gun on the heavy's large arm (side -1). The claws slide along the rail to a comfortably
// reachable point, the arm eases out near full stretch instead of snapping straight, and the elbow
// bends toward a body-fixed direction that stays clear of the root-to-claws line, so the elbow does
// not flip mid-draw. Presentation only; no simulation code reads it. Pure, header-only.
namespace unbound {

/// \brief How far the bend hint of `railArmPose` turns from straight down the chest (`-Q.up`)
///   toward the arm's own side, degrees (PLAN-weapon-arm-rails, Design 6, re-run 2026-10-04 with
///   the developer's body-fixed hint). Of 0, 15, 30, 45, 60 none keeps every gun-clearance,
///   no-snap and body-clearance promise of the callers; the failing (case, criterion) pairs over
///   the 42 probe cases are 48, 42, 41, 41 and 37. 30 is chosen over 60, although 60 has four
///   failing pairs fewer, because at 60 the hint comes within 10 degrees of the root-to-claws line
///   (heavy impaler S, a 28-degree step) while at 30 it keeps at least 39.8 degrees from it on
///   every sampled pose; the measured failures at 30 are listed on `armPose` and `carrierArmPoses`.
inline constexpr double k_rail_arm_outward_deg = 30.0;

/// \brief The share of the weapon arm's full reach (`l1 + l2`) over which `railArmPose` eases the
///   arm out instead of snapping it straight: the claws are held exactly on the rail up to `(1 -
///   k_rail_arm_soft_reach_band) * (l1 + l2)` from the root and come off it by at most `band * (l1
///   + l2) / e` (7.4 mm for the 200/200 arm) while the claw anchor is within full reach.
///   Engineering (PLAN-weapon-arm-rails, developer 2026-10-04: a soft reach near full stretch).
inline constexpr double k_rail_arm_soft_reach_band = 0.05;

namespace detail {

/// \brief The claw set every weapon arm ends in on a rail: `railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section)`.
[[nodiscard]] constexpr RailClawGeometry railArmClaw() {
    return railClaw(k_utility_arm_segment_radius, k_weapon_rail_half_section);
}

}  // namespace detail

/// \brief How far the claws may slide from the rail's centre: `h.z - c.saddle_half.forward` with
///   `h = weaponFrameVec(rail.half_extents)` and `c = railClaw(k_utility_arm_segment_radius,
///   k_weapon_rail_half_section)` (mm as `weaponFrameVec` converts): the largest `|g|` at which
///   the claws' saddle stays on the rail. Pure.
/// \pre `rail.half_extents.forward >= c.saddle_half.forward` (static_asserted for every rail
///   `weaponRail` returns on a robot carrier, `detail::everyRailHoldsTheClaws`).
[[nodiscard]] inline Length railSlideLimit(WeaponPart const& rail) {
    return MilliMeterF64{rail.half_extents.forward - detail::railArmClaw().saddle_half.forward};
}

/// \brief The claw hub centre on the gun posed as `box`, whose rail is `rail`, at slide `g`:
///   `box.center + box.right * o.x + box.forward * (o.z + clamp(g, -L, L)) + box.up * (o.y - h.y
///   + c.hub_offset.up)` with `o = weaponFrameVec(rail.offset)`, `h =
///   weaponFrameVec(rail.half_extents)` (x right, y up, z forward), `L = railSlideLimit(rail)`, `c`
///   as `railSlideLimit`. So the anchor lies on a line parallel to `box.forward`, under the rail's
///   bottom-face centre line by `-c.hub_offset.up` (the hub sphere's top touches the rail); it is
///   affine in `g` on `[-L, L]` and constant beyond; it moves rigidly with `box`. Reads only
///   `box`'s centre and axes, never `box.half_extents`. For a `k_large` weapon other than the
///   impalers L and ex-tip impalers L (whose rail is their folded limb since
///   PLAN-weapon-arm-rails), `railClawAnchor(box, *weaponRail(type, k_large), g)` is the point the
///   former `(box, type, g)` form returned. Pure.
/// \pre `box`'s axes unit and orthogonal; `rail` a `weaponRail` result.
[[nodiscard]] inline Vec3<Length> railClawAnchor(WeaponBoxPose const& box, WeaponPart const& rail,
                                                 Length g) {
    Vec3<Length> const o = weaponFrameVec(rail.offset);
    Vec3<Length> const h = weaponFrameVec(rail.half_extents);
    Length const limit = railSlideLimit(rail);
    Length const below = o.y - h.y + MilliMeterF64{detail::railArmClaw().hub_offset.up};
    return box.center + box.right * o.x + box.forward * (o.z + std::clamp(g, -limit, limit)) +
           box.up * below;
}

/// \brief The slide at which the claws hold a hanging gun: `-railSlideLimit(rail)` for `side` +1
///   (the rail's rear end: the arm-slot gun and the grapple launcher hang muzzle down, rear end
///   up, `hangingWeaponPose`), `+railSlideLimit(rail)` for `side` -1 (the front end: the large gun
///   hangs muzzle up). Pure.
/// \pre `side` is +1 or -1; as `railSlideLimit`.
[[nodiscard]] inline Length railRestSlide(WeaponPart const& rail, double side) {
    Length const limit = railSlideLimit(rail);
    return side > 0.0 ? -limit : limit;
}

/// \brief The slide at which the claws settle on the drawn gun `held`: `clamp(dot(K - C,
///   held.forward), -L, L)` with `C = held.center + held.forward * o.z` (the rail's centre along
///   the gun, `o = weaponFrameVec(rail.offset)`), `L = railSlideLimit(rail)` and `K` the effector
///   `armForward(weaponArmRoot(state, aim_frame, side), Q, armKeyframeDirections(k_weapon_fire,
///   suit, side), detail::weaponArmSegmentLengths(suit), 2)[2]`, `Q` the chest bone of
///   `restSkeletonPose(state, aim_frame)`: the rail point nearest the drawn keyframe's effector of
///   the upright body. A point on the gun, so it takes no body motion. Reads only `held`'s centre
///   and `forward`. Pure.
/// \pre as `weaponArmRoot`; `held.forward` unit; as `railSlideLimit`.
[[nodiscard]] inline Length railDrawnSlide(PlayerState const& state, Vec3<double> const& aim_frame,
                                           double side, WeaponBoxPose const& held,
                                           WeaponPart const& rail) {
    SkeletonPose const rest = restSkeletonPose(state, aim_frame);
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    std::array<Vec3<Length>, 4> const joints = armForward(
        detail::weaponArmRootOn(state, rest, side), rest.bones[toUnderlying(Bone::k_chest)],
        armKeyframeDirections(ArmKeyframe::k_weapon_fire, state.suit_type, side), lengths, 2);
    Vec3<Length> const rail_center = held.center + held.forward * weaponFrameVec(rail.offset).z;
    Length const limit = railSlideLimit(rail);
    return std::clamp(dot(joints[2] - rail_center, held.forward), -limit, limit);
}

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

/// \brief The two-segment weapon arm on `side` clamping the rail of the gun posed as `box`,
///   preferring the slide `preferred`: `railArmSolve(R, l1, l2, h, box, rail, preferred)` with `R =
///   weaponArmRoot(state, aim_frame, side, motion)`, `(l1, l2) =
///   detail::weaponArmSegmentLengths(suit)` and the bend hint `h = -Q.up * cos(beta) + Q.right *
///   (side * sin(beta))`, `beta = k_rail_arm_outward_deg` in radians, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim_frame, motion)`: body-fixed, down the chest tilted toward the
///   arm's own side (right for +1, left for -1), so it does not roll with the gun.
/// \pre as `weaponArmRoot` (`side` +1, or -1 on a suit with a large carrier; `aim_frame` unit;
///   every field of `motion` finite); `box`'s axes unit and orthogonal; `rail` a `weaponRail`
///   result. `preferred` may be any finite length.
/// \detail Every statement of `railArmSolve` holds with these arguments. Consequences: the result
///   is continuous in `box`, `preferred`, `aim_frame` and `motion` wherever `h` is not parallel to
///   the root-to-target chord; on every pose sampled for the promises of `armPose` and
///   `carrierArmPoses` the angle between `h` and the chord is at least 39.8 degrees (measured
///   2026-10-04). `motion`: the root and `Q` follow `torsoSkeletonPose(state, aim_frame, motion)`;
///   `box` and `preferred` are the caller's and are not moved by it. Pure, deterministic.
[[nodiscard]] inline RailArmPose railArmPose(PlayerState const& state,
                                             Vec3<double> const& aim_frame, double side,
                                             WeaponBoxPose const& box, WeaponPart const& rail,
                                             Length preferred, BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    double const outward = detail::armRadians(k_rail_arm_outward_deg);
    Vec3<double> const hint =
        chest.up * -std::cos(outward) + chest.right * (side * std::sin(outward));
    return railArmSolve(detail::weaponArmRootOn(state, torso, side), lengths[0], lengths[1], hint,
                        box, rail, preferred);
}

}  // namespace unbound
