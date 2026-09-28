#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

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

/// \brief Spherical interpolation from unit `a` (t = 0) to unit `b` (t = 1), `t` clamped to
///   [0, 1]; the result is unit.
/// \pre `a`, `b`, `antiparallel_axis` unit.
/// \detail `t <= 0` returns `a` and `t >= 1` returns `b` exactly; `a == b` returns `a`. Otherwise
///   the result lies on the great circle from `a` to `b` at the angle `t * acos(dot(a, b))` from
///   `a`. Nearly parallel ends (the angle's sine below 1e-9) fall back to the normalized linear
///   blend. Antiparallel ends (`dot(a, b) < -1 + 1e-9`) rotate `a` by `t * pi` about
///   `antiparallel_axis` (right-hand rule), so the midpoint is orthogonal to `a` and to the axis.
///   Pure.
[[nodiscard]] Vec3<double> slerpUnit(Vec3<double> const& a, Vec3<double> const& b, double t,
                                     Vec3<double> const& antiparallel_axis);

/// \brief Most segments `solveChain` handles.
inline constexpr std::size_t k_chain_max_segments = 5;

/// \brief `solveChain`'s pass cap (one pass is a backward and a forward FABRIK sweep). Sized by a
///   throwaway probe (2026-09-28, 800 000 random chains of 1..5 segments with random hints): 64
///   passes left the effector up to 54 mm off targets inside the documented class, 1024 passes
///   with the two-bone finish left none; a converged solve stops after a few passes.
inline constexpr int k_chain_max_iterations = 1024;

/// \brief A chain of `segment_count` segments: `joint[0]` the base .. `joint[segment_count]` the
///   effector; later entries zero.
struct ChainPosture {
    std::array<Vec3<Length>, k_chain_max_segments + 1> joint{};
    std::uint8_t segment_count = 0;
};

/// \brief Unconstrained FABRIK: the chain from `base` with `lengths` reaching for `target`,
///   seeded by `hint`.
/// \pre `1 <= lengths.size() <= k_chain_max_segments`; every length > 0; `hint.size() ==
///   lengths.size() + 1`; `hint[0] == base`.
/// \detail `segment_count = lengths.size()`. `joint[0] == base` exactly and `|joint[i+1] -
///   joint[i]| == lengths[i]` (relative 1e-9) always. With `d = |target - base|` and `S =
///   sum(lengths)`:
///   - `d >= S`: the chain is straight toward `target` (`joint[i+1] = joint[i] + unit(target -
///     base) * lengths[i]`), so at `d == S` the effector is on `target`.
///   - `d` below 1e-6 mm: `hint` re-lengthened: each segment keeps the direction from `hint[i]` to
///     `hint[i+1]` (a degenerate hint segment, shorter than 1e-9 mm, takes the previous segment's
///     direction, the first one world up).
///   - Otherwise FABRIK from the re-lengthened hint: at most `k_chain_max_iterations` passes, each
///     a backward sweep from `target` and a forward sweep from `base`, stopping once the effector
///     is within `k_arm_chain_target_tolerance_mm` of `target`. If it is still farther than that
///     and the chain has at least two segments, the last two are re-solved with `solveTwoBone`
///     from `joint[count - 2]` (bending toward the solved `joint[count - 1]`) whenever `target`
///     lies within their reach shell from there, which puts the effector on `target`. The
///     effector ends within the tolerance for every `d` in `[r + 0.25 S, 0.9 S]` with `r = max(0,
///     2 max(lengths) - S)` (the inner radius of the reachable shell), whatever the hint; closer
///     targets usually converge too but are not guaranteed. A single segment reaches only `d ==
///     S`.
///   Deterministic, pure: two calls with the same arguments give identical bits.
[[nodiscard]] ChainPosture solveChain(Vec3<Length> const& base, Vec3<Length> const& target,
                                      std::span<Length const> lengths,
                                      std::span<Vec3<Length> const> hint);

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
