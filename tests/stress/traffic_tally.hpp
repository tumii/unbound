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

/// \brief How a received snapshot datagram arrived and decoded.
enum class SnapshotKind : std::uint8_t {
    k_raw_full,
    k_raw_lean,
    k_delta_full,
    k_delta_lean,
    k_undecoded
};
inline constexpr std::size_t k_snapshot_kind_count = 5;

/// \brief The kind of a snapshot datagram of type `type` (k_snapshot or k_delta_snapshot) whose
///   decode gave `sections`, or nullopt when it did not decode: full when
///   (sections & k_full) == k_full, else lean; k_undecoded for nullopt. Pure.
/// \pre type is MessageType::k_snapshot or MessageType::k_delta_snapshot.
[[nodiscard]] SnapshotKind snapshotKind(MessageType type, std::optional<SnapshotSections> sections);

/// \brief Messages and bytes counted for one key.
struct MessageTally {
    std::int64_t messages = 0;
    std::int64_t bytes = 0;
};

/// \brief One stress client's received traffic, as the stress harness summary reports it.
struct TrafficTally {
    std::array<MessageTally, 256> by_type{};        ///< every received message, by its first byte
    std::array<MessageTally, 256> inner_by_type{};  ///< datagrams inside k_reliable envelopes
    /// Byte size of every received snapshot datagram, by SnapshotKind.
    std::array<std::vector<std::size_t>, k_snapshot_kind_count> snapshot_sizes{};
    /// Wire datagrams the received snapshots took, by SnapshotKind.
    std::array<std::int64_t, k_snapshot_kind_count> snapshot_datagrams{};
    std::int64_t snapshots_applied = 0;  ///< snapshots newer than the last one applied
    double max_snapshot_gap_ms = 0.0;    ///< longest wall time between two applied snapshots
    /// Bytes per delta part (head, six sections, tail); --tally only.
    std::array<std::int64_t, k_record_section_count + 2> delta_part_bytes{};
    std::int64_t owner_entry_count = 0;   ///< owner agent entries counted; --tally only
    std::int64_t owner_entry_bytes = 0;   ///< bytes of the owner agent entries; --tally only
    std::int64_t public_entry_count = 0;  ///< other agent entries counted; --tally only
    std::int64_t public_entry_bytes = 0;  ///< bytes of the other agent entries; --tally only

    /// \brief Adds `other` into this: every count, byte sum and part sum added, size vectors
    ///   appended, snapshots_applied added, max_snapshot_gap_ms the larger of the two.
    void merge(TrafficTally const& other);
};

/// \brief The bytes encodeRecordDelta(base, target, AgentEntryCoding::k_fields) spends on each
///   part: index 0 the head body, 1 + s for RecordSection s (its count varint and its entries),
///   k_record_section_count + 1 the tail body.
/// \detail The parts sum to encodeRecordDelta(base, target, k_fields).size(). A part depends only
///   on the same part of base and target, except the agent part, which also depends on both
///   heads (their ticks and sections decide field residuals). Pure.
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
