#ifndef UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
#define UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP

#include <SDL3/SDL.h>
#include <imgui.h>

#include "src/unbound/render/visuals.hpp"

// Tuning for the 3D entity pass's per-agent visuals: the neutral bot tint, the
// translucent shield shell, the skiing bottom-cap glow, the thruster plume, and
// the projectile tracer streak. 3D-only knobs (values shared with the 2D path
// live in render/visuals.hpp, referenced here). Data leaf, apart from the
// submission code in entity_effects.cpp / main.cpp.
namespace unbound::render {

// Render color for the uncontrolled bot capsules -- a neutral gray, so they
// read as "other agents on the field" distinct from the player's color.
constexpr SDL_FColor k_bot_color{0.6f, 0.6f, 0.68f, 1.0f};

// Shield bar overlay (ImU32 of the 2D path's shared k_shield_bar_color) and the
// translucent capsule shell (the 2D border's exact blue at a 3D-only alpha).
constexpr ImU32 k_shield_bar_color =
    IM_COL32(unbound::k_shield_bar_color.r, unbound::k_shield_bar_color.g,
             unbound::k_shield_bar_color.b, unbound::k_shield_bar_color.a);
// rgb: unbound::k_shield_border_color, the 2D border's exact blue. 2D draws this
// opaque as a solid ring behind the body; 3D instead submits a translucent
// capsule shell (see EntityRenderer::addTranslucentCapsule), so alpha here is
// a 3D-only translucency tuning constant, not restated from 2D (which draws
// it fully opaque).
constexpr SDL_FColor k_shield_shell_color{unbound::k_shield_border_color.r,
                                          unbound::k_shield_border_color.g,
                                          unbound::k_shield_border_color.b, 0.3f};
constexpr double k_shield_shell_inflate_scale = 1.08;  // ~8% larger, scaled about capsule center

// Skiing "effect color" glow (mirrors renderer.cpp's drawBottomCapGlow): an
// OPAQUE sphere, slightly inflated past the capsule radius, centered on the
// capsule's bottom cap, in the agent's effect color, drawn only while skiing.
constexpr double k_skiing_glow_inflate_scale = 1.02;  // just past the capsule surface

// Thruster plume: exhaust cone opposite the thrust vector, emitted only while
// jetting -- instantaneous per-frame geometry, starting in the capsule's lower
// half. Deliberately the brightest thing on an agent.
constexpr int k_thruster_plume_sphere_count = 6;
constexpr double k_thruster_plume_length_mm = 1500.0;
constexpr double k_thruster_plume_start_radius_mm = 160.0;
constexpr double k_thruster_plume_end_radius_mm = 50.0;
constexpr float k_thruster_plume_start_alpha = 0.95f;
constexpr float k_thruster_plume_end_alpha = 0.25f;
// Fraction of the feet-to-center height where the plume originates -- the
// capsule's lower half, not the exact center.
constexpr double k_thruster_plume_origin_height_fraction = 0.5;
// Below this thrust magnitude the direction is unreliable; fall back to
// straight down (the common case is thrusting up).
constexpr double k_thruster_plume_min_thrust_mm_per_s2 = 1.0;

// Melee wedge: a fan of translucent spheres along the swing's arc (apex + outer edge), drawn only
// while PlayerState::melee_swing_remaining_ns > 0, fading out over the swing.
constexpr int k_melee_wedge_arc_sphere_count = 8;
constexpr double k_melee_wedge_apex_radius_mm = 120.0;
constexpr double k_melee_wedge_edge_radius_mm = 90.0;
constexpr float k_melee_wedge_alpha = 0.55f;

// Projectile tracer streak: a crisp opaque head sphere trailed by one
// continuous translucent streak built from the per-id path history
// (buildTracerStreak, projectile_tracer.hpp).
constexpr float k_tracer_head_alpha = 0.1f;              // streak alpha just behind the head
constexpr double k_tracer_tail_radius_scale = 0.5;       // radius factor at the window's old edge
constexpr double k_tracer_fill_step_radius_factor = .5;  // sample spacing, in ball radii
constexpr int k_tracer_max_fill_per_segment =
    24;  // cap so a very fast round can't explode the count

// Per-kind overrides: chaingun rounds render as a bright, constant-width beam
// (90% of the inter-shot gap is trail, 10% is dark → near-continuous stream).

/// \brief The tracer streak's alpha just behind the head, for a projectile of `kind`.
constexpr float tracerHeadAlphaForProjectile(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_chaingun_round:
            return 0.7f;
        default:
            return k_tracer_head_alpha;
    }
}
/// \brief The tracer streak's radius factor at the window's old (tail) edge, for a projectile of
///   `kind`.
constexpr double tracerTailRadiusScaleForProjectile(ProjectileKind kind) {
    switch (kind) {
        case ProjectileKind::k_chaingun_round:
            return 1.0;
        default:
            return k_tracer_tail_radius_scale;
    }
}

}  // namespace unbound::render

#endif  // UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
