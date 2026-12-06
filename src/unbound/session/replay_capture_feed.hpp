/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <string>

#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/replay/playback_clock.hpp"
#include "src/unbound/replay/reader.hpp"
#include "src/unbound/replay/time_remap.hpp"
#include "src/unbound/session/session_feed.hpp"
#include "src/unbound/session/session_view.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound {

/// \brief The lockstep replay feed of an offline capture: publishes a replay's views on the
///   recording-time grid start + k x k_physics_tick_ns, stamped with a virtual clock, so a frame
///   loop driven by video time draws every frame at its exact recording time and hears every
///   one-shot at it. The published SessionView spectates: every recorded agent is in `others`,
///   none is in `local`.
/// \detail Not thread-safe; reads no clock; starts no thread.
class ReplayCaptureFeed {
   public:
    /// \brief A feed over `reader` whose stamps and clock speed follow `remap`; it has published
    ///   nothing yet; its clock is not paused.
    /// \pre reader.hasWorld(); reader.start() <= remap.fromNs() <= reader.end().
    ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, replay::TimeRemap remap,
                      std::int64_t epoch_base_ns);

    /// \brief The constant-speed feed: the remap constructor with
    ///   replay::TimeRemap({}, from_ns, speed_percent), so its clock runs at `speed_percent`.
    /// \pre reader.hasWorld(); reader.start() <= from_ns <= reader.end();
    ///   k_playback_speed_step_percent <= speed_percent <= k_playback_speed_max_percent and
    ///   speed_percent % k_playback_speed_step_percent == 0.
    ReplayCaptureFeed(replay::ReplayReader reader, std::string file_name, std::int64_t from_ns,
                      int speed_percent, std::int64_t epoch_base_ns);

    /// \brief The steady-epoch instant at which the capture's video passes recording time
    ///   `recording_ns`: epoch_base_ns + remap.videoNsAt(recording_ns) (negative offsets before
    ///   remap.fromNs()). For the constant-speed feed this is
    ///   epoch_base_ns + floor((recording_ns - from_ns) * 100 / speed_percent), rounded toward
    ///   negative infinity.
    [[nodiscard]] std::int64_t stampNs(std::int64_t recording_ns) const;

    /// \brief Publishes what a frame showing recording time `recording_ns` needs and returns the
    ///   sub-tick fraction that frame draws at.
    /// \detail With tick = k_physics_tick_ns, q = recording_ns + tick and G(t) the largest grid
    ///   point start + k * tick (k >= 0) that is <= min(t, reader.end()):
    ///   - The first call publishes G(q) - tick (only when it is >= start) and then G(q).
    ///   - A later call publishes, in increasing order, every grid point g with
    ///     last < g <= G(q), where last is the latest point already published; it publishes
    ///     nothing when G(q) == last.
    ///   Publishing g: the clock at position g, its speed set to lround(remap.percentAt(g))
    ///   (snapped to the step by PlaybackClock::setSpeed), not paused, then
    ///   SpoolPublisher::publish(reader, clock, jumped = false, live = false, at_live = false,
    ///   file_name, stampNs(g - tick), builder, a staging queue, scenes); each staged sound,
    ///   its play_at_ns re-derived as stampNs(t) from the recording time t its publish timed it at
    ///   (so the snapped clock speed does not shift it inside a ramp), is pushed to `sounds`; then
    ///   the builder's view published to `views`. So after the call views->read()->replay_playback
    ///   has position_ns == G(q), percent == snappedPlaybackPercent(lround(remap.percentAt(G(q))))
    ///   (speed_percent for the constant-speed feed), paused == false, active == true; every round
    ///   and agent of a publish after the first has prev_position from the publish before it; and a
    ///   sound pushed by the publish of g comes from a one-shot recorded at t in (previous point,
    ///   g] with play_at_ns within 1 us of stampNs(t). The first publish pushes no sounds.
    ///   Each publish pushes its SoundScene with tape.rate == the published percent / 100 and a
    ///   tape epoch fixed by the first publish: the feed never jumps or reverses, so the epoch does
    ///   not change across a ramp. Returns
    ///   clamp((q - last) / tick, 0.0, 1.0) with last the latest published point after the call
    ///   (1.0 once q passes reader.end()'s grid point by a tick or more).
    /// \pre recording_ns >= the remap's fromNs() on the first call and >= the previous call's
    /// recording_ns
    ///   after it; the pointers are non-null.
    double showAt(std::int64_t recording_ns, SnapshotBuffer<SessionView>* views, SoundQueue* sounds,
                  SoundSceneQueue* scenes);

    /// \brief How many views showAt has published since construction.
    [[nodiscard]] std::int64_t publishes() const;

   private:
    /// \brief The largest grid point that is <= min(t, reader.end()).
    /// \pre t >= reader.start().
    [[nodiscard]] std::int64_t gridAtOrBefore(std::int64_t t) const;
    /// \brief Publishes grid point `g` as showAt describes.
    void publishPoint(std::int64_t g, SnapshotBuffer<SessionView>* views, SoundQueue* sounds,
                      SoundSceneQueue* scenes);

    replay::ReplayReader m_reader;
    std::string m_file_name;
    replay::TimeRemap m_remap;
    std::int64_t m_epoch_base_ns;
    replay::PlaybackClock m_clock;
    SpoolPublisher m_publisher;
    SessionViewBuilder m_builder;
    bool m_published_any = false;
    std::int64_t m_last_ns = 0;
    std::int64_t m_publishes = 0;
};

}  // namespace unbound
