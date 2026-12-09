/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

// The shield blink's clock, a dependency-free leaf: the HUD shield bar's regen pulse
// (drawShieldRegenPulse, hud.cpp), the overcharge indicator's complementary blink
// (overcharge_visual.hpp) and a deployable's shield-shell blink (suit_render.hpp's
// shieldDrawBorder) all toggle on it.
namespace unbound {

/// \brief The shield blink's half period in nanoseconds: the blink is on for one half period and
///   off for the next (`(toNanos(now) / k_shield_blink_half_period_ns) % 2 == 0` is the on phase).
///   Not used by a suit's own world-space shield border, which fades from
///   render::shieldFlashAlpha instead.
inline constexpr std::int64_t k_shield_blink_half_period_ns = 150'000'000;

}  // namespace unbound
