#pragma once

#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// Pure function: the same (prev, input) pair always produces the same
// output state. This is what makes the simulation deterministically
// re-computable from a recorded input stream.
PlayerState step(const PlayerState& prev, const PlayerInputState& input);

}  // namespace fpsz
