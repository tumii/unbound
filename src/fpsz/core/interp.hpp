#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

#include "src/fpsz/core/units.hpp"
#include "src/fpsz/core/vec3.hpp"

namespace fpsz {

// Linear interpolation of an ExactLength coordinate; rounds to nearest mm.
[[nodiscard]] inline ExactLength lerpLen(ExactLength a, ExactLength b, double f) {
    double const a_mm = static_cast<double>(toMillimeters(a));
    double const b_mm = static_cast<double>(toMillimeters(b));
    return exactLengthFromMm(std::llround(a_mm + (b_mm - a_mm) * f));
}

// Component-wise lerp of an authoritative mm-space point.
[[nodiscard]] inline Vec3Point<ExactLength> lerpPoint(Vec3Point<ExactLength> const& a,
                                                       Vec3Point<ExactLength> const& b,
                                                       double f) {
    return Vec3Point<ExactLength>{lerpLen(a.x, b.x, f), lerpLen(a.y, b.y, f),
                                  lerpLen(a.z, b.z, f)};
}

// Clamped [0,1] sub-tick wall-clock fraction; 0.0 when tick is invalid.
[[nodiscard]] inline double subTickFraction(std::int64_t now_ns, std::int64_t tick_arrival_ns,
                                             std::int64_t tick_ns) {
    if (tick_arrival_ns < 0 || tick_ns <= 0) return 0.0;
    return std::clamp(static_cast<double>(now_ns - tick_arrival_ns) / static_cast<double>(tick_ns),
                      0.0, 1.0);
}

}  // namespace fpsz
