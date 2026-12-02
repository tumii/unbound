/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// Chain kernels for the presentation arms: the unit-vector slerp the keyframe rig blends with,
// an unconstrained N-segment FABRIK solve and the analytic two-bone limb (the
// human arms, the two-segment weapon arm). Deps: //unbound/common only, no state, no map, no render
// types.
namespace unbound {

/// \brief `solveChain`'s convergence radius: iteration stops once the effector is this close to
///   the target.
inline constexpr MilliMeterF64 k_arm_chain_target_tolerance_mm = 0.5 * mm;

/// \brief Spherical interpolation from unit `a` (t = 0) to unit `b` (t = 1), `t` clamped to
///   [0, 1]; the result is unit.
/// \detail `t <= 0` returns `a` and `t >= 1` returns `b` exactly; `a == b` returns `a`. Otherwise
///   the result lies on the great circle from `a` to `b` at the angle `t * acos(dot(a, b))` from
///   `a`. Nearly parallel ends (the angle's sine below 1e-9) fall back to the normalized linear
///   blend. Antiparallel ends (`dot(a, b) < -1 + 1e-9`) rotate `a` by `t * pi` about the part of
///   `antiparallel_axis` orthogonal to `a`, normalized (right-hand rule; if that part is shorter
///   than 1e-9, a fixed perpendicular of `a`), so for an axis orthogonal to `a` the midpoint is
///   orthogonal to `a` and to the axis. Pure.
/// \pre `a`, `b` unit; `antiparallel_axis` non-zero.
[[nodiscard]] Vec3<double> slerpUnit(Vec3<double> const& a, Vec3<double> const& b, double t,
                                     Vec3<double> const& antiparallel_axis);

/// \brief Most segments `solveChain` handles.
inline constexpr std::size_t k_chain_max_segments = 5;

/// \brief `solveChain`'s pass cap (one pass is a backward and a forward FABRIK sweep). Sized by a
///   throwaway probe (800 000 random chains of 1..5 segments with random hints): 64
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
/// \todo ISSUE 26-10-19-06 solveChain has no runtime user
[[nodiscard]] ChainPosture solveChain(Vec3<Length> const& base, Vec3<Length> const& target,
                                      std::span<Length const> lengths,
                                      std::span<Vec3<Length> const> hint);

/// \brief A solved two-segment limb: `root` (shoulder), `joint` (elbow), `effector` (wrist).
struct TwoBonePosture {
    Vec3<Length> root;
    Vec3<Length> joint;
    Vec3<Length> effector;
};

/// \brief How close to full reach (`first + second`) a `solveTwoBone` target counts as at full
///   reach. Engineering: a target a caller clamped onto the reach sphere
///   lands within rounding (about 1e-13 mm) of it on either side; without the band the elbow's
///   offset from the shoulder line would be the square root of that rounding noise.
inline constexpr MilliMeterF64 k_two_bone_full_reach_tolerance_mm = 1e-6 * mm;

/// \brief The bend hint that turns a limb from `root` toward the pole point `pole`: `unit(pole -
///   root)` (`solveTwoBone` keeps only its part across the root-to-target chord, so the joint bends
///   toward the pole); `fallback` when `pole` lies within 1e-6 mm of `root`. Pure.
[[nodiscard]] inline Vec3<double> poleBendHint(Vec3<Length> const& root, Vec3<Length> const& pole,
                                               Vec3<double> const& fallback) {
    Vec3<Length> const toward = pole - root;
    if (magnitude(toward) < 1e-6 * mm) return fallback;
    return normalized(toward);
}

/// \brief The two-segment limb from `root` with segment lengths `first` and `second` that puts
///   its effector on `target`, bending toward `bend_hint`.
/// \pre `first > 0`, `second > 0`; `bend_hint` non-zero.
/// \detail With `d = |target - root|`: `|joint - root| == first` and `|effector - joint| ==
///   second` (relative 1e-9) always. If `|first - second| <= d <= first + second`, `effector ==
///   target` within 1e-6 mm plus floating-point rounding (at the band's lower edge below, `d =
///   first + second - k_two_bone_full_reach_tolerance_mm`, the effector sits the band's width
///   from `target`, up to rounding). If `d >= first + second - k_two_bone_full_reach_tolerance_mm`,
///   the limb is exactly straight toward `target`: `joint = root + unit(target - root) * first` and
///   `effector = root + unit(target - root) * (first + second)`, with no component along `n` (the
///   part of `bend_hint` orthogonal to `target - root`, defined below): `dot(joint - root, n) ==
///   0`, so targets on the reach sphere up to rounding give the same straight limb whichever side
///   of it the rounding falls. If `d < |first - second|`,
///   the limb folds with `effector = root + unit(target - root) * |first - second|`. If `d` is
///   below 1e-6 mm, `unit(bend_hint)` stands in for the direction. The joint lies in the plane of
///   `target - root` and `bend_hint`, on `bend_hint`'s side: with `n` the part of `bend_hint`
///   orthogonal to `target - root`, `dot(joint - root, n) >= 0`. If `bend_hint` is parallel to
///   `target - root`, any unit vector orthogonal to it is used (deterministic: the cross product
///   with world +z, or with world +x if that is shorter than 1e-9). Pure, deterministic.
/// \todo ISSUE 26-09-30-14 Skeleton/solveTwoBone robustness, untested branches, nits
[[nodiscard]] TwoBonePosture solveTwoBone(Vec3<Length> const& root, Vec3<Length> const& target,
                                          Length first, Length second,
                                          Vec3<double> const& bend_hint);

}  // namespace unbound
