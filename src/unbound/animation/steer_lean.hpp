/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// ISSUE 26-12-17-06 Ski key lean reads as a stiff tilt; the inside knee bend is not visible

#include <algorithm>
#include <cmath>
#include <numbers>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/enum.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/modelling/suit/skeleton.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/agent_presentation.hpp"

// What the held move keys add to a suit's lean: the key lean in flight and on skis, and the drop
// that bends the inside knee of a ski lean. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief The key lean in flight, radians (10 degrees). Developer's choice.
inline constexpr double k_air_steer_lean = 10.0 * std::numbers::pi / 180.0;

/// \brief The ski key lean toward the held direction, radians (10 degrees). The promise J sweep
///   (body_motion_drive.hpp) is checked at it.
inline constexpr double k_ski_steer_lean = 10.0 * std::numbers::pi / 180.0;

/// \brief The largest backward ski key lean, radians (4 degrees). Promise J holds at it.
inline constexpr double k_ski_steer_lean_back = 4.0 * std::numbers::pi / 180.0;

/// \brief A unit horizontal steer direction in a heading basis: `forward` along the heading,
///   `right` along its right; both 0 for no steer.
struct SteerShare {
    double forward = 0.0;
    double right = 0.0;
    constexpr bool operator==(SteerShare const&) const = default;
};

/// \brief A lean: `pitch` positive forward, `roll` positive right, radians.
struct SteerLean {
    double pitch = 0.0;
    double roll = 0.0;
    constexpr bool operator==(SteerLean const&) const = default;
};

/// \brief The direction of `steer`'s horizontal part in the basis `(forward, right)`.
/// \pre `forward` and `right` unit, horizontal (z 0) and orthogonal; `steer` finite.
/// \detail With `d = (steer.x, steer.y, 0)`: `SteerShare{}` when `d.x^2 + d.y^2 <= 1e-9`;
///   otherwise `{dot(d, forward) / |d|, dot(d, right) / |d|}`, of unit length (1e-12).
///   `steer.z` has no effect; scaling `steer` by a positive factor changes nothing; `steer`
///   along `forward` gives `{1, 0}`, along `right` `{0, 1}`, along `-forward` `{-1, 0}`. Pure.
[[nodiscard]] inline SteerShare steerShareOf(Vec3<double> const& steer, Vec3<double> const& forward,
                                             Vec3<double> const& right) {
    double const squared = steer.x * steer.x + steer.y * steer.y;
    if (squared <= 1e-9) return SteerShare{};
    double const length = std::sqrt(squared);
    Vec3<double> const d{steer.x, steer.y, 0.0};
    return SteerShare{.forward = dot(d, forward) / length, .right = dot(d, right) / length};
}

/// \brief The ski key lean for `share`: `{max(k_ski_steer_lean * share.forward,
///   -k_ski_steer_lean_back), k_ski_steer_lean * share.right}`.
/// \pre `share` is `SteerShare{}` or of unit length.
/// \detail Zero share gives the zero lean; forward `{1, 0}` gives pitch `k_ski_steer_lean`;
///   right `{0, 1}` roll `k_ski_steer_lean`, left roll `-k_ski_steer_lean`; back `{-1, 0}` pitch
///   `-k_ski_steer_lean_back`; a back diagonal keeps its full roll share and clamps only the pitch.
///   Length never above `k_ski_steer_lean`; pitch never below `-k_ski_steer_lean_back`. Pure.
[[nodiscard]] inline SteerLean skiSteerLean(SteerShare share) {
    return SteerLean{.pitch = std::max(k_ski_steer_lean * share.forward, -k_ski_steer_lean_back),
                     .roll = k_ski_steer_lean * share.right};
}

/// \brief The flight lean: `velocity_lean` plus `k_air_steer_lean` toward `share`, capped in
///   length at `cap`.
/// \pre `cap > 0`; inputs finite; `share` as `skiSteerLean`.
/// \detail `s = {velocity_lean.pitch + k_air_steer_lean * share.forward, velocity_lean.roll +
///   k_air_steer_lean * share.right}`; when `hypot(s.pitch, s.roll) > cap` both are multiplied
///   by `cap / hypot(...)`, else `s` is returned unchanged (bit for bit). So the result's length
///   is at most `cap` (1e-12), its direction is that of `s`, a zero share returns `velocity_lean`
///   itself when its length is at most `cap`, and a share opposite a velocity lean of length
///   `k_air_steer_lean` or more shortens it by `k_air_steer_lean`. Pure.
[[nodiscard]] inline SteerLean flightLean(SteerLean velocity_lean, SteerShare share, double cap) {
    SteerLean s{.pitch = velocity_lean.pitch + k_air_steer_lean * share.forward,
                .roll = velocity_lean.roll + k_air_steer_lean * share.right};
    double const length = std::hypot(s.pitch, s.roll);
    if (length > cap) {
        double const scale = cap / length;
        s.pitch *= scale;
        s.roll *= scale;
    }
    return s;
}

/// \brief Whether `state` takes the ski key lean: `!body.ski_locked &&
///   (presentation.ski_preparing || (body.skiing && (body.grounded ||
///   presentation.structure_supported)))`. Speed and keys play no part. Pure.
[[nodiscard]] inline bool skiLeans(PlayerState const& state,
                                   AgentPresentation const& presentation) {
    auto const& body = state.live.body;
    return !body.ski_locked &&
           (presentation.ski_preparing ||
            (body.skiing && (body.grounded || presentation.structure_supported)));
}

/// \brief The drop of a ski lean: the smallest drop, not below `crouch_drop`, at which neither
///   leg's hip-to-ankle distance exceeds its unleaned crouch length.
/// \pre as `torsoSkeletonPose` (body_motion.hpp); `0 <= crouch_drop <
///   restLegLength(state.spawn.suit_type)`.
/// \detail Exactly `crouch_drop` when `motion.root_pitch == 0 && motion.root_roll == 0` (nothing
///   else is evaluated). Otherwise, per leg: `r` = the distance from the thigh's to the foot's
///   origin in `torsoSkeletonPose(state, aim_dir, BodyMotion{.drop = crouch_drop})` (the
///   crouched leg); with the leaned thigh origin `h0` and the ankle `target` as
///   `levelStanceDrop` builds them for `motion` (root lean only, level share `feet_level` when a
///   lean is set, `motion`'s step of that side and `foot_lift`), `u` the root's up, `c = target -
///   h0`: `d = max(0, -(c.u) - sqrt((c.u)^2 - |c|^2 + r^2))`, or 0 when the term under the root is
///   negative. Result `max(crouch_drop, d_left, d_right)`. Consequences, for `motion` with
///   `feet_level == 1`, zero steps and `drop` set to the result: each leg whose `d` binds has its
///   hip-to-ankle distance equal to its crouched `r` (1e-6 mm), the other leg's is at most its
///   `r`; under a pure right roll the left (outside) leg binds, so its knee keeps the crouch bend
///   and the right (inside) knee bends further; continuous in the lean; at least
///   `crouch_drop`. Does not read `drop`, `torso_pitch`, `head_pitch` or the foot angles. Pure.
[[nodiscard]] inline Length skiLeanDrop(PlayerState const& state, Vec3<double> const& aim_dir,
                                        BodyMotion const& motion, Length crouch_drop) {
    if (motion.root_pitch == 0.0 && motion.root_roll == 0.0) return crouch_drop;
    BodyMotion crouch;
    crouch.drop = crouch_drop;
    SkeletonPose const crouched = torsoSkeletonPose(state, aim_dir, crouch);
    BodyMotion lean_only;
    lean_only.root_pitch = motion.root_pitch;
    lean_only.root_roll = motion.root_roll;
    SkeletonPose const leaned = torsoSkeletonPose(state, aim_dir, lean_only);
    SkeletonPose const rest = restSkeletonPose(state, aim_dir);
    BoneFrame const& flat = rest.bones[toUnderlying(Bone::k_pelvis)];
    BoneFrame const root =
        detail::rolledFrame(detail::pitchedFrame(flat, motion.root_pitch), motion.root_roll);
    double const level_share = motion.feet_level;
    auto const leg_drop_mm = [&](Bone thigh, Bone foot, FootStep const& step) {
        double const r = magnitude(crouched.bones[toUnderlying(foot)].origin -
                                   crouched.bones[toUnderlying(thigh)].origin)
                             .numerical_value_in(mm);
        Vec3<Length> const hip = leaned.bones[toUnderlying(thigh)].origin;
        Vec3<Length> const ankle = leaned.bones[toUnderlying(foot)].origin;
        Vec3<Length> const target =
            detail::legAnkleTarget(ankle, rest.bones[toUnderlying(foot)].origin.z, root, flat, step,
                                   motion.foot_lift, level_share);
        Vec3<Length> const to_target = target - hip;
        Vec3<double> const c{to_target.x.numerical_value_in(mm), to_target.y.numerical_value_in(mm),
                             to_target.z.numerical_value_in(mm)};
        double const along = dot(c, root.up);
        double const discriminant = along * along - dot(c, c) + r * r;
        if (discriminant < 0.0) return 0.0;
        return std::max(0.0, -along - std::sqrt(discriminant));
    };
    double const drop_mm =
        std::max(leg_drop_mm(Bone::k_left_thigh, Bone::k_left_foot, motion.left_foot),
                 leg_drop_mm(Bone::k_right_thigh, Bone::k_right_foot, motion.right_foot));
    return std::max(crouch_drop, Length{drop_mm * mm});
}

}  // namespace unbound
