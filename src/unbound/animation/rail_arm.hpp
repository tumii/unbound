#pragma once

#include <algorithm>
#include <array>
#include <cmath>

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
// +1), any gun on the heavy's large arm (side -1). The claws slide along the rail to a reachable
// point and the elbow bends toward the rail's side of the gun, so the arm neither cuts through the
// gun nor flips its elbow mid-draw. Presentation only; no simulation code reads it. Pure,
// header-only.
namespace unbound {

/// \brief How far the bend hint of `railArmPose` turns from straight under the gun (`-box.up`)
///   toward the arm's own side, degrees. Engineering (PLAN-weapon-arm-rails, Design 6): the
///   smallest of 0, 15, 30, 45, 60 for which the gun-clearance, no-snap and body-clearance
///   promises of `railArmPose`'s callers (`armPose`, `carrierArmPoses`) hold.
inline constexpr double k_rail_arm_outward_deg = 0.0;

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
///   `box`'s centre and axes, never `box.half_extents`. For a `k_large` weapon,
///   `railClawAnchor(box, *weaponRail(type, k_large), g)` is the point the former `(box, type, g)`
///   form returned. Pure.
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
///   and whether the effector is on the claw anchor.
struct RailArmPose {
    ChainPosture chain;
    Length slide{};
    bool reached = false;
};

/// \brief The two-segment weapon arm on `side` clamping the rail of the gun posed as `box`,
///   preferring the slide `preferred`.
/// \pre as `weaponArmRoot` (`side` +1, or -1 on a suit with a large carrier; `aim_frame` unit;
///   every field of `motion` finite); `box`'s axes unit and orthogonal; `rail` a `weaponRail`
///   result. `preferred` may be any finite length.
/// \detail With `R = weaponArmRoot(state, aim_frame, side, motion)`, `Q` the chest bone of
///   `torsoSkeletonPose(state, aim_frame, motion)`, `(l1, l2) =
///   detail::weaponArmSegmentLengths(suit)`, `L = railSlideLimit(rail)` and `a(g) =
///   railClawAnchor(box, rail, g)`:
///   - Reach interval `I = {g in [-L, L] : |a(g) - R| <= l1 + l2}`, one closed interval or empty
///     (`a` is affine on `[-L, L]` and the reach ball convex), computed in closed form (the line
///     through `a` meets the reach sphere, then the result is cut to `[-L, L]`).
///   - `I` non-empty: `slide = clamp(preferred, min I, max I)` (`preferred` itself whenever it
///     lies in `I`), `reached` true, and `chain.joint[2]` is on `a(slide)` within 1e-6 mm. At an
///     end of `I` inside `(-L, L)` the anchor is at full reach and the arm is straight.
///   - `I` empty: `slide` is the `g` in `[-L, L]` minimising `|a(g) - R|` (`clamp(dot(R - a(0),
///     box.forward), -L, L)`), `reached` false, and the chain is straight toward `a(slide)`
///     (`solveTwoBone` beyond reach).
///   - Bend: `h = -box.up * cos(beta) + Q.right * (side * sin(beta))`, `beta =
///     k_rail_arm_outward_deg` in radians. The joints are `solveTwoBone(R, a(slide), l1, l2, h)`,
///     so the elbow lies on `h`'s side of the chord (`dot(joint[1] - R, n) >= 0`, `n` the part of
///     `h` orthogonal to `a(slide) - R`): toward the rail's side of the gun, away from its top,
///     tilted outward by `beta` toward the arm's own side.
///   - `chain.segment_count == 2`, `chain.joint[0] == R`, both segments exactly `l1`, `l2`
///     (relative 1e-9); entries past `joint[2]` zero.
///   Consequences:
///   - The result is continuous in `box`, `preferred`, `aim_frame` and `motion` wherever `h` is not
///     parallel to `a(slide) - R`.
///   - With `beta == 0` and `R` strictly on the rail side of the plane through the rail's bottom
///     face (`dot(R - B, box.up) < 0`, `B = box.center + box.up * (o.y - h.y)` with `o`, `h` as
///     `railClawAnchor`), every point of both segments lies strictly on that side, so none lies
///     inside the gun's envelope `box` or its rail (both lie on or above that plane).
///   `motion`: the root and `Q` follow `torsoSkeletonPose(state, aim_frame, motion)`; `box` and
///   `preferred` are the caller's and are not moved by it. Pure, deterministic: two calls with the
///   same arguments give identical bits.
[[nodiscard]] inline RailArmPose railArmPose(PlayerState const& state,
                                             Vec3<double> const& aim_frame, double side,
                                             WeaponBoxPose const& box, WeaponPart const& rail,
                                             Length preferred, BodyMotion const& motion = {}) {
    SkeletonPose const torso = torsoSkeletonPose(state, aim_frame, motion);
    BoneFrame const& chest = torso.bones[toUnderlying(Bone::k_chest)];
    std::array<Length, 2> const lengths = detail::weaponArmSegmentLengths(state.suit_type);
    Vec3<Length> const root = detail::weaponArmRootOn(state, torso, side);
    Length const limit = railSlideLimit(rail);
    double const reach_mm = (lengths[0] + lengths[1]).numerical_value_in(mm);
    Vec3<Length> const from_root = railClawAnchor(box, rail, 0.0 * mm) - root;
    double const along_mm = dot(from_root, box.forward).numerical_value_in(mm);
    double const distance_mm = magnitude(from_root).numerical_value_in(mm);
    double const discriminant =
        (along_mm * along_mm) - ((distance_mm * distance_mm) - (reach_mm * reach_mm));
    double const limit_mm = limit.numerical_value_in(mm);
    RailArmPose result;
    bool interval = false;
    double low_mm = 0.0;
    double high_mm = 0.0;
    if (discriminant >= 0.0) {
        double const half_width_mm = std::sqrt(discriminant);
        low_mm = std::max(-along_mm - half_width_mm, -limit_mm);
        high_mm = std::min(-along_mm + half_width_mm, limit_mm);
        interval = low_mm <= high_mm;
    }
    if (interval) {
        result.slide = std::clamp(preferred, Length{low_mm * mm}, Length{high_mm * mm});
        result.reached = true;
    } else {
        result.slide = std::clamp(-along_mm, -limit_mm, limit_mm) * mm;
    }
    double const outward = detail::armRadians(k_rail_arm_outward_deg);
    Vec3<double> const hint =
        box.up * -std::cos(outward) + chest.right * (side * std::sin(outward));
    TwoBonePosture const solved =
        solveTwoBone(root, railClawAnchor(box, rail, result.slide), lengths[0], lengths[1], hint);
    result.chain.segment_count = 2;
    result.chain.joint[0] = solved.root;
    result.chain.joint[1] = solved.joint;
    result.chain.joint[2] = solved.effector;
    return result;
}

}  // namespace unbound
