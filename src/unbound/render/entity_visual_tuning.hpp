#ifndef UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
#define UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP

#include <SDL3/SDL.h>
#include <imgui.h>

#include "src/unbound/render/visuals.hpp"

// Tuning for the 3D entity pass's per-agent visuals: the neutral bot tint, the
// translucent shield shell, the skiing bottom-cap glow, the modelled thrusters, and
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

// Modelled thrusters (PLAN-jetpack-blast.md Phase B): bodies + glowing outlets (always), cone
// flames while jetting, a dash flash, and a backfire sphere from the shared ground-effect
// clearance cast (world/jet_clearance.hpp, physics/jet_ground_effect.hpp) -- instantaneous
// per-frame geometry, like the plume it replaced. Deliberately the brightest thing on an agent.

// Below this thrust magnitude the direction is unreliable; fall back to straight up (the common
// case is thrusting up) -- same threshold and fallback direction the old plume used (inverted,
// since this names the thrust direction rather than the exhaust one).
constexpr double k_thruster_min_thrust_mm_per_s2 = 1.0;

// Thruster body sphere: the suit's own body colour, darkened by this scale (30% darker).
constexpr double k_thruster_body_darken_scale = 0.7;

// Outlet ("cut") sphere: radius and along-exhaust offset, both in fractions of the thruster body
// sphere's own radius.
constexpr double k_thruster_outlet_radius_scale = 0.7;
constexpr double k_thruster_outlet_offset_scale = 0.55;
constexpr float k_thruster_outlet_idle_alpha = 0.35f;
// Lerp-toward-white fraction for a firing outlet's opaque colour.
constexpr float k_thruster_outlet_firing_whiten = 0.4f;

// Flame cones: apex distance and base radius are absolute mm (draft: "3m" cones); the base's
// along-exhaust offset and (for a multi-flame thruster) ring radius are fractions of the
// thruster body sphere's own radius.
constexpr double k_thruster_flame_length_mm = 3000.0;
constexpr double k_thruster_flame_base_radius_mm = 70.0;
constexpr double k_thruster_flame_base_offset_scale = 0.9;
constexpr double k_thruster_flame_ring_radius_scale = 0.45;
constexpr float k_thruster_flame_alpha = 0.55f;

// Dash flash (PlayerState::dash_flash_ticks > 0): a firing flame turns fully opaque, lerps toward
// white by this fraction, and its base radius scales up.
constexpr float k_thruster_dash_flame_alpha = 1.0f;
constexpr float k_thruster_dash_whiten = 0.6f;
constexpr double k_thruster_dash_base_radius_scale = 1.5;

// Backfire sphere: max radius at zero clearance distance (draft: "3m radius on zero distance, 0
// radius on 3m distance"), and the minimum radius still worth drawing.
constexpr double k_thruster_backfire_max_radius_mm = 3000.0;
constexpr double k_thruster_backfire_min_radius_mm = 50.0;
constexpr float k_thruster_backfire_alpha = 0.18f;

// Melee wedge: a fan of translucent spheres along the swing's arc (apex + outer edge), drawn only
// while PlayerState::melee_swing_remaining_ns > 0, fading out over the swing.
constexpr int k_melee_wedge_arc_sphere_count = 8;
constexpr double k_melee_wedge_apex_radius_mm = 120.0;
constexpr double k_melee_wedge_edge_radius_mm = 90.0;
constexpr float k_melee_wedge_alpha = 0.55f;

// Melee trail (render/melee_trail.hpp's buildMeleeTrail, PLAN-weapon-models-2): the fading swept
// blade slabs behind the swing, replacing the wedge above. Segment count and thickness are
// seeds; the window (400ms) is deliberately > the swing (250ms) so the whole arc is still on
// screen the instant the sweep finishes, and < cooldown (700ms) - swing so it has fully faded
// before the next swing could commit (see weapon_pose.hpp's meleeSwingProgress).
constexpr int k_melee_trail_segment_count = 12;
constexpr double k_melee_trail_half_thickness_mm = 8.0;
constexpr float k_melee_trail_alpha = 0.6f;
constexpr double k_melee_trail_window_ns = 400'000'000.0;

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
