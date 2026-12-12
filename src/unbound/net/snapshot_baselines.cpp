/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/net/snapshot_baselines.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

SnapshotRecords withRoundSections(SnapshotRecords base, SnapshotRecords const& rounds) {
    for (RecordSection const section :
         {RecordSection::k_projectiles, RecordSection::k_explosions}) {
        auto const i = static_cast<std::size_t>(section);
        base.sections[i] = rounds.sections[i];
    }
    return base;
}

std::optional<ReceivedSnapshot> SnapshotBaselines::decodeParts(
    std::span<std::vector<std::byte> const> parts) const {
    std::vector<std::vector<std::byte> const*> pointers;
    pointers.reserve(parts.size());
    for (std::vector<std::byte> const& part : parts) pointers.push_back(&part);
    std::optional<DecodedSnapshot> decoded = decode(pointers);
    if (!decoded.has_value()) return std::nullopt;
    return std::move(decoded->snapshot);
}

std::optional<DecodedSnapshot> SnapshotBaselines::decode(
    std::span<std::vector<std::byte> const* const> parts) const {
    if (parts.empty()) throw std::runtime_error("SnapshotBaselines::decodeParts: no parts");
    std::vector<std::pair<SnapshotPartHeader, std::vector<std::byte> const*>> headed;
    headed.reserve(parts.size());
    for (std::vector<std::byte> const* part : parts)
        headed.emplace_back(decodeSnapshotPartHeader(*part), part);
    SnapshotPartHeader const& first = headed.front().first;
    for (auto const& [header, part] : headed) {
        if (header.tick_ns != first.tick_ns || header.base_tick_ns != first.base_tick_ns ||
            header.rounds_base_tick_ns != first.rounds_base_tick_ns ||
            header.actions_received != first.actions_received ||
            header.uplink_slack_ticks != first.uplink_slack_ticks || header.count != first.count) {
            throw std::runtime_error("SnapshotBaselines::decodeParts: part headers disagree");
        }
    }
    std::ranges::sort(headed, {}, [](auto const& h) { return h.first.index; });
    for (std::size_t i = 1; i < headed.size(); ++i) {
        if (headed[i].first.index == headed[i - 1].first.index)
            throw std::runtime_error("SnapshotBaselines::decodeParts: repeated part index");
    }
    if (headed.front().first.index != 0)
        throw std::runtime_error("SnapshotBaselines::decodeParts: part 0 missing");
    SnapshotRecords const empty;
    SnapshotRecords const* base = &empty;
    SnapshotRecords composed;
    if (first.base_tick_ns.has_value()) {
        auto const baseline = m_baselines.find(*first.base_tick_ns);
        if (baseline == m_baselines.end()) return std::nullopt;
        base = &baseline->second;
        if (first.rounds_base_tick_ns.has_value()) {
            auto const rounds = m_baselines.find(*first.rounds_base_tick_ns);
            if (rounds == m_baselines.end()) return std::nullopt;
            composed = withRoundSections(baseline->second, rounds->second);
            base = &composed;
        }
    }
    std::vector<SnapshotRecords> decoded;
    decoded.reserve(headed.size());
    for (auto const& [header, part] : headed) {
        decoded.push_back(
            decodeRecordDelta(*base, decodeSnapshotPartDelta(*part), AgentEntryCoding::k_fields));
        std::optional<SnapshotHead> const head = readSnapshotHead(decoded.back().head);
        if (!head.has_value() || head->tick_ns != first.tick_ns)
            throw std::runtime_error("SnapshotBaselines::decodeParts: head tick differs");
    }
    DecodedSnapshot result;
    result.records = joinRecordParts(decoded);
    ReceivedSnapshot& received = result.snapshot;
    received.world = deserializeWorldState(joinSnapshotRecords(result.records), &received.sections,
                                           nullptr, &received.owner);
    received.actions_received = first.actions_received;
    received.uplink_slack_ticks = first.uplink_slack_ticks;
    received.complete = headed.size() == first.count;
    return result;
}

void SnapshotBaselines::remember(ReceivedSnapshot const& snapshot) {
    remember(toNanos(snapshot.world.tick),
             snapshotRecords(snapshot.world, snapshot.sections, nullptr, snapshot.owner));
}

void SnapshotBaselines::remember(std::int64_t tick_ns, SnapshotRecords records) {
    m_baselines[tick_ns] = std::move(records);
    while (m_baselines.size() > k_capacity) {
        m_baselines.erase(m_baselines.begin());
    }
}

bool SnapshotBaselines::holds(std::int64_t tick_ns) const { return m_baselines.contains(tick_ns); }

void SnapshotBaselines::clear() { m_baselines.clear(); }

std::size_t SnapshotBaselines::size() const { return m_baselines.size(); }

}  // namespace unbound
