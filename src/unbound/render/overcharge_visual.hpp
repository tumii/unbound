#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/physics/state.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"

// The overcharge indicator (PLAN-overcharge-visuals): a suit hit by a shock payload or that just
// dashed (physics/state.hpp's isOvercharged) blinks cyan (PLAN-night2-color-redesign: shock/
// overcharge always reads as k_shock_hue), reusing the shield-regen blink's own clock
// (render/visuals.hpp's k_shield_blink_half_period_ns) but the OPPOSITE half-period, so a
// suit whose HUD shield bar is regen-pulsing (render/hud.cpp's drawShieldRegenPulse) and is also
// overcharged alternates blue/cyan there instead of the two indicators ever lighting the same
// frame. physics:types plus :visuals (for the shared blink-period constant) only, so both
// renderer backends and the HUD can depend on it without pulling in the 3D mesh/GPU leaves
// suit_render carries.
namespace unbound::render {

/// \brief The overcharge indicator colour (suit blink and HUD overlay), RGB 0-255 -- derived from
///   `unbound/common/weapon/projectile_palette.hpp`'s `k_shock_hue` (PLAN-night2-color-redesign:
///   one literal for "shock/overcharge" everywhere, never a second one here).
inline constexpr std::array<std::uint8_t, 3> k_overcharge_color{
    static_cast<std::uint8_t>(k_shock_hue.r * 255.0f + 0.5f),
    static_cast<std::uint8_t>(k_shock_hue.g * 255.0f + 0.5f),
    static_cast<std::uint8_t>(k_shock_hue.b * 255.0f + 0.5f)};

/// \brief Whether the overcharge indicator is lit for `state` at tick `now`.
/// \detail True iff `isOvercharged(state)` (physics/state.hpp) and `now` falls in an
///   ODD half-period of `k_shield_blink_half_period_ns` (render/visuals.hpp) -- the HUD shield
///   bar's regen pulse (`shieldRegenerating` plus the same formula's EVEN half-periods, see
///   hud.cpp's `drawShieldRegenPulse`) lights the complementary half, so an agent whose HUD bar is
///   regen-pulsing and is also overcharged never has both colours lit there on the same tick. A
///   deployable's own world-space shell (suit_render.cpp's `shieldDrawBorder`) is the same
///   complementary story; PLAN-night9-shield-flash's world-space suit shield border no longer
///   blinks at all (it fades from a block instead, `render::shieldFlashAlpha`), so it can draw on
///   the same tick as this indicator regardless of parity. Deterministic from the sim clock
///   (`now`, the published world tick), never wall time. False whenever `state` is not
///   overcharged, regardless of `now`, including exactly `now == 0`.
[[nodiscard]] bool overchargeBlinkOn(unbound::PlayerState const& state, unbound::TickPoint now);

}  // namespace unbound::render
