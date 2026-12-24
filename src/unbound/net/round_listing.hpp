/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/common/units.hpp"
#include "unbound/state/projectile.hpp"

// The message that tells one client which rounds are in flight (k_round_listing).
namespace unbound {

/// \brief The rounds in flight at one tick that one client rebuilds from events
///   (isReconstructedRound).
struct RoundListing {
    std::uint32_t map_generation = 0;
    /// The world tick the states are of.
    TickPoint tick = tickFromNanos(0);
    std::vector<ProjectileState> rounds;
};

/// \brief A k_round_listing datagram: `u8 type | u32 map_generation (little-endian) |
///   serializeWorldState(w, SnapshotSections::k_projectiles)`, w being an empty WorldState with
///   `tick` and `rounds`. Pure.
[[nodiscard]] std::vector<std::byte> encodeRoundListing(RoundListing const& listing);

/// \brief The inverse of encodeRoundListing, for every field serializeWorldState writes of a
///   projectile. Pure.
/// \throws std::runtime_error on an empty datagram, another type byte, a truncated generation,
///   sections other than k_projectiles, a world with an agent, a flag or a rubber patch, a tick
///   outside [0, 2^62] ns, and as deserializeWorldState.
/// \detail Bytes after the world are ignored.
[[nodiscard]] RoundListing decodeRoundListing(std::vector<std::byte> const& datagram);

}  // namespace unbound
