/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <numbers>
#include <optional>

#include "src/unbound/animation/body_motion.hpp"
#include "src/unbound/animation/skeleton_frame.hpp"
#include "unbound/common/suit/suit_type.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/state/agent.hpp"
#include "unbound/state/rules.hpp"

// How a flying suit's legs swing into its jet plume: the steered jet direction the thruster pre-aim
// shares, the swing it calls for in the leaned body's frame, and the foot step and foot angles that
// pose it. Presentation only; no simulation code reads it.
namespace unbound {

/// \brief The largest leg swing from the root's down axis, radians (55 degrees).
inline constexpr double k_leg_swing_max = 55.0 * std::numbers::pi / 180.0;
/// \brief The largest sideways part of a leg swing, radians (35 degrees): the swing's angle `a` and
///   its rightward share `t_r` keep `|t_r| sin(a) <= sin(k_leg_swing_side_max)`.
inline constexpr double k_leg_swing_side_max = 35.0 * std::numbers::pi / 180.0;
/// \brief Near a surface the legs still swing when the steered direction's unit z is at least this.
inline constexpr double k_leg_swing_lift_away_min_z = 0.5;

/// \brief What the leg swing reads beyond the agent's state: the steered jet direction (world,
///   unnormalized; zero for none) and whether a surface is near (`landingApproach`).
struct LegSwingInput {
    Vec3<double> steer{};
    bool near_surface = false;
};

/// \brief A leg swing in the root frame: the unit direction the feet move toward, as components
///   along the root's `right` and `forward` (`toward_right^2 + toward_forward^2 == 1`, or both 0
///   with `angle == 0`), and the angle of both legs from the root's down axis, radians, in
///   `[0, k_leg_swing_max]`.
struct LegSwing {
    double toward_right = 0.0;
    double toward_forward = 0.0;
    double angle = 0.0;
};

/// \brief The jet direction `state`'s held keys steer under `constraint`, the vector the thruster
///   pre-aim points against: `(w.x, w.y, held.jet_held ? A.z : 0)` with `held =
///   state.live.look.held`, `A = steerAxes(held)`, `w = steerWalkDirection(constraint,
///   steerViewForward(state.live.look.view_yaw), A.x, A.f)` (kinematics/steer.hpp). Not
///   normalized; zero with no move key and (jet not held or `thrust_z == 0`). Reads only `held`
///   and `view_yaw`, so it is the same whether or not the jet burns. Pure.
[[nodiscard]] Vec3<double> steeredJetDirection(PlayerState const& state,
                                               MovementConstraint const& constraint);

/// \brief The swing `input` calls for on a body whose root axes are `root`, or empty.
/// \pre `root.right`, `root.forward`, `root.up` orthonormal; `input.steer` finite.
/// \detail With `d = input.steer`: empty when `d.x^2 + d.y^2 <= 1e-9` (no horizontal steering:
///   none, hover, pure up or pure down), when `d.z < 0` (a down-jet), and when `input.near_surface`
///   and `d.z / |d| < k_leg_swing_lift_away_min_z` (a flat jet near a surface). Otherwise, with
///   `e = -d / |d|`, `e_r = dot(e, root.right)`, `e_f = dot(e, root.forward)`, `e_u = dot(e,
///   root.up)`, `s = hypot(e_r, e_f)`: for `s <= 1e-9` the zero swing `{0, 0, 0}`; else
///   `toward = (e_r, e_f) / s`, `a0 = min(atan2(s, -e_u), k_leg_swing_max)`, and `angle = a0`
///   unless `|toward_right| sin(a0) > sin(k_leg_swing_side_max)`, when `angle =
///   asin(sin(k_leg_swing_side_max) / |toward_right|)`. Consequences: when neither limit binds, the
///   unit leg direction `(sin(angle) toward_right, sin(angle) toward_forward, -cos(angle))` in root
///   axes is `e` (1e-9); a level root (`root` = heading right, heading forward, world up) and a
///   straight up-jet forward or back give 45 degrees exactly opposite to the move; any sideways jet
///   (up or flat, left or right) gives `k_leg_swing_side_max`; a flat jet forward or back gives
///   `k_leg_swing_max`; a diagonal never exceeds either limit. Scaling `d` by a positive factor
///   changes nothing. Only `root`'s axes are read. Pure.
[[nodiscard]] std::optional<LegSwing> legSwingOf(LegSwingInput const& input, BoneFrame const& root);

/// \brief The foot step that swings a leg of `suit` by `swing`: the displacement of the right
///   leg's rest ankle when the whole leg turns rigidly about the rest hip toward `swing`'s
///   direction by its angle, with the foot pitch that turns the foot with it. Used on both feet.
/// \pre `suit` valid; `swing` as `LegSwing` documents.
/// \detail With `v` the rest vector hip to ankle of the right leg (`suitSkeleton(suit).joint`,
///   components right, forward, up; plumb `(0, 0, -restLegLength(suit))` on every shipped suit) and
///   `R` the rotation by `swing.angle` about `(toward_forward, -toward_right, 0)`: `right`,
///   `forward` are `(R v - v)`'s, `lift = max(0, (R v - v).up)`, `pitch = atan2(-toward_forward
///   sin(angle), cos(angle))`. So `angle == 0` gives the zero step; for the plumb rest leg the
///   step is `restLegLength * (sin(angle) toward_right, sin(angle) toward_forward, 1 -
///   cos(angle))`, its length `2 restLegLength sin(angle / 2)`, and `lift >= 0`. Pure.
[[nodiscard]] FootStep legSwingStep(suit::SuitType suit, LegSwing const& swing);

/// \brief The foot roll that turns a swung foot with its leg: `asin(-toward_right sin(angle))`.
/// \detail With `legSwingStep`'s pitch `p` and this roll `q`, the foot axes `torsoSkeletonPose`
///   builds (root axes pitched by `p` about `right`, then rolled by `q` about the pitched
///   `forward`) have `up` equal to minus the leg direction `(sin(angle) toward_right, sin(angle)
///   toward_forward, -cos(angle))` (1e-9): the sole faces down the leg. 0 for `angle == 0`. Pure.
[[nodiscard]] double legSwingFootRoll(LegSwing const& swing);

}  // namespace unbound
