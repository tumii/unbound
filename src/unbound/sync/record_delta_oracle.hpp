/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/sync/record_delta.hpp"
#include "src/unbound/sync/snapshot_groups.hpp"
#include "src/unbound/sync/snapshot_records.hpp"

namespace unbound {

/// \brief The records `viewer` is sent of `snapshot` (SharedSnapshot's \detail), as a plain copy.
[[nodiscard]] SnapshotRecords viewerRecords(SharedSnapshot const& snapshot, bool full,
                                            std::optional<std::uint64_t> viewer);

/// \brief `target` as delta parts against `base`, encoded for one viewer alone: the reference for
///   SnapshotGroups::parts. Slow and simple.
/// \detail Every part P[i] is `encodeRecordDelta(base, S[i], agent_coding)`; S[i] has the target's
///   head, the target's tail for i == 0 and an empty one otherwise, and the entries the rule of
///   packDeltaParts puts into part i. Returns at least one part.
/// \throws std::length_error when there would be more than k_max_delta_parts parts.
[[nodiscard]] std::vector<std::vector<std::byte>> encodeRecordDeltaParts(
    SnapshotRecords const& base, SnapshotRecords const& target, AgentEntryCoding agent_coding,
    std::size_t max_part_bytes);

}  // namespace unbound
