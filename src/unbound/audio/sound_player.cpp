/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/audio/sound_player.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <thread>
#include <vector>

#include "src/unbound/audio/sound_knowledge.hpp"
#include "src/unbound/audio/sound_mixer.hpp"
#include "src/unbound/audio/sound_queue.hpp"
#include "src/unbound/audio/sound_tap.hpp"
#include "src/unbound/audio/sound_types.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound {

void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume,
                    SnapshotBuffer<SoundKindVolumes>* kind_volumes, VoiceBanks const* banks,
                    SoundTap* tap, SnapshotBuffer<SoundKnowledge>* knowledge) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("[sound] audio unavailable, playing silently: %s", SDL_GetError());
        return;
    }
    SDL_AudioSpec spec{};
    spec.freq = k_sound_sample_rate;
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;
    SDL_AudioStream* stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream == nullptr) {
        SDL_Log("[sound] could not open audio stream: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(stream);

    // ISSUE 26-12-29-00 No sound plays until every voice clip is resampled
    SoundMixer mixer(k_sound_sample_rate, *banks, stop_token);
    constexpr int k_chunk_frames = k_sound_sample_rate / 100;
    constexpr int k_chunk_bytes = k_chunk_frames * 2 * static_cast<int>(sizeof(float));
    constexpr int k_target_buffered_chunks = 2;
    constexpr int k_capture_device_chunks = 10;
    auto const now_ns = [] {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    std::shared_ptr<SoundScene const> applied_scene;
    std::shared_ptr<SoundKnowledge const> applied_known;
    while (!stop_token.stop_requested()) {
        std::vector<SoundEvent> events = queue->drain();
        std::shared_ptr<SoundKnowledge const> const known =
            knowledge != nullptr ? knowledge->readShared() : nullptr;
        bool const filtered = known != nullptr && known->active;
        if (filtered) {
            std::erase_if(events,
                          [&](SoundEvent const& event) { return !soundAudible(*known, event); });
        }
        // Loop selection runs on a newly published scene or knowledge, or again on the same ones
        // while a newcomer waits for a voice; the listener's gains follow every chunk regardless.
        std::shared_ptr<SoundScene const> const scene = scenes->readShared();
        bool const select =
            scene != applied_scene || known != applied_known || mixer.newcomerWaiting();
        std::optional<SoundScene> audible;
        if (select && filtered) audible = audibleScene(*known, *scene);
        SoundScene const* const selected = audible.has_value() ? &*audible : scene.get();
        applySoundPoll(&mixer, events, listener->read(), select ? selected : nullptr,
                       kind_volumes->read());
        applied_scene = scene;
        applied_known = known;
        float const gain = master_volume->read();
        if (tap != nullptr && tap->enabled()) {
            for (std::int64_t const t : captureChunkTimes(mixer.cursorNs(), now_ns())) {
                std::vector<float> chunk = mixer.renderChunk(t, k_chunk_frames);
                for (float& v : chunk) v = std::clamp(v * gain, -1.0F, 1.0F);
                if (SDL_GetAudioStreamQueued(stream) < k_capture_device_chunks * k_chunk_bytes) {
                    SDL_PutAudioStreamData(stream, chunk.data(),
                                           static_cast<int>(chunk.size() * sizeof(float)));
                }
                tap->push(t, chunk);
            }
        } else {
            for (int i = 0;
                 i <= k_target_buffered_chunks &&
                 SDL_GetAudioStreamQueued(stream) < k_target_buffered_chunks * k_chunk_bytes;
                 ++i) {
                std::int64_t const render_ns = now_ns();
                std::vector<float> chunk = mixer.renderChunk(render_ns, k_chunk_frames);
                for (float& v : chunk) v = std::clamp(v * gain, -1.0F, 1.0F);
                SDL_PutAudioStreamData(stream, chunk.data(),
                                       static_cast<int>(chunk.size() * sizeof(float)));
                if (tap != nullptr) tap->push(render_ns, chunk);
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    SDL_DestroyAudioStream(stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace unbound
