#pragma once

#include <cstdint>

#include "src/fpsz/core/types.hpp"

namespace fpsz {

struct PlayerState {
    std::int64_t timestamp_ns = 0;  // tick_index * 10'000'000, derived not wall-clock-sampled
    Vec2i position;                 // mm
    Vec2iVel velocity;               // mm/s
    std::int32_t energy_milli = 100000;  // 0..100000 = 0..100%
    bool grounded = false;
    bool jetting = false;
    bool prev_jump_held = false;  // for rising-edge jump detection, kept in state so step() stays pure
};

struct PlayerInputState {
    std::int64_t timestamp_ns = 0;
    bool move_left = false;
    bool move_right = false;
    bool jump_key_held = false;   // "up": jump if grounded+not jetting, else jets up
    bool ski_key_held = false;    // "down": ski if grounded+not jetting, else jets down
    bool jet_modifier_held = false;
};

}  // namespace fpsz
