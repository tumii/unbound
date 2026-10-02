#pragma once

#include <stop_token>

namespace unbound {

class SoundQueue;
class SoundSceneQueue;
struct ListenerPose;
template <typename T>
class SnapshotBuffer;

/// \brief The sound thread: owns an SDL STEREO audio stream, drains `queue` (one-shot
///   fire/explosion events) and the latest `scenes` SoundScene (sustained jet/attach voices and the
///   tape rate), and places each against the latest `listener` pose (distance + pan) until stop is
///   requested.
/// \detail If no audio device is available it logs and returns (the game stays playable, just
///   silent). SDL's audio subsystem is init/quit inside here; the caller only needs the buffers.
///   `master_volume` [0,1] scales the final mixed output, read fresh each poll iteration (like
///   `listener`) so a config-menu edit to GameConfig::master_volume_percent (converted to gain by
///   the caller) lands within a frame -- no restart needed.
/// \pre `queue`, `listener`, `scenes`, and `master_volume` are non-null and stay valid for as long
///   as this function runs (i.e. until `stop_token` is signalled and the caller's thread joins).
void runSoundThread(std::stop_token stop_token, SoundQueue* queue,
                    SnapshotBuffer<ListenerPose>* listener, SoundSceneQueue* scenes,
                    SnapshotBuffer<float>* master_volume);

}  // namespace unbound
