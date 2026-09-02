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
// occupied inventory slot on the player's own loadout (PlayerState::weapons),
// so the row count follows whatever slots the equipped suit/loadout actually
// filled. The equipped slot's row is highlighted. A fixed extra row for the
// arm (PlayerState::arm_item) always follows the occupied slots, never
// highlighted (the arm is never the equipped slot): its bar shows charge
// progress toward k_arm_spinup_ns while arm_charge_ns > 0, otherwise
// arm_cooldown_remaining draining like a slot's reload.
void drawWeaponHud(HudState const& hud_state, int window_width, int window_height);

}  // namespace unbound
