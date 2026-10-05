#ifndef UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
#define UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP

#include <SDL3/SDL.h>
#include <imgui.h>

#include <array>
#include <cstdint>

#include "src/unbound/render/overcharge_visual.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/color.hpp"

// Tuning for the 3D entity pass's per-agent visuals: the neutral bot tint, the
// translucent shield shell, the modelled thrusters, and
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
// rgb: unbound::k_shield_border_color, the 2D border's exact blue. An agent's shell/border is
// invisible except while flashing (PLAN-night9-shield-flash, render::shieldFlashAlpha) -- 2D
// overrides this colour's own alpha with the flash's own per-draw value; 3D instead scales THIS
// alpha (the shell's own 3D-only translucency, at full 0.3 while the flash is at its own peak) by
// the same flash fraction (render3d_impl.cpp's agentShieldShellColor), rather than drawing at a
// flat 0.3 regardless of flash age the way it once did.
constexpr SDL_FColor k_shield_shell_color{unbound::k_shield_border_color.r,
                                          unbound::k_shield_border_color.g,
                                          unbound::k_shield_border_color.b, 0.3f};
constexpr double k_shield_shell_inflate_scale = 1.08;  // ~8% larger, scaled about capsule center

// Overcharge indicator (PLAN-overcharge-visuals, fix round 1): render::k_overcharge_color's own
// rgb (the single colour source, shared with the HUD overlay), at a NEAR-OPAQUE alpha of its own
// -- deliberately NOT k_shield_shell_color's 0.3 (fix round 1: at that alpha, blended over a
// coloured body with the shield's own always-on blue shell often underneath, the result read as a
// muddy olive/brown that erased the team hue and lost the yellow entirely). Submitted through
// EntityRenderer::addOutlineCapsule (front-face-culled), which geometrically confines ANY alpha to
// the thin silhouette ring outside the body's own opaque surface -- so this can be near-opaque
// without ever hiding the team colour underneath: only that ring is painted, one flat saturated
// yellow, while the shield's own whole-face tint (drawn earlier in the ordinary translucent pass,
// via addTranslucentCapsule) still shows everywhere else exactly as before.
constexpr float k_overcharge_outline_alpha = 0.85f;
constexpr SDL_FColor k_overcharge_shell_color{
    toFloat(k_overcharge_color).r, toFloat(k_overcharge_color).g, toFloat(k_overcharge_color).b,
    k_overcharge_outline_alpha};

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

// Flame cones: the apex distance from the outlet in mm (draft: "3m" cones); the base radius is
// the pod's outlet radius (animation/thruster_firing.hpp `thrusterFlameRadiusMm`).
constexpr double k_thruster_flame_length_mm = 3000.0;
constexpr float k_thruster_flame_alpha = 0.55f;

// Dash flash (dashFlashActive, physics/jet_ground_effect.hpp): a firing flame turns fully opaque,
// lerps toward white by this fraction; its width stays the outlet's.
constexpr float k_thruster_dash_flame_alpha = 1.0f;
constexpr float k_thruster_dash_whiten = 0.6f;

// Backfire sphere: max radius at zero clearance distance (draft: "3m radius on zero distance, 0
// radius on 3m distance"), and the minimum radius still worth drawing.
constexpr double k_thruster_backfire_max_radius_mm = 3000.0;
constexpr double k_thruster_backfire_min_radius_mm = 50.0;
constexpr float k_thruster_backfire_alpha = 0.18f;

// Utility arm (animation/arm_pose.hpp's armPose) and carrier arms: the segments and joint spheres
// darken the body colour by this scale (thruster bodies use 0.7; the arm sits between body and
// thruster).
constexpr double k_arm_darken_scale = 0.8;

/// \brief The undersuit tone of the generated suit meshes (PLAN-suit-mesh-pipeline): the armour
///   colour's RGB scaled by this (dark, carrying the plates' hue; engineering).
constexpr double k_undersuit_tone_scale = 0.5;

/// \brief Saturation kept by `dulledArmorColor` (engineering).
constexpr double k_armor_saturation = 0.5;
/// \brief Brightness kept by `dulledArmorColor` (engineering).
constexpr double k_armor_value = 0.75;

/// \brief `c` as dull metal: with `y = 0.2126 r + 0.7152 g + 0.0722 b`, each channel `(y + (c -
///   y) * k_armor_saturation) * k_armor_value`; alpha kept. Pure. A gray stays gray (scaled by
///   `k_armor_value`); black stays black; no channel exceeds `max(r, g, b)` of `c`.
[[nodiscard]] constexpr SDL_FColor dulledArmorColor(SDL_FColor c) {
    double const y = (0.2126 * c.r) + (0.7152 * c.g) + (0.0722 * c.b);
    auto const dull = [y](float channel) {
        return static_cast<float>((y + ((channel - y) * k_armor_saturation)) * k_armor_value);
    };
    return SDL_FColor{dull(c.r), dull(c.g), dull(c.b), c.a};
}

/// \brief The plate colour of a suit on `team_id`: `dulledArmorColor(teamColor(team_id))` for a
///   team with a hue, else `dulledArmorColor(player_color)` (team 0 and teams without a hue).
///   Pure. Two players of one team get the same colour whatever their own colours.
[[nodiscard]] constexpr SDL_FColor suitArmorColor(std::uint8_t team_id, SDL_FColor player_color) {
    return dulledArmorColor(teamColor(team_id).value_or(player_color));
}

/// \brief The four-tone palette of every generated suit mesh draw (`MeshTone` order, the one
///   place that maps a suit's colours onto the mesh tones): primary `armor_color`; secondary
///   `effect_color`; undersuit `armor_color` with RGB scaled by `k_undersuit_tone_scale` (alpha
///   kept); emissive `identity_color`. Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> suitMeshPalette(SDL_FColor armor_color,
                                                                  SDL_FColor identity_color,
                                                                  SDL_FColor effect_color) {
    return {armor_color, effect_color,
            SDL_FColor{static_cast<float>(armor_color.r * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.g * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.b * k_undersuit_tone_scale), armor_color.a},
            identity_color};
}

/// \brief The mid-detail mannequin palette (`MeshTone` order; PLAN-mannequin-skeleton): primary
///   `armor_color` (the team plate colour, `suitArmorColor`), secondary `body_color` (the player
///   colour), undersuit `armor_color` with RGB scaled by `k_undersuit_tone_scale` (alpha kept),
///   emissive `body_color`. Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> mannequinPalette(SDL_FColor armor_color,
                                                                   SDL_FColor body_color) {
    return {armor_color, body_color,
            SDL_FColor{static_cast<float>(armor_color.r * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.g * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.b * k_undersuit_tone_scale), armor_color.a},
            body_color};
}

/// \brief The share of the player colour an eye orb is drawn in (`eyeOrbColor`): dark, so the
///   orb's lit colour stays small under its glow (art critic, PLAN-mannequin-skeleton fix round 3;
///   engineering).
constexpr double k_eye_orb_core_shade = 0.1;

/// \brief The colour an eye orb is drawn in: `body_color` (the player colour) with RGB scaled by
///   `k_eye_orb_core_shade`, alpha kept. Pure. A black `body_color` stays black (and then glows
///   not at all).
/// \detail The entity shader (render/entity_renderer.hpp) adds `color.rgb / max(color.rgb) *
///   glow` to the lit colour (capped at 1). That emissive term is the hue at the glow's peak
///   whatever the colour's brightness, while the lit term scales with it. Drawn in the full
///   player colour the two add to about twice the colour, which clips every channel of a light
///   colour to white; in this dark shade the orb's core is about `body_color / max(body_color) *
///   (glow + k_eye_orb_core_shade * max(body_color))`, so it keeps the player's hue below the clip
///   and only its brightest channel blooms.
[[nodiscard]] constexpr SDL_FColor eyeOrbColor(SDL_FColor body_color) {
    return SDL_FColor{static_cast<float>(body_color.r * k_eye_orb_core_shade),
                      static_cast<float>(body_color.g * k_eye_orb_core_shade),
                      static_cast<float>(body_color.b * k_eye_orb_core_shade), body_color.a};
}

// Melee trail (render/melee_trail.hpp's buildMeleeTrail, PLAN-weapon-models-2): the fading swept
// blade slabs behind the swing (the melee wedge's fan-of-spheres this replaced is gone). Segment
// count and thickness are seeds; the window (400ms) is deliberately > the swing (250ms) so the
// whole arc is still on screen the instant the sweep finishes, and < cooldown (700ms) - swing so
// it has fully faded before the next swing could commit (see weapon_pose.hpp's
// meleeSwingProgress).
constexpr int k_melee_trail_segment_count = 12;
constexpr double k_melee_trail_half_thickness_mm = 8.0;
constexpr float k_melee_trail_alpha = 0.6f;
constexpr double k_melee_trail_window_ns = 400'000'000.0;

// Trajectory preview and marker laser (PLAN-trajectory-preview, engineering, art-critic
// adjustable): the tube's alpha over the effect colour, and the beam's on-screen full width.
constexpr float k_trajectory_tube_alpha = 0.25f;
constexpr double k_marker_beam_target_px = 2.0;
// addMarkerBeam's segmenting: each segment is this fraction of its near end's camera distance long
// (so its far end is at most 1.25x farther), and at most this many segments are drawn (the last
// one runs to the beam's end).
constexpr double k_marker_beam_segment_distance_fraction = 0.25;
constexpr int k_marker_beam_max_segments = 64;

// Grapple aim help (PLAN-arm-aim-aids, engineering): the reach shell's alpha over the grapple
// line colour (a faint tint of everything out of reach), and the "won't hold" orb on ground.
constexpr float k_grapple_aim_shell_alpha = 0.08f;
constexpr SDL_FColor k_grapple_aim_ground_color{0.6f, 0.6f, 0.6f, 0.6f};

// Projectile tracer streak: a crisp opaque head sphere trailed by one
// continuous translucent streak built from the per-id path history
// (buildTracerStreak, projectile_tracer.hpp).
constexpr float k_tracer_head_alpha = 0.1f;              // streak alpha just behind the head
constexpr double k_tracer_tail_radius_scale = 0.5;       // radius factor at the window's old edge
constexpr double k_tracer_fill_step_radius_factor = .5;  // sample spacing, in ball radii
constexpr int k_tracer_max_fill_per_segment =
    24;  // cap so a very fast round can't explode the count

// Per-kind overrides: chaingun rounds render as a tapered cone tracer (usesConeTracer below)
// instead of the general sphere streak -- PLAN-chaingun-tracer, replacing the earlier bright
// constant-width beam tuning (the streak read as a chain of dim beads with gaps at 833 m/s / 10ms
// ticks; a solid cone per path segment reads as continuous lines of fire instead).

/// \brief The tracer streak's alpha just behind the head, for a projectile of `kind`.
constexpr float tracerHeadAlphaForProjectile(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_bullet_light:
            return 0.55f;
        default:
            return k_tracer_head_alpha;
    }
}
/// \brief The tracer streak's radius factor at the window's old (tail) edge, for a projectile of
///   `kind`.
constexpr double tracerTailRadiusScaleForProjectile(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_bullet_light:
            return 0.0;  // a point: the cone tracer's own tail comes to a sharp end
        default:
            return k_tracer_tail_radius_scale;
    }
}

/// \brief Whether `kind`'s own tracer draws as contiguous truncated cones (`ui::buildTracerCones`,
///   `EntityRenderer::addTranslucentOrientedCone`'s 6-argument overload) instead of the general
///   sphere streak (`ui::buildTracerStreak`, `addTranslucentSphere`). True only for
///   `k_bullet_light` (PLAN-chaingun-tracer) -- every other kind is unchanged, including the
///   protector turret's own rounds and shotgun pellets, which share this same
///   `weapon::ProjectileType`.
constexpr bool usesConeTracer(weapon::ProjectileType kind) {
    return kind == weapon::ProjectileType::k_bullet_light;
}

}  // namespace unbound::render

#endif  // UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
