#pragma once

#include <cstdint>

#include "src/fpsz/core/types.hpp"
#include "src/fpsz/physics/suit.hpp"

namespace fpsz {

struct PlayerState {
    std::int64_t timestamp_ns = 0;  // tick_index * 10'000'000, derived not wall-clock-sampled
    Vec3i position;                 // mm
    Vec3iVel velocity;              // mm/s
    std::int32_t energy = 1000;     // energy pool units, see constants.hpp
    // Which suit's tunables/dimensions this state belongs to -- the one
    // piece of "which entity is this" carried in the state itself (since
    // step() is now templated on the suit, but this state object alone
    // still flows on to rendering and collision, which need to know how
    // big this player's capsule is). Defaults to the suit this prototype
    // started with, pre-refactor.
    SuitType suit_type = SuitType::k_light;
    bool grounded = false;
    bool jetting = false;
    bool prev_jump_held =
        false;  // for rising-edge jump detection, kept in state so step() stays pure

    // Dash double-tap detection: rising-edge + last-press-timestamp
    // tracking for the jet key, kept in state so step() stays pure.
    bool prev_jet_held = false;
    std::int64_t last_jet_press_ns = -1;

    // Debug/visualization only, not authoritative physics state: the
    // force-vector breakdown from the most recent step(), in mm/s^2
    // (ground_normal is a unit vector, not an acceleration).
    Vec3d debug_gravity_accel;
    Vec3d debug_movement_accel;  // GroundModeAccel or Ski*Accel's contribution, see movement.hpp
    Vec3d debug_air_drag_accel;
    Vec3d debug_thrust_accel;
    Vec3d debug_net_accel;
    Vec3d debug_ground_normal;
    double debug_ground_height_mm = 0.0;  // ground height sampled at this tick's final position
};

struct PlayerInputState {
    std::int64_t timestamp_ns = 0;
    bool move_left = false;
    bool move_right = false;
    bool jump_key_held = false;  // "up": jump if grounded+not jetting, else jets up
    bool ski_key_held = false;   // "down": ski if grounded+not jetting, else jets down
    bool jet_modifier_held = false;
};

}  // namespace fpsz
