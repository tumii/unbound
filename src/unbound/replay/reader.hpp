/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <vector>

#include "src/unbound/net/messages.hpp"
#include "src/unbound/replay/replay_codec.hpp"
#include "src/unbound/replay/replay_format.hpp"
#include "unbound/state/agent_presentation.hpp"
#include "unbound/state/controls.hpp"
#include "unbound/state/world.hpp"

namespace unbound::replay {

/// \brief One recorded datagram and its recording time.
struct TimedMessage {
    NanosecondI64 time{};
    std::vector<std::byte> datagram;
};

/// \brief One agent's input as the server applied it in one recorded tick
/// (`ReplayReader::inputsAt`).
struct RecordedAgentInput {
    std::uint64_t agent_id = 0;
    PlayerInputState input;
};

/// \brief Random access over one decoded replay: worlds at any recording time, the convergent
///   state and one-shot messages around it, and the viewer.
/// \detail Owns the whole decoded file. A world record is rebuildable when a k_world_key precedes
///   or is it in file order (a k_world_delta before the first key is an orphan, as ChainDecoder
///   counts it, and is ignored). A segment is one k_world_key and the deltas after it up to the
///   next key; `worldAt` decodes whole segments on demand and keeps the decoded worlds of the two
///   segments it touched last. Own-controls records are ignored; input records feed `inputsAt`,
///   indexed the same way (an input segment is one k_input_key and the k_input_deltas after it;
///   a k_input_delta before the first k_input_key is an orphan and ignored). A k_message whose
///   datagram `messageType` rejects is in neither the convergent nor the one-shot index. Records
///   may be appended later (`append`, the growing live buffer); every query then
///   answers exactly as a reader constructed from all records at once would. The oldest ones may
///   be dropped (`dropBefore`). Not thread-safe.
class ReplayReader {
   public:
    /// \brief Indexes `replay` (no world is decoded yet).
    /// \throws std::runtime_error "replay has no world" when no world record is rebuildable (no
    ///   k_world_key, e.g. only orphan deltas or no world record at all).
    explicit ReplayReader(DecodedReplay replay);

    /// \brief An empty reader for `header`: no records, `hasWorld()` false. Records arrive
    ///   through `append`; until one of them is a k_world_key, `start`, `end` and `worldAt` must
    ///   not be called, while `convergentAt`, `oneShotsBetween` and `viewerAt` already answer
    ///   over what was appended.
    explicit ReplayReader(Header header);

    /// \brief Indexes `records` as if they had followed the existing ones in the file, so that
    ///   every query answers exactly as a reader constructed from the old and the new records in
    ///   one DecodedReplay would (the header is unchanged). A cached segment that the new deltas
    ///   extend is extended on its next use rather than decoded again. An empty `records`
    ///   changes nothing.
    /// \pre The times in `records` are non-decreasing and none is earlier than the last existing
    ///   record's time.
    void append(std::vector<Record> records);

    /// \brief Forgets what lies before the last k_world_key with time <= `t`: `start()` is then
    /// that
    ///   key's time. Changes nothing when no k_world_key has time <= `t` or only the first one has.
    /// \detail Of the records before that key only the latest k_message of each convergent type
    ///   stays, with its own time, so for every time at or after the new `start()` `worldAt`,
    ///   `presentationAt`, `convergentAt` and `viewerAt` answer as before. `oneShotsBetween` finds
    ///   no message recorded before the key, and `inputsAt` no input before the first k_input_key
    ///   after it. Later appends continue the stream as before.
    void dropBefore(NanosecondI64 t);

    /// \brief Whether a rebuildable world record (a k_world_key) has been indexed.
    [[nodiscard]] bool hasWorld() const { return !m_worlds.empty(); }

    /// \brief The file's header.
    [[nodiscard]] Header const& header() const { return m_replay.header; }
    /// \brief The time of the first rebuildable world record (the first k_world_key). Not 0 for
    ///   a ring file, whose records keep their original times.
    /// \pre hasWorld().
    [[nodiscard]] NanosecondI64 start() const { return m_worlds.front().time; }
    /// \brief The time of the last rebuildable world record.
    /// \pre hasWorld().
    [[nodiscard]] NanosecondI64 end() const { return m_worlds.back().time; }

    /// \brief The world at `t`, clamped to [start, end]: with `a` the last rebuildable world
    ///   record whose time is <= t (the last one in file order when several share that time) and
    ///   `b` the next one, `a`'s world when its time equals t or there is no `b`, else
    ///   `interpolateWorld(a, b, (t - a.time) / (b.time - a.time))`.
    /// \pre hasWorld().
    /// \throws std::runtime_error when a segment it has to decode has a delta that does not decode
    ///   against its base, or a world that `deserializeWorldState` rejects.
    [[nodiscard]] WorldState worldAt(NanosecondI64 t);

    /// \brief The recorded presentation at `t`, clamped to [start, end]: the presentation the world
    ///   record `a` of `worldAt`'s rule carries (its `SnapshotSections::k_presentation` section),
    ///   never interpolated; an empty `WorldPresentation` when that record carries none.
    /// \pre hasWorld().
    /// \throws std::runtime_error as `worldAt`.
    [[nodiscard]] WorldPresentation presentationAt(NanosecondI64 t);

    /// \brief For each convergent type (`isConvergentMessage`), the latest k_message of it with
    ///   time <= t (the last in file order among equal times), in ascending MessageType order;
    ///   types never seen by `t` are absent.
    [[nodiscard]] std::vector<std::vector<std::byte>> convergentAt(NanosecondI64 t) const;

    /// \brief The non-convergent k_messages with time in (from, to], in file order, when
    ///   from < to; those with time in [to, from), newest first (reverse file order), when
    ///   to < from; none when from == to.
    [[nodiscard]] std::vector<TimedMessage> oneShotsBetween(NanosecondI64 from,
                                                            NanosecondI64 to) const;

    /// \brief The viewer at `t` (RecordKind's viewer rule): consider the records with time <= t;
    ///   the agent id of the last k_viewer among them when no k_world_key follows it in file
    ///   order; nullopt when a k_world_key comes after the last k_viewer (a keyframe group
    ///   without a viewer), or when there is no k_viewer at all. Before the first k_world_key the
    ///   latest k_viewer counts. A k_viewer whose payload is not 8 bytes is ignored. The id is
    ///   returned as recorded; it may name no agent of `worldAt(t)`.
    [[nodiscard]] std::optional<std::uint64_t> viewerAt(NanosecondI64 t) const;

    /// \brief The inputs the server applied in the tick shown at `t`, one per agent, with the
    ///   short edges of the last `edge_hold` held.
    /// \detail
    ///   - The tick: `a` is the world record `worldAt(t)` takes as its `a` (the last world record
    ///     with time <= t, t clamped to [start, end]). The tick's input is the input record,
    ///     rebuilt along the input chain, whose time equals `a`'s (the last in file order when
    ///     several share it). None (a file without input records -- k_low and client files have
    ///     none --, an orphan input delta, no input at that time): empty result.
    ///   - Agent ids: entry i of that input belongs to agent i of the world record immediately
    ///     before `a` in time order (the world the tick stepped). Empty result when `a` is the
    ///     first world record or that world's agent count differs from the entry count. The
    ///     result lists the entries in that agent order.
    ///   - `input.controls` is the entry's controls. `input.intents`: copied from an entry that
    ///     decides (`PlayerIntents`). For an entry with an authored action list, `jump_pressed`,
    ///     `dash_pressed`, `fire_pressed` and `reload_pressed` are true when the list holds an
    ///     action of kind `k_jump`, `k_dash`, `k_fire` and `k_reload` respectively; every other
    ///     intent is default.
    ///   - Edge hold: each of those four edges is also true when an input record with time in
    ///     (a.time - edge_hold, a.time) has it in the entry of the same index (derived by the rule
    ///     above). Only records whose entry count equals the tick's count take part. No record
    ///     later than `a` takes part. `edge_hold == 0`: the tick alone. Levels (`controls`, and
    ///     the intents other than those four) are never held.
    ///   - After `append`, the result equals that of a reader constructed from all records at
    ///     once.
    /// \pre hasWorld(); edge_hold >= 0.
    /// \throws std::runtime_error when an input or world record it must rebuild does not decode
    ///   (ChainDecoder::feed, deserializeWorldInput, deserializeWorldState).
    [[nodiscard]] std::vector<RecordedAgentInput> inputsAt(NanosecondI64 t,
                                                           NanosecondI64 edge_hold);

   private:
    struct WorldEntry {
        NanosecondI64 time{};
        std::size_t segment = 0;
        std::size_t index_in_segment = 0;
    };
    struct MessageEntry {
        NanosecondI64 time{};
        std::size_t record = 0;
    };
    struct ViewerEntry {
        NanosecondI64 time{};
        std::optional<std::uint64_t> viewer;
    };
    struct DecodedWorld {
        WorldState world;
        WorldPresentation presentation;
    };
    struct InputEntry {
        NanosecondI64 time{};
        std::size_t segment = 0;
        std::size_t index_in_segment = 0;
    };
    struct CachedInputSegment {
        std::size_t segment = 0;
        ChainDecoder chains;
        std::vector<WorldInput> inputs;
    };
    struct CachedSegment {
        std::size_t segment = 0;
        ChainDecoder chains;
        std::shared_ptr<std::vector<DecodedWorld>> worlds;
    };

    /// \brief Adds `m_replay.records[index]` to the indexes (the constructor's per-record rule).
    void indexRecord(std::size_t index);
    /// \brief The decoded worlds of `segment`, from the cache (first decoding the records an
    ///   `append` added to it since it was cached) or decoded now (evicting the segment touched
    ///   longest ago when two are held).
    [[nodiscard]] std::shared_ptr<std::vector<DecodedWorld> const> segmentWorlds(
        std::size_t segment);
    /// \brief The world and presentation of `m_worlds[index]`.
    [[nodiscard]] DecodedWorld decodedOf(std::size_t index);
    /// \brief The world of `m_worlds[index]`.
    [[nodiscard]] WorldState worldOf(std::size_t index);
    /// \brief The index into `m_worlds` of the last record whose time is <= `t` clamped to
    ///   [start, end] (`worldAt`'s `a`).
    [[nodiscard]] std::size_t recordBefore(NanosecondI64 t) const;
    /// \brief The decoded input of `m_inputs[index]`, from the one cached input segment (first
    ///   decoding the records an `append` added to it) or after decoding its segment now, which
    ///   replaces the cached one. A throw leaves no input segment cached.
    [[nodiscard]] WorldInput const& inputOf(std::size_t index);

    DecodedReplay m_replay;
    std::vector<WorldEntry> m_worlds;
    std::vector<std::vector<std::size_t>> m_segments;
    std::map<MessageType, std::vector<MessageEntry>> m_convergent;
    std::vector<MessageEntry> m_one_shots;
    std::vector<ViewerEntry> m_viewer_events;
    std::vector<CachedSegment> m_cache;
    std::vector<InputEntry> m_inputs;
    std::vector<std::vector<std::size_t>> m_input_segments;
    std::optional<CachedInputSegment> m_input_cache;
};

}  // namespace unbound::replay
