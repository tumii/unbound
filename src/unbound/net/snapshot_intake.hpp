#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/net/snapshot_baselines.hpp"

namespace unbound {

/// \brief The client's snapshot-part intake: holds the parts of recent ticks, gives the newest
///   usable tick to apply (whole or partial), and remembers complete ticks as delta baselines.
/// \detail Not thread-safe; one per client session.
class SnapshotIntake {
   public:
    /// \brief The most ticks whose parts are held at once.
    static constexpr std::size_t k_max_ticks = 8;

    /// \brief Holds one k_snapshot_part datagram.
    /// \detail A part whose (tick, index) is already held is ignored when it agrees with the
    ///   tick's held parts; disagreement is checked first, so a part that disagrees throws even
    ///   when its (tick, index) is already held. A part of a tick not held
    ///   when k_max_ticks ticks are held drops the held tick with the lowest tick_ns, unless the
    ///   new part's tick is lower than all of them, in which case the new part is dropped.
    /// \throws std::runtime_error as decodeSnapshotPartHeader, or when the part's count,
    ///   base_tick_ns or actions_received differ from a held part of the same tick (the part is
    ///   not held).
    void add(std::vector<std::byte> datagram);

    /// \brief The newest held tick above `after_ns` that holds part 0 and whose held parts decode
    ///   (SnapshotBaselines::decodeParts with a value), decoded; nullopt when there is none.
    /// \detail Tries held ticks above `after_ns` from the newest down: a tick without part 0 or
    ///   whose base is not held is skipped and kept; a tick whose parts throw is forgotten and
    ///   skipped. The returned tick's parts stay held (rememberComplete still sees them).
    [[nodiscard]] std::optional<ReceivedSnapshot> takeNewest(std::int64_t after_ns);

    /// \brief Remembers every held tick whose `count` parts are all held as a baseline and forgets
    ///   its parts; returns the remembered ticks in ascending order (the ones to ack).
    /// \detail Ticks are processed in ascending order, so a complete tick whose base is a tick
    ///   remembered earlier in the same call decodes. A complete tick whose parts do not decode,
    ///   or whose base is not held, is forgotten without being remembered or returned.
    std::vector<std::int64_t> rememberComplete();

    /// \brief The baselines remembered so far.
    [[nodiscard]] SnapshotBaselines const& baselines() const;

    /// \brief The ticks whose parts are held, ascending.
    [[nodiscard]] std::vector<std::int64_t> heldTicks() const;

    /// \brief Forgets every held part and every baseline.
    void clear();

   private:
    /// \brief The held parts of one tick.
    struct HeldTick {
        /// The header of the first part held (index aside, every part agrees with it).
        SnapshotPartHeader header;
        /// The part datagrams by index.
        std::map<std::uint8_t, std::vector<std::byte>> parts;
    };

    /// \brief Copies of the part datagrams of `held`, in index order.
    [[nodiscard]] static std::vector<std::vector<std::byte>> partsOf(HeldTick const& held);

    SnapshotBaselines m_baselines;
    std::map<std::int64_t, HeldTick> m_ticks;
};

}  // namespace unbound
