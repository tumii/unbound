#pragma once

#include <cstdint>
#include <vector>

namespace unbound {

/// \brief The largest refine factor a manifest may ask for.
inline constexpr int k_max_refine = 16;

/// \brief How many samples an axis of `size` samples has after refining by `factor`: `(size - 1)
///   * factor + 1`.
/// \pre `size >= 1`; `1 <= factor <= k_max_refine`.
[[nodiscard]] constexpr std::uint32_t refinedGridSize(std::uint32_t size, int factor) {
    return (size - 1) * static_cast<std::uint32_t>(factor) + 1;
}

/// \brief The value at `t` between `p1` and `p2` of the slope-limited cubic through four
///   consecutive samples.
/// \pre all finite; `0 <= t <= 1`.
/// \detail With `tangent(a, b) = 0` when `a * b <= 0`, else `clamp((a + b) / 2, -c, c)` with `c
///   = 3 * min(|a|, |b|)`; `m1 = tangent(p1 - p0, p2 - p1)`, `m2 = tangent(p2 - p1, p3 - p2)`:
///   `(2t^3 - 3t^2 + 1) p1 + (t^3 - 2t^2 + t) m1 + (-2t^3 + 3t^2) p2 + (t^3 - t^2) m2`. `p1` at
///   `t == 0`, `p2` at `t == 1` (1e-9 relative); monotone in `t`, so always between `p1` and `p2`
///   (1e-9 relative); `p1` for every `t` when `p1 == p2` (1e-9 relative); the straight line for
///   four samples in arithmetic progression. Pure.
[[nodiscard]] double limitedCubic(double p0, double p1, double p2, double p3, double t);

/// \brief A `width` x `height` height grid (row-major, y outer) refined by `factor`.
/// \pre `width >= 2`, `height >= 2`; `heights.size() == width * height`; every height finite;
///   `1 <= factor <= k_max_refine`.
/// \detail The result is `refinedGridSize(width, factor)` x `refinedGridSize(height, factor)`,
///   row-major. Refined sample `(ix, iy)` lies in coarse cell `(cx, cy) = (min(ix / factor, width
///   - 2), min(iy / factor, height - 2))` at fraction `(tx, ty) = ((ix - cx * factor) / factor,
///   (iy - cy * factor) / factor)`. When `ix` and `iy` are both multiples of `factor` it is
///   `heights` at `(ix / factor, iy / factor)`, bit for bit. Otherwise, with `H(x, y)` the height
///   at the indices clamped onto the grid: `r_j = limitedCubic(H(cx - 1, y_j), H(cx, y_j), H(cx +
///   1, y_j), H(cx + 2, y_j), tx)` for `y_j = cy - 1 + j`, `j = 0..3`; the value is
///   `limitedCubic(r_0, r_1, r_2, r_3, ty)` clamped to the smallest and largest of the cell's four
///   corners `H(cx, cy)`, `H(cx + 1, cy)`, `H(cx, cy + 1)`, `H(cx + 1, cy + 1)`. So no refined
///   value lies outside its coarse cell's corner range (exactly), a constant grid stays constant,
///   and `factor == 1` returns `heights`. Deterministic.
[[nodiscard]] std::vector<double> refineHeights(std::vector<double> const& heights,
                                                std::uint32_t width, std::uint32_t height,
                                                int factor);

}  // namespace unbound
