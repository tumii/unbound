#pragma once

#include <stop_token>

namespace fpsz {

class SoundQueue;

// The sound thread: owns an SDL audio stream, drains `queue`, and plays a
// synthesized tone per event until stop is requested. If no audio device is
// available it logs and returns (the game stays playable, just silent). SDL's
// audio subsystem is init/quit inside here; the caller only needs the queue.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue);

}  // namespace fpsz
