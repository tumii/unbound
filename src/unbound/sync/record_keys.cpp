/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_keys.hpp"

#include <cstddef>
#include <unordered_map>

#include "unbound/kinematics/tuning.hpp"

namespace unbound {

namespace {

/// \brief `ns` divided by one physics tick, rounded toward negative infinity, without overflow
///   for any int64.
std::int64_t wholeTickFloor(std::int64_t ns) {
    std::int64_t quotient = ns / k_physics_tick_ns;
    if (ns % k_physics_tick_ns != 0 && ns < 0) --quotient;
    return quotient;
}

}  // namespace

std::vector<std::uint64_t> spawnRecordKeys(std::span<std::int64_t const> spawn_ns) {
    std::vector<std::uint64_t> keys;
    keys.reserve(spawn_ns.size());
    std::unordered_map<std::int64_t, std::uint64_t> seen_per_tick;
    seen_per_tick.reserve(spawn_ns.size());
    for (std::int64_t const ns : spawn_ns) {
        std::int64_t const tick = wholeTickFloor(ns);
        std::int64_t const phase = ((tick % k_spawn_key_period_ticks) + k_spawn_key_period_ticks) %
                                   k_spawn_key_period_ticks;
        std::uint64_t const ordinal = seen_per_tick[tick]++;
        keys.push_back(static_cast<std::uint64_t>(phase) +
                       static_cast<std::uint64_t>(k_spawn_key_period_ticks) * ordinal);
    }
    return keys;
}

}  // namespace unbound
