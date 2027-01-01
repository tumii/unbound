/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/net/delay_stream.hpp"
#include "src/unbound/render/session_types.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/session/spool_state.hpp"
#include "src/unbound/shell/playback_command.hpp"
#include "src/unbound/shell/session_datums.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"
#include "unbound/common/units.hpp"

// A joined client's delayed match: the host's delay batches kept as a growing replay, and the
// picture published from it.
namespace unbound {

/// \brief How far behind the newest delayed world the picture plays.
/// \detail Ten batches: a batch lost on the way is sent again after about a round trip, and half a
///   second covers that without stopping the picture.
inline constexpr NanosecondI64 k_delay_playout_ns = 500'000'000 * ns;
/// \brief An error of the playout head up to this is left alone; above it the head steers.
inline constexpr NanosecondI64 k_delay_steer_ns = 50'000'000 * ns;
/// \brief An error of the playout head above this jumps instead of steering.
inline constexpr NanosecondI64 k_delay_resync_ns = 1'000'000'000 * ns;
/// \brief The least wall time between two such jumps.
inline constexpr NanosecondI64 k_delay_resync_interval_ns = 500'000'000 * ns;

/// \brief The most bytes of the stream a DelayedSpool keeps (DelayedSpool::bytes).
/// \detail Engineering choice: about 25 minutes of a match with 32 players.
inline constexpr std::size_t k_delay_spool_max_bytes = std::size_t{256} << 20;
/// \brief What is kept at most once k_delay_spool_max_bytes was passed: the newest half.
inline constexpr std::size_t k_delay_spool_kept_bytes = k_delay_spool_max_bytes / 2;
/// \brief The most bytes of full worlds and records between two world keys of the kept stream: what
///   its reader decodes, and holds decoded, in one piece.
inline constexpr std::size_t k_delay_segment_max_bytes = std::size_t{8} << 20;
/// \brief What one kept record is counted as beside its payload: its own object, its index entry
///   and its allocation, rounded up.
inline constexpr std::size_t k_delay_record_overhead_bytes = 192;

/// \brief Where the delayed viewer's "now" stands.
struct PlayoutHead {
    NanosecondI64 position{};
    NanosecondI64 since_jump{};  ///< wall time since the last jump
    bool jumped = false;         ///< the step that returned this state jumped
};

/// \brief The playout head after `wall` of wall time, for a stream whose worlds span [start, end].
/// \detail target = max(start, end - k_delay_playout_ns).
///   - |target - position| > k_delay_resync_ns and since_jump + wall >= k_delay_resync_interval_ns:
///     position = target, jumped, since_jump = 0.
///   - Otherwise position advances by `wall`, by 1.05 * wall when it is more than k_delay_steer_ns
///     behind target, by 0.95 * wall when more than that ahead (rounded to the ns); then it is
///     clamped to [start, end]. since_jump grows by `wall`.
///   Position never moves backwards except by a jump. Pure.
/// \pre wall >= 0; start <= head.position <= end.
[[nodiscard]] PlayoutHead nextPlayoutHead(PlayoutHead head, NanosecondI64 start, NanosecondI64 end,
                                          NanosecondI64 wall);

/// \brief `streamed` and `live` as one chat list: ordered by received_at_ns (a tie keeps streamed
///   lines first, each list's own order kept), only the newest k_max_chat_backlog. Pure.
[[nodiscard]] std::vector<ChatLineTag> mergedChat(std::vector<ChatLineTag> const& streamed,
                                                  std::vector<ChatLineTag> const& live);

/// \brief A joined client's delayed match: takes the host's batches and publishes the picture.
/// \detail Times are the host's: a batch's world lies at first_tick * k_physics_tick_ns, a message
///   at its own tick. What the host sends is not trusted: the kept stream is bounded in bytes (see
///   `feed`), whatever its worlds unpack to. Not thread-safe; one per client thread.
class DelayedSpool {
   public:
    /// \brief Forgets the stream and the viewer's rewind state; the view keeps counting its round
    ///   and world epochs.
    void reset();

    /// \brief Takes the next batch (runClientThread's Doxygen, "Delayed").
    /// \detail Appends its world and messages to the current map's stream. Dropped whole, with the
    ///   stream unchanged: a batch the DelayWorldDecoder refuses (so after a gap everything up to
    ///   the next key), a batch without a key whose map generation is not the stream's, and one
    ///   whose first_tick no recording time can hold (above INT64_MAX / k_physics_tick_ns / 2).
    ///   A key of another map generation than the stream's, or one that starts before the end of
    ///   the last batch taken, starts a new stream and leaves a rewind: the picture goes on at that
    ///   key's world. Any other key continues the stream, also after a gap.
    ///   When bytes() passes k_delay_spool_max_bytes, the oldest part of the stream is dropped
    ///   until at most k_delay_spool_kept_bytes are left; playback goes on, and a viewer who had
    ///   rewound into the dropped part continues at the oldest world kept.
    /// \throws std::runtime_error when the world does not decode or its tick is outside
    ///   [0, k_max_wire_time_ns] (net/wire_time.hpp); the stream is then unchanged.
    /// \pre as encodeDelayBatch's.
    void feed(DelayBatch const& batch);

    /// \brief Whether a world has arrived since construction or the last reset().
    [[nodiscard]] bool hasPicture() const { return m_reader.has_value(); }

    /// \brief The size of the kept stream: for every record from its oldest world key on, the
    ///   payload plus k_delay_record_overhead_bytes. 0 without a picture.
    /// \detail After a drop of the oldest part the reader also keeps the latest dropped message of
    ///   each convergent type (ReplayReader::dropBefore); these few are not counted.
    [[nodiscard]] std::size_t bytes() const { return m_bytes; }

    /// \brief One iteration: moves the playout head by `wall`, acts on `command`, fills the view
    ///   and publishes it, its sounds and its scene.
    /// \detail `live` is the client's live view of this iteration. Watching (its local player is
    ///   bodiless k_watching): commands rewind, pause and return as nextSpoolState has them, with
    ///   the playout head as the head; the PlaybackView is active and live, at_live at the head,
    ///   end_ns the head. Not watching: commands are ignored, the view is at the head, carries
    ///   `live`'s local player, match state and team count, and its PlaybackView is inactive.
    ///   Both: chat is mergedChat(stream, live), for a viewer that is not watching with the
    ///   stream's k_all lines only; ping, connect progress, session profile, replay
    ///   status, local death, forced team moves, respawn refusals, kill-cam and highlight (neither
    ///   runs, their `ends` counts do) are `live`'s; `delay` is `live`'s without starts_at_ns;
    ///   poll, hit and rewind_first_tick stay empty. mode_changes is the larger of the last
    ///   published one (`live`'s on the first publish after a reset) and the streamed match state's
    ///   mode_changes - `mode_changes_baseline` (0 when that is negative), so it never falls
    ///   between two resets. While the stream holds no match state yet it is the last published
    ///   one. The baseline is below 0 when the host restarted and counts from 0 again while `live`
    ///   still counts the changes of the host before it. The session info, and so the map, is the
    ///   stream's. Epochs: the first publish after a reset and after a new stream has a round_epoch
    ///   and a world_epoch above `live`'s and above every one this spool published; a jump of the
    ///   playout head, entering, moving in and leaving a rewind, and a drop of the oldest part
    ///   raise round_epoch alone.
    /// \pre hasPicture(); the pointers are non-null; wall >= 0.
    void publish(SessionView const& live, std::optional<PlaybackCommand> const& command,
                 std::int64_t mode_changes_baseline, NanosecondI64 wall, std::int64_t now_ns,
                 SnapshotBuffer<SessionView>* out, SoundQueue* sounds, SoundSceneQueue* scenes);

    /// \brief The view last published (its epochs are what a live view must exceed).
    [[nodiscard]] SessionView const& view() const { return m_view.current(); }

   private:
    /// \brief One world key of the kept stream and the records up to the next one.
    struct Segment {
        NanosecondI64 time{};
        std::size_t bytes = 0;  ///< as DelayedSpool::bytes counts them
    };

    /// \brief Starts an empty stream for `map_generation` with the playout head at `time`.
    void startStream(std::uint32_t map_generation, NanosecondI64 time);
    /// \brief Drops the oldest segments as feed() says once bytes() is over its bound.
    void dropOldest();
    /// \brief How many mode changes the match state shown at `position` counts since `baseline`;
    ///   0 without one, and when it is older than the baseline (which may be below 0, see publish).
    [[nodiscard]] std::uint32_t streamedModeChanges(NanosecondI64 position,
                                                    std::int64_t baseline) const;

    DelayWorldDecoder m_decoder;
    std::optional<replay::ReplayReader> m_reader;
    std::uint32_t m_map_generation = 0;
    /// The tick after the last batch taken.
    std::uint64_t m_next_tick = 0;
    /// The last world's full bytes: the next delta's base.
    std::vector<std::byte> m_last_world;
    std::deque<Segment> m_segments;
    /// The full worlds and records of the newest segment, against k_delay_segment_max_bytes.
    std::size_t m_segment_weight = 0;
    std::size_t m_bytes = 0;
    PlayoutHead m_head;
    SpoolState m_state;
    /// A new stream has not been published yet.
    bool m_new_stream = false;
    /// The next publish is a jump although neither the head nor the viewer jumped.
    bool m_jump_pending = false;
    /// The mode-change count last published; empty after a reset.
    std::optional<std::uint32_t> m_mode_changes;
    SpoolPublisher m_publisher;
    SessionViewBuilder m_view;
};

}  // namespace unbound
