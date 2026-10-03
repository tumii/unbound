#pragma once

#include <cstdint>

// PLAN-spawn-loop-and-death-camera: why the local player died -- a data leaf, so the session view
// (app/session_view.hpp) names it without pulling in the kill-cam rules (app/killcam.hpp).
namespace unbound::app {

/// \brief Why the local player died (developer playtest 2026-10-01).
enum class DeathCause : std::uint8_t {
    k_killed,   ///< another agent is the killer (any kill detail, collisions included)
    k_suicide,  ///< a self-kill after the player's own suicide request (K)
    k_crater,   ///< any other self-kill: fall damage, the own explosive, the environment
};

}  // namespace unbound::app
