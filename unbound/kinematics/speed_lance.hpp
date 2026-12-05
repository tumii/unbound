/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>

#include "unbound/common/angle.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/kinematics/suit.hpp"
#include "unbound/kinematics/volume.hpp"
#include "unbound/kinematics/weapon_pose.hpp"
#include "unbound/modelling/frame_offset.hpp"
#include "unbound/modelling/weapon/speed_lance.hpp"
#include "unbound/state/agent.hpp"

// Where an agent's speed lance is, whether it reaches a target, and how fast the two close along
// it. The lance is rigid in the view frame, so the sim's hit test and the drawn lance share one
// definition.
namespace unbound {

/// \brief Where an agent's speed lance is: its butt, its tip and the unit direction butt -> tip.
struct SpeedLanceAxis {
    Vec3<Length> butt;
    Vec3<Length> tip;
    Vec3<double> direction;
};

/// \brief `state`'s speed lance for its committed look. With `e = eyePoint(state)`,
///   `f = aimDirFromViewAngles(state)`, the heading `h = (cos y, sin y, 0)` with `y =
///   yawFromQuantum(state.live.look.view_yaw)` and `(f, R, U) = detail::aimBasis(f, h)` (the
///   heading-aware basis, so near and at straight up or down `R` stays the body's right and the
///   tuck point stays under the left arm at every yaw):
///   `tip = e + f * k_speed_lance_tip_distance`; the tuck point
///   `k = e + R * o.right + U * o.up + f * o.forward` with `o = speedLanceTuckOffset(suit)`;
///   `direction = normalize(tip - k)`; `butt = tip - direction * k_speed_lance_length`.
/// \pre `state.spawn.suit_type` valid.
/// \detail Reads only `spawn.suit_type`, `live.body.position` and `live.look.view_yaw/view_pitch`
///   (whether the lance is deployed is the caller's business). `|tip - e| =
///   k_speed_lance_tip_distance` and `tip - e` is parallel to `f`, at every yaw and every pitch
///   within the pitch quantum's clamp of +-pi/2 (`common/angle.hpp`). Near vertical
///   `R` follows the heading continuously, so the tuck point (and the hit zone) does not jump
///   to a world-fixed side as the pitch approaches +-pi/2. `|tip - butt| = k_speed_lance_length`.
///   `direction` is unit, points from the tuck point toward the tip, and lies within 20 degrees of
///   `f` for every suit. Translating `live.body.position` translates all three points; turning
///   `view_yaw` turns them about the vertical through the feet. On a steep downward look the shaft
///   passes through the wielder's own left leg; the lance stays rigid to the view at every pitch,
///   since it is the hit zone. Pure.
[[nodiscard]] inline SpeedLanceAxis speedLanceAxis(PlayerState const& state) {
    Vec3<Length> const eye = eyePoint(state);
    Vec3<double> const forward = aimDirFromViewAngles(state);
    double const yaw = yawFromQuantum(state.live.look.view_yaw);
    detail::AimBasis const basis =
        detail::aimBasis(forward, Vec3<double>{std::cos(yaw), std::sin(yaw), 0.0});
    FrameOffsetMm const offset = speedLanceTuckOffset(state.spawn.suit_type);
    Vec3<Length> const tip = eye + forward * MilliMeterF64{k_speed_lance_tip_distance};
    Vec3<Length> const tuck = eye + basis.right * MilliMeterF64{offset.right} +
                              basis.up * MilliMeterF64{offset.up} +
                              basis.forward * MilliMeterF64{offset.forward};
    Vec3<double> const direction = normalized(tip - tuck);
    Vec3<Length> const butt = tip - direction * MilliMeterF64{k_speed_lance_length};
    return SpeedLanceAxis{butt, tip, direction};
}

namespace detail {

/// \brief The squared least distance between the segments `p1 -> q1` and `p2 -> q2` (plain
///   double millimetres), clamped at both ends of both segments; parallel and degenerate
///   (point-like) segments included.
[[nodiscard]] inline double segmentSegmentDistanceSquared(Vec3<double> const& p1,
                                                          Vec3<double> const& q1,
                                                          Vec3<double> const& p2,
                                                          Vec3<double> const& q2) {
    constexpr double k_epsilon = 1e-12;
    Vec3<double> const d1 = q1 - p1;
    Vec3<double> const d2 = q2 - p2;
    Vec3<double> const r = p1 - p2;
    double const a = dot(d1, d1);
    double const e = dot(d2, d2);
    double const f = dot(d2, r);
    double s = 0.0;
    double t = 0.0;
    if (a <= k_epsilon) {
        t = e <= k_epsilon ? 0.0 : std::clamp(f / e, 0.0, 1.0);
    } else {
        double const c = dot(d1, r);
        if (e <= k_epsilon) {
            s = std::clamp(-c / a, 0.0, 1.0);
        } else {
            double const b = dot(d1, d2);
            double const denom = a * e - b * b;
            s = denom > k_epsilon * a * e ? std::clamp((b * f - c * e) / denom, 0.0, 1.0) : 0.0;
            t = (b * s + f) / e;
            if (t < 0.0) {
                t = 0.0;
                s = std::clamp(-c / a, 0.0, 1.0);
            } else if (t > 1.0) {
                t = 1.0;
                s = std::clamp((b - c) / a, 0.0, 1.0);
            }
        }
    }
    Vec3<double> const gap = (p1 + d1 * s) - (p2 + d2 * t);
    return dot(gap, gap);
}

}  // namespace detail

/// \brief Whether `axis` (the segment butt -> tip, no thickness) reaches `target`'s capsule: the
///   least distance between that segment and the capsule's vertical core segment (from `target`'s
///   feet + its radius up to the feet + radius + `segmentLengthMm()`, `suitCapsule(target's suit)`)
///   is at most the capsule's radius.
/// \pre `target.spawn.suit_type` valid; `axis.butt != axis.tip`.
/// \detail Compared in double millimetres; a target within rounding of the bound may fall either
///   side (deterministic for one build). The least distance is the exact segment-segment
///   minimum, clamped at both ends of both segments (e.g. the closest-point method in Ericson,
///   Real-Time Collision Detection, 5.1.9), including parallel segments. So: a capsule the tip
///   is inside -> true; a capsule only the lance's backward extension beyond the butt, or its
///   forward extension beyond the tip, would cross -> false; a capsule beside the shaft at
///   exactly its radius -> true. Pure.
[[nodiscard]] inline bool speedLanceTouches(SpeedLanceAxis const& axis, PlayerState const& target) {
    auto const to_mm = [](Vec3<Length> const& v) {
        return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                            v.z.numerical_value_in(mm)};
    };
    Capsule const capsule = suitCapsule(target.spawn.suit_type);
    double const radius = capsule.radius_mm.numerical_value_in(mm);
    double const segment = capsule.segment_length_mm.numerical_value_in(mm);
    Vec3<double> const feet{
        static_cast<double>(target.live.body.position.x.numerical_value_in(mm)),
        static_cast<double>(target.live.body.position.y.numerical_value_in(mm)),
        static_cast<double>(target.live.body.position.z.numerical_value_in(mm))};
    Vec3<double> const core_bottom{feet.x, feet.y, feet.z + radius};
    Vec3<double> const core_top{feet.x, feet.y, feet.z + radius + segment};
    double const distance_squared = detail::segmentSegmentDistanceSquared(
        to_mm(axis.butt), to_mm(axis.tip), core_bottom, core_top);
    return distance_squared <= radius * radius;
}

/// \brief The closing speed of a speed lance hit: `max(0, dot(wielder_velocity -
///   target_velocity, direction))`, in m/s.
/// \pre `direction` is a unit vector.
/// \detail 0 for bodies moving apart along the lance, at relative rest, or passing each other
///   perpendicular to it. The wielder's own speed along the lance for a target at rest. Swapping
///   the two velocities and negating `direction` gives the same value. Pure.
[[nodiscard]] inline Speed speedLanceClosingSpeed(Vec3<ExactSpeed> const& wielder_velocity,
                                                  Vec3<ExactSpeed> const& target_velocity,
                                                  Vec3<double> const& direction) {
    auto const relative = [&](ExactSpeed wielder, ExactSpeed target) {
        return static_cast<double>(wielder.numerical_value_in(mm / s) -
                                   target.numerical_value_in(mm / s)) /
               1000.0;
    };
    double const along = relative(wielder_velocity.x, target_velocity.x) * direction.x +
                         relative(wielder_velocity.y, target_velocity.y) * direction.y +
                         relative(wielder_velocity.z, target_velocity.z) * direction.z;
    return std::max(0.0, along) * m / s;
}

}  // namespace unbound
