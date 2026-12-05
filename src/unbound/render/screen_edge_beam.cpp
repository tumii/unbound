/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/screen_edge_beam.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace unbound::render {

namespace {

/// \brief The ray parameter at which a ray from `from` with component `dir` leaves the slab
///   [0, extent]; infinity when `dir` is 0.
double slabExit(double from, double dir, double extent) {
    if (dir > 0.0) {
        return (extent - from) / dir;
    }
    if (dir < 0.0) {
        return -from / dir;
    }
    return std::numeric_limits<double>::infinity();
}

}  // namespace

render3d::Vec3 screenEdgeBeamStart(render3d::Vec3 const& start_mm, render3d::Vec3 const& end_mm,
                                   render3d::Camera3D const& camera, double viewport_w,
                                   double viewport_h) {
    render3d::Vec3 const back = start_mm - end_mm;
    double const length = std::sqrt(render3d::dot(back, back));
    if (length < 1.0) {
        return start_mm;
    }
    render3d::ScreenPoint const s =
        render3d::worldToScreen(camera, viewport_w, viewport_h, start_mm);
    if (s.behind || s.x < 0.0 || s.x > viewport_w || s.y < 0.0 || s.y > viewport_h) {
        return start_mm;
    }
    render3d::ScreenPoint const e = render3d::worldToScreen(camera, viewport_w, viewport_h, end_mm);
    if (e.behind) {
        return start_mm;
    }
    double const dx = s.x - e.x;
    double const dy = s.y - e.y;
    if (std::hypot(dx, dy) < 1e-9) {
        return start_mm;
    }
    double const t = std::min(slabExit(s.x, dx, viewport_w), slabExit(s.y, dy, viewport_h));
    render3d::Ray const ray =
        render3d::screenRay(camera, s.x + t * dx, s.y + t * dy, viewport_w, viewport_h);
    render3d::Vec3 const dir = back * (1.0 / length);
    double const b = render3d::dot(dir, ray.direction);
    double const denom = 1.0 - b * b;
    if (denom < 1e-12) {
        return start_mm;
    }
    render3d::Vec3 const w0 = start_mm - ray.origin;
    double const u =
        std::max(0.0, (b * render3d::dot(ray.direction, w0) - render3d::dot(dir, w0)) / denom);
    return start_mm + u * dir;
}

}  // namespace unbound::render
