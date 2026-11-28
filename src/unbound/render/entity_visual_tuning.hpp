#ifndef UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
#define UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP

#include <SDL3/SDL.h>
#include <imgui.h>

#include <array>
#include <cstdint>

#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/overcharge_visual.hpp"
#include "src/unbound/render/visuals.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/units.hpp"
#include "unbound/modelling/suit/thruster.hpp"

// Tuning for the 3D entity pass's per-agent visuals: the neutral bot tint, the
// translucent shield shell, the modelled thrusters, and
// the projectile tracer streak. 3D-only knobs (values shared with the 2D path
// live in render/visuals.hpp, referenced here). Data leaf, apart from the
// submission code in entity_effects.cpp / main.cpp.
namespace unbound::render {

/// \brief The draw alpha of the CORE heavy's dome shells: milky, the muscles read faintly through.
inline constexpr float k_core_dome_alpha = 0.7f;
/// \brief The share of the suit glow a dome shell draws at.
inline constexpr float k_core_dome_glow_share = 1.0f;

// The 3D shield shell's own translucency; its rgb is the agent's resolved effect colour. An agent's
// shell/border is invisible except while flashing (render::shieldFlashAlpha) -- 2D draws the border
// at the flash's own per-draw alpha; 3D instead scales THIS alpha (at full 0.3 while the flash is
// at its own peak) by the same flash fraction (render3d_impl.cpp's agentShieldShellColor).
constexpr float k_shield_shell_alpha = 0.3f;
constexpr double k_shield_shell_inflate_scale = 1.08;  // ~8% larger, scaled about capsule center

/// \brief The buckler shell's scale about the capsule centre: outside the shield shell
///   (k_shield_shell_inflate_scale), so the two never share a surface.
inline constexpr double k_buckler_shell_inflate_scale = 1.12;
static_assert(k_buckler_shell_inflate_scale > k_shield_shell_inflate_scale);

/// \brief The buckler dome's alpha seen from outside, at full setup.
inline constexpr float k_buckler_dome_alpha = 0.12f;
/// \brief The first-person buckler dome's alpha at 15, 30, 45 and 60 degrees from the view
///   centre: the anchors of the ramp `bucklerViewDomeBandAlpha` draws (0 at the centre).
inline constexpr std::array<float, 4> k_buckler_view_dome_alphas{0.02f, 0.04f, 0.07f, 0.11f};
static_assert(k_buckler_view_dome_alphas[0] < k_buckler_view_dome_alphas[1] &&
                  k_buckler_view_dome_alphas[1] < k_buckler_view_dome_alphas[2] &&
                  k_buckler_view_dome_alphas[2] < k_buckler_view_dome_alphas[3],
              "the first-person dome grows stronger toward the screen edges");
static_assert(k_buckler_view_dome_alphas[3] < k_buckler_dome_alpha,
              "the dome is fainter from inside than from outside");
/// \brief The buckler projector shell's alpha: a tinted bubble the fist and the world show
///   through (drawn without glow).
inline constexpr float k_buckler_projector_alpha = 0.3f;
/// \brief The alpha of the buckler dome's half disc in the 2D view, at full setup.
inline constexpr float k_buckler_dome_2d_alpha = 0.18f;
/// \brief The alpha of the buckler projector's half disc in the 2D view.
inline constexpr float k_buckler_projector_2d_alpha = 0.5f;

// Overcharge indicator: render::k_overcharge_color's own rgb (the single colour source, shared with
// the HUD overlay), at a NEAR-OPAQUE alpha of its own -- deliberately NOT k_shield_shell_alpha's
// 0.3 (at that alpha, blended over a coloured body with the shield's own always-on blue shell often
// underneath, the result read as a muddy olive/brown that erased the team hue and lost the yellow
// entirely). Submitted through EntityRenderer::addOutlineCapsule (front-face-culled), which
// geometrically confines ANY alpha to the thin silhouette ring outside the body's own opaque
// surface -- so this can be near-opaque without ever hiding the team colour underneath: only that
// ring is painted, one flat saturated yellow, while the shield's own whole-face tint (drawn earlier
// in the ordinary translucent pass, via addTranslucentCapsule) still shows everywhere else.
constexpr float k_overcharge_outline_alpha = 0.85f;
constexpr SDL_FColor k_overcharge_shell_color{
    toFloat(k_overcharge_color).r, toFloat(k_overcharge_color).g, toFloat(k_overcharge_color).b,
    k_overcharge_outline_alpha};

// Modelled thrusters: bodies + glowing outlets (always), cone flames while jetting, a dash flash,
// and a backfire sphere from the shared ground-effect clearance cast (world/jet_clearance.hpp,
// kinematics/jet_ground_effect.hpp) -- instantaneous per-frame geometry.
// Deliberately the brightest thing on an agent.

// RGB scale of a dark orb's dish colour (the effect colour; alpha kept): with
// `k_glow_peak_thruster_dish_idle` a faint tint.
/// \todo ISSUE 26-10-05-07 Thruster orbs, layout search and arm-ready nits
constexpr float k_thruster_dish_idle_scale = 0.35f;
// Lerp-toward-white fraction for a firing orb's dish colour.
constexpr float k_thruster_outlet_firing_whiten = 0.4f;

// Flame cones: the apex distance from the outlet in mm (draft: "3m" cones), the modelling
// `k_thruster_flame_length` every exhaust check sweeps; the base radius is the pod's outlet radius
// (animation/thruster_firing.hpp `thrusterFlameRadiusMm`).
constexpr double k_thruster_flame_length_mm =
    static_cast<double>(unbound::k_thruster_flame_length.numerical_value_in(unbound::mm));
constexpr float k_thruster_flame_alpha = 0.55f;

// Dash flash (dashFlashActive, kinematics/jet_ground_effect.hpp): a firing flame turns fully
// opaque, lerps toward white by this fraction; its width stays the outlet's.
constexpr float k_thruster_dash_flame_alpha = 1.0f;
constexpr float k_thruster_dash_whiten = 0.6f;

// Backfire sphere: max radius at zero clearance distance (draft: "3m radius on zero distance, 0
// radius on 3m distance"), and the minimum radius still worth drawing.
/// \todo ISSUE 26-09-05-00 Tune thruster flame, plume and backfire look
constexpr double k_thruster_backfire_max_radius_mm = 3000.0;
constexpr double k_thruster_backfire_min_radius_mm = 50.0;
constexpr float k_thruster_backfire_alpha = 0.18f;

// Utility arm (animation/arm_pose.hpp's armPose) and carrier arms: the segments and joint spheres
// darken the body colour by this scale (thruster bodies use 0.7; the arm sits between body and
// thruster).
constexpr double k_arm_darken_scale = 0.8;

/// \brief The RGB scale of a dark weapon part (`WeaponPart::dark`: a bore or a chamber mouth)
///   against its weapon's colour: dark enough to read as an opening, keeping the gun's hue.
constexpr double k_weapon_part_dark_scale = 0.3;

/// \brief The forearm mounts' colour (the side arm's link and pin, the melee rail): light steel
///   grey, distinct from the dark body and the gold guns.
constexpr SDL_FColor k_forearm_mount_color{0.62f, 0.64f, 0.67f, 1.0f};

/// \brief The undersuit tone of the generated suit meshes: the armour colour's RGB scaled by this
///   (dark, carrying the plates' hue; engineering).
constexpr double k_undersuit_tone_scale = 0.5;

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

/// \brief The share of the armour colour a suit's undersuit tone takes under skin `skin`:
///   `k_undersuit_tone_scale` for `k_plate_mail` (DEEP: a shade darker than the plates), 1 for
///   `k_hex_lattice` and `k_rough_skin` (MERC, CORE: the full team colour). Pure.
/// \pre `skin` is a declared enumerator.
[[nodiscard]] constexpr double undersuitToneScale(SkinStyle skin) {
    switch (skin) {
        case SkinStyle::k_plate_mail:
            return k_undersuit_tone_scale;
        case SkinStyle::k_hex_lattice:
        case SkinStyle::k_rough_skin:
            return 1.0;
    }
    return k_undersuit_tone_scale;
}

/// \brief The four-tone palette of a suit body drawn with skin `skin`: `suitMeshPalette(
///   armor_color, identity_color, effect_color)` with its `k_undersuit` entry `armor_color`'s RGB
///   times `undersuitToneScale(skin)` (alpha kept). Equals `suitMeshPalette` for `k_plate_mail`.
///   Pure.
/// \pre `skin` is a declared enumerator.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> suitBodyPalette(SDL_FColor armor_color,
                                                                  SDL_FColor identity_color,
                                                                  SDL_FColor effect_color,
                                                                  SkinStyle skin) {
    double const scale = undersuitToneScale(skin);
    std::array<SDL_FColor, 4> palette = suitMeshPalette(armor_color, identity_color, effect_color);
    palette[2] = SDL_FColor{static_cast<float>(armor_color.r * scale),
                            static_cast<float>(armor_color.g * scale),
                            static_cast<float>(armor_color.b * scale), armor_color.a};
    return palette;
}

/// \brief The mid-detail mannequin palette (`MeshTone` order): primary `armor_color` (the agent's
///   resolved team colour), secondary `body_color` (the player colour), undersuit
///   `armor_color` with RGB scaled by `k_undersuit_tone_scale` (alpha kept), emissive `body_color`.
///   Pure.
[[nodiscard]] constexpr std::array<SDL_FColor, 4> mannequinPalette(SDL_FColor armor_color,
                                                                   SDL_FColor body_color) {
    return {armor_color, body_color,
            SDL_FColor{static_cast<float>(armor_color.r * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.g * k_undersuit_tone_scale),
                       static_cast<float>(armor_color.b * k_undersuit_tone_scale), armor_color.a},
            body_color};
}

/// \brief The share of the player colour an eye orb is drawn in (`eyeOrbColor`): dark, so the
///   orb's lit colour stays small under its glow.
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

// Melee trail (render/melee_trail.hpp's buildMeleeTrail): the fading swept blade slabs behind the
// swing. Segment count and thickness are
// seeds; the window (400ms) is deliberately > the swing (250ms) so the whole arc is still on screen
// the instant the sweep finishes, and < cooldown (700ms) - swing so it has fully faded before the
// next swing could commit (see weapon_pose.hpp's meleeSwingProgress).
constexpr int k_melee_trail_segment_count = 12;
constexpr double k_melee_trail_half_thickness_mm = 8.0;
constexpr float k_melee_trail_alpha = 0.6f;
constexpr double k_melee_trail_window_ns = 400'000'000.0;

// Trajectory preview and marker laser (adjustable): the tube's alpha over the effect colour, and
// the beam's on-screen full width.
constexpr float k_trajectory_tube_alpha = 0.25f;
constexpr double k_marker_beam_target_px = 2.0;
/// \brief The wrist laser's hit dot: its on-screen diameter in pixels at any distance.
constexpr double k_laser_dot_target_px = 6.0;
// addMarkerBeam's segmenting: each segment is this fraction of its near end's camera distance long
// (so its far end is at most 1.25x farther), and at most this many segments are drawn (the last
// one runs to the beam's end).
constexpr double k_marker_beam_segment_distance_fraction = 0.25;
constexpr int k_marker_beam_max_segments = 64;

// Grapple aim help: the "won't hold" orb on ground.
constexpr SDL_FColor k_grapple_aim_ground_color{0.6f, 0.6f, 0.6f, 0.6f};

// Projectile tracer streak: a crisp opaque head sphere trailed by one
// continuous translucent streak built from the per-id path history
// (buildTracerStreak, projectile_tracer.hpp).
constexpr float k_tracer_head_alpha = 0.1f;              // streak alpha just behind the head
constexpr double k_tracer_tail_radius_scale = 0.5;       // radius factor at the window's old edge
constexpr double k_tracer_fill_step_radius_factor = .5;  // sample spacing, in ball radii
constexpr int k_tracer_max_fill_per_segment =
    24;  // cap so a very fast round can't explode the count

// Per-kind overrides: bullets (`weapon::isBullet`) render as a tapered cone tracer (usesConeTracer
// below) instead of the general sphere streak (the streak reads as a chain of dim beads with gaps
// at 833 m/s / 10ms ticks; a solid cone per path segment reads as continuous lines of fire
// instead).

/// \brief The tracer streak's alpha just behind the head, for a projectile of `kind`; both bullet
///   bodies share one value.
constexpr float tracerHeadAlphaForProjectile(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
            return 0.55f;
        default:
            return k_tracer_head_alpha;
    }
}
/// \brief The tracer streak's radius factor at the window's old (tail) edge, for a projectile of
///   `kind`; both bullet bodies share one value.
constexpr double tracerTailRadiusScaleForProjectile(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
            return 0.0;  // a point: the cone tracer's own tail comes to a sharp end
        default:
            return k_tracer_tail_radius_scale;
    }
}

/// \brief Whether `kind`'s own tracer draws as contiguous truncated cones (`ui::buildTracerCones`,
///   `EntityRenderer::addTranslucentOrientedCone`'s 6-argument overload) instead of the general
///   sphere streak (`ui::buildTracerStreak`, `addTranslucentSphere`). True exactly for
///   the bullet bodies (`weapon::isBullet(kind)`: pistol, revolver, shotgun pellets, chaingun and
///   the protector turret's rounds); every other kind draws the sphere streak.
/// \todo ISSUE 26-11-28-06 Bullet tracers saturate, so the heavy bullet's darker colour does not
/// show in flight
constexpr bool usesConeTracer(weapon::ProjectileType kind) { return weapon::isBullet(kind); }

}  // namespace unbound::render

#endif  // UNBOUND_APP_ENTITY_VISUAL_TUNING_HPP
