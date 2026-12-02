/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/surface_hit.hpp"

#include <cmath>

namespace unbound::render3d {

namespace {

using Point = std::array<double, 3>;

/// \brief How close (mm) to the surface a sphere trace stops.
constexpr double k_trace_epsilon_mm = 0.01;
/// \brief A sphere trace's step as a share of the field.
constexpr double k_trace_step_share = 0.9;
/// \brief The most steps a sphere trace takes.
constexpr int k_trace_max_steps = 512;
/// \brief The half step (mm) of the trace normal's central differences.
constexpr double k_trace_normal_half_step_mm = 0.5;

/// \brief `a` scaled to unit length, the zero vector when `a` has no length.
Point unitOrZero(Point const& a) {
    double const length = std::sqrt((a[0] * a[0]) + (a[1] * a[1]) + (a[2] * a[2]));
    if (length <= 0.0) return {0.0, 0.0, 0.0};
    return {a[0] / length, a[1] / length, a[2] / length};
}

}  // namespace

std::optional<SurfaceHit> surfaceHit(
    std::function<double(std::array<double, 3> const&)> const& outside,
    std::array<double, 3> const& origin, std::array<double, 3> const& direction, double max_mm) {
    if (outside(origin) < 0.0) return std::nullopt;
    double travelled = 0.0;
    for (int step = 0; step < k_trace_max_steps; ++step) {
        Point const p{origin[0] + (direction[0] * travelled),
                      origin[1] + (direction[1] * travelled),
                      origin[2] + (direction[2] * travelled)};
        double const field = outside(p);
        if (field <= k_trace_epsilon_mm) {
            double const h = k_trace_normal_half_step_mm;
            Point const gradient{outside({p[0] + h, p[1], p[2]}) - outside({p[0] - h, p[1], p[2]}),
                                 outside({p[0], p[1] + h, p[2]}) - outside({p[0], p[1] - h, p[2]}),
                                 outside({p[0], p[1], p[2] + h}) - outside({p[0], p[1], p[2] - h})};
            return SurfaceHit{.point = p, .normal = unitOrZero(gradient)};
        }
        travelled += k_trace_step_share * field;
        if (travelled > max_mm) return std::nullopt;
    }
    return std::nullopt;
}

}  // namespace unbound::render3d
