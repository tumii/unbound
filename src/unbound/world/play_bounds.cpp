#include "src/unbound/world/play_bounds.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace unbound {

BoundsPointMm clampToBounds(PlayBoundsMm const& bounds, double x_mm, double y_mm) {
    if (bounds.shape != PlayBoundsShape::k_circle) {
        return BoundsPointMm{std::clamp(x_mm, bounds.min_x_mm, bounds.max_x_mm),
                             std::clamp(y_mm, bounds.min_y_mm, bounds.max_y_mm)};
    }
    if (boundsContain(bounds, x_mm, y_mm)) return BoundsPointMm{x_mm, y_mm};
    double const dx = x_mm - bounds.center_x_mm;
    double const dy = y_mm - bounds.center_y_mm;
    double const scale = bounds.radius_mm / std::sqrt(dx * dx + dy * dy);
    return BoundsPointMm{bounds.center_x_mm + dx * scale, bounds.center_y_mm + dy * scale};
}

std::array<std::optional<double>, 2> boundsLineCrossings(PlayBoundsMm const& bounds,
                                                         Slice const& slice) {
    if (bounds.shape == PlayBoundsShape::k_circle) {
        double const rel_x = slice.origin.x - bounds.center_x_mm;
        double const rel_y = slice.origin.y - bounds.center_y_mm;
        double const dir_sq =
            slice.direction.x * slice.direction.x + slice.direction.y * slice.direction.y;
        double const foot_s = -(rel_x * slice.direction.x + rel_y * slice.direction.y) / dir_sq;
        double const foot_x = rel_x + foot_s * slice.direction.x;
        double const foot_y = rel_y + foot_s * slice.direction.y;
        double const remaining_sq =
            bounds.radius_mm * bounds.radius_mm - (foot_x * foot_x + foot_y * foot_y);
        if (remaining_sq < 0.0) return {std::nullopt, std::nullopt};
        double const half_chord_s = std::sqrt(remaining_sq / dir_sq);
        return {foot_s - half_chord_s, foot_s + half_chord_s};
    }
    double lo = -std::numeric_limits<double>::max();
    double hi = std::numeric_limits<double>::max();
    /// \brief Clips [lo, hi] against one axis-aligned slab [min_v, max_v]. A `dir` this close to
    ///   zero means the line runs parallel to the axis: it adds no constraint when `origin` lies
    ///   within the slab, and empties the range (a miss) when it lies outside.
    auto const clip_axis = [&](double origin, double dir, double min_v, double max_v) {
        if (std::abs(dir) < 1e-12) {
            if (origin < min_v || origin > max_v) {
                lo = std::numeric_limits<double>::max();
                hi = -std::numeric_limits<double>::max();
            }
            return;
        }
        double t0 = (min_v - origin) / dir;
        double t1 = (max_v - origin) / dir;
        if (t0 > t1) std::swap(t0, t1);
        lo = std::max(lo, t0);
        hi = std::min(hi, t1);
    };
    clip_axis(slice.origin.x, slice.direction.x, bounds.min_x_mm, bounds.max_x_mm);
    clip_axis(slice.origin.y, slice.direction.y, bounds.min_y_mm, bounds.max_y_mm);
    if (lo > hi) return {std::nullopt, std::nullopt};
    return {lo, hi};
}

}  // namespace unbound
