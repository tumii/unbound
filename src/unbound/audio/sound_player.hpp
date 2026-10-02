#pragma once

#include <stop_token>

namespace unbound {

class SoundQueue;
class SoundSceneQueue;
struct ListenerPose;
template <typename T>
class SnapshotBuffer;

/// \brief The sound thread: owns an SDL stereo audio stream and one SoundMixer. Each ~5 ms poll it
///   calls, in order, setListener(listener->read()), setScene(scenes->read()), push() for every
///   event drained from `queue`, then renders 10 ms chunks until ~20 ms are queued at the device,
///   times `master_volume` (read fresh each poll), clipped to [-1, 1].
/// \detail If no audio device is available it logs and returns (the game stays playable, just
///   silent). SDL's audio subsystem is init/quit inside here.
/// \pre every pointer is non-null and outlives the call.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume);

}  // namespace unbound
