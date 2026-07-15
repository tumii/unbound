#include "src/fpsz/audio/sound_player.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <thread>
#include <vector>

#include "src/fpsz/audio/sound.hpp"

namespace fpsz {

namespace {

constexpr int k_sample_rate = 44100;

// Render a ToneSpec to mono float PCM: a sine at freq under a quick attack +
// linear decay envelope, so it reads as a "blip" / "thud" rather than a click.
std::vector<float> renderTone(ToneSpec const& tone) {
    int const samples = std::max(1, k_sample_rate * tone.duration_ms / 1000);
    std::vector<float> pcm(static_cast<std::size_t>(samples));
    for (int i = 0; i < samples; ++i) {
        double const phase = 2.0 * M_PI * tone.freq_hz * i / k_sample_rate;
        double const progress = static_cast<double>(i) / samples;
        double const envelope = (1.0 - progress) * std::min(1.0, progress * 20.0);
        pcm[static_cast<std::size_t>(i)] =
            static_cast<float>(std::sin(phase) * envelope * tone.amplitude);
    }
    return pcm;
}

}  // namespace

void runSoundThread(std::stop_token stop_token, SoundQueue* queue) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("[sound] audio unavailable, playing silently: %s", SDL_GetError());
        return;
    }
    SDL_AudioSpec spec{};
    spec.freq = k_sample_rate;
    spec.format = SDL_AUDIO_F32;
    spec.channels = 1;
    SDL_AudioStream* stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream == nullptr) {
        SDL_Log("[sound] could not open audio stream: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(stream);

    // Each drained event is rendered to PCM and scheduled onto the SoundMixer at
    // its play time; the mixer MIXES overlapping tones (a hit and its remote
    // confirmation sound together) instead of the old serialize-into-one-stream
    // (which dropped bursts past a latency cap). We keep a couple of 10ms chunks
    // queued at the device so the ~5ms poll can't underrun -- small enough that
    // a tone scheduled a few ticks early (the look-ahead) still lands in a
    // not-yet-produced chunk rather than the fixed buffer latency.
    SoundMixer mixer(k_sample_rate);
    constexpr int k_chunk_frames = k_sample_rate / 100;  // 10ms, exact at 44100
    constexpr int k_chunk_bytes = k_chunk_frames * static_cast<int>(sizeof(float));
    constexpr int k_target_buffered_chunks = 2;  // ~20ms of headroom
    auto const now_ns = [] {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    while (!stop_token.stop_requested()) {
        for (SoundEvent const& event : queue->drain()) {
            mixer.schedule(event.play_at_ns, renderTone(synthesize(event)));
        }
        // Top the device queue back up to the target buffered chunks (bounded so
        // a failed PutAudioStreamData can't spin).
        for (int i = 0; i <= k_target_buffered_chunks &&
                        SDL_GetAudioStreamQueued(stream) < k_target_buffered_chunks * k_chunk_bytes;
             ++i) {
            std::vector<float> const chunk = mixer.renderChunk(now_ns(), k_chunk_frames);
            SDL_PutAudioStreamData(stream, chunk.data(),
                                   static_cast<int>(chunk.size() * sizeof(float)));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    SDL_DestroyAudioStream(stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace fpsz
