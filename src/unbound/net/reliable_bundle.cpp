/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/reliable_bundle.hpp"

#include <limits>
#include <span>
#include <stdexcept>

namespace unbound {

namespace {

/// \brief Throws unless `datagram` starts with the k_reliable type byte and holds the epoch.
void requireBundleHeader(std::vector<std::byte> const& datagram) {
    if (datagram.size() < 5) throw std::runtime_error("net message: truncated reliable bundle");
    if (datagram[0] != static_cast<std::byte>(MessageType::k_reliable)) {
        throw std::runtime_error("net message: not a reliable bundle");
    }
}

/// \brief The little-endian u32 at `bytes[pos]`.
/// \pre `bytes` holds 4 bytes from `pos` on.
std::uint32_t readEpoch(std::span<std::byte const> bytes, std::size_t pos) {
    std::uint32_t epoch = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        epoch |= std::to_integer<std::uint32_t>(bytes[pos + i]) << (8 * i);
    }
    return epoch;
}

}  // namespace

void appendReliableAck(std::vector<std::byte>& out, ReliableAck const& ack) {
    for (int i = 0; i < 4; ++i) {
        out.push_back(static_cast<std::byte>((ack.epoch >> (8 * i)) & 0xFFU));
    }
    appendVarint(out, ack.ack);
    appendVarint(out, ack.received_mask);
}

ReliableAck readReliableAck(std::span<std::byte const> bytes, std::size_t& pos) {
    if (pos + 4 > bytes.size()) throw std::runtime_error("net message: truncated reliable ack");
    ReliableAck ack{.epoch = readEpoch(bytes, pos)};
    pos += 4;
    ack.ack = readVarint(bytes, pos);
    std::uint64_t const mask = readVarint(bytes, pos);
    if (mask > std::numeric_limits<std::uint32_t>::max()) {
        throw std::runtime_error("net message: reliable ack mask above 32 bits");
    }
    ack.received_mask = static_cast<std::uint32_t>(mask);
    return ack;
}

std::vector<std::byte> encodeReliableBundle(ReliableBundle const& bundle) {
    std::vector<std::byte> out;
    out.push_back(static_cast<std::byte>(MessageType::k_reliable));
    appendReliableAck(
        out, ReliableAck{
                 .epoch = bundle.epoch, .ack = bundle.ack, .received_mask = bundle.received_mask});
    appendVarint(out, bundle.entries.size());
    std::uint64_t previous = 0;
    for (ReliableEntry const& entry : bundle.entries) {
        appendVarint(out, entry.seq - previous);
        previous = entry.seq;
        appendVarint(
            out, (static_cast<std::uint64_t>(entry.bytes.size()) << 1) | (entry.more ? 1U : 0U));
        out.insert(out.end(), entry.bytes.begin(), entry.bytes.end());
    }
    return out;
}

ReliableBundle decodeReliableBundle(std::vector<std::byte> const& datagram) {
    requireBundleHeader(datagram);
    std::span<std::byte const> const bytes(datagram);
    std::size_t pos = 1;
    ReliableAck const ack = readReliableAck(bytes, pos);
    ReliableBundle bundle{.epoch = ack.epoch, .ack = ack.ack, .received_mask = ack.received_mask};
    std::uint64_t const count = readVarint(bytes, pos);
    std::uint64_t previous = 0;
    for (std::uint64_t i = 0; i < count; ++i) {
        std::uint64_t const seq_field = readVarint(bytes, pos);
        if (seq_field == 0) throw std::runtime_error("net message: reliable seq not increasing");
        if (seq_field > std::numeric_limits<std::uint64_t>::max() - previous) {
            throw std::runtime_error("net message: reliable seq past UINT64_MAX");
        }
        previous += seq_field;
        std::uint64_t const length_field = readVarint(bytes, pos);
        std::uint64_t const length = length_field >> 1;
        if (length > bytes.size() - pos) {
            throw std::runtime_error("net message: reliable entry runs past the datagram");
        }
        auto const begin = datagram.begin() + static_cast<std::ptrdiff_t>(pos);
        bundle.entries.push_back(ReliableEntry{
            .seq = previous,
            .more = (length_field & 1U) != 0,
            .bytes = std::vector<std::byte>(begin, begin + static_cast<std::ptrdiff_t>(length)),
        });
        pos += static_cast<std::size_t>(length);
    }
    if (pos != bytes.size()) throw std::runtime_error("net message: bytes after reliable bundle");
    return bundle;
}

std::uint32_t decodeReliableBundleEpoch(std::vector<std::byte> const& datagram) {
    requireBundleHeader(datagram);
    return readEpoch(datagram, 1);
}

}  // namespace unbound
