#pragma once

#include "src/unbound/render_api/view_state.hpp"

namespace unbound {

// The free-floating "Player Debug" window (Player/Timing/Controls tabs):
// position/velocity/grounded/jetting/equipped weapon, bird's-eye-mode
// prompts, render fps and per-phase tick timing, and the static controls
// reference text.
void drawPlayerDebugPanel(HudState const& hud_state);

// Always-visible top-left ping readout (fixed 3-digit width so the corner
// never shifts), independent of the Player Debug window's Timing tab.
void drawPingOverlay(HudState const& hud_state);

// The fps readout, one row below the ping overlay. White at/above 95% of the
// render cap (hud_state.max_fps), yellow below that, red below 50% -- a
// at-a-glance "am I hitting frame budget" light.
void drawFpsOverlay(HudState const& hud_state);

// The bottom-left pinned health/energy bar overlay.
void drawStatusBars(HudState const& hud_state, int window_width, int window_height);

// The right-edge pinned speed gauge overlay.
void drawSpeedGauge(HudState const& hud_state, int window_width, int window_height);

// The bottom-right pinned per-weapon reload-bar overlay -- one row per
// weapon actually available on the equipped suit (see weapon.hpp's
// weaponAvailableForSuit), so a Light suit shows 3 rows, Medium 4, Heavy
// 5. The equipped weapon's row is highlighted.
void drawWeaponHud(HudState const& hud_state, int window_width, int window_height);

}  // namespace unbound
