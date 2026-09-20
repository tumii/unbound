#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/physics/state.hpp"
#include "src/unbound/world/projectile_palette.hpp"

// The overcharge indicator (PLAN-overcharge-visuals): a suit hit by a shock payload or that just
// dashed (physics/state.hpp's isOvercharged) blinks cyan (PLAN-night2-color-redesign: shock/
// overcharge always reads as k_shock_hue), reusing the shield-regen blink's own clock
// (render/visuals.hpp's k_shield_blink_half_period_ns) but the OPPOSITE half-period, so a
// suit that is both regenerating shield and overcharged alternates blue/cyan instead of the two
// indicators ever lighting the same frame. physics:types plus :visuals (for the shared blink-
// period constant) only, so both renderer backends and the HUD can depend on it without pulling in
// the 3D mesh/GPU leaves suit_render carries.
namespace unbound::render {

/// \brief The overcharge indicator colour (suit blink and HUD overlay), RGB 0-255 -- derived from
///   `world/projectile_palette.hpp`'s `k_shock_hue` (PLAN-night2-color-redesign: one literal for
///   "shock/overcharge" everywhere, never a second one here).
inline constexpr std::array<std::uint8_t, 3> k_overcharge_color{
    static_cast<std::uint8_t>(k_shock_hue.r * 255.0f + 0.5f),
    static_cast<std::uint8_t>(k_shock_hue.g * 255.0f + 0.5f),
    static_cast<std::uint8_t>(k_shock_hue.b * 255.0f + 0.5f)};

/// \brief Whether the overcharge indicator is lit for `state` right now.
/// \detail True iff `isOvercharged(state)` (physics/state.hpp) and `state.timestamp` falls in an
///   ODD half-period of `k_shield_blink_half_period_ns` (render/visuals.hpp) -- the shield-regen
///   blink (`shieldRegenerating` plus the same formula's EVEN half-periods, see hud.cpp's
///   `drawShieldRegenPulse`, renderer.cpp's `drawPlayer`, suit_render.cpp's `shieldDrawBorder`)
///   lights the complementary half, so an agent that is both regenerating shield and overcharged
///   never has both colours lit on the same tick. Deterministic from the sim clock
///   (`state.timestamp`), never wall time. False whenever `state` is not overcharged, regardless of
///   timestamp, including exactly `state.timestamp == 0`.
[[nodiscard]] bool overchargeBlinkOn(unbound::PlayerState const& state);

}  // namespace unbound::render
