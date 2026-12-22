/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/spectator_message.hpp"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <stdexcept>
#include <string>
#include <utility>

#include "src/unbound/net/messages.hpp"

namespace unbound {

namespace {

/// \brief The byte at `pos`, advancing `pos`.
/// \throws std::runtime_error when `pos` is at the end.
std::uint8_t readByte(std::vector<std::byte> const& datagram, std::size_t& pos) {
    if (pos >= datagram.size()) throw std::runtime_error("net message: truncated spectator list");
    return std::to_integer<std::uint8_t>(datagram[pos++]);
}

}  // namespace

std::vector<std::byte> encodeSpectators(SpectatorList const& list) {
    std::vector<std::byte> out{static_cast<std::byte>(MessageType::k_spectators),
                               static_cast<std::byte>(list.total),
                               static_cast<std::byte>(list.names.size())};
    for (std::string const& name : list.names) {
        out.push_back(static_cast<std::byte>(name.size()));
        std::ranges::transform(name, std::back_inserter(out),
                               [](char c) { return static_cast<std::byte>(c); });
    }
    return out;
}

SpectatorList decodeSpectators(std::vector<std::byte> const& datagram) {
    if (messageType(datagram) != MessageType::k_spectators) {
        throw std::runtime_error("net message: unexpected type");
    }
    std::size_t pos = 1;
    SpectatorList list;
    list.total = readByte(datagram, pos);
    std::uint8_t const name_count = readByte(datagram, pos);
    if (name_count > k_max_listed_spectators || name_count > list.total) {
        throw std::runtime_error("net message: too many spectator names");
    }
    list.names.reserve(name_count);
    for (std::uint8_t i = 0; i < name_count; ++i) {
        std::uint8_t const length = readByte(datagram, pos);
        if (length > k_max_player_name_bytes) {
            throw std::runtime_error("net message: spectator name too long");
        }
        std::string name;
        name.reserve(length);
        for (std::uint8_t k = 0; k < length; ++k) {
            name.push_back(static_cast<char>(readByte(datagram, pos)));
        }
        list.names.push_back(std::move(name));
    }
    return list;
}

}  // namespace unbound
