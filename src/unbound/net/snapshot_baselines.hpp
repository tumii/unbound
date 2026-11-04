#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief One snapshot as the client received it: the world, the sections it carried, its
///   actions-received marker and, for a per-viewer snapshot, the agent written in owner form.
struct ReceivedSnapshot {
    WorldState world;
    SnapshotSections sections = SnapshotSections::k_agents_only;
    std::uint64_t actions_received = k_every_action_received;
    /// The agent_id of the snapshot's form-1 agent (deserializeWorldState's owner_out); empty
    /// without k_per_viewer or when every agent was public.
    std::optional<std::uint64_t> owner;
};

/// \brief The client's snapshot decode and delta baselines: the records of the snapshots it
///   remembered, by tick, and the decode of a raw or delta snapshot datagram.
/// \detail Holds at most k_capacity ticks; remembering beyond that drops the oldest tick. Not
///   thread-safe; one per client session.
class SnapshotBaselines {
   public:
    /// \brief How many snapshots are kept: as many as the host's ring holds.
    static constexpr std::size_t k_capacity = 64;

    /// \brief Decodes a k_snapshot or k_delta_snapshot datagram.
    /// \detail k_snapshot: `world` and `sections` as `decodeSnapshot`, `actions_received` as
    ///   `decodeSnapshotActionsReceived`. k_delta_snapshot: nullopt when no baseline is held for
    ///   its base tick (`decodeDeltaSnapshotBaseTick`); otherwise `world` and `sections` are
    ///   `deserializeWorldState(joinSnapshotRecords(decodeRecordDelta(baseline, delta,
    ///   AgentEntryCoding::k_fields)))` and its
    ///   sections, `actions_received` as `decodeDeltaSnapshotActionsReceived`. Both kinds: `owner`
    ///   as deserializeWorldState's owner_out for the decoded world bytes. Remembers nothing.
    ///   The baseline is chosen by the base tick alone; a delta encoded against other records
    ///   than the ones held for that tick may still decode, so the base tick must name the
    ///   records the encoder used.
    /// \throws std::runtime_error when `datagram` is empty or of another type, its header is cut
    ///   short, its delta does not decode (decodeRecordDelta with k_fields), or its world bytes do
    ///   not decode (deserializeWorldState).
    [[nodiscard]] std::optional<ReceivedSnapshot> decode(
        std::vector<std::byte> const& datagram) const;

    /// \brief Remembers `snapshot` as the baseline of its tick:
    ///   `snapshotRecords(snapshot.world, snapshot.sections, nullptr, snapshot.owner)`.
    /// \detail A public record leaves out exactly the fields its decode fills, so for a decoded
    ///   snapshot these records equal the ones the host built it from.
    ///   Replaces a baseline already held for `snapshot.world.tick`; when this makes more
    ///   than k_capacity, the baseline with the lowest tick is dropped. `actions_received` is not
    ///   part of the baseline.
    /// \pre `snapshot.sections` does not have `k_presentation` (the network never sends it).
    void remember(ReceivedSnapshot const& snapshot);

    /// \brief Forgets every baseline.
    void clear();

    /// \brief The number of baselines held.
    [[nodiscard]] std::size_t size() const;

   private:
    std::map<std::int64_t, SnapshotRecords> m_baselines;
};

}  // namespace unbound
