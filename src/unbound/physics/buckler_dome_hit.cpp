/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/physics/buckler_dome_hit.hpp"

#include <cmath>
#include <optional>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

namespace {

/// \brief `v` as plain millimetres.
Vec3<double> inMm(Vec3<Length> const& v) {
    return Vec3<double>{v.x.numerical_value_in(mm), v.y.numerical_value_in(mm),
                        v.z.numerical_value_in(mm)};
}

}  // namespace

std::optional<DomeEntry> sweptSphereDomeEntry(Vec3<Length> const& round_prev,
                                              Vec3<Length> const& round_now, Length round_radius,
                                              Vec3<Length> const& centre_prev,
                                              Vec3<Length> const& centre_now, Length dome_radius,
                                              Vec3<double> const& pole) {
    Vec3<double> const start = inMm(round_prev - centre_prev);
    Vec3<double> const motion = inMm(round_now - centre_now) - start;
    double const reach = (dome_radius + round_radius).numerical_value_in(mm);
    double const c = dot(start, start) - reach * reach;
    if (c <= 0.0) return std::nullopt;
    double const a = dot(motion, motion);
    double const b = dot(start, motion);
    if (a <= 0.0 || b >= 0.0) return std::nullopt;
    double const disc = b * b - a * c;
    if (disc < 0.0) return std::nullopt;
    double const t = (-b - std::sqrt(disc)) / a;
    if (t > 1.0) return std::nullopt;
    Vec3<double> const q = start + motion * t;
    if (dot(q, pole) <= 0.0) return std::nullopt;
    return DomeEntry{.t = t, .normal = q / std::sqrt(dot(q, q))};
}

}  // namespace unbound
