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

    // Sounds are queued (concatenated) into one stream, not mixed; drop new
    // ones once ~120ms is already pending so rapid fire can't build unbounded
    // latency. A dropped blip in a burst is imperceptible.
    int const max_queued_bytes = k_sample_rate * static_cast<int>(sizeof(float)) * 120 / 1000;
    while (!stop_token.stop_requested()) {
        for (SoundEvent const& event : queue->drain()) {
            if (SDL_GetAudioStreamQueued(stream) > max_queued_bytes) continue;
            std::vector<float> const pcm = renderTone(synthesize(event));
            SDL_PutAudioStreamData(stream, pcm.data(),
                                   static_cast<int>(pcm.size() * sizeof(float)));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    SDL_DestroyAudioStream(stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace fpsz
