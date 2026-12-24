/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "unbound/state/projectile.hpp"

// When a beam round counts as a hit on an agent, and the message that tells the host of one a
// client predicted (k_beam_hit).
namespace unbound {

/// \brief Whether `round`, as a stepWorld result holds it, is a beam round that this step ended on
///   an agent: its body is a beam (isBeamProjectile(weapon::projectile(round.spawn.weapon))) and
///   `round.scratch.struck_agent` is set.
/// \detail The one rule for client and host. Damage plays no part: a blocked hit and a hit on a
///   teammate count. Agent id 0 is an agent like any other. False for a beam that ended on a
///   surface or is still flying, and for every other body. `scratch` is never serialized, so a
///   round from a snapshot gives false. Pure.
[[nodiscard]] bool isBeamHit(ProjectileState const& round);

/// \brief A k_beam_hit datagram (client -> server, reliable): the type byte, then `projectile_id`
/// as
///   u64 little-endian.
/// \detail A joined client's prediction ended its own beam round `projectile_id` on an agent. For
///   the host's statistics only (server/beam_shots.hpp); it changes nothing in the match.
[[nodiscard]] std::vector<std::byte> encodeBeamHit(std::uint64_t projectile_id);

/// \brief The id a k_beam_hit names. Bytes after it are ignored.
/// \throws std::runtime_error on an empty datagram, another message type or a datagram shorter than
///   1 + 8 bytes.
[[nodiscard]] std::uint64_t decodeBeamHit(std::vector<std::byte> const& datagram);

}  // namespace unbound
