#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"

namespace unbound::render {

/// \brief Whether a shield of `shield`/`shield_max` hitpoints, last damaged at `last_damage` (or
///   never), is regenerating at `now`.
/// \detail True iff `shield_max > 0`, `shield < shield_max`, and the no-damage gate is open --
///   `last_damage` unset, or at least `k_shield_regen_delay` (`physics/sim_constants.hpp`) has
///   elapsed since it. The primitive both the PlayerState overload below and a deployable's own
///   shield indicator (2D/3D deployable drawing) share, so every shield-regen indicator in the
///   game agrees on when a shield is recharging.
[[nodiscard]] bool shieldRegenerating(std::int32_t shield, std::int32_t shield_max,
                                      std::optional<unbound::TickPoint> last_damage,
                                      unbound::TickPoint now);

/// \brief Whether a player's shield is regenerating this tick.
/// \detail Forwards to the primitive overload above with `state.shield`, `k_shield_max_hitpoints`
///   (`physics/sim_constants.hpp`), `state.last_damage` and `state.timestamp` -- the single source
///   of truth for this gate: the HUD shield-bar pulse (`hud.cpp`) and the world-space
///   shield-border blink (`renderer.cpp`, `suit_render.cpp`) all key off it, so every shield-regen
///   indicator agrees on when the shield is recharging.
[[nodiscard]] bool shieldRegenerating(unbound::PlayerState const& state);

}  // namespace unbound::render
