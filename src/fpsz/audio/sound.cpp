#include "src/fpsz/audio/sound.hpp"

#include <algorithm>

namespace fpsz {

std::vector<float> SoundMixer::renderChunk(std::int64_t now_ns, int samples) {
    if (samples < 0) samples = 0;
    if (!m_started || m_cursor_ns < now_ns) {
        m_cursor_ns = now_ns;  // first chunk, or catch up after an underrun
        m_started = true;
    }
    // Anchor a late tone's start to the cursor EXACTLY ONCE, so it plays from
    // its first sample. Re-clamping to the advancing cursor every chunk would
    // restart the tone at sample 0 each chunk (an endless hum) and never let
    // it finish, growing m_pending without bound.
    for (Scheduled& s : m_pending) {
        if (!s.anchored) {
            if (s.play_at_ns < m_cursor_ns) s.play_at_ns = m_cursor_ns;
            s.anchored = true;
        }
    }
    std::vector<float> out(static_cast<std::size_t>(samples), 0.0F);
    for (Scheduled const& s : m_pending) {
        // Sample index of `s` at the cursor: negative => starts later in this
        // chunk; positive => began in an earlier chunk, resume mid-tone.
        std::int64_t const off = (m_cursor_ns - s.play_at_ns) * m_sample_rate / 1'000'000'000;
        for (int c = 0; c < samples; ++c) {
            std::int64_t const si = off + c;
            if (si < 0) continue;
            if (si >= static_cast<std::int64_t>(s.pcm.size())) break;
            out[static_cast<std::size_t>(c)] += s.pcm[static_cast<std::size_t>(si)];
        }
    }
    for (float& v : out) v = std::clamp(v, -1.0F, 1.0F);
    m_cursor_ns += static_cast<std::int64_t>(samples) * 1'000'000'000 / m_sample_rate;
    // Drop tones that have fully played before the new cursor.
    std::erase_if(m_pending, [&](Scheduled const& s) {
        std::int64_t const dur_ns =
            static_cast<std::int64_t>(s.pcm.size()) * 1'000'000'000 / m_sample_rate;
        return s.play_at_ns + dur_ns <= m_cursor_ns;
    });
    return out;
}

ToneSpec synthesize(SoundEvent event) {
    bool const local = event.origin == SoundOrigin::k_local;
    switch (event.kind) {
        case SoundKind::k_fire:
            // Short blip; the local (predicted) shot is crisper than remote.
            return local ? ToneSpec{880.0, 55, 0.25} : ToneSpec{620.0, 55, 0.18};
        case SoundKind::k_explosion:
            // Low, longer thud; local is a touch brighter/louder than remote.
            return local ? ToneSpec{150.0, 260, 0.35} : ToneSpec{110.0, 300, 0.28};
    }
    return ToneSpec{440.0, 50, 0.2};
}

}  // namespace fpsz
