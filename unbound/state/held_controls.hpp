/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// The held control levels of one tick, as pure data.
namespace unbound {

/// \brief The held control levels of one tick: PlayerControls without its tick, view, aim target
///   and laser level (those travel as AgentLook's view_yaw, view_pitch, aim_target and laser_on).
/// \detail Replicated in AgentLook::held so every viewer can step an agent with the levels it was
///   holding. thrust_z is -1, 0 or +1 in any state the sim produces.
struct HeldControls {
    bool move_left = false;
    bool move_right = false;
    bool move_forward = false;
    bool move_back = false;
    bool jet_held = false;
    std::int8_t thrust_z = 0;
    bool ski_held = false;
    bool attach_held = false;
    bool fire_held = false;
    bool melee_held = false;
    bool operator==(HeldControls const&) const = default;
};

}  // namespace unbound
