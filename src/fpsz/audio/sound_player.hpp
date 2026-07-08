#pragma once

#include <stop_token>

namespace fpsz {

class SoundQueue;

// The sound "render" thread: owns an SDL audio stream, drains `queue`, and
// plays a synthesized tone per event -- the audio counterpart of the render
// loop. Runs until stop is requested. If no audio device is available it logs
// and returns (the game stays fully playable, just silent). SDL's audio
// subsystem is init/quit inside here, so the caller only needs the queue.
void runSoundThread(std::stop_token stop_token, SoundQueue* queue);

}  // namespace fpsz
