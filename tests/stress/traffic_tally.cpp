#include "tests/stress/traffic_tally.hpp"

#include <algorithm>
#include <cmath>

#include "src/unbound/sync/record_delta.hpp"

namespace unbound {

namespace {
// encodeRecordDelta writes one byte for each empty part, so a delta with a single non-empty part
// spends this many bytes on the other parts.
constexpr std::size_t k_empty_other_parts_bytes = k_record_section_count + 1;
}  // namespace

SnapshotKind snapshotKind(MessageType type, std::optional<SnapshotSections> sections) {
    if (!sections) return SnapshotKind::k_undecoded;
    bool const full = (*sections & SnapshotSections::k_full) == SnapshotSections::k_full;
    if (type == MessageType::k_snapshot) {
        return full ? SnapshotKind::k_raw_full : SnapshotKind::k_raw_lean;
    }
    return full ? SnapshotKind::k_delta_full : SnapshotKind::k_delta_lean;
}

void TrafficTally::merge(TrafficTally const& other) {
    for (std::size_t i = 0; i < by_type.size(); ++i) {
        by_type[i].messages += other.by_type[i].messages;
        by_type[i].bytes += other.by_type[i].bytes;
        inner_by_type[i].messages += other.inner_by_type[i].messages;
        inner_by_type[i].bytes += other.inner_by_type[i].bytes;
    }
    for (std::size_t k = 0; k < k_snapshot_kind_count; ++k) {
        snapshot_sizes[k].insert(snapshot_sizes[k].end(), other.snapshot_sizes[k].begin(),
                                 other.snapshot_sizes[k].end());
        snapshot_datagrams[k] += other.snapshot_datagrams[k];
    }
    snapshots_applied += other.snapshots_applied;
    max_snapshot_gap_ms = std::max(max_snapshot_gap_ms, other.max_snapshot_gap_ms);
    for (std::size_t i = 0; i < delta_part_bytes.size(); ++i) {
        delta_part_bytes[i] += other.delta_part_bytes[i];
    }
    owner_entry_count += other.owner_entry_count;
    owner_entry_bytes += other.owner_entry_bytes;
    public_entry_count += other.public_entry_count;
    public_entry_bytes += other.public_entry_bytes;
}

std::array<std::size_t, k_record_section_count + 2> deltaPartBytes(SnapshotRecords const& base,
                                                                   SnapshotRecords const& target) {
    std::array<std::size_t, k_record_section_count + 2> parts{};
    SnapshotRecords base_head;
    SnapshotRecords target_head;
    base_head.head = base.head;
    target_head.head = target.head;
    parts[0] = encodeRecordDelta(base_head, target_head).size() - k_empty_other_parts_bytes;
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        SnapshotRecords base_section;
        SnapshotRecords target_section;
        base_section.sections[s] = base.sections[s];
        target_section.sections[s] = target.sections[s];
        parts[1 + s] =
            encodeRecordDelta(base_section, target_section).size() - k_empty_other_parts_bytes;
    }
    SnapshotRecords base_tail;
    SnapshotRecords target_tail;
    base_tail.tail = base.tail;
    target_tail.tail = target.tail;
    parts[k_record_section_count + 1] =
        encodeRecordDelta(base_tail, target_tail).size() - k_empty_other_parts_bytes;
    return parts;
}

std::vector<std::size_t> deltaEntryBytes(SnapshotRecords const& base, SnapshotRecords const& target,
                                         RecordSection section) {
    auto const s = static_cast<std::size_t>(section);
    SnapshotRecords base_section;
    base_section.sections[s] = base.sections[s];
    std::vector<std::size_t> entries;
    entries.reserve(target.sections[s].size());
    for (SnapshotRecord const& record : target.sections[s]) {
        SnapshotRecords target_one;
        target_one.sections[s].push_back(record);
        entries.push_back(encodeRecordDelta(base_section, target_one).size() -
                          k_empty_other_parts_bytes - 1);
    }
    return entries;
}

std::size_t nearestRankPercentile(std::vector<std::size_t> values, double q) {
    if (values.empty()) return 0;
    std::sort(values.begin(), values.end());
    double const exact = q * static_cast<double>(values.size());
    auto rank = static_cast<std::size_t>(std::ceil(exact - 1e-9));
    rank = std::clamp<std::size_t>(rank, 1, values.size());
    return values[rank - 1];
}

}  // namespace unbound
