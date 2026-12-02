/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>

#include "unbound/common/vec3.hpp"

// The aux-arm tube's centre-line rule: a leg from the root and a circular-arc bend into the end,
// as two cubic Bezier spans. A pure curve rule; the tubes' roots and ends are tube_switch.hpp's.
namespace unbound {

/// \brief A tube's centre line as two cubic Bezier spans (mm): `leg_mm` from the root to the
///   knee, `bend_mm` from the knee to the end; `bend_mm[0] == leg_mm[3]`. `leg_share` is the
///   parameter share of the leg in `tubeShapePoint` (in (0, 1]; 1 when there is no bend),
///   `bend_rad` the bend's angle in [0, pi].
struct TubeShape {
    std::array<Vec3<double>, 4> leg_mm;
    std::array<Vec3<double>, 4> bend_mm;
    double leg_share;
    double bend_rad;
};

/// \brief The tube from `root` (leaving along `root_tangent`) to `end` (arriving along
///   `end_tangent`) with a bend of radius `bend_radius_mm` at its end, turned toward the root.
/// \pre `root_tangent`, `end_tangent` unit (within 1e-9); `bend_radius_mm > 0`; every input finite.
/// \detail With `rho = bend_radius_mm`, `t1 = end_tangent`, `rel = root - end`, `p = rel - t1
///   (rel . t1)` (the root's offset across the end's line) and `b = |p|`: for `b < 1e-9` the angle
///   `theta` is 0; else `n = p / b`, `a = -(rel . t1)`, `o = b - rho`, `M = hypot(a, o)`, `raw =
///   atan2(o, a) + asin(M > rho ? rho / M : 1)` (the angle at which a line from the root's
///   projection is tangent to the bend circle), `folded = pi (1 - cos raw) / 2` (kept in [0, pi]
///   without a jump), `s = clamp(b / rho, 0, 1)` and `theta = folded s^2 (3 - 2 s)` (the bend
///   shrinks to nothing as the root nears the end's line). The knee is `K = end + n rho (1 - cos
///   theta) - t1 rho sin theta` with the knee direction `d = t1 cos theta - n sin theta` (`K =
///   end`, `d = t1` for `theta = 0`); with `arm = (4/3) tan(theta / 4) rho` and `L = |K - root|`:
///   `leg_mm = (root, root + root_tangent L / 3, K - d L / 3, K)`, `bend_mm = (K, K + d arm, end -
///   t1 arm, end)` (a circular-arc approximation of radius `rho` in the plane of `t1` and `n`),
///   `leg_share = L / (L + rho theta)` (1 when `L + rho theta <= 1e-9`), `bend_rad = theta`.
///   Classes:
///   - straight: `end = root + l root_tangent` (`l > 0`), `end_tangent == root_tangent`:
///     `bend_rad 0`, `leg_share 1`, every bend point on `end`, the leg on the segment;
///   - U: `end_tangent == -root_tangent`, `root - end = l end_tangent + 2 rho n` (`n` unit,
///     orthogonal to `end_tangent`, `l > 2 rho`): `bend_rad == pi` (within 1e-9), knee
///     `end + 2 rho n`, the leg on the straight line from `root` to the knee;
///   - root further to the side (`b > 2 rho`, `a < 0`): `0 < bend_rad < pi`;
///   - root on the end's line (`b < 1e-9`): `bend_rad 0`, the leg arrives along `end_tangent`.
///   Always: `leg_mm[0] == root`, `bend_mm[3] == end`; `leg_mm[1] - leg_mm[0]` along
///   `root_tangent` (non-negative multiple); the last non-degenerate control leg arrives along
///   `end_tangent`; `|knee - end| == 2 rho sin(bend_rad / 2)`; `bend_rad` and every control point
///   continuous in `root`, `end` and the tangents (the fold and the smoothstep), so a smooth input
///   path gives a smooth shape. Pure, deterministic.
[[nodiscard]] TubeShape tubeShapeBetween(Vec3<double> const& root, Vec3<double> const& root_tangent,
                                         Vec3<double> const& end, Vec3<double> const& end_tangent,
                                         double bend_radius_mm);

/// \brief The point of `shape` at `t` in [0, 1]: the leg at `t / leg_share` for `t <=
///   leg_share` (`leg_mm[3]` when `leg_share == 0`), else the bend at `(t - leg_share) / (1 -
///   leg_share)` (Bernstein form). `t = 0` the root, `t = 1` the end. Pure.
[[nodiscard]] Vec3<double> tubeShapePoint(TubeShape const& shape, double t);

}  // namespace unbound
