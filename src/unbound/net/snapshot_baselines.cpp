#include "src/unbound/net/snapshot_baselines.hpp"

#include <stdexcept>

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
