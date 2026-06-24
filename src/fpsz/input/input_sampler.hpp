#pragma once

#include <cstdint>

#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// Reads the current SDL keyboard state. Must be called from the thread
// that is pumping SDL events (SDL's main-thread requirement).
PlayerInputState sampleInput(std::int64_t now_ns);

}  // namespace fpsz
