/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <stop_token>

#include "src/unbound/audio/sound_types.hpp"

namespace unbound {

/// \brief The sound thread's output rate in Hz (stereo float).
inline constexpr int k_sound_sample_rate = 44'100;

class SoundQueue;
class SoundTap;
class SoundSceneQueue;
template <typename T>
class SnapshotBuffer;

/// \brief The sound thread: owns an SDL stereo audio stream and one SoundMixer. Each ~5 ms poll it
///   drains `queue`, reads listener, scene and volumes (`kind_volumes` fresh each poll), calls
///   applySoundPoll, then renders 10 ms chunks until ~20 ms are queued at the device, times
///   `master_volume` (read fresh each poll), clipped to [-1, 1].
/// \detail If no audio device is available it logs and returns (the game stays playable, just
///   silent). SDL's audio subsystem is init/quit inside here. `banks` is handed to the
///   SoundMixer constructor.
///   `tap` (nullable): while it is enabled, each poll renders one chunk at each time of
///   captureChunkTimes(mixer cursor, now) and pushes every chunk, after gain and clamp, to the
///   tap with that time; the device gets a chunk only while fewer than 10 chunks are queued on it.
///   The tapped stream thus follows wall time without gaps even when the device pulls late.
///   While the tap is disabled or null, the poll renders as described above and pushes each
///   device chunk to an enabled tap with the render time passed to renderChunk. Without an audio
///   device nothing is pushed.
/// \pre every pointer except `tap` is non-null; every non-null pointer outlives the call.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume,
                    SnapshotBuffer<SoundKindVolumes>* kind_volumes, VoiceBanks const* banks,
                    SoundTap* tap);

}  // namespace unbound
