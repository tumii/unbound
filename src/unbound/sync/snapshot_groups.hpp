/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/sync/delta_parts.hpp"
#include "src/unbound/sync/serialization.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The sections bits every network snapshot carries on top of its world sections.
inline constexpr SnapshotSections k_network_sections =
    SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;

/// \brief The sections of every cadence snapshot a joined client is sent.
inline constexpr SnapshotSections k_joined_snapshot_sections =
    SnapshotSections::k_projectiles | SnapshotSections::k_deployables | k_network_sections;

/// \brief The records of one viewer's own rounds, in world order; never empty.
/// \detail An own round has an agent-minted id (isAgentMintedProjectileId) and `viewer` as its
///   `spawn.owner`.
struct ViewerRounds {
    std::uint64_t viewer = 0;
    std::vector<SnapshotRecord> records;
};

/// \brief One cadence snapshot's records, shared by every viewer.
/// \detail The records of viewer V are `records` with the agent record of key V replaced by the
///   record of key V in `owners`, and with V's `own_rounds` records appended to the projectile
///   section; unchanged where V is empty or has no such entry. For an empty V, and for every V in
///   makeSharedSnapshot's `viewers`, they equal
///   `snapshotRecords(w, k_joined_snapshot_sections, nullptr, V)`, w being the state with only
///   these projectiles: first those no agent minted, then V's own rounds (ViewerRounds; none when
///   V is empty), each group in world order.
struct SharedSnapshot {
    std::int64_t tick_ns = 0;
    /// Every agent in public form; projectiles: those no agent minted; no explosions; empty tail.
    SnapshotRecords records;
    /// Owner-form agent records, in no promised order; every key is the key of an agent record in
    /// `records`.
    std::vector<SnapshotRecord> owners;
    /// At most one entry per viewer, in no promised order; also for a viewer whose agent is not in
    /// the world.
    std::vector<ViewerRounds> own_rounds;
};

/// \brief The shared records of `state` for `viewers`.
/// \detail An id that is no agent of `state` adds no owner record; one without own rounds
///   (ViewerRounds) adds no `own_rounds` entry. Agent-minted rounds of owners not in `viewers` are
///   left out. Pure.
/// \pre agent ids in `state.agents` are unique, and so are the ids in `viewers`.
[[nodiscard]] SharedSnapshot makeSharedSnapshot(WorldState const& state,
                                                std::span<std::uint64_t const> viewers);

/// \brief The snapshot a viewer acked, as it was sent.
struct SnapshotDeltaBase {
    SharedSnapshot const& snapshot;
    /// The viewer it was sent to then.
    std::optional<std::uint64_t> viewer;
};

/// \brief Encodes one snapshot for many viewers; what viewers share is encoded once. Not
///   thread-safe.
class SnapshotGroups {
   public:
    /// \brief Encodes nothing yet.
    /// \pre `target` and every snapshot passed to parts() outlive this object unchanged and
    ///   unmoved.
    explicit SnapshotGroups(SharedSnapshot const& target);

    /// \brief The delta parts of the target for `viewer`, each decodable alone against the base;
    ///   nullopt when they would be more than k_max_delta_parts.
    /// \detail T: the viewer's records of the target; B: the base viewer's records of the base
    ///   (SharedSnapshot), SnapshotRecords{} without a base. The parts decoded against B with
    ///   `decodeRecordDelta(B, part, AgentEntryCoding::k_fields)` and joined by joinRecordParts are
    ///   T; part i is `encodeRecordDelta(B, S[i], k_fields)`, S[i] holding T's head and the entries
    ///   packDeltaParts puts into part i. The bytes do not depend on earlier calls. Strong
    ///   guarantee: after an exception, later calls give the same bytes as without it.
    [[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> parts(
        std::optional<std::uint64_t> viewer, std::optional<SnapshotDeltaBase> const& base,
        std::size_t max_part_bytes);

    /// \brief How many section entries were encoded since construction.
    /// \detail Per call of parts(), the sum of:
    ///   - every entry of the target's `records` (agents, projectiles, deployables, flags and
    ///     rubber patches), on the first call with this base snapshot (no base counts as one more
    ///     base snapshot);
    ///   - 1 per own round `viewer` has in the target;
    ///   - 1 for `viewer` when the target has its owner record;
    ///   - 1 for the base viewer when the base has its owner record, it is an agent of the target
    ///     and the line above did not count it already.
    ///   The part limit never causes an entry to be encoded again.
    [[nodiscard]] std::size_t entriesEncoded() const;

   private:
    /// \brief The entries of the target's `records`, encoded against those of one snapshot.
    struct Block {
        /// Null: encoded against nothing.
        SharedSnapshot const* source = nullptr;
        /// Indexed by RecordSection.
        std::array<EncodedSection, k_record_section_count> sections;
    };

    /// \brief The block encoded against `source`; when there is none yet, encodes and adds it.
    /// \detail A block is added only once it is complete, so an exception leaves the blocks as they
    ///   were. The reference is valid until the next call.
    Block const& blockFor(SharedSnapshot const* source);

    /// \brief The agent entries that differ from the shared ones for `viewer` on `base`, in
    ///   ascending index order: that of `viewer` when the target has its owner record, and that of
    ///   the base's viewer when the base has its owner record and it is an agent of the target.
    std::vector<EntryReplacement> viewerEntries(std::optional<std::uint64_t> viewer,
                                                std::optional<SnapshotDeltaBase> const& base);

    /// \brief The projectile section for a viewer with `rounds`: the entries of `shared`, then
    /// those
    ///   of `rounds`, each against the base viewer's own round of the same key, else against
    ///   nothing.
    EncodedSection withOwnRounds(EncodedSection const& shared,
                                 std::span<SnapshotRecord const> rounds,
                                 std::optional<SnapshotDeltaBase> const& base);

    SharedSnapshot const& m_target;
    /// One per base snapshot.
    std::vector<Block> m_blocks;
    std::size_t m_entries_encoded = 0;
};

}  // namespace unbound
