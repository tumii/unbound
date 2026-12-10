/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "src/unbound/replay/replay_format.hpp"
#include "src/unbound/replay/stream_memory.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief One tick call's world (and applied input) payload bytes, serialized at most once and
///   shared by every recorder fed that tick.
/// \detail `world()` is `serializeWorldState(world, k_full | k_loadouts | k_presentation,
///   &presentation)` and `input()` is `serializeWorldInput(*input)`, each computed on its first
///   call and returned unchanged after that.
/// \pre `world`, `presentation` and `input` (when non-null) outlive this object and do not change
///   while it is used.
class TickBytes {
   public:
    TickBytes(WorldState const& world, WorldPresentation const& presentation,
              WorldInput const* input = nullptr);

    /// \brief The recorded world payload.
    [[nodiscard]] std::vector<std::byte> const& world();
    /// \brief The recorded input payload.
    /// \pre Constructed with a non-null `input`.
    [[nodiscard]] std::vector<std::byte> const& input();
    /// \brief The input this tick call carries; nullptr when none.
    [[nodiscard]] WorldInput const* appliedInput() const { return m_input; }

   private:
    WorldState const& m_world;
    WorldPresentation const& m_presentation;
    WorldInput const* m_input;
    std::optional<std::vector<std::byte>> m_world_bytes;
    std::optional<std::vector<std::byte>> m_input_bytes;
};

/// \brief Turns one role's per-tick stream into records (file format in replay_format.hpp).
/// \detail Recording time starts at 0 on the first tick call (`recordServerTick` or
///   `beginClientTick`) and advances by k_physics_tick_ns on each later one; every record carries
///   the time of the tick call that precedes it. Tick index n = number of tick calls - 1.
///   Chains: a world or input record is a key when it is its chain's first record, or its
///   chain's first record at or after a tick index that is a multiple of k_keyframe_period_ticks
///   since the chain's last key (so with records every tick, keys land exactly on n = 0 and the
///   multiples of k_keyframe_period_ticks), or the first world record after `forceWorldKey`;
///   otherwise it is `encodeByteDelta` of its full bytes
///   against the full bytes of the previous record of its chain. After every k_world_key the
///   recorder writes, at the same time, one k_message per `memory.convergentMessages()` entry (in
///   that order), then a k_viewer (little-endian `u64` agent id) when `memory.viewer()` is set.
///   The world payload is always `serializeWorldState(world, k_full | k_loadouts | k_presentation,
///   &presentation)`, `presentation` the one the tick call passed (an empty `WorldPresentation`
///   by default).
///
///   Record order at a file's start is accepted as it falls, and readers tolerate it: a client
///   file begins with the k_messages received before its first presented world, at time 0 and
///   before the first k_world_key (which lands on the first tick its fidelity records a world);
///   on the listen host, a file opened by a map change can carry up to one tick of the old map's
///   chat at time 0. A ring save keeps the records' original times (its first record need not be
///   at 0), and its header's `started_unix_s` is the save time, not the recording's start.
class Recorder {
   public:
    /// \brief A recorder for `role` at `fidelity`, at recording time 0 with no tick call yet and
    ///   no chain started.
    Recorder(Role role, Fidelity fidelity);

    /// \brief Server role, once per host tick after `GameHost::tick`: advances the clock, then
    ///   writes, in order: the world (when n is a multiple of the fidelity's period: every tick for
    ///   k_high, every k_low_period_ticks for k_low) with its keyframe group when it is a key, the
    ///   input (k_high only, when `applied_input` is non-null; payload `serializeWorldInput`), then
    ///   each datagram of `messages` for which `isRecordedMessage(k_server, type)` holds, as a
    ///   k_message in the given order (others and undecodable ones are skipped).
    /// \pre Constructed with Role::k_server.
    void recordServerTick(WorldState const& world, WorldInput const* applied_input,
                          std::span<std::vector<std::byte> const> messages,
                          StreamMemory const& memory, WorldPresentation const& presentation = {});

    /// \brief The same as the overload above, with the world, presentation and input taken from
    ///   `bytes`, whose payloads may already have been serialized for another recorder.
    /// \pre Constructed with Role::k_server.
    void recordServerTick(TickBytes& bytes, std::span<std::vector<std::byte> const> messages,
                          StreamMemory const& memory);

    /// \brief Client role: advances the clock by one tick. Call once per client loop iteration,
    ///   before that iteration's other calls.
    /// \pre Constructed with Role::k_client.
    void beginClientTick();

    /// \brief Client role, once per loop iteration after the world is composed: writes the
    ///   presented world when n is a multiple of the fidelity's period (every tick for k_high,
    ///   every k_low_period_ticks for k_low), with its keyframe group when it is a key.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordPresentedWorld(WorldState const& world, StreamMemory const& memory,
                              WorldPresentation const& presentation = {});

    /// \brief The same as the overload above, with the world and presentation taken from `bytes`.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordPresentedWorld(TickBytes& bytes, StreamMemory const& memory);

    /// \brief Client role: a k_message of `datagram` when `isRecordedMessage(k_client, type)`;
    ///   otherwise, and for an empty or unrecognised datagram, nothing.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordReceivedMessage(std::vector<std::byte> const& datagram);

    /// \brief Makes the next world record a k_world_key with its keyframe group, so a change of
    ///   `memory.viewer()` (e.g. a cleared viewer) is restated without waiting for the periodic
    ///   key. Later periodic keys keep landing on the multiples of k_keyframe_period_ticks.
    void forceWorldKey();

    /// \brief Client role: a k_viewer record for `agent_id`.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordViewer(std::uint64_t agent_id);

    /// \brief Client role, once per loop iteration after its predict steps: for k_high one
    ///   k_own_controls (`serializePlayerControls(controls)`, when `controls` is non-empty), then
    ///   k_actions k_messages (`encodeActions` of consecutive runs of at most
    ///   k_max_actions_per_message actions each, in order, when `actions` is non-empty); for k_low
    ///   nothing.
    /// \pre Role::k_client; `beginClientTick` called at least once.
    void recordOwnTick(std::span<PlayerControls const> controls,
                       std::span<AgentAction const> actions);

    /// \brief The records written since the last call, in write order.
    [[nodiscard]] std::vector<Record> takeRecords();

    /// \brief The current recording time (0 before the first tick call).
    [[nodiscard]] NanosecondI64 now() const;

   private:
    struct ChainState {
        std::optional<std::vector<std::byte>> previous;
        std::int64_t last_key_tick = 0;
    };

    /// \brief Counts one tick call.
    void advanceClock() { ++m_tick_calls; }
    /// \brief n, the current tick index.
    [[nodiscard]] std::int64_t tickIndex() const { return m_tick_calls - 1; }
    /// \brief Whether tick n records a world under this fidelity.
    [[nodiscard]] bool worldDue() const;
    /// \brief Writes the world record (with `presentation`) and, when it is a key, the keyframe
    ///   group.
    void recordWorld(TickBytes& bytes, StreamMemory const& memory);
    /// \brief Writes `full_bytes` as the chain's key or delta (see the class \detail); true when
    ///   it wrote a key.
    [[nodiscard]] bool writeChain(ChainState& chain, RecordKind key_kind, RecordKind delta_kind,
                                  std::vector<std::byte> full_bytes);
    /// \brief Appends one record at the current time.
    void push(RecordKind kind, std::vector<std::byte> payload);

    Role m_role;
    Fidelity m_fidelity;
    std::int64_t m_tick_calls = 0;
    ChainState m_world_chain;
    ChainState m_input_chain;
    std::vector<Record> m_records;
};

}  // namespace unbound::replay
