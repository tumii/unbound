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
    k_undecoded,
    /// A k_snapshot_part whose header names a base tick.
    k_part_delta,
    /// A k_snapshot_part against empty records (no base tick).
    k_part_empty_base,
};
inline constexpr std::size_t k_snapshot_kind_count = 7;

/// \brief The tally kind of a snapshot datagram: for k_snapshot_part, k_part_delta when
///   `part_has_base` is true, else k_part_empty_base (`sections` is ignored); for k_snapshot and
///   k_delta_snapshot, raw or delta by type, full when `(sections & k_full) == k_full`, else
///   lean, and k_undecoded when `sections` is nullopt (it did not decode). Pure.
/// \pre type is k_snapshot, k_delta_snapshot or k_snapshot_part; part_has_base has a value
///   exactly when type is k_snapshot_part.
[[nodiscard]] SnapshotKind snapshotKind(MessageType type, std::optional<SnapshotSections> sections,
                                        std::optional<bool> part_has_base = std::nullopt);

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

    /// \brief Adds `other` into this: every count, byte sum and part sum added, size vectors
    ///   and parts_per_tick appended, snapshots_applied and partial_applied added,
    ///   max_snapshot_gap_ms the larger of the two.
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
