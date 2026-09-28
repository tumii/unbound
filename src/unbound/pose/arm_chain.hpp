#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/core/units.hpp"
#include "src/unbound/core/vec3.hpp"

// A rigid three-segment chain -- a base joint, two hinge joints and an effector -- with
// joint-angle limits, a root cone and a joint-rate cap, solved by FABRIK (forward-and-backward
// reaching). Deps: core only, no state, no map, no render types, so any arm-shaped asset
// (pose/arm_pose.hpp's utility arm, later the smaller array arms) can reuse it. See
// docs/plans/PLAN-arm-kinematics.md's Design section ("Chain model").
namespace unbound {

/// \brief The rigid geometry and joint limits of a base + 2 hinge joints + effector chain.
/// \detail `rest_direction` is unit, the axis of the root cone; every angle is radians.
struct ArmChainSpec {
    std::array<Length, 3> segment_length;
    std::array<double, 2> bend_max_rad;
    double root_cone_half_angle_rad;
    Vec3<double> rest_direction;
    double max_rate_rad_s;
};

/// \brief Four points: base, joint_1, joint_2, effector, in whichever frame the caller uses
///   consistently with `spec.rest_direction`.
struct ArmPosture {
    std::array<Vec3<Length>, 4> joint;
};

/// \brief Which constraint a posture breaks, or `k_none`.
enum class ArmPostureViolation : std::uint8_t {
    k_none,
    k_segment_length,
    k_root_cone,
    k_bend_joint_1,
    k_bend_joint_2,
};

/// \brief Relative tolerance `postureViolation` allows a posture's own segment lengths
///   (`|joint[i+1] - joint[i]|`) to differ from `ArmChainSpec::segment_length[i]` before
///   reporting `k_segment_length`.
inline constexpr double k_arm_chain_length_tolerance = 1e-6;

/// \brief `solvePosture`'s iteration cap -- FABRIK converges in under 10 passes on a 3-link chain.
inline constexpr int k_arm_chain_max_iterations = 16;

/// \brief `solvePosture`'s own convergence radius: iteration stops once the effector is this
///   close to the target.
inline constexpr MilliMeterF64 k_arm_chain_target_tolerance_mm = 0.5 * mm;

/// \brief `posturePath`'s fixed sub-step duration (one sim tick).
inline constexpr double k_arm_chain_step_s = 0.01;

/// \brief The first violated constraint of `posture` against `spec`, checked in enum order
///   (`k_segment_length` with relative tolerance `k_arm_chain_length_tolerance`, then the root
///   cone, then joint_1's turn angle, then joint_2's). Pure.
/// \pre Every `spec.segment_length > 0` (the relative length-tolerance check divides by it).
[[nodiscard]] ArmPostureViolation postureViolation(ArmChainSpec const& spec,
                                                   ArmPosture const& posture);

/// \brief A viable posture with base `base` whose effector is at (or, if unreachable, as close
///   as the constraints allow to) `target`, iterated from `hint`.
/// \pre `hint.joint[0] == base`; every `spec.segment_length > 0`; `spec.rest_direction` unit.
/// \detail FABRIK from `hint`, at most `k_arm_chain_max_iterations` passes, constraint
///   projection after every backward pass, stops when the effector is within
///   `k_arm_chain_target_tolerance_mm` of `target`. Result always satisfies
///   `postureViolation == k_none`. For a target within reach and within the limits, the effector
///   lands within the tolerance. `hint` may violate the constraints; it only seeds the iteration.
///   Deterministic.
[[nodiscard]] ArmPosture solvePosture(ArmChainSpec const& spec, Vec3<Length> const& base,
                                      Vec3<Length> const& target, ArmPosture const& hint);

/// \brief `from` moved one step of `dt` toward `solvePosture(spec, from.joint[0], target, from)`
///   with no segment direction rotating more than `spec.max_rate_rad_s * dt`.
/// \pre `dt > 0`; `postureViolation(spec, from) == k_none`.
/// \detail Each segment direction slerps toward the solved direction by at most the rate cap;
///   points are rebuilt from the base along the limited directions; constraints projected once
///   more. Result satisfies `postureViolation == k_none`; with `dt` large enough to cover every
///   rotation it equals the solved posture. Pure.
[[nodiscard]] ArmPosture advancePosture(ArmChainSpec const& spec, ArmPosture const& from,
                                        Vec3<Length> const& target, SecondF64 dt);

/// \brief The posture `elapsed_s` seconds into a transition from `from` toward effector `target`:
///   `advancePosture` applied in fixed `k_arm_chain_step_s` sub-steps (last one the remainder).
/// \pre `elapsed_s >= 0`; `postureViolation(spec, from) == k_none`.
/// \detail `elapsed_s == 0` returns `from`. Monotone: the effector's distance to `target` never
///   increases with `elapsed_s`. Pure and stateless, so two callers with the same arguments get
///   bit-identical postures.
[[nodiscard]] ArmPosture posturePath(ArmChainSpec const& spec, ArmPosture const& from,
                                     Vec3<Length> const& target, double elapsed_s);

/// \brief A solved two-segment limb: `root` (shoulder), `joint` (elbow), `effector` (wrist).
struct TwoBonePosture {
    Vec3<Length> root;
    Vec3<Length> joint;
    Vec3<Length> effector;
};

/// \brief The two-segment limb from `root` with segment lengths `first` and `second` that puts
///   its effector on `target`, bending toward `bend_hint`.
/// \pre `first > 0`, `second > 0`; `bend_hint` non-zero.
/// \detail With `d = |target - root|`: `|joint - root| == first` and `|effector - joint| ==
///   second` (relative 1e-9) always. If `|first - second| <= d <= first + second`, `effector ==
///   target` (within 1e-6 mm). If `d > first + second`, the limb is straight toward `target`
///   (`effector = root + unit(target - root) * (first + second)`). If `d < |first - second|`,
///   the limb folds with `effector = root + unit(target - root) * |first - second|`. If `d` is
///   below 1e-6 mm, `unit(bend_hint)` stands in for the direction. The joint lies in the plane of
///   `target - root` and `bend_hint`, on `bend_hint`'s side: with `n` the part of `bend_hint`
///   orthogonal to `target - root`, `dot(joint - root, n) >= 0`. If `bend_hint` is parallel to
///   `target - root`, any unit vector orthogonal to it is used (deterministic: the cross product
///   with world +z, or with world +x if that is shorter than 1e-9). Pure, deterministic.
[[nodiscard]] TwoBonePosture solveTwoBone(Vec3<Length> const& root, Vec3<Length> const& target,
                                          Length first, Length second,
                                          Vec3<double> const& bend_hint);

}  // namespace unbound
