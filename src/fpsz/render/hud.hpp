#pragma once

#include <cstdint>

#include "src/fpsz/physics/state.hpp"

namespace fpsz {

// Which input mode main.cpp's event loop and render loop are in --
// gates which keys/clicks do what and which view (playing vs. the
// bird's-eye respawn picker) is drawn.
enum class AppMode {
    k_playing,
    k_birds_eye_select_spawn,      // bird's-eye view shown, waiting for the first click
    k_birds_eye_select_direction,  // spawn point chosen, waiting for the second click
};

// Per-tick wall-clock cost of each phase of the physics tick, published by
// the physics thread for the HUD's Timing tab. Watch collision_resolve_us
// as projectile/capsule counts grow -- collision.hpp's sweep is still
// O(n^2), no broad phase yet.
struct PhysicsTickTiming {
    std::int64_t ego_step_us = 0;
    std::int64_t projectiles_step_us = 0;
    std::int64_t collision_resolve_us = 0;
    std::int64_t total_us = 0;
    int projectile_count = 0;
};

// The client's measured round-trip time to the server, published by the
// session thread's ping/pong probe (see session.cpp) for the HUD readout.
// available=false means "no sample yet" or "not networked" -- distinct
// from an honest 0ms sample -- so the HUD can show "local" instead.
struct NetworkPing {
    bool available = false;
    double rtt_ms = 0.0;
};

// Everything every HUD panel below needs, bundled so each function takes
// one parameter instead of a dozen loose ones. `snapshot` already carries
// most of it (position/velocity/armor/energy/suit_type/current_weapon/
// weapon_cooldown_remaining); the rest is render-loop-local state that
// has no business living on PlayerState (app_mode, the not-yet-committed
// pending_suit_type, fps, per-tick timing).
struct HudState {
    PlayerState snapshot;
    AppMode app_mode = AppMode::k_playing;
    SuitType pending_suit_type = SuitType::k_light;
    double fps = 0.0;
    double max_fps = 240.0;  // the render-fps cap (config.max_render_fps), the
                             // reference the fps overlay colors against
    PhysicsTickTiming timing;
    int projectile_count = 0;
    NetworkPing ping;
};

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

}  // namespace fpsz
