#include "src/unbound/audio/sound_player.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <thread>
#include <utility>
#include <vector>

#include "src/unbound/audio/sound.hpp"
#include "src/unbound/sync/snapshot_buffer.hpp"

namespace unbound {

namespace {

constexpr int k_sample_rate = 44100;

// Identifies one continuous voice: an agent plus which loop it is running.
struct LoopKey {
    std::uint64_t agent_id = 0;
    LoopKind kind = LoopKind::k_jet;
    bool operator<(LoopKey const& o) const {
        return agent_id != o.agent_id ? agent_id < o.agent_id
                                      : static_cast<int>(kind) < static_cast<int>(o.kind);
    }
};

}  // namespace

void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume) {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
        SDL_Log("[sound] audio unavailable, playing silently: %s", SDL_GetError());
        return;
    }
    SDL_AudioSpec spec{};
    spec.freq = k_sample_rate;
    spec.format = SDL_AUDIO_F32;
    spec.channels = 2;  // stereo: sounds are placed in 3D (distance + pan)
    SDL_AudioStream* stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
    if (stream == nullptr) {
        SDL_Log("[sound] could not open audio stream: %s", SDL_GetError());
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }
    SDL_ResumeAudioStreamDevice(stream);

    // Keep a couple of 10ms chunks queued at the device so the ~5ms poll can't
    // underrun -- yet small enough that a tone scheduled a few ticks early (the
    // look-ahead) still lands in a not-yet-produced chunk instead of adding to
    // a fixed buffer latency.
    SoundMixer mixer(k_sample_rate);
    // Live continuous voices, keyed so a loop persists across frames while its
    // agent keeps jetting/attaching (started/stopped by diffing the replace-set).
    std::map<LoopKey, std::unique_ptr<LoopVoice>> voices;
    constexpr int k_chunk_frames = k_sample_rate / 100;  // 10ms, exact at 44100
    constexpr int k_chunk_bytes =
        k_chunk_frames * 2 * static_cast<int>(sizeof(float));  // 2 = stereo
    constexpr int k_target_buffered_chunks = 2;                // ~20ms of headroom
    auto const now_ns = [] {
        return std::chrono::duration_cast<std::chrono::nanoseconds>(
                   std::chrono::steady_clock::now().time_since_epoch())
            .count();
    };
    while (!stop_token.stop_requested()) {
        ListenerPose const pose = listener->read();
        float const gain = master_volume->read();
        for (SoundEvent const& event : queue->drain()) {
            // Local ego-origin sounds are "you": full, centered. Everything else
            // is placed by distance + pan.
            StereoGain const gain = event.origin == SoundOrigin::k_local
                                        ? StereoGain{}
                                        : stereoGainFrom(spatialize(pose, event.source_position));
            std::vector<float> pcm = renderTone(synthesize(event), k_sample_rate);
            if (event.playback_rate != 1.0) pcm = retimeTone(pcm, event.playback_rate);
            mixer.schedule(event.play_at_ns, std::move(pcm), gain);
        }
        // Reconcile the continuous voices against this frame's replace-set:
        // start (attack) new ones, keep+reposition present ones, release
        // (fade-out) the ones no longer in the set.
        SoundScene const scene = scenes->read();
        std::vector<LoopSource> const& active = scene.loops;
        std::map<LoopKey, LoopSource> wanted;
        for (LoopSource const& s : active) wanted[LoopKey{s.source_id, s.kind}] = s;
        for (auto const& [key, src] : wanted) {
            auto it = voices.find(key);
            if (it == voices.end()) {
                it =
                    voices.emplace(key, std::make_unique<LoopVoice>(key.kind, k_sample_rate)).first;
            }
            it->second->attack();  // revive a mid-fade voice so a 1-frame flag drop can't retrigger
            it->second->setPlacement(stereoGainFrom(spatialize(pose, src.position)));
            it->second->setCarveWork(src.carve_work);
            it->second->setRate(scene.tape.rate);
        }
        for (auto& [key, voice] : voices) {
            if (wanted.find(key) == wanted.end()) voice->release();
        }
        std::erase_if(voices, [](auto const& kv) { return kv.second->finished(); });

        // Top the device queue back up to the target buffered chunks (bounded so
        // a failed PutAudioStreamData can't spin).
        for (int i = 0; i <= k_target_buffered_chunks &&
                        SDL_GetAudioStreamQueued(stream) < k_target_buffered_chunks * k_chunk_bytes;
             ++i) {
            std::vector<float> chunk = mixer.renderChunk(now_ns(), k_chunk_frames);
            for (auto& [key, voice] : voices) voice->render(&chunk, k_chunk_frames);
            // Master gain, then clip (loops + tones together).
            for (float& v : chunk) v = std::clamp(v * gain, -1.0F, 1.0F);
            SDL_PutAudioStreamData(stream, chunk.data(),
                                   static_cast<int>(chunk.size() * sizeof(float)));
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    SDL_DestroyAudioStream(stream);
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

}  // namespace unbound
