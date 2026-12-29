/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/net/fragment.hpp"
#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"
#include "src/unbound/sync/record_delta.hpp"

namespace unbound {

/// \brief The client's snapshot-part intake: holds the parts of recent ticks, gives the newest
///   usable tick to apply (whole or partial), and remembers complete ticks as delta baselines.
/// \detail Not thread-safe; one per client session.
class SnapshotIntake {
   public:
    /// \brief The most ticks whose parts are held at once.
    static constexpr std::size_t k_max_ticks = 8;
    /// \brief The longest k_snapshot_part datagram add() accepts: the largest message
    ///   fragmentPayload carries (k_max_fragments * k_fragment_chunk_bytes).
    static constexpr std::size_t k_max_snapshot_part_bytes =
        k_max_fragments * k_fragment_chunk_bytes;
    /// \brief The most bytes of part datagrams held for one tick: the record delta's rebuilt cap
    ///   (k_max_rebuilt_snapshot_bytes, sync/record_delta) plus the headers of the most parts a
    ///   tick can have (255, the largest u8 count, times k_snapshot_part_header_max_bytes).
    static constexpr std::size_t k_max_snapshot_tick_bytes =
        k_max_rebuilt_snapshot_bytes +
        std::size_t{std::numeric_limits<std::uint8_t>::max()} * k_snapshot_part_header_max_bytes;

    /// \brief Holds one k_snapshot_part datagram.
    /// \detail Ignored, without throwing: a part whose header map_generation differs from
    ///   mapGeneration(); a part whose tick is at or below the newest tick rememberComplete()
    ///   returned since construction, the last clear() or the last generation change; a part
    ///   whose (tick, index) is already held and that agrees with the tick's held parts.
    ///   Disagreement is checked before the held (tick, index), so a part that disagrees throws
    ///   even when its (tick, index) is already held. A part of a tick not held when k_max_ticks
    ///   ticks are held drops the held tick with the lowest tick_ns, unless the new part's tick is
    ///   lower than all of them, in which case the new part is dropped.
    /// \throws std::runtime_error as decodeSnapshotPartHeader; when the datagram is longer than
    ///   k_max_snapshot_part_bytes; when holding it would make its tick's held bytes exceed
    ///   k_max_snapshot_tick_bytes; or when the part's count, base_tick_ns,
    ///   actions_received or uplink_slack_ticks differ from a held part of the same tick. A part
    ///   that throws is not held.
    void add(std::vector<std::byte> datagram);

    /// \brief Takes the map generation parts must carry to be held. When `generation` differs
    ///   from mapGeneration(), first forgets every held part, every baseline and the newest
    ///   remembered tick (as clear()); the same generation changes nothing.
    void setMapGeneration(std::uint32_t generation);

    /// \brief The map generation parts must carry; 0 until setMapGeneration.
    [[nodiscard]] std::uint32_t mapGeneration() const;

    /// \brief The newest held tick above `after_ns` that holds part 0 and whose held parts decode
    ///   (SnapshotBaselines::decodeParts with a value), decoded; nullopt when there is none.
    /// \detail Tries held ticks above `after_ns` from the newest down: a tick without part 0 or
    ///   whose base is not held is skipped and kept; a tick whose parts throw is
    ///   forgotten and skipped. The returned tick's parts stay held (rememberComplete still sees
    ///   them).
    [[nodiscard]] std::optional<ReceivedSnapshot> takeNewest(std::int64_t after_ns);

    /// \brief Remembers every held tick whose `count` parts are all held as a baseline and forgets
    ///   its parts; returns the remembered ticks in ascending order (newestRemembered() is the
    ///   one to ack).
    /// \detail Ticks are processed in ascending order, so a complete tick whose base is a tick
    ///   remembered earlier in the same call decodes. A complete tick whose parts do not decode,
    ///   or whose base is not held, is forgotten without being remembered or
    ///   returned.
    std::vector<std::int64_t> rememberComplete();

    /// \brief The newest tick rememberComplete() returned since construction, the last clear() or
    ///   the last change of the map generation; nullopt when there is none. The tick to ack.
    /// \detail Never falls between two of these events.
    [[nodiscard]] std::optional<std::int64_t> newestRemembered() const;

    /// \brief The baselines remembered so far.
    [[nodiscard]] SnapshotBaselines const& baselines() const;

    /// \brief The ticks whose parts are held, ascending.
    [[nodiscard]] std::vector<std::int64_t> heldTicks() const;

    /// \brief Forgets every held part, every baseline and the newest remembered tick; keeps
    ///   mapGeneration().
    void clear();

   private:
    /// \brief The held parts of one tick.
    struct HeldTick {
        /// The header of the first part held (index aside, every part agrees with it).
        SnapshotPartHeader header;
        /// The part datagrams by index.
        std::map<std::uint8_t, std::vector<std::byte>> parts;
        /// The summed sizes of `parts`.
        std::size_t bytes = 0;
    };

    /// \brief The joined records of a complete tick takeNewest decoded, kept so rememberComplete
    ///   need not decode that tick again.
    struct CompleteDecode {
        std::int64_t tick_ns = 0;
        std::optional<std::int64_t> base_tick_ns;
        SnapshotRecords records;
    };

    /// \brief Pointers to the part datagrams of `held`, in index order.
    [[nodiscard]] static std::vector<std::vector<std::byte> const*> partsOf(HeldTick const& held);

    SnapshotBaselines m_baselines;
    std::map<std::int64_t, HeldTick> m_ticks;
    std::uint32_t m_map_generation = 0;
    /// See newestRemembered().
    std::optional<std::int64_t> m_newest_remembered_ns;
    /// The last complete decode takeNewest made; cleared by rememberComplete, clear() and
    /// whenever a held tick is dropped.
    std::optional<CompleteDecode> m_complete_decode;
};

}  // namespace unbound
