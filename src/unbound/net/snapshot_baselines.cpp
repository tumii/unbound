#include "src/unbound/net/snapshot_baselines.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/sync/record_delta.hpp"
#include "unbound/common/units.hpp"

namespace unbound {

std::optional<ReceivedSnapshot> SnapshotBaselines::decode(
    std::vector<std::byte> const& datagram) const {
    MessageType const type = messageType(datagram);
    if (type == MessageType::k_snapshot) {
        ReceivedSnapshot received;
        received.world = decodeSnapshot(datagram, &received.sections, &received.owner);
        received.actions_received = decodeSnapshotActionsReceived(datagram);
        return received;
    }
    if (type != MessageType::k_delta_snapshot) {
        throw std::runtime_error("SnapshotBaselines::decode: not a snapshot datagram");
    }
    auto const baseline = m_baselines.find(decodeDeltaSnapshotBaseTick(datagram));
    if (baseline == m_baselines.end()) return std::nullopt;
    SnapshotRecords const records = decodeRecordDelta(
        baseline->second, decodeDeltaSnapshotDelta(datagram), AgentEntryCoding::k_fields);
    ReceivedSnapshot received;
    received.world = deserializeWorldState(joinSnapshotRecords(records), &received.sections,
                                           nullptr, &received.owner);
    received.actions_received = decodeDeltaSnapshotActionsReceived(datagram);
    return received;
}

std::optional<ReceivedSnapshot> SnapshotBaselines::decodeParts(
    std::span<std::vector<std::byte> const> parts) const {
    if (parts.empty()) throw std::runtime_error("SnapshotBaselines::decodeParts: no parts");
    std::vector<std::pair<SnapshotPartHeader, std::vector<std::byte> const*>> headed;
    headed.reserve(parts.size());
    for (std::vector<std::byte> const& part : parts)
        headed.emplace_back(decodeSnapshotPartHeader(part), &part);
    SnapshotPartHeader const& first = headed.front().first;
    for (auto const& [header, part] : headed) {
        if (header.tick_ns != first.tick_ns || header.base_tick_ns != first.base_tick_ns ||
            header.actions_received != first.actions_received || header.count != first.count) {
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
    if (first.base_tick_ns.has_value()) {
        auto const baseline = m_baselines.find(*first.base_tick_ns);
        if (baseline == m_baselines.end()) return std::nullopt;
        base = &baseline->second;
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
    ReceivedSnapshot received;
    received.world = deserializeWorldState(joinSnapshotRecords(joinRecordParts(decoded)),
                                           &received.sections, nullptr, &received.owner);
    received.actions_received = first.actions_received;
    received.complete = headed.size() == first.count;
    return received;
}

void SnapshotBaselines::remember(ReceivedSnapshot const& snapshot) {
    m_baselines[toNanos(snapshot.world.tick)] =
        snapshotRecords(snapshot.world, snapshot.sections, nullptr, snapshot.owner);
    while (m_baselines.size() > k_capacity) {
        m_baselines.erase(m_baselines.begin());
    }
}

void SnapshotBaselines::clear() { m_baselines.clear(); }

std::size_t SnapshotBaselines::size() const { return m_baselines.size(); }

}  // namespace unbound
