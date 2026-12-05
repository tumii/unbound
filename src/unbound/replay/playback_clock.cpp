/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/replay/playback_clock.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>

namespace unbound::replay {

PlaybackClock::PlaybackClock(NanosecondI64 start, NanosecondI64 end)
    : m_start(start), m_end(end), m_position(start) {
    assert(start <= end);
}

NanosecondI64 PlaybackClock::clamped(NanosecondI64 t) const {
    return std::clamp(t, m_start, m_end);
}

void PlaybackClock::faster() {
    m_percent = m_percent == -k_speed_step_percent
                    ? k_speed_step_percent
                    : std::min(m_percent + k_speed_step_percent, k_speed_max_percent);
}

void PlaybackClock::slower() {
    m_percent = m_percent == k_speed_step_percent
                    ? -k_speed_step_percent
                    : std::max(m_percent - k_speed_step_percent, -k_speed_max_percent);
}

void PlaybackClock::setSpeed(int percent) { m_percent = snappedPlaybackPercent(percent); }

void PlaybackClock::reset() {
    m_percent = 100;
    m_paused = false;
}

void PlaybackClock::togglePause() {
    if (!m_paused) {
        m_paused = true;
        return;
    }
    if (m_percent > 0 && m_position == m_end) {
        m_position = m_start;
        ++m_jumps;
    } else if (m_percent < 0 && m_position == m_start) {
        m_position = m_end;
        ++m_jumps;
    }
    m_paused = false;
}

void PlaybackClock::advance(NanosecondI64 wall) {
    assert(wall >= 0 * ns);
    if (m_paused) return;
    double const scaled =
        static_cast<double>(wall.numerical_value_in(ns)) * static_cast<double>(m_percent) / 100.0;
    m_position = clamped(m_position + std::llround(scaled) * ns);
    if ((m_percent > 0 && m_position == m_end) || (m_percent < 0 && m_position == m_start)) {
        m_paused = true;
    }
}

void PlaybackClock::jumpBy(NanosecondI64 delta) {
    m_position = clamped(m_position + delta);
    ++m_jumps;
}

void PlaybackClock::jumpTo(NanosecondI64 t) {
    m_position = clamped(t);
    ++m_jumps;
}

void PlaybackClock::setEnd(NanosecondI64 end) {
    assert(m_start <= end);
    m_end = end;
    m_position = clamped(m_position);
}

}  // namespace unbound::replay
