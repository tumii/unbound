#pragma once

#include <cstdint>

#include "src/fpsz/core/types.hpp"

namespace fpsz {

struct PlayerState {
    std::int64_t m_timestamp_ns = 0;  // tick_index * 10'000'000, derived not wall-clock-sampled
    Vec3i m_position;                 // mm
    Vec3iVel m_velocity;              // mm/s
    std::int32_t m_energy = 1000;     // energy pool units, see constants.hpp
    bool m_grounded = false;
    bool m_jetting = false;
    bool m_prev_jump_held =
        false;  // for rising-edge jump detection, kept in state so step() stays pure

    // Dash double-tap detection: rising-edge + last-press-timestamp
    // tracking for the jet key, kept in state so step() stays pure.
    bool m_prev_jet_held = false;
    std::int64_t m_last_jet_press_ns = -1;

    // Debug/visualization only, not authoritative physics state: the
    // force-vector breakdown from the most recent step(), in mm/s^2
    // (ground_normal is a unit vector, not an acceleration).
    Vec3d m_debug_gravity_accel;
    Vec3d m_debug_movement_accel;  // GroundModeAccel or Ski*Accel's contribution, see movement.hpp
    Vec3d m_debug_air_drag_accel;
    Vec3d m_debug_thrust_accel;
    Vec3d m_debug_net_accel;
    Vec3d m_debug_ground_normal;
    double m_debug_ground_height_mm = 0.0;  // ground height sampled at this tick's final position
};

struct PlayerInputState {
    std::int64_t m_timestamp_ns = 0;
    bool m_move_left = false;
    bool m_move_right = false;
    bool m_jump_key_held = false;  // "up": jump if grounded+not jetting, else jets up
    bool m_ski_key_held = false;   // "down": ski if grounded+not jetting, else jets down
    bool m_jet_modifier_held = false;
};

}  // namespace fpsz
