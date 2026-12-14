/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/units.hpp"

namespace unbound {

/// \brief A stand grab this close to its announced time (either side, inclusive) scores 3x.
inline constexpr NanosecondI64 k_grab_timing_triple_window = 2'000'000'000 * ns;
/// \brief A stand grab this close to its announced time (either side, inclusive) and outside
///   k_grab_timing_triple_window scores 2x.
inline constexpr NanosecondI64 k_grab_timing_double_window = 4'000'000'000 * ns;
/// \brief A stand grab this close to its announced time (either side, inclusive) and outside
///   k_grab_timing_double_window scores 1.5x.
inline constexpr NanosecondI64 k_grab_timing_half_window = 6'000'000'000 * ns;

/// \brief The percent a stand grab's points are multiplied by when it happens `offset` after
///   its announced grab time (negative: before it): 300 when |offset| <=
///   k_grab_timing_triple_window, 200 when <= k_grab_timing_double_window, 150 when <=
///   k_grab_timing_half_window, 100 otherwise. Pure.
/// \pre offset is not the most negative NanosecondI64 value (its absolute value fits).
[[nodiscard]] constexpr std::int64_t grabTimingPercent(NanosecondI64 offset) {
    NanosecondI64 const magnitude = offset < NanosecondI64{} ? -offset : offset;
    if (magnitude <= k_grab_timing_triple_window) return 300;
    if (magnitude <= k_grab_timing_double_window) return 200;
    if (magnitude <= k_grab_timing_half_window) return 150;
    return 100;
}

}  // namespace unbound
