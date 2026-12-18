/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

namespace unbound {

/// \brief How long a drawn beam holds full bright (ns): long enough to always be sighted on a
///   joined client, since its readability is the whole "who shot from where" signal.
inline constexpr std::int64_t k_beam_hold_ns = 1'300'000'000;
/// \brief How long a drawn beam then takes to fade to nothing (ns).
inline constexpr std::int64_t k_beam_fade_ns = 200'000'000;

/// \brief A beam's visibility `age_ns` after it was fired: 1 for age_ns <= k_beam_hold_ns
///   (negative ages included), then linear down to 0 at k_beam_hold_ns + k_beam_fade_ns, exactly 0
///   at and beyond. Pure.
[[nodiscard]] constexpr double beamFadeLevel(std::int64_t age_ns) {
    if (age_ns <= k_beam_hold_ns) return 1.0;
    std::int64_t const fade_age_ns = age_ns - k_beam_hold_ns;
    if (fade_age_ns >= k_beam_fade_ns) return 0.0;
    return 1.0 - static_cast<double>(fade_age_ns) / static_cast<double>(k_beam_fade_ns);
}

}  // namespace unbound
