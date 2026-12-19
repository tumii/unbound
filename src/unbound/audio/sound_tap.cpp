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

}  // namespace unbound
