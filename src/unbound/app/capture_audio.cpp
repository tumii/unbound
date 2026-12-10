/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/app/capture_audio.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>

namespace unbound::app {

namespace {

constexpr std::int64_t k_ns_per_s = 1'000'000'000;
constexpr std::uint32_t k_wav_header_bytes = 44;
constexpr long k_pcm16_max = 32767;

/// \brief Appends `value` to `*bytes` as `width` little-endian bytes.
void appendLittleEndian(std::vector<std::uint8_t>* bytes, std::uint32_t value, int width) {
    for (int i = 0; i < width; ++i) {
        bytes->push_back(static_cast<std::uint8_t>((value >> (8 * i)) & 0xFFU));
    }
}

/// \brief Appends the four ASCII characters of `tag` to `*bytes`.
void appendTag(std::vector<std::uint8_t>* bytes, char const (&tag)[5]) {
    bytes->insert(bytes->end(), tag, tag + 4);
}

}  // namespace

CaptureAudio::CaptureAudio(int sample_rate, VoiceSampleBank const& samples,
                           SoundKindVolumes volumes, float master_gain)
    : m_sample_rate(sample_rate),
      m_mixer(sample_rate, samples),
      m_volumes(volumes),
      m_master_gain(master_gain) {}

void CaptureAudio::render(SoundQueue* queue, ListenerPose const& listener, SoundScene scene,
                          std::int64_t now_ns, int samples) {
    std::vector<SoundEvent> const events = queue->drain();
    applySoundPoll(&m_mixer, events, listener, &scene, m_volumes);
    int const piece = m_sample_rate / 100;
    for (int offset = 0; offset < samples; offset += piece) {
        int const n = std::min(piece, samples - offset);
        std::int64_t const at = now_ns + static_cast<std::int64_t>(offset) * k_ns_per_s /
                                             static_cast<std::int64_t>(m_sample_rate);
        std::vector<float> const chunk = m_mixer.renderChunk(at, n);
        for (float const v : chunk) {
            m_interleaved.push_back(std::clamp(v * m_master_gain, -1.0F, 1.0F));
        }
    }
}

std::vector<float> const& CaptureAudio::interleaved() const { return m_interleaved; }

std::vector<std::uint8_t> encodeWavPcm16(std::span<float const> interleaved, int sample_rate) {
    auto const data_bytes = static_cast<std::uint32_t>(2 * interleaved.size());
    auto const rate = static_cast<std::uint32_t>(sample_rate);
    std::vector<std::uint8_t> bytes;
    bytes.reserve(k_wav_header_bytes + data_bytes);
    appendTag(&bytes, "RIFF");
    appendLittleEndian(&bytes, 36 + data_bytes, 4);
    appendTag(&bytes, "WAVE");
    appendTag(&bytes, "fmt ");
    appendLittleEndian(&bytes, 16, 4);
    appendLittleEndian(&bytes, 1, 2);
    appendLittleEndian(&bytes, 2, 2);
    appendLittleEndian(&bytes, rate, 4);
    appendLittleEndian(&bytes, rate * 4, 4);
    appendLittleEndian(&bytes, 4, 2);
    appendLittleEndian(&bytes, 16, 2);
    appendTag(&bytes, "data");
    appendLittleEndian(&bytes, data_bytes, 4);
    for (float const v : interleaved) {
        long const scaled = std::clamp(std::lround(static_cast<double>(v) * k_pcm16_max),
                                       -k_pcm16_max, k_pcm16_max);
        appendLittleEndian(&bytes, static_cast<std::uint32_t>(static_cast<std::uint16_t>(scaled)),
                           2);
    }
    return bytes;
}

bool writeWavFile(std::string const& path, std::span<float const> interleaved, int sample_rate) {
    std::vector<std::uint8_t> const bytes = encodeWavPcm16(interleaved, sample_rate);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) return false;
    file.write(reinterpret_cast<char const*>(bytes.data()),
               static_cast<std::streamsize>(bytes.size()));
    file.flush();
    return static_cast<bool>(file);
}

}  // namespace unbound::app
