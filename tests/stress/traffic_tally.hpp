/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {

/// \brief A received snapshot datagram's kind for the tally.
enum class SnapshotKind : std::uint8_t {
    /// A k_snapshot_part whose header names a base tick.
    k_part_delta,
    /// A k_snapshot_part against empty records (no base tick).
    k_part_empty_base,
    /// A k_snapshot_part whose header does not decode.
    k_undecoded,
};
inline constexpr std::size_t k_snapshot_kind_count = 3;

/// \brief k_part_delta when `part_has_base`, else k_part_empty_base. Pure.
[[nodiscard]] SnapshotKind snapshotKind(bool part_has_base);

/// \brief Messages and bytes counted for one key.
struct MessageTally {
    std::int64_t messages = 0;
    std::int64_t bytes = 0;
};

/// \brief One stress client's traffic, as the stress harness summary reports it. Everything but
///   sent_by_type is about what it received.
struct TrafficTally {
    std::array<MessageTally, 256> by_type{};        ///< every received message, by its first byte
    std::array<MessageTally, 256> inner_by_type{};  ///< payloads delivered from k_reliable bundles
    /// Every message the client put on its socket (lost ones not among them), by its first byte;
    /// bytes without the transport's token.
    std::array<MessageTally, 256> sent_by_type{};
    /// Entries (payload copies, duplicates included) in the received k_reliable bundles that
    /// decode.
    std::int64_t reliable_entries = 0;
    /// Seqs the client's reliable stream delivered: the summed rise of its deliveredSeq across
    /// each unwrap.
    std::int64_t reliable_seqs = 0;
    /// Payloads the client's reliable stream returned ahead of a missing earlier seq: the summed
    /// rise of its earlyDeliveredCount across each unwrap.
    std::int64_t reliable_early = 0;
    /// Byte size of every received snapshot datagram, by SnapshotKind.
    std::array<std::vector<std::size_t>, k_snapshot_kind_count> snapshot_sizes{};
    /// Wire datagrams the received snapshots took, by SnapshotKind.
    std::array<std::int64_t, k_snapshot_kind_count> snapshot_datagrams{};
    std::int64_t snapshots_applied = 0;  ///< snapshots newer than the last one applied
    double max_snapshot_gap_ms = 0.0;    ///< longest wall time between two applied snapshots
    /// The header `count` of every tick whose part 0 arrived, in arrival order.
    std::vector<std::size_t> parts_per_tick;
    /// Ticks applied from some but not all of their parts.
    std::int64_t partial_applied = 0;
    /// Bytes per delta part (head, six sections, tail); --tally only.
    std::array<std::int64_t, k_record_section_count + 2> delta_part_bytes{};
    std::int64_t owner_entry_count = 0;   ///< owner agent entries counted; --tally only
    std::int64_t owner_entry_bytes = 0;   ///< bytes of the owner agent entries; --tally only
    std::int64_t public_entry_count = 0;  ///< other agent entries counted; --tally only
    std::int64_t public_entry_bytes = 0;  ///< bytes of the other agent entries; --tally only

    /// \brief Adds `other` into this: every count (sent_by_type, reliable_entries,
    ///   reliable_seqs and reliable_early included), byte sum and part sum added, size vectors
    ///   and parts_per_tick appended, snapshots_applied and partial_applied added,
    ///   max_snapshot_gap_ms the larger of the two.
    void merge(TrafficTally const& other);
};

/// \brief The bytes encodeRecordDelta(base, target, AgentEntryCoding::k_fields) spends on each
///   part: index 0 the head body, 1 + s for RecordSection s (its count varint and its entries),
///   k_record_section_count + 1 the tail body.
/// \detail The parts sum to encodeRecordDelta(base, target, k_fields).size(). A part depends only
///   on the same part of base and target, except the agent part, which also depends on both
///   heads (their ticks and sections decide how an agent entry is coded). Pure.
/// \pre base and target satisfy encodeRecordDelta's precondition.
[[nodiscard]] std::array<std::size_t, k_record_section_count + 2> deltaPartBytes(
    SnapshotRecords const& base, SnapshotRecords const& target);

/// \brief The bytes encodeRecordDelta(base, target, k_fields) spends on each entry of `section`,
///   in target order: the entry's key varint and its body.
/// \detail The varint length of the section's record count plus the sum of these equals
///   deltaPartBytes(base, target)[1 + section]. An entry equal to the first base record with its
///   key costs varint length of the key + 1. Pure.
/// \pre as deltaPartBytes.
[[nodiscard]] std::vector<std::size_t> deltaEntryBytes(SnapshotRecords const& base,
                                                       SnapshotRecords const& target,
                                                       RecordSection section);

/// \brief The nearest-rank q-quantile of `values`: the value at 1-based rank ceil(q * n) of the
///   sorted values (rank 1 for q == 0); 0 for empty `values`. Pure.
/// \pre 0 <= q <= 1.
[[nodiscard]] std::size_t nearestRankPercentile(std::vector<std::size_t> values, double q);

}  // namespace unbound
