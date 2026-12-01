/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief How fast a body moves, in the words of the spot line and the grab score.
enum class SpeedClass : std::uint8_t { k_still, k_slow, k_fast, k_very_fast, k_ludicrous };

/// \brief The class of a speed in mm/s, by km/h = speed_mm_s * 36 / 10000 compared exactly in
///   integers: k_ludicrous above 300 km/h (speed_mm_s * 36 > 3'000'000), k_very_fast above 200,
///   k_fast above 100, k_slow from 20 km/h (speed_mm_s * 36 >= 200'000) up to and including 100,
///   k_still below 20. In mm/s: k_slow from 5556, k_fast from 27778, k_very_fast from 55556,
///   k_ludicrous from 83334. Pure.
/// \pre speed_mm_s >= 0.
[[nodiscard]] constexpr SpeedClass speedClassOf(std::int64_t speed_mm_s) {
    std::int64_t const scaled = speed_mm_s > INT64_MAX / 36 ? INT64_MAX : speed_mm_s * 36;
    if (scaled > 3'000'000) return SpeedClass::k_ludicrous;
    if (scaled > 2'000'000) return SpeedClass::k_very_fast;
    if (scaled > 1'000'000) return SpeedClass::k_fast;
    if (scaled >= 200'000) return SpeedClass::k_slow;
    return SpeedClass::k_still;
}

}  // namespace unbound
