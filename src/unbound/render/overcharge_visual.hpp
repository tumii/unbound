/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"

// The overcharge indicator: a suit hit by a shock payload or that just dashed
// (kinematics/agent_queries.hpp's isOvercharged) blinks cyan (shock/ overcharge always reads as
// k_shock_hue), reusing the shield-regen blink's own clock (render/visuals.hpp's
// k_shield_blink_half_period_ns) but the OPPOSITE half-period, so a suit whose HUD shield bar is
// regen-pulsing (render/hud.cpp's drawShieldRegenPulse) and is also overcharged alternates
// blue/cyan there instead of the two indicators ever lighting the same frame. :visuals (for the
// shared blink-period constant) plus //unbound/common only, so both renderer backends and
// the HUD can depend on it without pulling in the 3D mesh/GPU leaves suit_render carries.
namespace unbound::render {

/// \brief The overcharge indicator colour (suit blink, HUD pulse, HUD overcharge ring): exactly
///   `k_shock_hue` (`unbound/common/weapon/projectile_palette.hpp`), never a second literal.
/// \todo ISSUE 26-09-20-02 Separate shock cyan from payload and faction colours
inline constexpr Color k_overcharge_color = k_shock_hue;

/// \brief Whether the overcharge indicator is lit at tick `now` for an agent whose overcharge
///   state is `overcharged` (callers pass `isOvercharged(state)`, kinematics/agent_queries.hpp).
/// \detail False whenever `overcharged` is false, for every `now`. When true: true iff `now`
///   falls in an ODD half-period of `k_shield_blink_half_period_ns` (render/visuals.hpp), i.e.
///   `(toNanos(now) / k_shield_blink_half_period_ns) % 2 == 1`; so false at `now == 0`, false one
///   nanosecond before the first half-period boundary, true from the boundary on. The HUD shield
///   bar's regen pulse (`shieldRegenerating` plus the same formula's EVEN half-periods, see
///   hud.cpp's `drawShieldRegenPulse`) lights the complementary EVEN half-periods, so the two are
///   never lit on the same tick. A deployable's own world-space shell (suit_render.cpp's
///   `shieldDrawBorder`) is the same complementary story; a suit's world-space shield border does
///   not blink at all (it fades from a block instead, `render::shieldFlashAlpha`), so it can draw
///   on the same tick as this indicator regardless of parity. Deterministic from the sim clock
///   (`now`, the published world tick), never wall time. Pure.
/// \todo ISSUE 26-09-20-03 Fix overcharge flood, mortar trail ellipses, kill feed clip, blast cover
/// \todo ISSUE 26-09-20-14 Define overcharge same-tick rule and fix visual test tautology
[[nodiscard]] bool overchargeBlinkOn(bool overcharged, unbound::TickPoint now);

}  // namespace unbound::render
