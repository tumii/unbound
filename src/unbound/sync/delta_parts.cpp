/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/delta_parts.hpp"

#include <cstdint>
#include <utility>

#include "src/unbound/sync/varint.hpp"

namespace unbound {

namespace {

using Bytes = std::vector<std::byte>;

/// \brief The entries [begin, end) of one section.
struct IndexRange {
    std::size_t begin = 0;
    std::size_t end = 0;
};

/// \brief The entries one part holds, and the part's encoded size with them.
struct PartRanges {
    std::array<IndexRange, k_record_section_count> sections;
    std::size_t bytes = 0;
};

/// \brief The number of bytes appendVarint writes for `v`.
std::size_t varintSize(std::uint64_t v) {
    std::size_t n = 1;
    while (v >= 0x80) {
        v >>= 7;
        ++n;
    }
    return n;
}

/// \brief The offset in `section.bytes` at which entry `index` starts; the end of the bytes for
///   the entry count.
/// \pre index <= section.ends.size().
std::size_t entryStart(EncodedSection const& section, std::size_t index) {
    return index == 0 ? 0 : section.ends[index - 1];
}

/// \brief The size of every entry of `entries` as the viewer gets it, in index order.
std::vector<std::size_t> entrySizes(SectionEntries const& entries) {
    std::vector<std::size_t> sizes;
    if (entries.shared == nullptr) return sizes;
    sizes.reserve(entries.shared->ends.size());
    for (std::size_t i = 0; i < entries.shared->ends.size(); ++i)
        sizes.push_back(entryBytes(*entries.shared, i).size());
    for (EntryReplacement const& r : entries.replacements) sizes[r.index] = r.bytes.size();
    return sizes;
}

/// \brief How much `part` grows by one more entry of `entry_bytes` bytes in section `s`.
std::size_t growth(PartRanges const& part, std::size_t s, std::size_t entry_bytes) {
    std::size_t const count = part.sections[s].end - part.sections[s].begin;
    return entry_bytes + varintSize(count + 1) - varintSize(count);
}

/// \brief Adds entry `index` of section `s`, `entry_bytes` bytes long, to `part`.
/// \pre `part` holds no entry of the section yet, or its last one is `index - 1`.
void addEntry(PartRanges& part, std::size_t s, std::size_t index, std::size_t entry_bytes) {
    part.bytes += growth(part, s, entry_bytes);
    IndexRange& range = part.sections[s];
    if (range.begin == range.end) range.begin = index;
    range.end = index + 1;
}

/// \brief Appends the entries `range` of `entries`: runs of shared entries in one copy, and the
///   replacements between them.
void appendRange(Bytes& out, SectionEntries const& entries, IndexRange range) {
    if (range.begin == range.end) return;
    EncodedSection const& shared = *entries.shared;
    auto const append_shared = [&](std::size_t begin, std::size_t end) {
        auto const from = static_cast<std::ptrdiff_t>(entryStart(shared, begin));
        auto const to = static_cast<std::ptrdiff_t>(entryStart(shared, end));
        out.insert(out.end(), shared.bytes.begin() + from, shared.bytes.begin() + to);
    };
    std::size_t next = range.begin;
    for (EntryReplacement const& r : entries.replacements) {
        if (r.index < range.begin || r.index >= range.end) continue;
        append_shared(next, r.index);
        out.insert(out.end(), r.bytes.begin(), r.bytes.end());
        next = r.index + 1;
    }
    append_shared(next, range.end);
}

}  // namespace

std::span<std::byte const> entryBytes(EncodedSection const& section, std::size_t index) {
    std::size_t const start = entryStart(section, index);
    return std::span<std::byte const>(section.bytes).subspan(start, section.ends[index] - start);
}

// ISSUE 26-12-11-85 Snapshot part 0 holds every frame entry unsplit
std::optional<std::vector<std::vector<std::byte>>> packDeltaParts(
    std::span<std::byte const> head_body,
    std::array<SectionEntries, k_record_section_count> const& sections,
    std::span<std::byte const> tail_body, std::size_t max_part_bytes) {
    PartRanges const empty_part{
        .sections = {},
        .bytes = head_body.size() + k_record_section_count * varintSize(0) + tail_body.size()};
    std::vector<PartRanges> parts{empty_part};
    for (RecordSection const frame :
         {RecordSection::k_deployables, RecordSection::k_flags, RecordSection::k_rubber_patches}) {
        auto const s = static_cast<std::size_t>(frame);
        std::vector<std::size_t> const sizes = entrySizes(sections[s]);
        for (std::size_t i = 0; i < sizes.size(); ++i) addEntry(parts[0], s, i, sizes[i]);
    }
    for (RecordSection const movable :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        auto const s = static_cast<std::size_t>(movable);
        std::vector<std::size_t> const sizes = entrySizes(sections[s]);
        for (std::size_t i = 0; i < sizes.size(); ++i) {
            if (parts.back().bytes + growth(parts.back(), s, sizes[i]) > max_part_bytes)
                parts.push_back(empty_part);
            addEntry(parts.back(), s, i, sizes[i]);
        }
    }
    if (parts.size() > k_max_delta_parts) return std::nullopt;
    std::vector<Bytes> out;
    out.reserve(parts.size());
    for (PartRanges const& part : parts) {
        Bytes bytes;
        bytes.reserve(part.bytes);
        bytes.insert(bytes.end(), head_body.begin(), head_body.end());
        for (std::size_t s = 0; s < k_record_section_count; ++s) {
            IndexRange const range = part.sections[s];
            appendVarint(bytes, range.end - range.begin);
            appendRange(bytes, sections[s], range);
        }
        bytes.insert(bytes.end(), tail_body.begin(), tail_body.end());
        out.push_back(std::move(bytes));
    }
    return out;
}

}  // namespace unbound
