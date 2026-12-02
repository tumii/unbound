/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <vector>

#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_types.hpp"

namespace unbound::app {

/// \brief The capture's offline sound: the sound thread's mixing (audio/sound_player.cpp:
///   applySoundPoll, renderChunk, master gain, clip) driven by the caller's virtual clock and
///   collected in memory instead of an SDL device.
class CaptureAudio {
   public:
    /// \brief A mixer at `sample_rate` over `samples`, with `volumes` per cue kind and
    ///   `master_gain` on every rendered value; nothing rendered yet.
    /// \pre sample_rate >= 100; master_gain >= 0.
    CaptureAudio(int sample_rate, VoiceSampleBank const& samples, SoundKindVolumes volumes,
                 float master_gain);

    /// \brief Mixes the next `samples` frames and appends them.
    /// \detail Drains `queue`, then applySoundPoll(mixer, those events, listener, scene,
    ///   volumes), then renders in consecutive pieces of at most sample_rate / 100 frames: piece
    ///   k starting `o` frames into this call is renderChunk(now_ns + floor(o * 1e9 /
    ///   sample_rate), n). Every value becomes clamp(value * master_gain, -1, 1). samples == 0
    ///   still drains and applies the poll and appends nothing.
    /// \pre queue is non-null; samples >= 0.
    void render(SoundQueue* queue, ListenerPose const& listener, SoundScene scene,
                std::int64_t now_ns, int samples);

    /// \brief Everything rendered so far, interleaved L/R (2 floats per frame), each in [-1, 1].
    [[nodiscard]] std::vector<float> const& interleaved() const;

   private:
    int m_sample_rate;
    SoundMixer m_mixer;
    SoundKindVolumes m_volumes;
    float m_master_gain;
    std::vector<float> m_interleaved;
};

/// \brief The bytes of a 16-bit PCM stereo WAV file holding `interleaved` at `sample_rate`.
/// \detail A 44-byte little-endian header: "RIFF", 36 + D (u32), "WAVE", "fmt ", 16 (u32),
///   1 (u16, PCM), 2 (u16 channels), sample_rate (u32), sample_rate * 4 (u32 byte rate),
///   4 (u16 block align), 16 (u16 bits), "data", D (u32); then D = 2 * interleaved.size() bytes:
///   each value v as the int16 clamp(lround(v * 32767), -32767, 32767), in order.
/// \pre interleaved.size() is even; sample_rate > 0.
[[nodiscard]] std::vector<std::uint8_t> encodeWavPcm16(std::span<float const> interleaved,
                                                       int sample_rate);

/// \brief Writes encodeWavPcm16(interleaved, sample_rate) to `path` (its parent must exist),
///   replacing any file there; false when the file cannot be opened or fully written.
/// \pre as encodeWavPcm16.
[[nodiscard]] bool writeWavFile(std::string const& path, std::span<float const> interleaved,
                                int sample_rate);

}  // namespace unbound::app
