/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_ack.hpp"

#include <limits>
#include <stdexcept>

namespace unbound {

void appendReliableAck(std::vector<std::byte>& out, ReliableAck const& ack) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((ack.epoch >> (8 * i)) & 0xFFU));
    }
    appendVarint(out, ack.ack);
    appendVarint(out, ack.received_mask);
}

ReliableAck readReliableAck(std::span<std::byte const> bytes, std::size_t& pos) {
    if (pos + 4 > bytes.size()) throw std::runtime_error("net message: truncated reliable ack");
    ReliableAck ack;
    for (int i = 0; i < 4; ++i) {
        ack.epoch |= std::to_integer<std::uint32_t>(bytes[pos++]) << (8 * i);
    }
    ack.ack = readVarint(bytes, pos);
    std::uint64_t const mask = readVarint(bytes, pos);
    if (mask > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("net message: reliable ack mask above 32 bits");
    }
    ack.received_mask = static_cast<std::uint32_t>(mask);
    return ack;
}

}  // namespace unbound
