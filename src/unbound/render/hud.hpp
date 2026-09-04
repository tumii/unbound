#pragma once

#include <array>

#include "src/unbound/render/view_state.hpp"

namespace unbound {

/// \brief Fill fraction per grenade pip (HUD `weapons` element's arm row), indices
///   `< grenadeCountForSuit(state.suit_type)` meaningful, the rest always 0. Pure.
/// \detail Pip `i < state.grenades_ready` -> 1.0 (ready); pip `i == state.grenades_ready`, only
///   when the pouch isn't already full (`state.grenades_ready < grenadeCountForSuit(state.
///   suit_type)`) -> the refill progress `1 - grenade_reload_remaining_ns / k_grenade_reload_ns`
///   (constants.hpp); every other pip (including `i == state.grenades_ready` on a full pouch)
///   -> 0.0.
[[nodiscard]] std::array<float, 5> grenadePipFills(PlayerState const& state);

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
///   (panel/bar/weapons/fps/ping/debug_vectors/text/line/circle/keymap/minimap); `bar` reads
///   `HudElement::stat` (render/hud_bar_values.hpp's `hudBarFraction`/`hudBarLabel`) to pick and
///   render which of health/shield/energy/speed/arm it shows, `panel` fills `bg` and outlines in
///   `color` when `border` > 0, `keymap` reads `hud_state.keys`. `minimap` draws
///   `hud_state.overview` (terrain from `hud_state.overview_terrain` when the element's `terrain`
///   is set) per render/minimap_layout.hpp's fit, gated on `hud_state.world_hud &&
///   hud_state.overview != nullptr`; a null `overview_terrain` only drops the terrain layer. Every
///   drawer is ImGui-foreground-draw-list based (no ImGui::Begin window), so elements never fight
///   over window IDs no matter how many of the same type appear. Beyond `enabled`, `fps`/`ping`
///   always draw; `minimap` requires `hud_state.world_hud`; `panel`/`bar`/`weapons`/
///   `debug_vectors` additionally require `hud_state.gameplay_hud`; `text`/`line`/`circle`/
///   `keymap` additionally require `hud_state.aim_hud` (a strict subset of `gameplay_hud`) -- the
///   caller (each backend's drawFrame) fills all three from its FrameScene, reproducing the old
///   per-panel/crosshair scene-state gates HudState alone cannot express.
/// \pre window_width > 0 && window_height > 0 (resolveHudRect's own precondition; forwarded here
///   unchanged for every element that draws).
void drawHudLayout(HudState const& hud_state, int window_width, int window_height);

}  // namespace unbound
