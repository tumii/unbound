#pragma once

#include "src/unbound/render/view_state.hpp"

namespace unbound {

// The free-floating "Player Debug" window (Player/Timing/Controls tabs):
// position/velocity/grounded/jetting/equipped weapon, bird's-eye-mode
// prompts, render fps and per-phase tick timing, and the static controls
// reference text.
void drawPlayerDebugPanel(HudState const& hud_state);

/// \brief Draws every enabled, gated element of `hud_state.layout` (render/hud_layout.hpp) at its
///   resolved screen rect, in line order (so a later element draws over an earlier one), for a
///   `window_width` x `window_height` viewport.
/// \detail A `k_chat` element is skipped -- main.cpp draws the chat log/input itself (an
///   interactive ImGui window, not a foreground overlay) using the first enabled `k_chat`
///   element's own resolved rect. `hud_state.layout == nullptr` draws nothing. Dispatches by
///   HudElement::type to an internal drawer per type
///   (status_bars/bar/weapons/fps/ping/debug_vectors/text/line/circle/keymap); `bar` reads
///   `HudElement::stat` to pick which of health/shield/energy/speed/arm it shows, `keymap` reads
///   `hud_state.keys`. Every drawer is ImGui-foreground-draw-list based (no ImGui::Begin window),
///   so elements never fight over window IDs no matter how many of the same type appear. Beyond
///   `enabled`, `fps`/`ping` always draw; `status_bars`/`bar`/`weapons`/`debug_vectors`
///   additionally require `hud_state.gameplay_hud`; `text`/`line`/`circle`/`keymap` additionally
///   require `hud_state.aim_hud` (a strict subset of `gameplay_hud`) -- the caller (each backend's
///   drawFrame) fills both from its FrameScene, reproducing the old per-panel/crosshair
///   scene-state gates HudState alone cannot express.
/// \pre window_width > 0 && window_height > 0 (resolveHudRect's own precondition; forwarded here
///   unchanged for every element that draws).
void drawHudLayout(HudState const& hud_state, int window_width, int window_height);

}  // namespace unbound
