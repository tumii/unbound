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

/// \brief The sections bits every network snapshot carries on top of its full or lean kind.
inline constexpr SnapshotSections k_network_sections =
    SnapshotSections::k_per_viewer | SnapshotSections::k_expiry_ticks;

/// \brief One cadence snapshot's records, shared by every viewer.
/// \detail The full records of viewer V are `full` with the agent record of key V replaced by the
///   record of key V in `owners`; unchanged when V is empty or `owners` has no such record. V's
///   lean records are the same without projectiles and explosions and with `lean_head` as head.
struct SharedSnapshot {
    std::int64_t tick_ns = 0;
    /// Every agent in public form; the tail is empty.
    SnapshotRecords full;
    std::vector<std::byte> lean_head;
    /// Owner-form agent records, in no promised order; every key is the key of an agent record in
    /// `full`.
    std::vector<SnapshotRecord> owners;
};

/// \brief The shared records of `state`, with the owner record of every id in `viewers` that is
///   an agent of `state`.
/// \detail `full` is snapshotRecords(state, k_full | k_network_sections); `lean_head` is the head
///   of snapshotRecords(state, k_deployables | k_network_sections); an owner record is
///   ownerAgentRecord(state, k_full | k_network_sections, id). Ids that are not in the world are
///   left out. Pure.
/// \pre agent ids in `state.agents` are unique, and so are the ids in `viewers`.
[[nodiscard]] SharedSnapshot makeSharedSnapshot(WorldState const& state,
                                                std::span<std::uint64_t const> viewers);

/// \brief The snapshot a viewer acked, as it was sent.
struct SnapshotDeltaBase {
    SharedSnapshot const& snapshot;
    /// Whether it was sent full.
    bool full = false;
    /// The viewer it was sent to then.
    std::optional<std::uint64_t> viewer;
    /// When set, a full target's projectiles and explosions are encoded against those of
    /// `rounds->full` instead of the base's own. A lean target ignores it.
    SharedSnapshot const* rounds = nullptr;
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
    /// \detail Let T be the viewer's full or lean records of the target (SharedSnapshot) and B the
    ///   base viewer's records of the base in the kind it was sent, with the projectile and
    ///   explosion sections of `base->rounds->full` when rounds is set and `full` is true;
    ///   SnapshotRecords{} without a base. Then the parts, decoded with
    ///   `decodeRecordDelta(B, part, AgentEntryCoding::k_fields)` and joined by joinRecordParts,
    ///   are T; and part i is `encodeRecordDelta(B, S[i], k_fields)`, S[i] holding T's head and the
    ///   entries packDeltaParts puts into part i. The bytes do not depend on earlier calls.
    ///   Strong guarantee: after an exception, later calls give the same bytes as without it.
    [[nodiscard]] std::optional<std::vector<std::vector<std::byte>>> parts(
        bool full, std::optional<std::uint64_t> viewer,
        std::optional<SnapshotDeltaBase> const& base, std::size_t max_part_bytes);

    /// \brief How many section entries were encoded since construction.
    /// \detail Per call of parts(), the sum of:
    ///   - the target's agents, deployables, flags and rubber patches, on the first call with this
    ///     base snapshot (no base counts as one more base snapshot);
    ///   - for a full target, its projectiles and explosions, on the first call with this rounds
    ///     source (`rounds` when set, else the base snapshot when it was sent full, else none);
    ///   - 1 for `viewer` when the target has its owner record;
    ///   - 1 for the base viewer when the base has its owner record, it is an agent of the target
    ///     and the line above did not count it already.
    ///   A base's kind, a target's kind and the part limit never cause an entry to be encoded
    ///   again.
    [[nodiscard]] std::size_t entriesEncoded() const;

   private:
    /// \brief Some of the target's sections, encoded against the public records of one snapshot.
    struct Block {
        /// Null: encoded against nothing.
        SharedSnapshot const* source = nullptr;
        /// Indexed by RecordSection; the sections the block does not cover are empty.
        std::array<EncodedSection, k_record_section_count> sections;
    };

    /// \brief The block of `blocks` encoded against `source`; when there is none yet, encodes
    ///   `covered` and adds it.
    /// \detail A block is added only once it is complete, so an exception leaves `blocks` as it
    ///   was. The reference is valid until the next call with the same `blocks`.
    Block const& blockFor(std::vector<Block>& blocks, SharedSnapshot const* source,
                          std::span<RecordSection const> covered);

    /// \brief The agent entries that differ from the shared ones for `viewer` on `base`, in
    ///   ascending index order: that of `viewer` when the target has its owner record, and that of
    ///   the base's viewer when the base has its owner record and it is an agent of the target.
    std::vector<EntryReplacement> viewerEntries(std::optional<std::uint64_t> viewer,
                                                std::optional<SnapshotDeltaBase> const& base);

    SharedSnapshot const& m_target;
    /// Agents, deployables, flags and rubber patches, one block per base snapshot.
    std::vector<Block> m_base_blocks;
    /// Projectiles and explosions, one block per rounds source.
    std::vector<Block> m_rounds_blocks;
    std::size_t m_entries_encoded = 0;
};

}  // namespace unbound
