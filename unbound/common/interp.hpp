/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"

namespace unbound {

/// \brief Linearly interpolates `a` to `b` by fraction `f`, rounded to the nearest mm.
/// \detail `a + (b - a) * f` in double mm, then std::llround: a result exactly halfway between two
///   whole mm rounds away from zero (2.5 to 3, -2.5 to -3). `f` is not clamped: values outside
///   [0,1] extrapolate.
[[nodiscard]] inline ExactLength lerpLen(ExactLength a, ExactLength b, double f) {
    double const a_mm = static_cast<double>(toMillimeters(a));
    double const b_mm = static_cast<double>(toMillimeters(b));
    return exactLengthFromMm(std::llround(a_mm + (b_mm - a_mm) * f));
}

/// \brief Component-wise `lerpLen` of an authoritative mm-space point (each axis rounds as
///   `lerpLen` does, an exact .5 mm away from zero).
[[nodiscard]] inline Vec3Point<ExactLength> lerpPoint(Vec3Point<ExactLength> const& a,
                                                      Vec3Point<ExactLength> const& b, double f) {
    return Vec3Point<ExactLength>{lerpLen(a.x, b.x, f), lerpLen(a.y, b.y, f), lerpLen(a.z, b.z, f)};
}

/// Sub-tick wall-clock fraction elapsed since `tick_arrival_ns`, clamped to
/// [0,1]. Returns 0.0 when the tick hasn't arrived (`tick_arrival_ns < 0`) or
/// `tick_ns` is non-positive.
[[nodiscard]] inline double subTickFraction(std::int64_t now_ns, std::int64_t tick_arrival_ns,
                                            std::int64_t tick_ns) {
    if (tick_arrival_ns < 0 || tick_ns <= 0) return 0.0;
    return std::clamp(static_cast<double>(now_ns - tick_arrival_ns) / static_cast<double>(tick_ns),
                      0.0, 1.0);
}

}  // namespace unbound
