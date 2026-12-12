/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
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
    /// False when the snapshot was decoded from some but not all of its parts (decodeParts);
    /// such a world lacks the agents, projectiles and explosions of the missing parts.
    bool complete = true;
    /// The parts' header value (SnapshotPartHeader::uplink_slack_ticks).
    std::optional<std::int8_t> uplink_slack_ticks;
};

/// \brief A decoded snapshot together with the joined records it was deserialized from.
struct DecodedSnapshot {
    ReceivedSnapshot snapshot;
    /// `joinRecordParts` of the decoded parts: for a complete snapshot, the records the host
    /// built it from.
    SnapshotRecords records;
};

/// \brief The delta base of a snapshot part whose header names a rounds base: `base` with its
///   projectile and explosion sections (RecordSection::k_projectiles, k_explosions) replaced by
///   those of `rounds`; head, tail and every other section are `base`'s. Pure.
[[nodiscard]] SnapshotRecords withRoundSections(SnapshotRecords base,
                                                SnapshotRecords const& rounds);

/// \brief The client's snapshot decode and delta baselines: the records of the snapshots it
///   remembered, by tick, and the decode of the parts of
///   one snapshot tick.
/// \detail Holds at most k_capacity ticks; remembering beyond that drops the oldest tick. Not
///   thread-safe; one per client session.
class SnapshotBaselines {
   public:
    /// \brief How many snapshots are kept: as many as the host's ring holds.
    static constexpr std::size_t k_capacity = 64;

    /// \brief Decodes some or all parts of one snapshot tick (k_snapshot_part datagrams, any
    ///   order), which must include part 0.
    /// \detail All parts must agree on tick_ns, base_tick_ns, rounds_base_tick_ns,
    ///   actions_received, uplink_slack_ticks and count, and have distinct indices. The base
    ///   records are SnapshotRecords{} when the header has no base_tick_ns; else the baseline held
    ///   for base_tick_ns, and when the header also has rounds_base_tick_ns, withRoundSections(that
    ///   baseline, the baseline held for rounds_base_tick_ns). Each part's delta is decoded as
    ///   `decodeRecordDelta(base records, delta, AgentEntryCoding::k_fields)`; the results are
    ///   joined by `joinRecordParts` in index order; `world`, `sections` and `owner` are as
    ///   `deserializeWorldState` gives them for
    ///   `deserializeWorldState(joinSnapshotRecords(joined))`; `actions_received` and
    ///   `uplink_slack_ticks` are the headers';
    ///   `complete` is whether all `count` parts are given. Returns nullopt when base_tick_ns or
    ///   rounds_base_tick_ns names a tick with no baseline held. Remembers nothing.
    /// \throws std::runtime_error when `parts` is empty, a datagram's header does not decode
    ///   (decodeSnapshotPartHeader), the headers disagree, an index repeats, part 0 is missing, a
    ///   delta does not decode, a decoded head does not read (readSnapshotHead) or its tick
    ///   differs from tick_ns, or the world bytes do not decode.
    [[nodiscard]] std::optional<ReceivedSnapshot> decodeParts(
        std::span<std::vector<std::byte> const> parts) const;

    /// \brief decodeParts on the datagrams `parts` points at, also giving the joined records.
    /// \detail Decodes, throws and returns nullopt exactly as decodeParts does for the pointed-at
    ///   datagrams; `snapshot` is what decodeParts returns and `records` the joined records it was
    ///   deserialized from.
    /// \pre Every pointer in `parts` is non-null.
    [[nodiscard]] std::optional<DecodedSnapshot> decode(
        std::span<std::vector<std::byte> const* const> parts) const;

    /// \brief Remembers `snapshot` as the baseline of its tick:
    ///   `snapshotRecords(snapshot.world, snapshot.sections, nullptr, snapshot.owner)`.
    /// \detail A public record leaves out exactly the fields its decode fills, so for a decoded
    ///   snapshot these records equal the ones the host built it from.
    ///   Replaces a baseline already held for `snapshot.world.tick`; when this makes more
    ///   than k_capacity, the baseline with the lowest tick is dropped. `actions_received` is not
    ///   part of the baseline.
    /// \pre `snapshot.sections` does not have `k_presentation` (the network never sends it).
    /// \pre `snapshot.complete` (a partial world must never become a delta base).
    void remember(ReceivedSnapshot const& snapshot);

    /// \brief Remembers `records` as the baseline of `tick_ns`, as remember(ReceivedSnapshot)
    ///   does with the records it builds.
    /// \pre `records` are the `records` of a complete DecodedSnapshot of tick `tick_ns`, which
    ///   equal what remember(ReceivedSnapshot) would build from its `snapshot`.
    void remember(std::int64_t tick_ns, SnapshotRecords records);

    /// \brief Whether a baseline is held for `tick_ns`.
    [[nodiscard]] bool holds(std::int64_t tick_ns) const;

    /// \brief Forgets every baseline.
    void clear();

    /// \brief The number of baselines held.
    [[nodiscard]] std::size_t size() const;

   private:
    std::map<std::int64_t, SnapshotRecords> m_baselines;
};

}  // namespace unbound
