/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/round_listing.hpp"

#include <cstdint>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "unbound/common/units.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

namespace {

/// \brief Bytes before the world: the type and the map generation.
constexpr std::size_t k_round_listing_header_bytes = 5;

/// \brief The latest world tick a listing may name: the bound of actionPastLateWindow.
constexpr std::int64_t k_max_listing_tick_ns = std::int64_t{1} << 62;

}  // namespace

std::vector<std::byte> encodeRoundListing(RoundListing const& listing) {
    WorldState world;
    world.tick = listing.tick;
    world.projectiles = listing.rounds;
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_round_listing)};
    for (std::uint32_t shift = 0; shift < 32; shift += 8) {
        out.push_back(static_cast<std::byte>((listing.map_generation >> shift) & 0xFFU));
    }
    std::vector<std::byte> const bytes =
        serializeWorldState(world, SnapshotSections::k_projectiles);
    out.insert(out.end(), bytes.begin(), bytes.end());
    return out;
}

RoundListing decodeRoundListing(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_round_listing) {
        throw std::runtime_error("net message: unexpected type");
    }
    if (datagram.size() < k_round_listing_header_bytes) {
        throw std::runtime_error("net message: truncated round listing");
    }
    RoundListing listing;
    for (std::size_t i = 0; i < 4; ++i) {
        listing.map_generation |= std::to_integer<std::uint32_t>(datagram[1 + i]) << (8 * i);
    }
    SnapshotSections sections = SnapshotSections::k_agents_only;
    WorldState world = deserializeWorldState(
        std::vector<std::byte>(datagram.begin() + k_round_listing_header_bytes, datagram.end()),
        &sections);
    if (sections != SnapshotSections::k_projectiles || !world.agents.empty() ||
        !world.flags.empty() || !world.rubber_patches.empty()) {
        throw std::runtime_error("net message: a round listing holds only rounds");
    }
    if (toNanos(world.tick) < 0 || toNanos(world.tick) > k_max_listing_tick_ns) {
        throw std::runtime_error("net message: round listing tick out of range");
    }
    listing.tick = world.tick;
    listing.rounds = std::move(world.projectiles);
    return listing;
}

}  // namespace unbound
