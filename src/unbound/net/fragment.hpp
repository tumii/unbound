/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace unbound {

/// \brief The largest UDP payload the transport puts on the wire, transport trailer included.
/// \detail Inside the IPv6 minimum MTU less the IPv6 and UDP headers, so no datagram the
///   transport sends needs IP fragmentation on a sane path.
inline constexpr std::size_t k_max_datagram_bytes = 1200;
/// \brief Bytes a transport may append after each datagram's payload: UdpChannel's admission
///   token or host tag.
inline constexpr std::size_t k_transport_trailer_bytes = 8;
/// \brief The largest payload sent as one datagram.
inline constexpr std::size_t k_max_whole_payload_bytes =
    k_max_datagram_bytes - k_transport_trailer_bytes;
/// \brief The first byte of every fragment datagram; no MessageType and no transport tag uses it.
inline constexpr std::byte k_fragment_tag{0xFF};
/// \brief Fragment header: u8 k_fragment_tag, u32 message id (little-endian), u8 index, u8 count.
inline constexpr std::size_t k_fragment_header_bytes = 7;
/// \brief The most payload bytes one fragment carries.
inline constexpr std::size_t k_fragment_chunk_bytes =
    k_max_whole_payload_bytes - k_fragment_header_bytes;
/// \brief The most fragments one message has.
inline constexpr std::size_t k_max_fragments = 64;
/// \brief The largest message fragmentPayload can carry.
inline constexpr std::size_t k_max_message_bytes = k_max_fragments * k_fragment_chunk_bytes;
/// \brief The most incomplete messages one FragmentAssembler holds.
inline constexpr std::size_t k_max_partial_messages = 4;

/// \brief The datagrams that carry `payload` across a datagram link.
/// \detail
///   - `payload.size() > k_max_message_bytes`: empty (nothing is sent; the caller reports the
///   drop).
///   - `payload.size() <= k_max_whole_payload_bytes` and (`payload` empty or `payload[0] !=
///     k_fragment_tag`): one datagram, byte-equal to `payload`.
///   - Otherwise n = ceil(size / k_fragment_chunk_bytes) datagrams (n >= 1). Datagram i is
///     `k_fragment_tag`, `message_id` as u32 little-endian, u8 i, u8 n, then payload bytes
///     [i * k_fragment_chunk_bytes, min(size, (i + 1) * k_fragment_chunk_bytes)); every chunk is
///     non-empty.
///   Every returned datagram is at most k_max_whole_payload_bytes long. Pure.
[[nodiscard]] std::vector<std::vector<std::byte>> fragmentPayload(
    std::span<std::byte const> payload, std::uint32_t message_id);

/// \brief Reassembles the messages fragmentPayload split, for one sending peer.
class FragmentAssembler {
   public:
    /// \brief Takes one received datagram (any transport trailer already removed); returns the
    ///   message it completes, if any.
    /// \detail
    ///   - Empty, or not starting with k_fragment_tag: a whole message, returned unchanged
    ///     (no state change).
    ///   - A fragment shorter than k_fragment_header_bytes + 1, with count 0 or above
    ///     k_max_fragments, with index >= count, or with a chunk longer than
    ///     k_fragment_chunk_bytes: malformed; nullopt; no state change.
    ///   - A fragment whose message id has a partial with a different count: that partial is
    ///     discarded; nullopt.
    ///   - A fragment whose index its partial already holds: nullopt; no state change.
    ///   - A fragment with count 1 whose id has no partial is a whole message: its chunk is
    ///     returned; no state change.
    ///   - Any other fragment of an id without a partial starts one; when k_max_partial_messages
    ///     partials are held already, the partial whose first fragment arrived earliest is
    ///     discarded first.
    ///   - The fragment that gives its partial every index in [0, count) returns the chunks
    ///     concatenated in index order and discards the partial.
    ///   Arrival order is free. A completed id is not remembered: a late duplicate starts a new
    ///   partial that eviction later removes.
    [[nodiscard]] std::optional<std::vector<std::byte>> accept(std::span<std::byte const> datagram);
    /// \brief Incomplete messages held; never above k_max_partial_messages.
    [[nodiscard]] std::size_t partialCount() const;
    /// \brief Discards every partial.
    void clear();

   private:
    /// \brief One incomplete message: its id, fragment count and the chunks received so far.
    struct Partial {
        std::uint32_t id = 0;
        std::uint8_t count = 0;
        std::size_t received = 0;
        std::vector<std::optional<std::vector<std::byte>>> chunks;
    };
    std::vector<Partial> m_partials;  ///< oldest first
};

}  // namespace unbound
