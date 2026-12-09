/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

// Chain kernels for the presentation arms: the unit-vector slerp the keyframe rig blends with,
// the chain posture shape and the analytic two-bone limb (the human arms, the two-segment weapon
// arm). Deps: //unbound/common only, no state, no map, no render types.
namespace unbound {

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

/// \brief Most segments a `ChainPosture` holds.
inline constexpr std::size_t k_chain_max_segments = 5;

/// \brief A chain of `segment_count` segments: `joint[0]` the base .. `joint[segment_count]` the
///   effector; later entries zero.
struct ChainPosture {
    std::array<Vec3<Length>, k_chain_max_segments + 1> joint{};
    std::uint8_t segment_count = 0;
};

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

/// \brief How close to the inner reach (`|first - second|`) a `solveTwoBone` target counts as
///   folded. Engineering: the inner-limit counterpart of `k_two_bone_full_reach_tolerance_mm`;
///   without the band the elbow's offset from the shoulder line would be the square root of the
///   rounding noise of a target placed on the inner reach sphere.
inline constexpr MilliMeterF64 k_two_bone_inner_reach_tolerance_mm = 1e-6 * mm;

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
///   target` within 1e-6 mm plus floating-point rounding (at the edges of the two bands below,
///   the effector sits up to a band's width from `target`, up to rounding). If `d >= first + second
///   - k_two_bone_full_reach_tolerance_mm`, the limb is exactly straight toward `target`: `joint =
///   root + unit(target - root) * first` and `effector = root + unit(target - root) * (first +
///   second)`, with no component along `n` (the part of `bend_hint` orthogonal to `target - root`,
///   defined below): `dot(joint - root, n) == 0`, so targets on the reach sphere up to rounding
///   give the same straight limb whichever side of it the rounding falls. If `first != second` and
///   `d <= |first - second| + k_two_bone_inner_reach_tolerance_mm`, the limb is exactly folded
///   along `unit(target - root)`: `joint = root + unit(target - root) * first` if `first > second`,
///   `root - unit(target - root)
///   * first` otherwise, and `effector = root + unit(target - root) * |first - second|`, with no
///   component along `n` (`dot(joint - root, n) == 0`). If `d` is
///   below 1e-6 mm, `unit(bend_hint)` stands in for the direction. The joint lies in the plane of
///   `target - root` and `bend_hint`, on `bend_hint`'s side: with `n` the part of `bend_hint`
///   orthogonal to `target - root`, `dot(joint - root, n) >= 0`. If `bend_hint` is parallel to
///   `target - root`, any unit vector orthogonal to it is used (deterministic: the cross product
///   with world +z, or with world +x if that is shorter than 1e-9). Pure, deterministic.
[[nodiscard]] TwoBonePosture solveTwoBone(Vec3<Length> const& root, Vec3<Length> const& target,
                                          Length first, Length second,
                                          Vec3<double> const& bend_hint);

}  // namespace unbound
