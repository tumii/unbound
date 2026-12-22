/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "src/unbound/sync/snapshot_records.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/world.hpp"

namespace unbound {

/// \brief The match as delayed spectators get it: every host tick recorded once, as encoded
///   k_delay_batch datagrams numbered 0, 1, 2, ...
/// \detail Ticks are the ring's own count of tick() calls, from 0, never reset. A batch is held
///   from the tick() that closes it until it is dropped; the open batch is not visible through any
///   query but ticksUntilStart.
class DelayRing {
   public:
    /// \brief An empty ring that keeps at least `retain_ticks` of the past.
    /// \pre retain_ticks > 0.
    explicit DelayRing(std::int64_t retain_ticks);

    /// \brief Queues `datagram` for the coming tick() call. Kept only when
    ///   replay::isRecordedMessage(Role::k_server, type) holds; an empty or unknown one is
    ///   ignored.
    /// \detail Any number and size of datagrams may be observed; nothing throws. When a batch
    ///   closes with more than k_max_delay_batch_messages messages or a datagram longer than
    ///   k_max_delay_batch_bytes, some of its observed messages are left out until it meets both.
    ///   Its world and a key's convergent group are never left out. The observed messages are
    ///   chosen in three classes, each class only from the room the earlier ones leave: first the
    ///   one-shots (every recorded type not named next), then the convergent types (restated
    ///   later anyway), last k_chat_line and k_voice_line. Within a class they are taken in
    ///   observe() order, over all the batch's ticks, each kept when the batch with it and
    ///   everything kept so far still meets both limits. So chat and voice go first, and within a
    ///   class the newest go, except that a message short enough for the room left is kept after
    ///   a longer one was not. The same holds when the one-shots alone are over a limit. The kept
    ///   messages stay in observe() order with their offsets; a batch within both limits keeps
    ///   everything.
    ///   What is never left out has no limit of its own: the host's encoders cap the rows of each
    ///   convergent datagram at 255, and the world grows with its agents and projectiles. When
    ///   world and convergent group alone are longer than k_max_delay_batch_bytes, the batch holds
    ///   exactly those, and its datagram decodes but is longer than the limit.
    /// \todo ISSUE 26-12-22-10 A delayed-stream key can be too big to send on a large server
    void observe(std::vector<std::byte> const& datagram);

    /// \brief Records one host tick: the world after it and the messages observed since the
    ///   previous call.
    /// \detail Opens a batch when none is open (its world is `world`), closes the open one before
    ///   that when `map_generation` differs from it, and closes the batch once it covers
    ///   k_delay_batch_max_ticks ticks. A batch is a key when it is the ring's first, when its map
    ///   generation differs from the previous batch's, or when its first tick is at least
    ///   replay::k_keyframe_period_ticks after the last key's. A key's messages start with the
    ///   latest datagram of each convergent type (StreamMemory::convergentMessages, this tick's
    ///   included), at offset 0; the tick's own follow in observe() order, so a convergent
    ///   datagram observed for a key's first tick is in the batch twice. Messages past the batch's
    ///   limits are left out as observe() says. Then drops old segments:
    ///   while the second-oldest key batch is due at `retain_ticks`, every batch before it.
    /// \pre as snapshotRecords(world, k_delay_world_sections, &presentation) and
    ///   encodeRecordDelta of its result.
    void tick(WorldState const& world, WorldPresentation const& presentation,
              std::uint32_t map_generation);

    /// \brief The number of the newest key batch due at `delay_ticks`; nullopt when none is.
    /// \detail A batch is due at `delay_ticks` when it is closed and its last tick is at least
    ///   that many ticks before the newest recorded tick.
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::optional<std::uint64_t> startFor(std::int64_t delay_ticks) const;

    /// \brief The datagram of batch `number` when it is held and due at `delay_ticks`, else
    ///   nullptr. Valid until the next tick().
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::vector<std::byte> const* dueBatch(std::uint64_t number,
                                                         std::int64_t delay_ticks) const;

    /// \brief How many more ticks must be recorded until startFor(delay_ticks) has a value; 0 when
    ///   it has one. For an empty ring: delay_ticks + k_delay_batch_max_ticks.
    /// \detail Exact once the ring's first batch is closed. Before that (an empty ring included)
    ///   the value takes that batch to run its full k_delay_batch_max_ticks ticks; when a map
    ///   change closes it early, the value was up to k_delay_batch_max_ticks - 1 ticks too high.
    /// \pre 0 <= delay_ticks <= retain_ticks.
    [[nodiscard]] std::int64_t ticksUntilStart(std::int64_t delay_ticks) const;

    /// \brief The number of the oldest held batch (always a key); nullopt while none is closed.
    [[nodiscard]] std::optional<std::uint64_t> oldest() const;

    /// \brief The number of the oldest held key batch numbered above `number`, due or not; nullopt
    ///   when none is held.
    [[nodiscard]] std::optional<std::uint64_t> nextKeyAfter(std::uint64_t number) const;

    /// \brief The summed size of the held datagrams.
    [[nodiscard]] std::size_t bytes() const;

   private:
    /// \brief A closed batch as it is sent.
    struct HeldBatch {
        std::vector<std::byte> datagram;
        std::int64_t last_tick = 0;
        bool key = false;
    };

    /// \brief Whether `batch`'s last tick is at least `delay_ticks` before the newest one.
    [[nodiscard]] bool isDue(HeldBatch const& batch, std::int64_t delay_ticks) const;

    /// \brief Opens a batch of no ticks yet whose first tick is the coming one: its world delta
    ///   and, for a key, its convergent messages.
    /// \pre No batch is open.
    void openBatch(WorldState const& world, WorldPresentation const& presentation,
                   std::uint32_t map_generation);

    /// \brief Encodes the open batch, cut to its limits as observe() says, and holds it.
    /// \pre A batch is open.
    void closeBatch();

    /// \brief Drops the oldest segment while the next segment's key is due at the retained delay.
    void dropOldSegments();

    std::int64_t m_retain_ticks;
    std::int64_t m_tick_count = 0;
    replay::StreamMemory m_memory;
    std::vector<std::vector<std::byte>> m_observed;
    std::optional<DelayBatch> m_open;
    /// How many of the open batch's messages, from the front, are its key's convergent group.
    std::size_t m_open_group_count = 0;
    /// The records of the latest opened batch's world: the next delta's base.
    SnapshotRecords m_records;
    /// The map generation of the latest opened batch; nullopt before the first.
    std::optional<std::uint32_t> m_map_generation;
    std::int64_t m_last_key_tick = 0;
    std::deque<HeldBatch> m_held;
    std::uint64_t m_oldest_number = 0;
};

}  // namespace unbound
