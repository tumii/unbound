/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/record_delta_oracle.hpp"

#include <algorithm>
#include <array>
#include <stdexcept>
#include <utility>

#include "src/unbound/sync/delta_parts.hpp"
#include "src/unbound/sync/varint.hpp"

namespace unbound {

namespace {

using Bytes = std::vector<std::byte>;

/// \brief The encoded entries (key varint and body) of every section of `target` against `base`,
///   indexed by RecordSection and in target order.
std::vector<std::vector<Bytes>> encodeEntries(SnapshotRecords const& base,
                                              SnapshotRecords const& target,
                                              AgentEntryCoding agent_coding) {
    std::vector<std::vector<Bytes>> entries(k_record_section_count);
    std::optional<RecordHeads> const heads = readRecordHeads(base.head, target.head);
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        for (SnapshotRecord const& r : target.sections[s]) {
            auto const b = std::ranges::find(base.sections[s], r.key, &SnapshotRecord::key);
            appendRecordEntry(entries[s].emplace_back(), static_cast<RecordSection>(s),
                              b == base.sections[s].end() ? nullptr : &*b, r, agent_coding, heads);
        }
    }
    return entries;
}

/// \brief The number of bytes appendVarint writes for `v`.
std::size_t varintSize(std::uint64_t v) {
    std::size_t n = 1;
    while (v >= 0x80) {
        v >>= 7;
        ++n;
    }
    return n;
}

}  // namespace

SnapshotRecords viewerRecords(SharedSnapshot const& snapshot, std::optional<std::uint64_t> viewer) {
    SnapshotRecords records = snapshot.records;
    if (!viewer) return records;
    auto const owner = std::ranges::find(snapshot.owners, *viewer, &SnapshotRecord::key);
    if (owner != snapshot.owners.end()) {
        std::vector<SnapshotRecord>& agents =
            records.sections[static_cast<std::size_t>(RecordSection::k_agents)];
        auto const agent = std::ranges::find(agents, *viewer, &SnapshotRecord::key);
        if (agent != agents.end()) *agent = *owner;
    }
    auto const own = std::ranges::find(snapshot.own_rounds, *viewer, &ViewerRounds::viewer);
    if (own != snapshot.own_rounds.end()) {
        std::vector<SnapshotRecord>& projectiles =
            records.sections[static_cast<std::size_t>(RecordSection::k_projectiles)];
        projectiles.insert(projectiles.end(), own->records.begin(), own->records.end());
    }
    return records;
}

std::vector<std::vector<std::byte>> encodeRecordDeltaParts(SnapshotRecords const& base,
                                                           SnapshotRecords const& target,
                                                           AgentEntryCoding agent_coding,
                                                           std::size_t max_part_bytes) {
    std::vector<std::vector<Bytes>> const entries = encodeEntries(base, target, agent_coding);
    Bytes head_body;
    appendRecordBody(head_body, base.head, target.head);
    Bytes first_tail_body;
    appendRecordBody(first_tail_body, base.tail, target.tail);
    Bytes other_tail_body;
    appendRecordBody(other_tail_body, base.tail, Bytes{});
    struct Part {
        std::array<std::vector<Bytes const*>, k_record_section_count> sections;
        std::size_t entry_bytes = 0;
    };
    std::vector<Part> parts(1);
    auto const size_with = [&](std::size_t index, Part const& part, std::size_t extra_section,
                               std::size_t extra_bytes) {
        std::size_t n = head_body.size() + part.entry_bytes + extra_bytes +
                        (index == 0 ? first_tail_body : other_tail_body).size();
        for (std::size_t s = 0; s < k_record_section_count; ++s)
            n += varintSize(part.sections[s].size() + (s == extra_section ? 1 : 0));
        return n;
    };
    auto const add = [](Part& part, std::size_t s, Bytes const& e) {
        part.sections[s].push_back(&e);
        part.entry_bytes += e.size();
    };
    for (RecordSection const frame :
         {RecordSection::k_deployables, RecordSection::k_flags, RecordSection::k_rubber_patches}) {
        auto const s = static_cast<std::size_t>(frame);
        for (Bytes const& e : entries[s]) add(parts[0], s, e);
    }
    for (RecordSection const movable :
         {RecordSection::k_agents, RecordSection::k_projectiles, RecordSection::k_explosions}) {
        auto const s = static_cast<std::size_t>(movable);
        for (Bytes const& e : entries[s]) {
            if (size_with(parts.size() - 1, parts.back(), s, e.size()) > max_part_bytes)
                parts.emplace_back();
            add(parts.back(), s, e);
        }
    }
    if (parts.size() > k_max_delta_parts)
        throw std::length_error("encodeRecordDeltaParts: more than 255 parts");
    std::vector<Bytes> out;
    out.reserve(parts.size());
    for (std::size_t i = 0; i < parts.size(); ++i) {
        Bytes bytes = head_body;
        for (std::vector<Bytes const*> const& section : parts[i].sections) {
            appendVarint(bytes, section.size());
            for (Bytes const* e : section) bytes.insert(bytes.end(), e->begin(), e->end());
        }
        Bytes const& tail = i == 0 ? first_tail_body : other_tail_body;
        bytes.insert(bytes.end(), tail.begin(), tail.end());
        out.push_back(std::move(bytes));
    }
    return out;
}

}  // namespace unbound
