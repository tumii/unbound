/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <algorithm>
#include <cstdint>

#include "unbound/common/units.hpp"

// The buckler's rules as numbers and pure functions: the setup before it blocks, the energy a
// blocked hitpoint costs and the passive drain while it is up. A data leaf: nothing here reads a
// state.
namespace unbound {
inline namespace game {

/// \brief Time from the deploy commit until the buckler blocks (200 ms, 20 ticks).
inline constexpr NanosecondI64 k_buckler_setup = 200'000'000 * ns;

/// \brief Energy units one hitpoint absorbed by the buckler costs its wielder (2; tuning).
inline constexpr std::int32_t k_buckler_energy_per_hitpoint = 2;

/// \brief Energy units the raised buckler drains per second, setup included (20).
inline constexpr std::int32_t k_buckler_drain_per_second = 20;

/// \brief What the buckler takes of one damage instance.
struct BucklerBlock {
    std::int32_t absorbed = 0;      ///< hitpoints the buckler takes; the rest goes on to the body
    std::int32_t energy_spent = 0;  ///< `absorbed * k_buckler_energy_per_hitpoint`
};

/// \brief The share of a `damage` hitpoint hit a buckler absorbs when its wielder has `energy`.
/// \pre `damage >= 0`, `energy >= 0`.
/// \detail `absorbed = min(damage, energy / k_buckler_energy_per_hitpoint)` (integer division),
///   `energy_spent = absorbed * k_buckler_energy_per_hitpoint`. So `energy_spent <= energy`, and
///   `damage - absorbed > 0` exactly when `energy < damage * k_buckler_energy_per_hitpoint`;
///   then `energy - energy_spent < k_buckler_energy_per_hitpoint`. `damage == 0` or
///   `energy < k_buckler_energy_per_hitpoint` gives `{0, 0}`. Pure, constexpr.
[[nodiscard]] constexpr BucklerBlock bucklerBlock(std::int32_t damage, std::int32_t energy) {
    std::int32_t const absorbed = std::min(damage, energy / k_buckler_energy_per_hitpoint);
    return {.absorbed = absorbed, .energy_spent = absorbed * k_buckler_energy_per_hitpoint};
}

/// \brief Whole energy units the passive drain has taken `elapsed` after the deploy commit:
///   0 for `elapsed <= 0`, else `floor(elapsed_ns * k_buckler_drain_per_second / 1e9)` in integer
///   arithmetic.
/// \pre `elapsed <= 1e8 s` (the product fits `std::int64_t`).
/// \detail Non-decreasing in `elapsed`; the first unit falls at 50 ms; exactly
///   `k_buckler_drain_per_second * n` at `n` whole seconds. A tick's drain is
///   `bucklerDrainSince(e) - bucklerDrainSince(e - k_physics_tick)`, which is 0 or 1 per 10 ms
///   tick and sums to `bucklerDrainSince(e)` over the ticks from the commit on. Pure, constexpr.
[[nodiscard]] constexpr std::int64_t bucklerDrainSince(NanosecondI64 elapsed) {
    std::int64_t const nanos = toNanos(elapsed);
    if (nanos <= 0) return 0;
    return nanos * k_buckler_drain_per_second / 1'000'000'000;
}

}  // namespace game
}  // namespace unbound
