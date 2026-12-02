/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace unbound {

/// \brief One serialized element of a snapshot section and the key that identifies it across
///   snapshots (see snapshotRecords for which key each section uses).
struct SnapshotRecord {
    std::uint64_t key = 0;
    std::vector<std::byte> bytes;
    bool operator==(SnapshotRecord const&) const = default;
};

/// \brief The keyed sections of a serialized WorldState, in wire order.
enum class RecordSection : std::uint8_t {
    k_agents,
    k_projectiles,
    k_explosions,
    k_deployables,
    k_flags,
    k_rubber_patches,
};
/// \brief Number of RecordSection values.
inline constexpr std::size_t k_record_section_count = 6;

/// \brief A serialized WorldState cut into records: `head` (the bytes before the agent count),
///   each section's records in state order (indexed by RecordSection), and `tail` (the bytes after
///   the last rubber patch).
struct SnapshotRecords {
    std::vector<std::byte> head;
    std::array<std::vector<SnapshotRecord>, k_record_section_count> sections;
    std::vector<std::byte> tail;
    bool operator==(SnapshotRecords const&) const = default;
};

/// \brief The bytes the records stand for: `head`, then for each section in RecordSection order
///   its record count as `u32` little-endian followed by its records' bytes in order, then `tail`.
///   Keys are not written. Default-constructed records give 24 zero bytes.
[[nodiscard]] std::vector<std::byte> joinSnapshotRecords(SnapshotRecords const& records);

}  // namespace unbound
