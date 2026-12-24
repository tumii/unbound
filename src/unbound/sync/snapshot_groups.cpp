/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/sync/snapshot_groups.hpp"

#include <algorithm>
#include <unordered_map>
#include <utility>

#include "src/unbound/sync/record_delta.hpp"
#include "unbound/common/units.hpp"
#include "unbound/kinematics/remote_round.hpp"
#include "unbound/state/projectile.hpp"

namespace unbound {

namespace {

/// \brief The records of `section` in `records`.
std::vector<SnapshotRecord> const& sectionOf(SnapshotRecords const& records,
                                             RecordSection section) {
    return records.sections[static_cast<std::size_t>(section)];
}

/// \brief The first record of `records` with `key`, or null.
SnapshotRecord const* findRecord(std::span<SnapshotRecord const> records, std::uint64_t key) {
    auto const it = std::ranges::find(records, key, &SnapshotRecord::key);
    return it == records.end() ? nullptr : &*it;
}

/// \brief The records of `viewer`'s own rounds in `snapshot`; empty when it has none.
std::span<SnapshotRecord const> ownRoundsOf(SharedSnapshot const& snapshot,
                                            std::optional<std::uint64_t> viewer) {
    if (!viewer) return {};
    auto const it = std::ranges::find(snapshot.own_rounds, *viewer, &ViewerRounds::viewer);
    if (it == snapshot.own_rounds.end()) return {};
    return it->records;
}

/// \brief The heads the agent entries of `target` against `source` (null: against nothing) are
///   encoded with.
std::optional<RecordHeads> agentHeads(SharedSnapshot const* source, SharedSnapshot const& target) {
    std::span<std::byte const> base_head;
    if (source != nullptr) base_head = source->records.head;
    return readRecordHeads(base_head, target.records.head);
}

/// \brief Every entry of `section` of `target` against the public records of `source` (null:
///   against nothing).
EncodedSection encodeSection(SharedSnapshot const* source, SharedSnapshot const& target,
                             RecordSection section, std::optional<RecordHeads> const& heads) {
    std::unordered_map<std::uint64_t, SnapshotRecord const*> first;
    if (source != nullptr) {
        std::vector<SnapshotRecord> const& base = sectionOf(source->records, section);
        first.reserve(base.size());
        for (SnapshotRecord const& r : base) first.try_emplace(r.key, &r);
    }
    std::vector<SnapshotRecord> const& records = sectionOf(target.records, section);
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
                          .records = snapshotRecords(state, k_joined_snapshot_sections),
                          .owners = {},
                          .own_rounds = {}};
    std::vector<SnapshotRecord>& unminted =
        shared.records.sections[static_cast<std::size_t>(RecordSection::k_projectiles)];
    std::vector<SnapshotRecord> projectiles = std::exchange(unminted, {});
    for (std::size_t i = 0; i < projectiles.size(); ++i) {
        ProjectileSpawn const& spawn = state.projectiles[i].spawn;
        if (!isAgentMintedProjectileId(spawn.id)) {
            unminted.push_back(std::move(projectiles[i]));
            continue;
        }
        if (std::ranges::find(viewers, spawn.owner) == viewers.end()) continue;
        auto own = std::ranges::find(shared.own_rounds, spawn.owner, &ViewerRounds::viewer);
        if (own == shared.own_rounds.end()) {
            own = shared.own_rounds.insert(own, ViewerRounds{.viewer = spawn.owner, .records = {}});
        }
        own->records.push_back(std::move(projectiles[i]));
    }
    for (std::uint64_t const id : viewers) {
        if (std::optional<SnapshotRecord> owner =
                ownerAgentRecord(state, k_joined_snapshot_sections, id))
            shared.owners.push_back(std::move(*owner));
    }
    return shared;
}

SnapshotGroups::SnapshotGroups(SharedSnapshot const& target) : m_target(target) {}

SnapshotGroups::Block const& SnapshotGroups::blockFor(SharedSnapshot const* source) {
    auto const known = std::ranges::find(m_blocks, source, &Block::source);
    if (known != m_blocks.end()) return *known;
    Block block{.source = source, .sections = {}};
    std::optional<RecordHeads> const heads = agentHeads(source, m_target);
    std::size_t encoded = 0;
    for (std::size_t s = 0; s < k_record_section_count; ++s) {
        block.sections[s] = encodeSection(source, m_target, static_cast<RecordSection>(s), heads);
        encoded += block.sections[s].ends.size();
    }
    m_blocks.push_back(std::move(block));
    m_entries_encoded += encoded;
    return m_blocks.back();
}

EncodedSection SnapshotGroups::withOwnRounds(EncodedSection const& shared,
                                             std::span<SnapshotRecord const> rounds,
                                             std::optional<SnapshotDeltaBase> const& base) {
    std::span<SnapshotRecord const> const base_rounds =
        base ? ownRoundsOf(base->snapshot, base->viewer) : std::span<SnapshotRecord const>{};
    EncodedSection section = shared;
    for (SnapshotRecord const& round : rounds) {
        appendRecordEntry(section.bytes, RecordSection::k_projectiles,
                          findRecord(base_rounds, round.key), round, AgentEntryCoding::k_fields,
                          std::nullopt);
        section.ends.push_back(section.bytes.size());
        ++m_entries_encoded;
    }
    return section;
}

std::vector<EntryReplacement> SnapshotGroups::viewerEntries(
    std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base) {
    SnapshotRecord const* const target_owner =
        viewer ? findRecord(m_target.owners, *viewer) : nullptr;
    SnapshotRecord const* const base_owner =
        base && base->viewer ? findRecord(base->snapshot.owners, *base->viewer) : nullptr;
    std::optional<RecordHeads> const heads = agentHeads(base ? &base->snapshot : nullptr, m_target);
    std::vector<SnapshotRecord> const& agents =
        sectionOf(m_target.records, RecordSection::k_agents);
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
            from = findRecord(sectionOf(base->snapshot.records, RecordSection::k_agents), key);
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
    std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base,
    std::size_t max_part_bytes) {
    Block const& block = blockFor(base ? &base->snapshot : nullptr);
    std::array<SectionEntries, k_record_section_count> sections;
    for (std::size_t s = 0; s < k_record_section_count; ++s)
        sections[s].shared = &block.sections[s];
    sections[static_cast<std::size_t>(RecordSection::k_agents)].replacements =
        viewerEntries(viewer, base);
    std::span<SnapshotRecord const> const own_rounds = ownRoundsOf(m_target, viewer);
    EncodedSection projectiles;
    if (!own_rounds.empty()) {
        SectionEntries& section = sections[static_cast<std::size_t>(RecordSection::k_projectiles)];
        projectiles = withOwnRounds(*section.shared, own_rounds, base);
        section.shared = &projectiles;
    }
    std::vector<std::byte> const no_base_head;
    std::vector<std::byte> head_body;
    appendRecordBody(head_body, base ? base->snapshot.records.head : no_base_head,
                     m_target.records.head);
    std::vector<std::byte> tail_body;
    appendRecordBody(tail_body, {}, {});
    return packDeltaParts(head_body, sections, tail_body, max_part_bytes);
}

std::size_t SnapshotGroups::entriesEncoded() const { return m_entries_encoded; }

}  // namespace unbound
