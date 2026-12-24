/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/sync/varint.hpp"

namespace unbound {

/// \brief How many seqs past the cumulative ack's gap an ack names one by one.
inline constexpr int k_reliable_ack_mask_bits = 32;

/// \brief What one end of a reliable stream has received: the unit every bundle
///   and every k_inputs datagram carries.
struct ReliableAck {
    /// \brief The stream epoch it speaks of.
    std::uint32_t epoch = 0;
    /// \brief Every seq up to this one has arrived.
    std::uint64_t ack = 0;
    /// \brief Bit i set: seq ack + 2 + i has arrived too. Seq ack + 1 has not.
    std::uint32_t received_mask = 0;
    bool operator==(ReliableAck const&) const = default;
};

/// \brief The most bytes appendReliableAck writes: u32 epoch, a 10-byte and a 5-byte varint.
inline constexpr std::size_t k_reliable_ack_max_bytes = 4 + k_max_varint_bytes + 5;

/// \brief Appends `u32 epoch LE | varint ack | varint received_mask` to `out`.
/// \detail Varints are unsigned LEB128 (sync/varint.hpp): a zero mask takes 1 byte, any other at
///   most 5.
void appendReliableAck(std::vector<std::byte>& out, ReliableAck const& ack);

/// \brief Reads what appendReliableAck wrote, starting at `pos`, and moves `pos` behind it.
/// \detail Bytes behind the unit are left unread.
/// \throws std::runtime_error when bytes are missing, on a malformed varint (as readVarint), or on
///   a mask above 32 bits. `pos` is then unspecified.
[[nodiscard]] ReliableAck readReliableAck(std::span<std::byte const> bytes, std::size_t& pos);

}  // namespace unbound
