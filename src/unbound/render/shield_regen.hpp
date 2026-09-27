#pragma once

#include <cstdint>
#include <optional>

#include "src/unbound/core/units.hpp"
#include "src/unbound/physics/state.hpp"
#include "unbound/game/shield.hpp"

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

/// \brief Whether a player's shield is regenerating at tick `now`.
/// \detail Forwards to the primitive overload above with `state.vitals.shield`,
/// `k_shield_max_hitpoints`
///   (`physics/sim_constants.hpp`), `state.vitals.last_damage` and `now`. The single caller
///   is the HUD shield-bar pulse (`hud.cpp`'s `drawShieldRegenPulse`) -- since PLAN-night9-shield-
///   flash a suit's own world-space shield border/shell no longer keys off this at all (it fades
///   from a block instead, `render::shieldFlashAlpha`); a deployable's own world-space shield
///   indicator still keys off the PRIMITIVE overload above directly (renderer.cpp's
///   `drawDeployableSlices`, suit_render.cpp's `shieldDrawBorder`), not this one.
[[nodiscard]] bool shieldRegenerating(unbound::PlayerState const& state, unbound::TickPoint now);

}  // namespace unbound::render
