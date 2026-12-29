/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/beam_hit.hpp"

#include <stdexcept>

#include "src/unbound/net/messages.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/weapons.hpp"

namespace unbound {

namespace {

/// \brief Bytes of a k_beam_hit: the type and the projectile id.
constexpr std::size_t k_beam_hit_bytes = 1 + sizeof(std::uint64_t);

}  // namespace

bool isBeamHit(ProjectileState const& round) {
    return round.scratch.struck_agent.has_value() &&
           isBeamProjectile(weapon::projectile(round.spawn.weapon));
}

std::vector<std::byte> encodeBeamHit(std::uint64_t projectile_id) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_beam_hit)};
    for (std::uint32_t shift = 0; shift < 64; shift += 8) {
        out.push_back(static_cast<std::byte>((projectile_id >> shift) & 0xFFU));
    }
    return out;
}

std::uint64_t decodeBeamHit(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_beam_hit) {
        throw std::runtime_error("net message: unexpected type");
    }
    if (datagram.size() < k_beam_hit_bytes) {
        throw std::runtime_error("net message: truncated beam hit");
    }
    std::uint64_t projectile_id = 0;
    for (std::size_t i = 0; i < sizeof(projectile_id); ++i) {
        projectile_id |= std::to_integer<std::uint64_t>(datagram[1 + i]) << (8 * i);
    }
    return projectile_id;
}

}  // namespace unbound
