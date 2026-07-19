#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "src/fpsz/physics/projectile_kind.hpp"

// Visual DATA shared by the 2D renderer (renderer.cpp/hud.cpp) and the 3D
// entity/HUD-overlay code in app/main.cpp.
//
// Both render paths are permanent, so the colors/timings/pixel sizes both
// paths draw identically must have exactly one definition --
// GUIDELINES.md's "separate data from algorithm" / "data, one source of
// truth". This header holds ONLY that: constexpr constants and small pure
// lookup functions, no drawing code. It may use SDL types (render/ already
// links SDL) but never ImGui -- consumers convert to ImU32
// (IM_COL32(c.r, c.g, c.b, c.a)) or SDL_Color/SDL_FColor at the call site.
//
// What does NOT live here (deliberately local to each consumer):
//   * Per-suit capsule dimensions / max armor -- one source of truth already
//     (suit.hpp's table), each file bridges runtime SuitType -> that table
//     with its own small dispatch switch (see main.cpp's capsuleDimsForSuit).
//   * hud.cpp's weaponHudColor -- its RGB values are close to but NOT
//     byte-identical to colorForProjectileKind's (e.g. mortar green (60,200,
//     80) vs (64,204,89)), a deliberate HUD-legibility retune, so it is not
//     the same data and stays private to hud.cpp.
//   * Values that differ by design between the 2D and 3D paths (e.g. the 3D
//     shield shell's inflate scale/alpha, the 3D nameplate's distance-scaled
//     bar width) -- those are 3D-only tuning constants in main.cpp.

namespace fpsz {

// --- Projectile palette -----------------------------------------------
// Tracer/explosion color per projectile body. Ground truth: projectile
// colors come from here, never re-hardcoded.
inline constexpr SDL_FColor colorForProjectileKind(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_chaingun_round:
            return SDL_FColor{1.0f, 0.9f, 0.2f, 1.0f};  // yellow tracer
        case ProjectileKind::k_disc:
            return SDL_FColor{0.2f, 0.4f, 1.0f, 1.0f};  // blue
        case ProjectileKind::k_grenade:
            return SDL_FColor{1.0f, 0.55f, 0.1f, 1.0f};  // orange
        case ProjectileKind::k_mortar:
            return SDL_FColor{0.25f, 0.8f, 0.35f, 1.0f};  // green
        case ProjectileKind::k_test_ball:
            return SDL_FColor{0.85f, 0.15f, 0.15f, 1.0f};  // original red
    }
    return SDL_FColor{0.85f, 0.15f, 0.15f, 1.0f};
}

// --- Explosions ----------------------------------------------------------
// Explosions expand linearly to their physics radius and fade 1 -> 0 over a
// punchy, short visual lifetime -- purely cosmetic, distinct from (and much
// shorter than) the trail lifetime below.
inline constexpr std::int64_t k_explosion_visual_lifetime_ns = 350'000'000;  // 350ms

// --- Trails (ego + projectile) --------------------------------------------
// Every trail shows the last N ms of its subject's path as one continuous
// streak, fading from the head (newest, k_trail_start_alpha) to the window's
// oldest edge (0) by age. The window is per projectile kind -- rapid small
// rounds get a short one, slow heavy projectiles a long one -- so both render
// paths must read THIS table, never a re-hardcoded duration.
inline constexpr std::int64_t trailWindowNsForProjectile(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_chaingun_round:
            return 100'000'000;  // 100ms: dense, short
        case ProjectileKind::k_disc:
            return 250'000'000;  // 250ms
        case ProjectileKind::k_test_ball:
            return 300'000'000;  // 300ms
        case ProjectileKind::k_grenade:
            return 500'000'000;  // 500ms: long arc
        case ProjectileKind::k_mortar:
            return 500'000'000;  // 500ms: long arc
    }
    return 300'000'000;
}
// Jet/ego motion trail window.
inline constexpr std::int64_t k_ego_trail_window_ns = 500'000'000;  // 500ms
// History deques must retain at least the longest window above so a trail can
// always fade smoothly to its oldest edge; entries beyond this are pruned.
inline constexpr std::int64_t k_trail_history_retention_ns = 500'000'000;  // 500ms
inline constexpr float k_trail_start_alpha = 0.5f;
// Fallback trail color when no per-player effect color is supplied (drawTrail's
// default). The ego's trail is normally drawn in the player's configured effect
// color; this green matches drawPlayer's default body color.
inline constexpr SDL_FColor k_ego_trail_color{0.3f, 0.8f, 0.5f, 1.0f};

// --- Skiing / jet "effect color" glow -------------------------------------
// When an agent is skiing, its capsule's bottom cap glows in the player's
// configured effect color (the jet trail uses the same color) -- drawn as a
// filled bottom-cap arc (2D) or a translucent sphere at the bottom cap (3D) at
// this opacity, over the body so the base color still reads through.
inline constexpr float k_effect_glow_alpha = 0.7f;
// Effect color for bots (agents with no roster entry) -- a neutral light gray,
// the effect-color analogue of main.cpp's k_bot_color body tint.
inline constexpr SDL_FColor k_bot_effect_color{0.7f, 0.7f, 0.78f, 1.0f};

// --- Shield visuals --------------------------------------------------------
// k_shield_max_hitpoints/k_shield_regen_delay (the sim's own shield
// thresholds/timing) stay in physics/constants.hpp -- those are simulation
// data, referenced directly by both render paths, not restated here.

// Blue capsule border / shell: solid while a shield remains, blinking while
// it regenerates. rgba is the 2D border's exact color (drawn opaque); the 3D
// shell reuses the same rgb at its own translucency (a 3D-only tuning
// choice, see main.cpp).
inline constexpr SDL_FColor k_shield_border_color{0.3f, 0.6f, 1.0f, 1.0f};
// Semi-transparent overlay filling the health-bar frame left-to-right by
// shield / k_shield_max_hitpoints, drawn after the health fill so it
// overlays it. Byte values (not SDL_FColor) since the 2D path sets this via
// SDL_SetRenderDrawColor's Uint8 channels.
inline constexpr SDL_Color k_shield_bar_color{70, 140, 255, 130};
inline constexpr std::int64_t k_shield_blink_half_period_ns = 150'000'000;  // 150ms on/off

// --- Health/shield status bar (shared by drawCapsuleStatusBars (2D) and
// drawNameplate3d (3D)) ------------------------------------------------
// Pixel sizes of the bar itself (width is NOT shared -- 2D sizes it off the
// capsule's on-screen radius with its own minimum, 3D off perspective depth
// with its own clamp range; both stay local tuning constants).
inline constexpr float k_status_bar_height_px = 10.0f;
inline constexpr float k_status_bar_border_px = 2.0f;  // white frame thickness (outset)
inline constexpr float k_status_bar_gap_px = 7.0f;     // above the capsule's top / world anchor

// White border frame, dark backing, green health fill -- the three-rect
// stack both paths draw identically.
inline constexpr SDL_Color k_status_bar_border_color{255, 255, 255, 255};
inline constexpr SDL_Color k_status_bar_backing_color{20, 20, 24, 230};
inline constexpr SDL_Color k_health_fill_color{60, 200, 80, 255};

// --- Debug force-vector overlay (shared by renderer.cpp's drawDebugVectors
// (2D) and main.cpp's 3D corner force widget / at-ego ground-normal line)
// ---------------------------------------------------------------------
// Below this magnitude (mm/s^2), an acceleration arrow is skipped rather
// than drawn as visual noise near zero.
inline constexpr double k_debug_vector_min_accel_mm_per_s2 = 50.0;

// Arrowhead geometry for the labeled force/normal arrows (screen pixels).
inline constexpr float k_debug_arrow_head_length_px = 9.0f;
inline constexpr float k_debug_arrow_head_width_px = 4.5f;

// One named force's color + label, styled identically in both paths.
struct DebugForceStyle {
    SDL_Color color;
    char const* label;
};
inline constexpr DebugForceStyle k_debug_gravity_style{{255, 80, 80, 255}, "gravity"};
inline constexpr DebugForceStyle k_debug_movement_style{{255, 180, 60, 255}, "movement"};
inline constexpr DebugForceStyle k_debug_air_drag_style{{100, 160, 255, 255}, "air drag"};
inline constexpr DebugForceStyle k_debug_thrust_style{{80, 255, 120, 255}, "thrust"};
inline constexpr DebugForceStyle k_debug_net_style{{255, 255, 255, 255}, "net"};
// Ground-normal line: gray, unlabeled.
inline constexpr SDL_Color k_debug_ground_normal_color{160, 160, 160, 255};

// Ground-normal line is only drawn near the ground (the closer to a real
// contact, the more it matters), running from the ground itself through the
// capsule's full height and this far further -- true world scale, not a
// force-scaled arrow.
inline constexpr double k_ground_normal_show_distance_mm = 2000.0;        // 2m
inline constexpr double k_ground_normal_extension_above_ego_mm = 1000.0;  // 1m

}  // namespace fpsz
