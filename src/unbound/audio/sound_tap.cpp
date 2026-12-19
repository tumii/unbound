/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_tap.hpp"

#include <utility>

namespace unbound {

void SoundTap::setEnabled(bool enabled) { m_enabled.store(enabled); }

bool SoundTap::enabled() const { return m_enabled.load(); }

void SoundTap::push(std::int64_t render_ns, std::span<float const> samples) {
    if (!m_enabled.load()) return;
    std::scoped_lock const lock(m_mutex);
    m_chunks.push_back(
        SoundTapChunk{render_ns, std::vector<float>(samples.begin(), samples.end())});
}

std::vector<SoundTapChunk> SoundTap::drain() {
    std::scoped_lock const lock(m_mutex);
    return std::exchange(m_chunks, {});
}

std::vector<std::int64_t> captureChunkTimes(std::int64_t cursor_ns, std::int64_t now_ns) {
    std::int64_t const start = cursor_ns < now_ns - k_capture_max_lag_ns ? now_ns : cursor_ns;
    std::vector<std::int64_t> times;
    for (std::int64_t t = start; t < now_ns + k_capture_lead_ns; t += k_sound_chunk_ns) {
        times.push_back(t);
    }
    return times;
}

}  // namespace unbound
