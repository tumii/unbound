/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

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

/// \brief Two layers closer than this (mm) at a sample touch there.
inline constexpr double k_layer_contact_mm = 0.1;

/// \brief Restores contact and order of a refined layer against the refined layer below it.
/// \pre `width >= 2`, `height >= 2`; `lower_authored` and `upper_authored` hold `width * height`
///   finite heights (mm, row-major, y outer); `lower_refined` and `*upper_refined` hold
///   `refinedGridSize(width, factor) * refinedGridSize(height, factor)`, each within its own
///   layer's coarse-cell corner range (as `refineHeights` returns); `1 <= factor <=
///   k_max_refine`; `upper_refined` non-null.
/// \detail For every refined sample `(ix, iy)` that is not an authored one (not both indices
///   multiples of `factor`), in its coarse cell as `refineHeights` defines it, with `d_c` the
///   authored `upper - lower` at the cell's four corners and `e = k_layer_contact_mm`: all `|d_c|
///   <= e`: the upper becomes the lower's refined height; else all `d_c >= -e`: `max(upper,
///   lower)`; else all `d_c <= e`: `min(upper, lower)`; else unchanged. Authored samples and
///   `lower_refined` are never changed. Afterwards: in a cell whose corners all touch the two
///   refined layers are equal; in a cell whose corners are ordered one way the refined layers
///   are ordered that way (never crossing); every upper value lies within its coarse cell's
///   corner range grown by `e`. With `factor == 1` nothing changes. Deterministic.
void restoreLayerOrder(std::vector<double> const& lower_authored,
                       std::vector<double> const& upper_authored, std::uint32_t width,
                       std::uint32_t height, int factor, std::vector<double> const& lower_refined,
                       std::vector<double>* upper_refined);

}  // namespace unbound
