/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// Why the local player died -- a data leaf, so the session view
// (shell/session_datums.hpp) names it without pulling in the kill-cam rules (shell/killcam.hpp).
namespace unbound::app {

/// \brief Why the local player died.
enum class DeathCause : std::uint8_t {
    k_killed,   ///< another agent is the killer (any kill detail, collisions included)
    k_suicide,  ///< a self-kill after the player's own suicide request (K)
    k_crater,   ///< any other self-kill: fall damage, the own explosive, the environment
};

}  // namespace unbound::app
