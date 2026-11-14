#include "src/unbound/world/terrain_refine.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

namespace {

/// \brief The limited tangent at a sample from the differences `before` and `after` around it.
/// \detail 0 when the differences differ in sign or one is 0; otherwise their mean clamped to
///   three times the smaller magnitude, so the cubic through it stays monotone.
double limitedTangent(double before, double after) {
    if (before * after <= 0.0) return 0.0;
    double const cap = 3.0 * std::min(std::abs(before), std::abs(after));
    return std::clamp((before + after) / 2.0, -cap, cap);
}

}  // namespace

double limitedCubic(double p0, double p1, double p2, double p3, double t) {
    double const m1 = limitedTangent(p1 - p0, p2 - p1);
    double const m2 = limitedTangent(p2 - p1, p3 - p2);
    double const t2 = t * t;
    double const t3 = t2 * t;
    return (2.0 * t3 - 3.0 * t2 + 1.0) * p1 + (t3 - 2.0 * t2 + t) * m1 +
           (-2.0 * t3 + 3.0 * t2) * p2 + (t3 - t2) * m2;
}

std::vector<double> refineHeights(std::vector<double> const& heights, std::uint32_t width,
                                  std::uint32_t height, int factor) {
    if (factor == 1) return heights;
    std::int64_t const w = width;
    std::int64_t const h = height;
    std::int64_t const n = factor;
    std::int64_t const out_w = refinedGridSize(width, factor);
    std::int64_t const out_h = refinedGridSize(height, factor);
    auto at = [&](std::int64_t x, std::int64_t y) {
        x = std::clamp<std::int64_t>(x, 0, w - 1);
        y = std::clamp<std::int64_t>(y, 0, h - 1);
        return heights[static_cast<std::size_t>(y * w + x)];
    };
    std::vector<double> out(static_cast<std::size_t>(out_w * out_h));
    for (std::int64_t iy = 0; iy < out_h; ++iy) {
        std::int64_t const cy = std::min(iy / n, h - 2);
        double const ty = static_cast<double>(iy - cy * n) / static_cast<double>(n);
        for (std::int64_t ix = 0; ix < out_w; ++ix) {
            std::size_t const o = static_cast<std::size_t>(iy * out_w + ix);
            if (ix % n == 0 && iy % n == 0) {
                out[o] = at(ix / n, iy / n);
                continue;
            }
            std::int64_t const cx = std::min(ix / n, w - 2);
            double const tx = static_cast<double>(ix - cx * n) / static_cast<double>(n);
            std::array<double, 4> r{};
            for (std::int64_t j = 0; j < 4; ++j) {
                std::int64_t const y = cy - 1 + j;
                r[static_cast<std::size_t>(j)] =
                    limitedCubic(at(cx - 1, y), at(cx, y), at(cx + 1, y), at(cx + 2, y), tx);
            }
            double const v = limitedCubic(r[0], r[1], r[2], r[3], ty);
            double const c00 = at(cx, cy);
            double const c10 = at(cx + 1, cy);
            double const c01 = at(cx, cy + 1);
            double const c11 = at(cx + 1, cy + 1);
            out[o] = std::clamp(v, std::min({c00, c10, c01, c11}), std::max({c00, c10, c01, c11}));
        }
    }
    return out;
}

}  // namespace unbound
