#pragma once

#include <stop_token>

namespace unbound {

class SoundQueue;
class SoundSceneQueue;
struct ListenerPose;
struct SoundKindVolumes;
template <typename T>
class SnapshotBuffer;

/// \brief The sound thread: owns an SDL stereo audio stream and one SoundMixer. Each ~5 ms poll it
///   drains `queue`, then calls, in order, setListener(listener->read()), setScene(scenes->read())
///   and push() for every drained event (draining first means every event was pushed after the
///   scene its producer published before it, so a reversed-tape event never meets an older tape),
///   then renders 10 ms chunks until ~20 ms are queued at the device, times `master_volume` (read
///   fresh each poll), clipped to [-1, 1].
/// \detail `kind_volumes` (read fresh each poll) goes to SoundMixer::setKindVolumes.
///   If no audio device is available it logs and returns (the game stays playable, just
///   silent). SDL's audio subsystem is init/quit inside here.
/// \pre every pointer is non-null and outlives the call.
/// \todo ISSUE 26-10-03-08 Audio test gaps and tuning-pinned expectations
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume,
                    SnapshotBuffer<SoundKindVolumes>* kind_volumes);

}  // namespace unbound
