/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"

// The messages a delayed spectator receives: runs of host ticks (k_delay_batch), its delay state
// (k_delay_state), and the decoder that rebuilds the recorded world bytes from the runs.
namespace unbound {

/// \brief The most ticks one DelayBatch covers.
inline constexpr std::uint8_t k_delay_batch_max_ticks = 5;
/// \brief The most messages one decoded DelayBatch may hold.
inline constexpr std::size_t k_max_delay_batch_messages = 4096;
/// \brief The longest k_delay_batch datagram a transport carries: what DelayRing cuts a batch's
///   messages to. encodeDelayBatch and decodeDelayBatch do not check it.
inline constexpr std::size_t k_max_delay_batch_bytes = k_max_message_bytes;
/// \brief The sections of a delayed world: a replay world record's.
inline constexpr SnapshotSections k_delay_world_sections =
    SnapshotSections::k_full | SnapshotSections::k_loadouts | SnapshotSections::k_presentation;

/// \brief One datagram the host fed to the match's record, and the batch tick it belongs to.
struct DelayMessage {
    std::uint8_t tick_offset = 0;  ///< 0 = the batch's first tick
    std::vector<std::byte> datagram;
    bool operator==(DelayMessage const&) const = default;
};

/// \brief A run of 1 to k_delay_batch_max_ticks host ticks of the delayed match.
struct DelayBatch {
    std::uint64_t first_tick = 0;  ///< in the ring's ticks, which never restart
    std::uint8_t tick_count = 1;
    std::uint32_t map_generation = 0;
    bool key = false;
    /// The world after the first tick: encodeRecordDelta(base, records, k_fields), `records` being
    /// snapshotRecords(world, k_delay_world_sections, &presentation) and `base` empty for a key,
    /// else the previous batch's records.
    std::vector<std::byte> world_delta;
    std::vector<DelayMessage> messages;  ///< in feed order, tick_offset non-decreasing
    bool operator==(DelayBatch const&) const = default;
};

/// \brief A k_delay_batch datagram: the type byte, `varint first_tick`, `u8 tick_count`,
///   `varint map_generation`, `u8 key` (0/1), `varint` length and bytes of world_delta, `varint`
///   message count, then per message `u8 tick_offset`, `varint` length, bytes.
/// \detail world_delta and the message datagrams are carried as opaque bytes; either may be empty.
/// \pre 1 <= tick_count <= k_delay_batch_max_ticks; every tick_offset < tick_count, non-decreasing;
///   at most k_max_delay_batch_messages messages.
[[nodiscard]] std::vector<std::byte> encodeDelayBatch(DelayBatch const& batch);

/// \brief The inverse of encodeDelayBatch.
/// \throws std::runtime_error ("net message: ...") on an empty datagram, another type byte, a
///   truncated field, a length past the end, a tick_count, key byte, tick_offset (at or above
///   tick_count, or below the previous message's) or message count outside the precondition, a
///   map_generation above UINT32_MAX, or bytes after the last message; std::runtime_error as
///   readVarint on a varint that is complete but malformed. Every length is checked before it is
///   allocated.
[[nodiscard]] DelayBatch decodeDelayBatch(std::vector<std::byte> const& datagram);

/// \brief Whether the recipient watches delayed, and by how much.
struct DelayStateData {
    bool delayed = false;
    std::uint16_t delay_s = 0;  ///< the server's spectator delay; also sent when not delayed
    /// Whole seconds (rounded up) until the first batch is due; 0 when one is due already or when
    /// not delayed. What the client counts down from while it has no picture.
    std::uint16_t starts_in_s = 0;
    bool operator==(DelayStateData const&) const = default;
};

/// \brief A k_delay_state datagram: the type byte, `u8 delayed` (0/1), `u16 delay_s`,
///   `u16 starts_in_s`, little-endian.
[[nodiscard]] std::vector<std::byte> encodeDelayState(DelayStateData const& state);

/// \brief The inverse of encodeDelayState.
/// \throws std::runtime_error ("net message: ...") on an empty datagram, another type byte, a size
///   other than 6 bytes or a delayed byte above 1.
[[nodiscard]] DelayStateData decodeDelayState(std::vector<std::byte> const& datagram);

/// \brief Rebuilds the recorded world bytes from batches fed in order.
class DelayWorldDecoder {
   public:
    /// \brief `batch`'s world as serializeWorldState(world, k_delay_world_sections,
    ///   &presentation) wrote it (a replay's k_world_key payload).
    /// \detail nullopt, with the state unchanged, for a non-key batch that does not continue the
    ///   last decoded one: before any key, or when its first_tick is not the last batch's
    ///   first_tick + tick_count. A key is decoded whatever came before it and starts the chain
    ///   anew. Reads first_tick, tick_count, key and world_delta only.
    /// \throws std::runtime_error when the delta does not decode (decodeRecordDelta); the state is
    ///   then unchanged.
    [[nodiscard]] std::optional<std::vector<std::byte>> feed(DelayBatch const& batch);

   private:
    std::optional<SnapshotRecords> m_records;
    std::uint64_t m_next_tick = 0;
};

}  // namespace unbound
