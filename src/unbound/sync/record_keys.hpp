/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <vector>

namespace unbound {

/// \brief The period, in physics ticks, of the spawn-tick part of a spawn record key
///   (spawnRecordKeys).
/// \detail Longer than any keyed element lives (a rubber patch, 500 ticks) plus the most ticks
///   between a snapshot and the base the host encodes it against (64 cadence snapshots of 5
///   ticks), so two elements of a base and a target the host pairs never share a key unless they
///   share their spawn tick and ordinal.
inline constexpr std::int64_t k_spawn_key_period_ticks = 1024;

/// \brief The record keys of a snapshot section whose elements are identified by when they
///   spawned (explosions, rubber patches): one key per element of `spawn_ns`, in order.
/// \detail For element i, s_i = floor(spawn_ns[i] / k_physics_tick_ns) (whole ticks, rounded
///   toward negative infinity, defined for every int64) and n_i = the number of j < i with
///   s_j == s_i; key_i = (s_i mod P) + P * n_i with P = k_spawn_key_period_ticks and the mod in
///   [0, P). Consequences: appending elements leaves every earlier key unchanged; removing every
///   element whose whole tick is some s leaves every other key unchanged (removing only some of a
///   tick's elements renumbers that tick's later ones); keys are pairwise distinct whenever every
///   s_i lies in one window of P consecutive ticks; elements P ticks apart with the same ordinal
///   share a key. Pure.
[[nodiscard]] std::vector<std::uint64_t> spawnRecordKeys(std::span<std::int64_t const> spawn_ns);

}  // namespace unbound
