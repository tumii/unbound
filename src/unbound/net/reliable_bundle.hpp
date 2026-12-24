/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {

/// \brief How many seqs past the cumulative ack's gap an ack names one by one.
inline constexpr int k_reliable_ack_mask_bits = 32;

/// \brief What one end of a reliable stream has received: the unit every bundle carries.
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

/// \brief Bytes a bundle spends before its first entry, at most: type byte, the ack unit
///   (k_reliable_ack_max_bytes) and a count varint of at most 2 bytes (count below 2^14).
inline constexpr std::size_t k_reliable_bundle_header_max_bytes = 1 + k_reliable_ack_max_bytes + 2;
/// \brief Bytes one entry spends besides its payload bytes, at most: the seq varint and a length
///   varint of at most 2 bytes (len at most 8191).
inline constexpr std::size_t k_reliable_entry_overhead_max_bytes = k_max_varint_bytes + 2;
/// \brief The most bytes a bundle holding one entry adds to that entry's payload bytes.
inline constexpr std::size_t k_reliable_single_payload_overhead_bytes =
    k_reliable_bundle_header_max_bytes + k_reliable_entry_overhead_max_bytes;
// ISSUE 26-12-12-05 Chunk the raw Welcome and snapshot part 0
/// \brief The largest payload (or chunk) a bundle of k_max_whole_payload_bytes carries alone.
inline constexpr std::size_t k_reliable_chunk_bytes =
    k_max_whole_payload_bytes - k_reliable_single_payload_overhead_bytes;

/// \brief One payload copy in a bundle: its seq, whether the payload continues in seq + 1, and
///   its bytes.
struct ReliableEntry {
    std::uint64_t seq = 0;
    bool more = false;
    std::vector<std::byte> bytes;
    bool operator==(ReliableEntry const&) const = default;
};

/// \brief One k_reliable datagram: the sender's ack unit (ReliableAck) and the payload copies it
///   carries (possibly none: a bare ack).
struct ReliableBundle {
    std::uint32_t epoch = 0;
    std::uint64_t ack = 0;
    std::vector<ReliableEntry> entries;
    /// \brief See ReliableAck::received_mask. On the wire it comes before the entries.
    std::uint32_t received_mask = 0;
    bool operator==(ReliableBundle const&) const = default;
};

/// \brief A complete k_reliable datagram: `u8 type | u32 epoch LE | varint ack | varint
///   received_mask | varint count`, then per entry `varint seq_field | varint (len << 1 | more) |
///   len bytes`, where seq_field is the first entry's seq and every later entry's seq minus the
///   previous entry's. The three fields after the type byte are appendReliableAck's.
/// \pre Entry seqs strictly increase and the first is at least 1.
/// \detail Varints are unsigned LEB128 (sync/varint.hpp). Its size is at most
///   k_reliable_bundle_header_max_bytes + the sum over entries of
///   (k_reliable_entry_overhead_max_bytes + bytes.size()) whenever there are fewer than 2^14
///   entries of at most 8191 bytes each. decodeReliableBundle(encodeReliableBundle(b)) == b for
///   every b meeting the precondition.
[[nodiscard]] std::vector<std::byte> encodeReliableBundle(ReliableBundle const& bundle);

/// \brief The bundle encodeReliableBundle wrote.
/// \throws std::runtime_error on a malformed varint (as readVarint), and with "net message: ..." on
///   a type byte other than k_reliable, fewer than 5 bytes, a received_mask above 32 bits, a first
///   seq of 0, a seq delta of 0, a seq past UINT64_MAX, an entry whose length runs past the
///   datagram, or bytes after the last entry.
[[nodiscard]] ReliableBundle decodeReliableBundle(std::vector<std::byte> const& datagram);

/// \brief The epoch of a k_reliable datagram (bytes 1..4, little-endian), without decoding the
///   rest.
/// \throws std::runtime_error on a type byte other than k_reliable or fewer than 5 bytes.
[[nodiscard]] std::uint32_t decodeReliableBundleEpoch(std::vector<std::byte> const& datagram);

}  // namespace unbound
