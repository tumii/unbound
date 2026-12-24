/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/snapshot_groups.hpp"

#include <algorithm>
#include <unordered_map>
#include <utility>

#include "src/unbound/sync/record_delta.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

namespace {

constexpr SnapshotSections k_full_sections = SnapshotSections::k_full | k_network_sections;
constexpr SnapshotSections k_lean_sections = SnapshotSections::k_deployables | k_network_sections;
static_assert(agentLayoutSections(k_full_sections) == agentLayoutSections(k_lean_sections),
              "agent entries are shared between full and lean snapshots");

constexpr std::array k_base_sections = {RecordSection::k_agents, RecordSection::k_deployables,
                                        RecordSection::k_flags, RecordSection::k_rubber_patches};
constexpr std::array k_rounds_sections = {RecordSection::k_projectiles,
                                          RecordSection::k_explosions};

/// \brief The records of `section` in `records`.
std::vector<SnapshotRecord> const& sectionOf(SnapshotRecords const& records,
                                             RecordSection section) {
    return records.sections[static_cast<std::size_t>(section)];
}

/// \brief The first record of `records` with `key`, or null.
SnapshotRecord const* findRecord(std::vector<SnapshotRecord> const& records, std::uint64_t key) {
    auto const it = std::ranges::find(records, key, &SnapshotRecord::key);
    return it == records.end() ? nullptr : &*it;
}

/// \brief The heads the agent entries of `target` against `source` are encoded with; nullopt when
///   `source` is null.
/// \detail The full heads stand for every kind: they differ from the lean ones only in bits no
///   agent entry reads (agentLayoutSections).
std::optional<RecordHeads> agentHeads(SharedSnapshot const* source, SharedSnapshot const& target) {
    if (source == nullptr) return std::nullopt;
    return readRecordHeads(source->full.head, target.full.head);
}

/// \brief Every entry of `section` of `target` against the public records of `source` (null:
///   against nothing).
EncodedSection encodeSection(SharedSnapshot const* source, SharedSnapshot const& target,
                             RecordSection section, std::optional<RecordHeads> const& heads) {
    std::unordered_map<std::uint64_t, SnapshotRecord const*> first;
    if (source != nullptr) {
        std::vector<SnapshotRecord> const& base = sectionOf(source->full, section);
        first.reserve(base.size());
        for (SnapshotRecord const& r : base) first.try_emplace(r.key, &r);
    }
    std::vector<SnapshotRecord> const& records = sectionOf(target.full, section);
    EncodedSection encoded;
    encoded.ends.reserve(records.size());
    for (SnapshotRecord const& r : records) {
        auto const it = first.find(r.key);
        appendRecordEntry(encoded.bytes, section, it == first.end() ? nullptr : it->second, r,
                          AgentEntryCoding::k_fields, heads);
        encoded.ends.push_back(encoded.bytes.size());
    }
    return encoded;
}

}  // namespace

SharedSnapshot makeSharedSnapshot(WorldState const& state, std::span<std::uint64_t const> viewers) {
    SharedSnapshot shared{.tick_ns = toNanos(state.tick),
                          .full = snapshotRecords(state, k_full_sections),
                          .lean_head = {},
                          .owners = {}};
    shared.lean_head = narrowedRecords(shared.full, k_lean_sections).head;
    for (std::uint64_t const id : viewers) {
        if (std::optional<SnapshotRecord> owner = ownerAgentRecord(state, k_full_sections, id))
            shared.owners.push_back(std::move(*owner));
    }
    return shared;
}

SnapshotGroups::SnapshotGroups(SharedSnapshot const& target) : m_target(target) {}

SnapshotGroups::Block const& SnapshotGroups::blockFor(std::vector<Block>& blocks,
                                                      SharedSnapshot const* source,
                                                      std::span<RecordSection const> covered) {
    auto const known = std::ranges::find(blocks, source, &Block::source);
    if (known != blocks.end()) return *known;
    Block block{.source = source, .sections = {}};
    std::optional<RecordHeads> const heads = agentHeads(source, m_target);
    std::size_t encoded = 0;
    for (RecordSection const section : covered) {
        EncodedSection& entries = block.sections[static_cast<std::size_t>(section)];
        entries = encodeSection(source, m_target, section, heads);
        encoded += entries.ends.size();
    }
    blocks.push_back(std::move(block));
    m_entries_encoded += encoded;
    return blocks.back();
}

std::vector<EntryReplacement> SnapshotGroups::viewerEntries(
    std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base) {
    SnapshotRecord const* const target_owner =
        viewer ? findRecord(m_target.owners, *viewer) : nullptr;
    SnapshotRecord const* const base_owner =
        base && base->viewer ? findRecord(base->snapshot.owners, *base->viewer) : nullptr;
    std::optional<RecordHeads> const heads = agentHeads(base ? &base->snapshot : nullptr, m_target);
    std::vector<SnapshotRecord> const& agents = sectionOf(m_target.full, RecordSection::k_agents);
    std::vector<EntryReplacement> entries;
    auto const add = [&](std::uint64_t key) {
        SnapshotRecord const* const shared = findRecord(agents, key);
        if (shared == nullptr) return;
        SnapshotRecord const& to =
            target_owner != nullptr && target_owner->key == key ? *target_owner : *shared;
        SnapshotRecord const* from = nullptr;
        if (base_owner != nullptr && base_owner->key == key) {
            from = base_owner;
        } else if (base) {
            from = findRecord(sectionOf(base->snapshot.full, RecordSection::k_agents), key);
        }
        EntryReplacement& entry = entries.emplace_back();
        entry.index = static_cast<std::size_t>(shared - agents.data());
        appendRecordEntry(entry.bytes, RecordSection::k_agents, from, to,
                          AgentEntryCoding::k_fields, heads);
        ++m_entries_encoded;
    };
    if (target_owner != nullptr) add(target_owner->key);
    if (base_owner != nullptr && (target_owner == nullptr || target_owner->key != base_owner->key))
        add(base_owner->key);
    std::ranges::sort(entries, {}, &EntryReplacement::index);
    return entries;
}

std::optional<std::vector<std::vector<std::byte>>> SnapshotGroups::parts(
    bool full, std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base,
    std::size_t max_part_bytes) {
    std::array<SectionEntries, k_record_section_count> sections;
    auto const share = [&sections](Block const& block, std::span<RecordSection const> covered) {
        for (RecordSection const section : covered) {
            auto const s = static_cast<std::size_t>(section);
            sections[s].shared = &block.sections[s];
        }
    };
    share(blockFor(m_base_blocks, base ? &base->snapshot : nullptr, k_base_sections),
          k_base_sections);
    if (full) {
        SharedSnapshot const* rounds = nullptr;
        if (base) rounds = base->rounds == nullptr && base->full ? &base->snapshot : base->rounds;
        share(blockFor(m_rounds_blocks, rounds, k_rounds_sections), k_rounds_sections);
    }
    sections[static_cast<std::size_t>(RecordSection::k_agents)].replacements =
        viewerEntries(viewer, base);
    std::vector<std::byte> const no_base_head;
    std::vector<std::byte> const& base_head = !base        ? no_base_head
                                              : base->full ? base->snapshot.full.head
                                                           : base->snapshot.lean_head;
    std::vector<std::byte> head_body;
    appendRecordBody(head_body, base_head, full ? m_target.full.head : m_target.lean_head);
    std::vector<std::byte> tail_body;
    appendRecordBody(tail_body, {}, {});
    return packDeltaParts(head_body, sections, tail_body, max_part_bytes);
}

std::size_t SnapshotGroups::entriesEncoded() const { return m_entries_encoded; }

}  // namespace unbound
