#pragma once

#include "src/unbound/physics/state.hpp"

namespace unbound::render {

/// \brief Whether a player's shield is regenerating this tick.
/// \detail True when the no-damage gate is open -- `state.last_damage` unset, or at least
///   `k_shield_regen_delay` (`physics/sim_constants.hpp`) has elapsed since it -- and the shield
///   is below `k_shield_max_hitpoints`. The single source of truth for this gate: the HUD
///   shield-bar pulse (`hud.cpp`) and the world-space shield-border blink (`renderer.cpp`,
///   `suit_render.cpp`) all key off it, so every shield-regen indicator agrees on when the shield
///   is recharging.
[[nodiscard]] bool shieldRegenerating(unbound::PlayerState const& state);

}  // namespace unbound::render
