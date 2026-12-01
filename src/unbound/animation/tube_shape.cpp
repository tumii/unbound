/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/animation/tube_shape.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>

#include "unbound/common/vec3.hpp"

namespace unbound {
namespace {

using V = Vec3<double>;

/// \brief The cubic Bezier `c` at `s` in [0, 1], Bernstein form. Pure.
V cubicAt(std::array<V, 4> const& c, double s) {
    double const u = 1.0 - s;
    return (c[0] * (u * u * u)) + (c[1] * (3.0 * u * u * s)) + (c[2] * (3.0 * u * s * s)) +
           (c[3] * (s * s * s));
}

}  // namespace

TubeShape tubeShapeBetween(V const& root, V const& root_tangent, V const& end, V const& end_tangent,
                           double bend_radius_mm) {
    double const rho = bend_radius_mm;
    V const& t1 = end_tangent;
    V const rel = root - end;
    V const across = rel - (t1 * dot(rel, t1));
    double const b = magnitude(across);
    double theta = 0.0;
    V n = across;
    if (b >= 1e-9) {
        n = across * (1.0 / b);
        double const a = -dot(rel, t1);
        double const o = b - rho;
        double const reach = std::hypot(a, o);
        double const raw = std::atan2(o, a) + std::asin(reach > rho ? rho / reach : 1.0);
        double const folded = 0.5 * std::numbers::pi * (1.0 - std::cos(raw));
        double const s = std::clamp(b / rho, 0.0, 1.0);
        theta = folded * s * s * (3.0 - (2.0 * s));
    }
    V const knee = end + (n * (rho * (1.0 - std::cos(theta)))) - (t1 * (rho * std::sin(theta)));
    V const knee_dir = (t1 * std::cos(theta)) - (n * std::sin(theta));
    double const arm = (4.0 / 3.0) * std::tan(theta / 4.0) * rho;
    double const leg = magnitude(knee - root);
    double const bend = rho * theta;
    return TubeShape{.leg_mm = {root, root + (root_tangent * (leg / 3.0)),
                                knee - (knee_dir * (leg / 3.0)), knee},
                     .bend_mm = {knee, knee + (knee_dir * arm), end - (t1 * arm), end},
                     .leg_share = leg + bend > 1e-9 ? leg / (leg + bend) : 1.0,
                     .bend_rad = theta};
}

V tubeShapePoint(TubeShape const& shape, double t) {
    double const share = shape.leg_share;
    if (t <= share) return share > 0.0 ? cubicAt(shape.leg_mm, t / share) : shape.leg_mm[3];
    return cubicAt(shape.bend_mm, (t - share) / (1.0 - share));
}

}  // namespace unbound
