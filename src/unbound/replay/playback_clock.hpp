/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "unbound/common/playback_speed.hpp"
#include "unbound/common/units.hpp"

namespace unbound::replay {

/// \brief One speed key press changes the playback speed by this many percent
///   (`k_playback_speed_step_percent`, unbound/common/playback_speed.hpp).
inline constexpr int k_speed_step_percent = k_playback_speed_step_percent;
/// \brief The fastest playback speed, forward and in reverse, in percent
///   (`k_playback_speed_max_percent`).
inline constexpr int k_speed_max_percent = k_playback_speed_max_percent;

/// \brief Playback position and speed over the recording times [start, end]. Pure: reads no clock;
/// the caller passes the elapsed wall time in.
/// \detail Speed is a percent in {-k_speed_max_percent .. -k_speed_step_percent,
///   k_speed_step_percent .. k_speed_max_percent} in steps of k_speed_step_percent; 0 never
///   occurs. A new clock is at `start`, 100 %, not paused, with `jumps() == 0`.
class PlaybackClock {
   public:
    /// \brief A clock at `start`, 100 %, playing, no jumps.
    /// \pre start <= end.
    PlaybackClock(NanosecondI64 start, NanosecondI64 end);

    /// \brief Speed + k_speed_step_percent; -k_speed_step_percent becomes +k_speed_step_percent
    ///   (0 is skipped); stays at +k_speed_max_percent. Position and pause unchanged.
    void faster();
    /// \brief Speed - k_speed_step_percent; +k_speed_step_percent becomes -k_speed_step_percent
    ///   (0 is skipped); stays at -k_speed_max_percent. Position and pause unchanged.
    void slower();
    /// \brief Speed 100 %, not paused. Position unchanged.
    void reset();
    /// \brief Speed `snappedPlaybackPercent(percent)` (unbound/common/playback_speed.hpp: the
    ///   nearest valid speed, 0 skipped toward `percent`'s sign, clamped to +-k_speed_max_percent).
    ///   Position, pause and `jumps()` unchanged.
    void setSpeed(int percent);
    /// \brief Flips pause. Unpausing at `end` with a positive speed moves to `start` first;
    ///   unpausing at `start` with a negative speed moves to `end` first; each such move counts
    ///   as a jump (`jumps()` + 1). When start == end, unpausing moves to the same point and still
    ///   counts a jump.
    void togglePause();
    /// \brief Unless paused: position += wall * percent / 100 (rounded to the ns, halves away from
    ///   zero), clamped to [start, end]. Afterwards, being at `end` with a positive speed or at
    ///   `start` with a negative speed pauses (so advancing while already at that end pauses
    ///   without moving). Paused: nothing changes.
    /// \pre wall >= 0.
    void advance(NanosecondI64 wall);
    /// \brief Position += delta, clamped to [start, end]; speed and pause unchanged; `jumps()` + 1
    ///   (also when the clamp leaves the position where it was).
    void jumpBy(NanosecondI64 delta);
    /// \brief Position = t, clamped to [start, end]; speed and pause unchanged; `jumps()` + 1.
    void jumpTo(NanosecondI64 t);
    /// \brief Moves the end to `end` (a growing live buffer); the position is
    ///   clamped to [start, new end]; speed, pause and `jumps()` are unchanged (a clamp is not a
    ///   jump). Later calls (`advance`, the jumps, `togglePause`) use the new end.
    /// \pre start <= end.
    void setEnd(NanosecondI64 end);

    /// \brief The current recording time, always within [start, end].
    [[nodiscard]] NanosecondI64 position() const { return m_position; }
    /// \brief The speed in percent (never 0).
    [[nodiscard]] int percent() const { return m_percent; }
    /// \brief Whether the clock is paused (advance leaves the position alone).
    [[nodiscard]] bool paused() const { return m_paused; }
    /// \brief How many jumps happened so far (a caller compares it to know one happened).
    [[nodiscard]] std::uint64_t jumps() const { return m_jumps; }
    /// \brief The `start` the clock was constructed with.
    [[nodiscard]] NanosecondI64 start() const { return m_start; }
    /// \brief The current end: the constructor's, or the last `setEnd`'s.
    [[nodiscard]] NanosecondI64 end() const { return m_end; }

   private:
    /// \brief `t` clamped to [start, end].
    [[nodiscard]] NanosecondI64 clamped(NanosecondI64 t) const;

    NanosecondI64 m_start;
    NanosecondI64 m_end;
    NanosecondI64 m_position;
    int m_percent = 100;
    bool m_paused = false;
    std::uint64_t m_jumps = 0;
};

}  // namespace unbound::replay
