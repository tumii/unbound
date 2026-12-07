/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <deque>
#include <optional>

#include "src/unbound/world/chat.hpp"
#include "src/unbound/world/color_palette.hpp"
#include "src/unbound/world/team_palette.hpp"
#include "unbound/common/color.hpp"
#include "unbound/common/types.hpp"
#include "unbound/common/units.hpp"
#include "unbound/common/vec3.hpp"
#include "unbound/common/weapon/projectile_palette.hpp"
#include "unbound/common/weapon/projectile_properties.hpp"
#include "unbound/common/weapon/projectiles.hpp"
#include "unbound/common/weapon/weapon_table.hpp"
#include "unbound/game/game_mode.hpp"
#include "unbound/game/match_event.hpp"
#include "unbound/kinematics/tuning.hpp"
#include "unbound/modelling/weapon/round_size.hpp"
#include "unbound/state/deployable.hpp"
#include "unbound/state/ended_round.hpp"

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
//     (the suit table, suit::describe; kinematics/suit.hpp's suitCapsule).
//   * Values that differ by design between the 2D and 3D paths (e.g. the 3D
//     shield shell's inflate scale/alpha, the 3D nameplate's distance-scaled
//     bar width) -- those are 3D-only tuning constants in main.cpp.
//
// The weapon box's colour and the HUD bar's colour are the SAME data, weaponColor below, converted
// to ImU32 at hud.cpp's call sites.

namespace unbound {

// --- Projectile palette -----------------------------------------------

/// \brief `color` as an opaque SDL colour: each of r, g, b is `byte / 255.0f` (the same value
///   `toFloat(color)` gives), alpha is 1 whatever `color.a` is.
[[nodiscard]] constexpr SDL_FColor opaqueSdlColor(Color color) {
    ColorF32 const f = toFloat(color);
    return SDL_FColor{f.r, f.g, f.b, 1.0f};
}

/// \brief A projectile body's own color, `opaqueSdlColor(projectileHue(kind))`
///   (`unbound/common/weapon/projectile_palette.hpp`), for the call sites that know only the body
///   (the overview symbols): white for a body without a color of its own. Everything that knows the
///   firing weapon draws with `colorForProjectile`.
/// \todo ISSUE 26-09-07-02 Fix railgun colour and model readability
inline constexpr SDL_FColor colorForProjectileKind(weapon::ProjectileType kind) {
    return opaqueSdlColor(projectileHue(kind));
}

/// \brief A round's, its trail's and its explosion's colour: `opaqueSdlColor(weaponHue(fired_by))`
///   (`unbound/common/weapon/projectile_palette.hpp`; `weaponHue` is `weapon::color`) -- the body's
///   color, mixed with a tinting payload's (a shuriken is a white-blue disc), or the payload's own
///   color for a body without one (a grenade reads red/orange/cyan by payload).
/// \detail A round whose behavior hovers (a mine) draws its two-disc figure in its payload's
///   colour (`mineCoreColor`), the same as the settled hover mine deployable it becomes.
/// \todo ISSUE 26-09-16-01 Fix shuriken round, launcher and trail look
inline constexpr SDL_FColor colorForProjectile(weapon::WeaponType fired_by) {
    return opaqueSdlColor(weaponHue(fired_by));
}

/// \brief A round's (and its trail's) draw colour as the palette resolves it for its owner:
///   `opaqueSdlColor(paletteProjectile(palette, owner_agent, owner_team, weaponHue(fired_by)))`.
///   Equals `colorForProjectile(fired_by)` whenever the palette leaves the round unmixed.
[[nodiscard]] inline SDL_FColor roundColor(ColorPalette const& palette, std::uint64_t owner_agent,
                                           std::uint8_t owner_team, weapon::WeaponType fired_by) {
    return opaqueSdlColor(paletteProjectile(palette, owner_agent, owner_team, weaponHue(fired_by)));
}

/// \brief `roundColor` for a call site that knows only the round's body kind:
///   `opaqueSdlColor(paletteProjectile(palette, owner_agent, owner_team, projectileHue(kind)))`.
///   Equals `colorForProjectileKind(kind)` whenever the palette leaves the round unmixed.
[[nodiscard]] inline SDL_FColor roundKindColor(ColorPalette const& palette,
                                               std::uint64_t owner_agent, std::uint8_t owner_team,
                                               weapon::ProjectileType kind) {
    return opaqueSdlColor(paletteProjectile(palette, owner_agent, owner_team, projectileHue(kind)));
}

// --- Weapon box palette ----------------------------------------------------

/// \brief The weapon box's colour per `weapon::WeaponType` -- also the HUD reload bar's and the
/// melee
///   swing trail's colour for that weapon: `weapon::color(type)`, the same colour its rounds fly in
///   (the sword light grey, the shock baton cyan, the speed lance white, a disc launcher blue, a
///   shuriken launcher white-blue). Size reads from the box silhouette (//unbound/modelling:weapon
///   `weaponBoxHalfExtents`).
[[nodiscard]] inline constexpr SDL_FColor weaponColor(weapon::WeaponType type) {
    return colorForProjectile(type);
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

// A beam trail (isBeamTrailProjectile) holds full bright long enough to always be sighted on a
// joined client (its readability IS the whole "who shot from where" signal), then fades out quickly
// rather than the general streak's immediate linear fade. Numbers are draft (1.3s full, fade over
// the next 200ms).
inline constexpr std::int64_t k_beam_hold_ns = 1'300'000'000;  // 1.3s full bright
inline constexpr std::int64_t k_beam_fade_ns = 200'000'000;    // 200ms fade to 0

/// \brief The fade window (ns) for a projectile of `kind`'s trail streak; see the section comment
///   above for the shared trail-rendering model. `k_rail_slug` (a beam trail,
///   `isBeamTrailProjectile`) is `k_beam_hold_ns + k_beam_fade_ns` -- its own hold-then-fade
///   window, not a linear one -- `k_shockwave` (a push wave part, drawn as a growing sphere) is 0:
///   no streak -- so `k_trail_history_retention_ns` (which must cover every kind's
///   window) stays correct off this same return value. `k_launcher_grenade` gets `k_grenade`'s
///   window (500 ms, shared with `k_mine`); `k_bullet_heavy` shares `k_bullet_light`'s.
/// \todo ISSUE 26-07-18-00 Rework projectile trails and fix trail start artifacts
inline constexpr std::int64_t trailWindowNsForProjectile(weapon::ProjectileType kind) {
    switch (kind) {
        case weapon::ProjectileType::k_bullet_light:
        case weapon::ProjectileType::k_bullet_heavy:
            return 100'000'000;
        case weapon::ProjectileType::k_disc:
            return 250'000'000;
        case weapon::ProjectileType::k_ball:
            return 300'000'000;
        case weapon::ProjectileType::k_grenade:
        case weapon::ProjectileType::k_launcher_grenade:
        case weapon::ProjectileType::k_mine:
            return 500'000'000;
        case weapon::ProjectileType::k_mortar_shell:
            return 800'000'000;
        case weapon::ProjectileType::k_rail_slug:
            return k_beam_hold_ns + k_beam_fade_ns;
        // bolt: flies fast and flat like the disc, same window.
        case weapon::ProjectileType::k_bolt:
            return 250'000'000;
        case weapon::ProjectileType::k_shockwave:
            return 0;
        default:
            return 300'000'000;
    }
}

/// \brief The opacity of a shockwave part at the muzzle; it fades with `shockwaveFade`
///   (kinematics/projectile.hpp) to 0 at the range. Overlapping parts compound, so the cluster
///   reads as a dense core with a softer rim.
inline constexpr float k_shockwave_part_alpha = 0.3f;

// Jet/ego motion trail window.
inline constexpr std::int64_t k_ego_trail_window_ns = 500'000'000;  // 500ms
/// k_trail_history_retention_ns (unbound/state/ended_round.hpp): history deques retain at least the
/// longest window above so a trail can always fade smoothly to its oldest edge.
static_assert(k_trail_history_retention_ns >= k_beam_hold_ns + k_beam_fade_ns);
inline constexpr float k_trail_start_alpha = 0.5f;

/// \brief The drawn radius of a round's own head sphere AND its own trail/streak (both render
///   backends' live-head draw, persistent trail tube and, in the 3D backend, the tracer streak
///   samples): `k_bullet_draw_radius` (//unbound/modelling:weapon, 12 mm) for a bullet
///   (`weapon::isBullet(kind)`),
///   else `weapon::describe(kind).radius` (every other kind -- head and trail agree).
[[nodiscard]] inline MilliMeterF64 projectileHeadRenderRadiusMm(weapon::ProjectileType kind) {
    if (weapon::isBullet(kind)) return MilliMeterF64{k_bullet_draw_radius};
    return weapon::describe(kind).radius;
}

/// \brief Minimum on-screen full width, in pixels, of every non-beam projectile's head and trail
///   in both backends (a little bolder than the grapple line's 2.5 px).
inline constexpr double k_projectile_trail_min_px = 3.0;

/// \brief The smallest 3D radius a non-beam projectile's head or trail sample
///   `camera_distance_mm` from the camera is drawn at: `(k_projectile_trail_min_px / 2) *
///   camera_distance_mm / viewport_px_per_radian`, the radius that subtends
///   `k_projectile_trail_min_px` on screen. 0 at distance 0, linear in distance. Pure.
/// \pre `camera_distance_mm >= 0`; `viewport_px_per_radian > 0`.
[[nodiscard]] inline MilliMeterF64 projectileTrailFloorRadiusMm(double camera_distance_mm,
                                                                double viewport_px_per_radian) {
    return ((k_projectile_trail_min_px / 2.0) * camera_distance_mm / viewport_px_per_radian) * mm;
}

/// \brief The 3D draw radius of a `kind` head/trail sample `camera_distance_mm` from the camera:
///   `max(projectileHeadRenderRadiusMm(kind), (k_projectile_trail_min_px / 2) *
///   camera_distance_mm / viewport_px_per_radian)`, so the sample never subtends less than
///   `k_projectile_trail_min_px` on screen. Pure.
/// \pre `camera_distance_mm >= 0`; `viewport_px_per_radian > 0`.
[[nodiscard]] inline MilliMeterF64 projectileTrailRadiusMm(weapon::ProjectileType kind,
                                                           double camera_distance_mm,
                                                           double viewport_px_per_radian) {
    double const floor_mm = projectileTrailFloorRadiusMm(camera_distance_mm, viewport_px_per_radian)
                                .numerical_value_in(mm);
    double const head_mm = projectileHeadRenderRadiusMm(kind).numerical_value_in(mm);
    return (head_mm > floor_mm ? head_mm : floor_mm) * mm;
}

/// \brief Largest on-screen full width, in pixels, of a non-beam round's trail sample (never of
///   its head): a trail near the camera reads as a thin streak.
inline constexpr double k_projectile_trail_max_px = 8.0;

/// \brief The 3D radius a trail sample of own radius `radius_mm` is drawn at, `camera_distance_mm`
///   from the camera and `view_depth_mm` along the camera's forward axis:
///   `min(max(radius_mm, projectileTrailFloorRadiusMm(d, ppr)), (k_projectile_trail_max_px / 2) *
///   max(view_depth_mm, 0)^2 / d / ppr)`; 0 when `camera_distance_mm == 0`.
/// \detail A sphere `d` from the camera at angle t off the view axis (`view_depth_mm = d cos t`)
///   projects at most `f r / (d cos^2 t) = f r d / view_depth^2` pixels in radius, `f` the
///   projection's focal length in pixels. The cap therefore keeps the sample's on-screen full
///   width at or below `k_projectile_trail_max_px` anywhere on screen whenever `ppr >= f` (true
///   for `ppr = viewport height / vertical fov`, since `tan x >= x`). The floor keeps the on-axis
///   meaning of `projectileTrailFloorRadiusMm`; where the two cross (far off axis, `cos^2 t <
///   min_px / max_px`) the cap wins. A sample at or behind the camera plane (`view_depth_mm <= 0`)
///   gets 0. Pure.
/// \pre `camera_distance_mm >= 0`; `|view_depth_mm| <= camera_distance_mm`;
///   `viewport_px_per_radian > 0`; `radius_mm >= 0`.
[[nodiscard]] inline MilliMeterF64 projectileTrailSampleRadiusMm(double radius_mm,
                                                                 double camera_distance_mm,
                                                                 double view_depth_mm,
                                                                 double viewport_px_per_radian) {
    if (camera_distance_mm <= 0.0) return 0.0 * mm;
    double const floor_mm = projectileTrailFloorRadiusMm(camera_distance_mm, viewport_px_per_radian)
                                .numerical_value_in(mm);
    double const depth_mm = view_depth_mm > 0.0 ? view_depth_mm : 0.0;
    double const cap_mm = (k_projectile_trail_max_px / 2.0) * depth_mm * depth_mm /
                          camera_distance_mm / viewport_px_per_radian;
    double const widened_mm = radius_mm > floor_mm ? radius_mm : floor_mm;
    return (widened_mm < cap_mm ? widened_mm : cap_mm) * mm;
}

/// \brief The 3D radius a trail sample of `kind` on the view axis at `camera_distance_mm` is drawn
///   at: `min(projectileTrailRadiusMm(kind, d, ppr), (k_projectile_trail_max_px / 2) * d / ppr)`,
///   the radius form above with `projectileHeadRenderRadiusMm(kind)` and `view_depth_mm == d`.
/// \detail So a sample subtends at least `k_projectile_trail_min_px` and at most
///   `k_projectile_trail_max_px` on screen when the round's own radius lies outside that band,
///   and exactly its own radius in between. 0 at distance 0. Never larger than
///   `projectileTrailRadiusMm`. Pure.
/// \pre `camera_distance_mm >= 0`; `viewport_px_per_radian > 0`.
[[nodiscard]] inline MilliMeterF64 projectileTrailSampleRadiusMm(weapon::ProjectileType kind,
                                                                 double camera_distance_mm,
                                                                 double viewport_px_per_radian) {
    return projectileTrailSampleRadiusMm(projectileHeadRenderRadiusMm(kind).numerical_value_in(mm),
                                         camera_distance_mm, camera_distance_mm,
                                         viewport_px_per_radian);
}

/// \brief Whether `kind`'s own trail renders as ONE fading beam segment (muzzle straight to its
///   impact/despawn point) instead of the general per-kind streak of intermediate samples.
/// \detail True only for the railgun's near-hitscan slug: its entire flight resolves within its own
///   spawn tick, so a streak of small samples spaced along its ~500m straight-line path reads as an
///   invisible dim smudge rather than a visible shot. `kind` has no gravity/drag
///   (`weapon::describe`), so its path is exactly straight for its whole flight and one segment is
///   always correct -- never a chain of them. Forwards to
///   `unbound/common/weapon/projectile_properties.hpp`'s
///   `isBeamProjectile` -- that is the one place the kind list is spelled out.
inline constexpr bool isBeamTrailProjectile(weapon::ProjectileType kind) {
    return isBeamProjectile(kind);
}

/// \brief The trail's alpha at age 0 ("head brightness"): full bright (1.0) for a beam trail
///   (`isBeamTrailProjectile`), the shared muted streak brightness (`k_trail_start_alpha`)
///   otherwise.
inline constexpr float trailHeadAlphaForProjectile(weapon::ProjectileType kind) {
    return isBeamTrailProjectile(kind) ? 1.0f : k_trail_start_alpha;
}

/// \brief A beam trail's (`isBeamTrailProjectile`) own alpha `age_ns` after its muzzle entry was
///   recorded: `trailHeadAlphaForProjectile(kind)` for `age_ns <= k_beam_hold_ns` (including
///   negative ages), then linearly down to 0 at `k_beam_hold_ns + k_beam_fade_ns`, exactly 0 at or
///   beyond that combined window, and 0 for any `kind` that is not a beam trail. Callers only draw
///   the segment while this is greater than 0.
[[nodiscard]] inline constexpr float beamTrailAlpha(weapon::ProjectileType kind,
                                                    std::int64_t age_ns) {
    if (!isBeamTrailProjectile(kind)) return 0.0f;
    float const head_alpha = trailHeadAlphaForProjectile(kind);
    if (age_ns <= k_beam_hold_ns) return head_alpha;
    std::int64_t const fade_age_ns = age_ns - k_beam_hold_ns;
    if (fade_age_ns >= k_beam_fade_ns) return 0.0f;
    return head_alpha *
           (1.0f - static_cast<float>(fade_age_ns) / static_cast<float>(k_beam_fade_ns));
}

/// \brief The two world-space (mm) endpoints of a beam trail's (`isBeamTrailProjectile`) own
///   drawn cylinder.
struct BeamSegment {
    Vec3<Length> start;
    Vec3<Length> end;
};

/// \brief Builds a beam trail's own straight segment purely in world mm, both endpoints and the
///   direction between them taken from the SAME frame: `start` is `prev_position` (the round's own
///   muzzle for a freshly-fired LOCAL round -- see `renderer3d_impl.cpp`'s own `updateBeamTrail`),
///   `end` is `start` moved along `normalize(velocity)` by the round's own actual path length
///   (`magnitude(position_at_despawn - prev_position)`), NOT `position_at_despawn` itself.
/// \detail A beam kind's own collision resolution can leave `position_at_despawn` off the round's
///   true straight line -- e.g. a map-edge wall clamp that clips only the one out-of-bounds axis
///   and leaves the other two at their full-tick (unclamped) values, which a "nigh-hitscan" round
///   (tens of metres per tick) could overshoot far enough to bend the recorded impact point
///   noticeably off `velocity`'s own direction (this builder is defensive: it never trusts
///   `position_at_despawn`'s own DIRECTION, only its scalar distance from `start`) -- so the drawn
///   beam's direction is always exactly `normalize(velocity)`, never whatever direction the two raw
///   endpoints happen to imply. `distance_travelled_mm` on a genuine miss (the round survived its
///   own full lifetime with no `position_at_despawn` recorded, e.g. a caller that only has the
///   fired velocity and the projectile kind's own lifetime) is `speed * lifetime` -- see
///   `distanceForMiss` below.
/// \pre `velocity` is nonzero.
/// \detail `velocity` is converted to a plain double `Vec3` (mm/s) before normalizing rather than
///   calling `normalized`/`magnitude` on the `Vec3<ExactSpeed>` directly: `common/vec3.hpp`'s
///   generic `normalized`/`magnitude` divide component-by-component (`v.x / len`), and for an
///   INTEGER-rep quantity like `ExactSpeed` that division truncates in C++'s own integer-division
///   sense -- `4906584 / 4999999` (a real fired velocity's own x-component over its own magnitude)
///   is `0`, not `~0.98`, so every component but the (rare) single dominant axis lands on exactly
///   `0`, collapsing the whole direction to `{0,0,0}` for almost any real velocity (found while
///   pinning this very function's own test). `weapon_pose.hpp`'s `beamMuzzlePoint` had the
///   identical latent bug -- fixed alongside this one; see its own doc.
[[nodiscard]] inline BeamSegment beamSegment(Vec3<Length> const& prev_position,
                                             Vec3<Length> const& position_at_despawn,
                                             Vec3<ExactSpeed> const& velocity) {
    Vec3<double> const velocity_mm_per_s{
        static_cast<double>(velocity.x.numerical_value_in(mm / s)),
        static_cast<double>(velocity.y.numerical_value_in(mm / s)),
        static_cast<double>(velocity.z.numerical_value_in(mm / s))};
    Vec3<double> const direction = normalized(velocity_mm_per_s);
    Length const distance = magnitude(position_at_despawn - prev_position);
    return {prev_position, prev_position + direction * distance};
}

/// \brief The muzzle a beam-kind round (`isBeamTrailProjectile`) was fired from, recovered from
///   the round's own state in the snapshot where a renderer first sees it.
/// \detail Returns `prev_position - velocity * (n * k_physics_tick_ns)` with
///   `n = max(age_ns, 0) / k_physics_tick_ns` (integer division: whole ticks only). A fired round
///   is stamped with the tick of the snapshot it first appears in and takes its first step in
///   that same tick, so at age 0 `prev_position` IS the muzzle (n = 0, returned unchanged), and
///   at age n ticks `prev_position` is `n` ticks of straight flight downrange of it. Independent
///   of the firer's current pose, so it is equally right for the ego, a remote shooter and a
///   firer who has since died -- PROVIDED `prev_position`/`velocity`/`age_ns` obey the ONE
///   spawn-tick convention this function relies on (see `\pre`). A negative `age_ns` is treated as
///   0. Pure.
/// \pre The round's kind has no gravity and no drag (true for every `isBeamTrailProjectile`
///   kind), so its velocity has been constant since the muzzle. `velocity` may be zero (the
///   result is then `prev_position`).
/// \pre `prev_position`/`age_ns` must come from a `ProjectileState` whose own age-0 snapshot
///   already reflects ONE `stepProjectile` call taken in its own spawn tick (`now ==
///   spawn_timestamp`), matching `physics/world_step.cpp`'s own spawn sequencing. Guaranteed for
///   every LOCAL round by `stepWorld` itself (spawn, then step every projectile including the
///   just-spawned one, same tick); guaranteed for a RECONSTRUCTED REMOTE round by
///   `client/remote_projectile_reconstructor.hpp`'s `RemoteProjectileReconstructor::ingest`, which
///   seeds a freshly ingested round so its own catch-up loop's first iteration performs exactly
///   that spawn-tick step (see that class's own doc for how). A caller reading a `ProjectileState`
///   from anywhere else must establish the same convention itself, or this function's `n`-tick
///   arithmetic is off by one tick.
[[nodiscard]] inline Vec3<Length> beamMuzzleFromFlight(Vec3<Length> const& prev_position,
                                                       Vec3<ExactSpeed> const& velocity,
                                                       std::int64_t age_ns) {
    std::int64_t const clamped_age_ns = age_ns < 0 ? 0 : age_ns;
    std::int64_t const n = clamped_age_ns / k_physics_tick_ns;
    double const elapsed_s = static_cast<double>(n) * static_cast<double>(k_physics_tick_ns) * 1e-9;
    Vec3<Length> const travel{
        static_cast<double>(velocity.x.numerical_value_in(mm / s)) * elapsed_s * mm,
        static_cast<double>(velocity.y.numerical_value_in(mm / s)) * elapsed_s * mm,
        static_cast<double>(velocity.z.numerical_value_in(mm / s)) * elapsed_s * mm};
    return prev_position - travel;
}

/// \brief The path length a beam-kind round travels before its own hard lifetime ends, on a miss
///   (nothing recorded a `position_at_despawn` -- it simply expired mid-flight):
///   `magnitude(velocity)
///   * lifetime` -- the distance form of `beamSegment`'s own doc ("lifetime x speed on a miss").
[[nodiscard]] inline Length distanceForMiss(Vec3<ExactSpeed> const& velocity,
                                            NanosecondI64 lifetime) {
    Speed const speed = magnitude(velocity);
    double const lifetime_s = static_cast<double>(lifetime.numerical_value_in(ns)) * 1e-9;
    return speed * (lifetime_s * s);
}

// Fallback trail color when no per-player effect color is supplied (drawTrail's
// default). The ego's trail is normally drawn in the player's configured effect
// color.
inline constexpr SDL_FColor k_ego_trail_color{0.3f, 0.8f, 0.5f, 1.0f};

// --- Grapple line (screen-space width bound, polyline/fade)
// ------------------------------------------------- The cord: animation/grapple_pose.hpp's
// grappleRopeGeometry(state, hand) polyline (one cylinder per leg), at its own alpha, in both
// render paths. The 3D backend's own cylinder radius is not a fixed physical size: a fixed radius
// reads as a wide opaque wedge in first person, where the camera sits right at a segment's own near
// end and views the cylinder end-on. entity_effects.cpp's addGrappleLine instead derives the radius
// per segment from the camera's own distance so each leg subtends a near-constant
// k_grapple_line_target_px on screen at any range; the two constants below bound that derived
// radius and the near-camera push-out.
inline constexpr SDL_FColor k_grapple_line_color{1.0f, 0.2f, 0.8f, 1.0f};  // draft "bright pink"
inline constexpr double k_grapple_line_target_px = 2.5;  // desired on-screen full width
inline constexpr double k_grapple_line_min_radius_mm = 2.0;
inline constexpr double k_grapple_line_min_camera_distance_mm = 600.0;  // ~0.6m
// The hook head drawn at the rope's far end while the hook flies or holds: a sphere (3D) or disc
// (2D) in a lighter pink than the cord, at least the hook's own body radius and at least
// k_grapple_hook_target_px full width on screen, so it reads at 720p next to the thin cord.
inline constexpr SDL_FColor k_grapple_hook_color{1.0f, 0.7f, 0.95f, 1.0f};
inline constexpr double k_grapple_hook_target_px = 9.0;

// --- Map-screen spawn markers -------------------------------------------------
namespace render {
// Yellow, matching the 2D birds-eye crosshair (255,220,60); the heading arrow
// (render/hud_common.hpp's drawSpawnDragArrow, both backends) is translucent (alpha 160/255).
inline constexpr SDL_FColor k_map_spawn_marker_color{1.0f, 0.863f, 0.235f, 1.0f};
inline constexpr SDL_FColor k_map_dir_line_color{1.0f, 0.863f, 0.235f, 0.627f};
}  // namespace render

// --- Spawn zones (map overview) --------------------------------------------
// The picker paints every authored spawn zone (world/spawn_zone.hpp) in its
// team's resolved effect colour (`paletteTeam(palette, zone_team).effect`; an
// UNBOUND zone, team 0, takes MERC's effect colour).
// A zone the viewer may not spawn in (zoneServesTeam) still draws -- where the
// other team comes up is map knowledge -- but weaker, so the zones that ARE
// yours read first.
// The fill MULTIPLIES the overview under it (spawnZoneTint), so the ground's
// relief and the structure tops inside a zone stay legible in the zone's hue.
// The outline is the crisp footprint edge: the zone's hue (sunk toward black by
// this factor for a zone the viewer may not use), then lifted toward white.
/// \todo ISSUE 26-10-18-01 Fixed presentation colours collide with the CORE/DEEP palette
inline constexpr float k_spawn_zone_foreign_dim = 0.40f;
inline constexpr float k_spawn_zone_outline_lift = 0.45f;

/// \brief How far a foreign zone's tint goes from white toward its hue (engineering value).
inline constexpr float k_spawn_zone_foreign_tint = 0.40f;

/// \brief The refused-pick veil's colour over the map view (engineering: a neutral grey that reads
///   as "not here" with the terrain still recognisable beneath).
inline constexpr SDL_FColor k_spawn_veil_rgb{0.30f, 0.30f, 0.32f, 1.0f};

/// \brief The multiplicative tint a spawn zone lays over the map overview: the overview colour
///   under the zone is multiplied channel by channel with it.
/// \detail `serves_viewer` true: `zone_effect`'s RGB. False: each channel `1 - (1 - c) *
///   k_spawn_zone_foreign_tint` of `zone_effect`'s channel `c`, so the tint lies between the
///   serving tint and white per channel, and a white effect gives white either way. Alpha is 1 in
///   both cases. Pure, constexpr.
/// \pre every channel of `zone_effect` in [0, 1].
[[nodiscard]] inline constexpr SDL_FColor spawnZoneTint(SDL_FColor zone_effect,
                                                        bool serves_viewer) {
    if (serves_viewer) return SDL_FColor{zone_effect.r, zone_effect.g, zone_effect.b, 1.0f};
    auto const wash = [](float c) { return 1.0f - (1.0f - c) * k_spawn_zone_foreign_tint; };
    return SDL_FColor{wash(zone_effect.r), wash(zone_effect.g), wash(zone_effect.b), 1.0f};
}

/// \brief The outline's base colour: `zone_effect` for a zone that serves the viewer, else its RGB
///   scaled by `k_spawn_zone_foreign_dim`; alpha 1. Only `spawnZoneOutlineColor` builds on it.
[[nodiscard]] inline constexpr SDL_FColor spawnZoneColor(SDL_FColor zone_effect,
                                                         bool serves_viewer) {
    float const k = serves_viewer ? 1.0f : k_spawn_zone_foreign_dim;
    return SDL_FColor{zone_effect.r * k, zone_effect.g * k, zone_effect.b * k, 1.0f};
}

/// \brief The footprint outline colour: `spawnZoneColor(zone_effect, serves_viewer)` lifted
///   `k_spawn_zone_outline_lift` of the way toward white, alpha 1.
/// \todo ISSUE 26-11-18-02 Spawn zone tint leftovers: foreign outline on bright ground, dark
/// ground, outline pixels
[[nodiscard]] inline constexpr SDL_FColor spawnZoneOutlineColor(SDL_FColor zone_effect,
                                                                bool serves_viewer) {
    SDL_FColor const base = spawnZoneColor(zone_effect, serves_viewer);
    auto const lift = [](float c) { return c + (1.0f - c) * k_spawn_zone_outline_lift; };
    return SDL_FColor{lift(base.r), lift(base.g), lift(base.b), 1.0f};
}

// --- Shield visuals --------------------------------------------------------
// k_shield_max_hitpoints/k_shield_regen_delay (the sim's own shield
// thresholds/timing) stay in unbound/game/shield.hpp -- those are simulation
// data, referenced directly by both render paths, not restated here.

// The capsule border / shell draws in the agent's (or a deployable owner's) resolved effect
// colour. On a SUIT it is invisible except for up to 600ms after the shield last blocked damage,
// faded by render::shieldFlashAlpha (render/shield_flash.hpp) -- a suit has no
// solid-while-holding or blinking-while-regenerating border (the HUD shield bar's own regen pulse,
// drawShieldRegenPulse in hud.cpp, is the only place regeneration still shows). A DEPLOYABLE's
// shield uses the solid-while-holding, blinking-while-regenerating rule (render::shieldDrawBorder,
// suit_render.hpp), so its shell stays permanent and recognisable before the first hit.
/// \brief A DEPLOYABLE's shield overlay over its 2D health bar: semi-transparent, filling the bar
///   frame left-to-right by its shield fraction, drawn after the health fill. Byte values (not
///   SDL_FColor) since the 2D path sets this via SDL_SetRenderDrawColor's Uint8 channels. An
///   agent's overlay uses its own effect colour instead (`k_shield_bar_overlay_alpha`).
inline constexpr SDL_Color k_shield_bar_color{70, 140, 255, 130};
/// \brief Alpha of an agent's shield overlay over its health bar; the RGB is the agent's own
///   effect colour (both backends).
inline constexpr std::uint8_t k_shield_bar_overlay_alpha = k_shield_bar_color.a;
// Still used for the HUD shield bar's own regen pulse (drawShieldRegenPulse, hud.cpp), the
// overcharge indicator's complementary blink (overcharge_visual.hpp) and a DEPLOYABLE's own
// shield-shell blink (suit_render.hpp's shieldDrawBorder) -- not by a suit's own world-space shield
// border/shell, which fades from render::shieldFlashAlpha instead (see above).
inline constexpr std::int64_t k_shield_blink_half_period_ns = 150'000'000;  // 150ms on/off

// --- Structure slice cross-section (2D) -------------------------------
// The 2D view is a vertical cut through the world along the slice line; a
// structure/deployable solid shows where it crosses that plane. Steel-gray,
// semi-transparent so ground/agents read through, with a brighter outline.
inline constexpr SDL_FColor k_structure_slice_fill{0.42f, 0.46f, 0.52f, 0.55f};
inline constexpr SDL_FColor k_structure_slice_outline{0.78f, 0.84f, 0.92f, 0.9f};

// --- Deployable visuals ------------------------------------------------
// Engineering choices: a block in its owner's team colour turning red as it dies; the shield
// shell's inflate/alpha match the agent capsule's own shell look.
/// \brief The flag stand's (pole, T-bar, disc, socket) colour in both backends: a neutral grey,
///   because a stand has no owner; only the flag patch carries the team colour.
inline constexpr SDL_FColor k_flag_stand_color{0.55f, 0.58f, 0.62f, 1.0f};
inline constexpr SDL_FColor k_deployable_empty_color{0.85f, 0.20f, 0.15f, 1.0f};
inline constexpr float k_deployable_shield_shell_alpha = 0.35f;
inline constexpr double k_deployable_shield_shell_inflate_mm = 150.0;

/// \brief A deployable's body colour: `base` (its owner's resolved team colour) at full hit
///   points, linear in RGB to `k_deployable_empty_color` at 0; `hitpoint_fraction` is clamped to
///   [0, 1]; alpha always 1. Pure.
[[nodiscard]] constexpr SDL_FColor deployableColor(SDL_FColor base, double hitpoint_fraction) {
    double const clamped =
        hitpoint_fraction < 0.0 ? 0.0 : (hitpoint_fraction > 1.0 ? 1.0 : hitpoint_fraction);
    auto const lerp = [&](float full, float empty) {
        return static_cast<float>((static_cast<double>(full) * clamped) +
                                  (static_cast<double>(empty) * (1.0 - clamped)));
    };
    return SDL_FColor{lerp(base.r, k_deployable_empty_color.r),
                      lerp(base.g, k_deployable_empty_color.g),
                      lerp(base.b, k_deployable_empty_color.b), 1.0f};
}

// --- Mine visuals -------------------------------- A mine's body reads in its owner's team colour,
// reddening with damage (mineBodyColor below), flashing red once right after it arms, then blinking
// red at 4Hz while an agent sits inside its capture radius (DeployableLive::mine_alert); its core
// carries the payload's colour (mineCoreColor).

inline constexpr SDL_FColor k_mine_alert_color{1.0f, 0.12f, 0.12f, 1.0f};  // red

// The payload core -- the body takes its owner's team colour whatever the payload (the arm flash
// and alert blink read on any mine), but a small inset/cap in the payload's own colour lets a
// player tell an explosive, kinetic or shock mine apart before it goes off.
// `k_mine_core_radius_scale` is shared by both backends' own geometry (2D's inset rectangle, 3D's
// cap quad); `k_mine_core_cap_half_thickness_mm` is 3D-only (the flat quad's own half-height,
// engineering choice: thin enough to read as a marking, not a second disc) -- until night6's own
// hover-mine model replaces this placeholder cap.
inline constexpr double k_mine_core_radius_scale = 0.5;
inline constexpr double k_mine_core_cap_half_thickness_mm = 8.0;

/// \brief A `k_mine` deployable's payload core colour: `opaqueSdlColor(payloadHue(payload))`
///   (`unbound/common/weapon/projectile_palette.hpp`) -- explosive red, kinetic orange or
///   `k_shock_hue` cyan, drawn at `k_mine_core_radius_scale` of the mine's own radius, ON TOP of
///   (never instead of) the `mineBodyColor` body.
[[nodiscard]] constexpr SDL_FColor mineCoreColor(weapon::PayloadType payload) {
    return opaqueSdlColor(payloadHue(payload));
}

/// \brief How long a mine flashes k_mine_alert_color right after arming -- engineering value,
///   "blink red once".
inline constexpr std::int64_t k_mine_arm_flash_ns = 200'000'000;
/// \brief The alert blink's full period (ns): red for its first half, the payload colour for its
/// second
///   -- engineering value, a 4Hz blink ("blinking red repeatedly").
inline constexpr std::int64_t k_mine_alert_blink_period_ns = 250'000'000;

/// \brief Whether a `k_mine` deployable shows `k_mine_alert_color` at `sim_now_ns`: while
///   `d.live.mine_armed` and fewer than `k_mine_arm_flash_ns` have elapsed since
///   `d.live.mine_armed_at` (the post-arm flash), or while `d.live.mine_alert` and the elapsed time
///   since `mine_armed_at` falls in the first half of every `k_mine_alert_blink_period_ns` period
///   (the alert blink); false otherwise, including the whole time a mine is still arming. Pure.
/// \pre `d.spawn.kind == k_mine`.
[[nodiscard]] constexpr bool mineAlertOn(DeployableState const& d, std::int64_t sim_now_ns) {
    if (!d.live.mine_armed) return false;
    std::int64_t const since_armed_ns = sim_now_ns - toNanos(d.live.mine_armed_at);
    if (since_armed_ns < k_mine_arm_flash_ns) return true;
    return d.live.mine_alert &&
           (since_armed_ns % k_mine_alert_blink_period_ns) < (k_mine_alert_blink_period_ns / 2);
}

/// \brief The colour a `k_mine` deployable draws at `sim_now_ns` (the sim tick's own raw
///   nanoseconds, `common/units.hpp`'s `toNanos`, never wall-clock): `k_mine_alert_color` while
///   `d.live.mine_armed` and fewer than `k_mine_arm_flash_ns` have elapsed since
///   `d.live.mine_armed_at` (the post-arm flash), or while `d.live.mine_alert` and the elapsed time
///   since `mine_armed_at` falls in the first half of every `k_mine_alert_blink_period_ns` period
///   (the alert blink); its payload's colour (`mineCoreColor(d.spawn.payload)`) otherwise,
///   including the whole time a mine is still arming (`!mine_armed`).
/// \pre `d.spawn.kind == k_mine`.
[[nodiscard]] constexpr SDL_FColor mineDisplayColor(DeployableState const& d,
                                                    std::int64_t sim_now_ns) {
    return mineAlertOn(d, sim_now_ns) ? k_mine_alert_color : mineCoreColor(d.spawn.payload);
}

/// \brief The body colour of a `k_mine` deployable at `sim_now_ns`: `k_mine_alert_color` while
///   `mineAlertOn(d, sim_now_ns)` (the post-arm flash and the alert blink), else
///   `deployableColor(owner_team, d.live.hitpoints / d.spawn.hitpoints_max)` (fraction 0 for
///   `hitpoints_max <= 0`), so the body is the owner's team colour at full hit points and reddens
///   with damage. The payload colour stays on the mine's core (`mineCoreColor`). Pure.
/// \pre `d.spawn.kind == k_mine`.
[[nodiscard]] constexpr SDL_FColor mineBodyColor(DeployableState const& d, std::int64_t sim_now_ns,
                                                 SDL_FColor owner_team) {
    if (mineAlertOn(d, sim_now_ns)) return k_mine_alert_color;
    double const fraction =
        d.spawn.hitpoints_max > 0
            ? static_cast<double>(d.live.hitpoints) / static_cast<double>(d.spawn.hitpoints_max)
            : 0.0;
    return deployableColor(owner_team, fraction);
}

// --- HUD overlay panel background ------------------------------------------
// Every fixed ImGui overlay panel (status bars, weapon HUD, chat) shares this
// one translucency so the world stays readable behind all of them alike --
// never a second, heavier magic number re-hardcoded at a new panel's call
// site.
inline constexpr float k_hud_panel_bg_alpha = 0.35f;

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

/// \brief One named force's color + label, styled identically in both paths.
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

// --- Chat line colouring ----------------------------------------------------
// The SENDER'S NAME renders in that sender's own roster identity colour --
// never a second colour table here. The LINE TEXT is coloured by chatLineColor
// (below) instead, by scope.
inline constexpr SDL_FColor k_chat_all_color{1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr SDL_FColor k_chat_spectator_color{0.95f, 0.85f, 0.2f, 1.0f};

/// \brief The colour a chat line's text draws in, for a line of `scope` sent by `sender_team` as
///   seen by a viewer on `own_team`; `sender_effect` is the sender team's resolved effect colour
///   (`paletteTeam(palette, sender_team).effect`), nullopt for a sender on no numbered team.
/// \detail Neutral white for all-chat (yellow if the sender was a spectator, tagged "(spec)"),
///   `*sender_effect` for a team line the viewer may read when it is set, yellow for a
///   spectator-to-spectator team line, white for any other team line. DELIBERATE ASYMMETRY: a
///   SPECTATOR (`own_team == k_spectator_team`) is a permitted recipient of EVERY team's chat --
///   `GameServer::chatVisibleTo` lets a spectator viewer through regardless of the line's team --
///   while a PLAYER still only ever receives its own team's line, so a team line whose `sender_team
///   != own_team` and `own_team != k_spectator_team` falls back to `k_chat_all_color` (never
///   delivered live in that case; the fallback is defensive only). Do not simplify this back into a
///   plain `sender_team == own_team` equality check -- that would silently re-hide spectator
///   visibility.
inline constexpr SDL_FColor chatLineColor(ChatScope scope, std::uint8_t sender_team,
                                          std::uint8_t own_team,
                                          std::optional<SDL_FColor> sender_effect) {
    if (scope == ChatScope::k_all) {
        // A spectator's all-chat line is tagged "(spec)" in this same yellow.
        return sender_team == k_spectator_team ? k_chat_spectator_color : k_chat_all_color;
    }
    bool const viewer_may_read_every_team = own_team == k_spectator_team;  // the asymmetry
    if (sender_team != own_team && !viewer_may_read_every_team) {
        return k_chat_all_color;  // never delivered live: a team line never leaves its team
    }
    if (sender_effect.has_value()) return *sender_effect;
    // Sender has no numbered team (team 0, or spectator-to-spectator team chat).
    return sender_team == k_spectator_team ? k_chat_spectator_color : k_chat_all_color;
}

// --- Match banners ----------------------------------------------------------
// The transient centre-screen announcement one MatchEventData shows to ONE
// viewer: the same event reads differently per viewer (the round its team won
// is the round the other team lost, and a promotion concerns nobody but the
// player promoted), so the selection is a pure function of the event plus who
// is watching -- shared by both render paths, never re-decided per backend.

/// \brief Which transient centre-screen banner a resolved `MatchBanner` shows.
enum class MatchBannerKind : std::uint8_t {
    k_none = 0,
    k_round_start,
    k_round_won,
    k_round_lost,
    k_round_draw,
    k_round_over,
    k_match_won,
    k_match_lost,
    k_match_over,
    k_match_draw,
    k_up_next,
    k_eliminated,
    k_opponent_down,
    k_overtime,
    k_map_won,
    k_map_over,
    k_countdown,
};

inline constexpr SDL_FColor k_banner_neutral_color{1.0f, 1.0f, 1.0f, 1.0f};
inline constexpr SDL_FColor k_banner_good_color{0.35f, 0.95f, 0.35f, 1.0f};
inline constexpr SDL_FColor k_banner_bad_color{0.95f, 0.35f, 0.30f, 1.0f};
inline constexpr SDL_FColor k_banner_alert_color{0.95f, 0.85f, 0.2f, 1.0f};
// A banner holds fully opaque this long, then fades out over this long -- the
// chat overlay's ageing rule, at a banner's much shorter reading time.
inline constexpr double k_match_banner_hold_s = 2.5;
inline constexpr double k_match_banner_fade_s = 1.0;
// Centre-screen placement (fraction of viewport height) and text scale, so the
// banner clears the Tab scoreboard (0.12) and the crosshair alike.
inline constexpr float k_match_banner_screen_y = 0.24f;
inline constexpr float k_match_banner_text_scale = 2.0f;

/// \brief One resolved banner. `text` is the fixed label; `shows_round` asks the draw site to
///   append the round number, which only a round-start banner names.
/// \todo ISSUE 26-08-04-03 Duel banner is one line of text with no animation or sound
struct MatchBanner {
    MatchBannerKind kind = MatchBannerKind::k_none;
    SDL_FColor color = k_banner_neutral_color;
    char const* text = "";
    bool shows_round = false;
};

/// \brief Who is watching: the agent id the announcement is measured against and the team the
///   server has it on (0 = none, `k_spectator_team` = spectating).
struct MatchBannerViewer {
    std::uint64_t agent_id = 0;
    std::uint8_t team_id = 0;
};

/// \todo ISSUE 26-12-07-07 matchBannerFor's Doxygen does not say the feed kinds raise no banner
/// \brief The banner `event` shows `viewer`, or a `k_none` banner when that event is not this
///   viewer's business (someone else's promotion or elimination).
/// \detail k_overtime shows "OVERTIME" in `k_banner_alert_color` to every viewer (own team,
///   enemy team, teamless or spectating alike).
///   k_match_end with detail != k_verdict_detail_winner and winner_team 0 (a drawn or leaderless
///   match) shows "MATCH DRAW" in `k_banner_neutral_color` to every viewer. Any other k_match_end
///   shows "MATCH WON" to the viewer whose agent_id equals subject_agent when detail is
///   k_verdict_detail_winner (agent 0 included) or who is on winner_team, "MATCH LOST" to
///   another viewer on a numbered team, and "MATCH OVER" to the rest.
///   k_map_end shows "MAP WON" in `k_banner_good_color` to the viewer whose agent_id equals
///   subject_agent when detail is k_verdict_detail_winner (agent 0 included), and "MAP OVER" in
///   `k_banner_neutral_color` to everyone else.
///   k_countdown shows its value as text to every viewer in `k_banner_neutral_color`: "3", "2",
///   "1" for values 3, 2, 1 and "GO" for 0; any other value is a k_none banner.
[[nodiscard]] inline constexpr MatchBanner matchBannerFor(MatchEventData const& event,
                                                          MatchBannerViewer const& viewer) {
    bool const own_team = isNumberedTeam(viewer.team_id);
    bool const subject_is_viewer = event.subject_agent == viewer.agent_id;
    bool const names_winner = event.detail == k_verdict_detail_winner;
    switch (event.kind) {
        case MatchEventKind::k_round_start:
            return MatchBanner{MatchBannerKind::k_round_start, k_banner_neutral_color, "ROUND",
                               true};
        case MatchEventKind::k_round_end:
            if (event.winner_team == 0) {
                return MatchBanner{MatchBannerKind::k_round_draw, k_banner_alert_color,
                                   "ROUND DRAW"};
            }
            if (subject_is_viewer || (own_team && viewer.team_id == event.winner_team)) {
                return MatchBanner{MatchBannerKind::k_round_won, k_banner_good_color, "ROUND WON"};
            }
            if (own_team) {
                return MatchBanner{MatchBannerKind::k_round_lost, k_banner_bad_color, "ROUND LOST"};
            }
            return MatchBanner{MatchBannerKind::k_round_over, k_banner_neutral_color,
                               "ROUND OVER"};  // ISSUE 26-12-07-09 ROUND OVER banner shows in
                                               // killfeed-HUD captures
        case MatchEventKind::k_match_end:
            if (event.winner_team == 0 && !names_winner) {
                return MatchBanner{MatchBannerKind::k_match_draw, k_banner_neutral_color,
                                   "MATCH DRAW"};
            }
            if ((subject_is_viewer && names_winner) ||
                (own_team && viewer.team_id == event.winner_team)) {
                return MatchBanner{MatchBannerKind::k_match_won, k_banner_good_color, "MATCH WON"};
            }
            if (own_team) {
                return MatchBanner{MatchBannerKind::k_match_lost, k_banner_bad_color, "MATCH LOST"};
            }
            return MatchBanner{MatchBannerKind::k_match_over, k_banner_neutral_color, "MATCH OVER"};
        case MatchEventKind::k_up_next:
            if (!subject_is_viewer) break;
            return MatchBanner{MatchBannerKind::k_up_next, k_banner_alert_color, "YOU ARE UP NEXT"};
        case MatchEventKind::k_elimination:
            if (subject_is_viewer) {
                return MatchBanner{MatchBannerKind::k_eliminated, k_banner_bad_color, "ELIMINATED"};
            }
            if (event.other_agent == viewer.agent_id && event.other_agent != event.subject_agent) {
                return MatchBanner{MatchBannerKind::k_opponent_down, k_banner_good_color,
                                   "OPPONENT DOWN"};
            }
            break;
        case MatchEventKind::k_flag_taken:
        case MatchEventKind::k_flag_returned:
        case MatchEventKind::k_flag_captured:
            // Feed lines (ui/flag_announcement.hpp), not centre banners.
            break;
        case MatchEventKind::k_kill:
        case MatchEventKind::k_player_joined:
        case MatchEventKind::k_player_left:
        case MatchEventKind::k_team_joined:
        case MatchEventKind::k_flag_dropped:
        case MatchEventKind::k_flag_denial:
            // Feed lines (ui/event_log.hpp), not centre banners.
            break;
        case MatchEventKind::k_overtime:
            return MatchBanner{MatchBannerKind::k_overtime, k_banner_alert_color, "OVERTIME"};
        case MatchEventKind::k_map_end:
            if (subject_is_viewer && names_winner) {
                return MatchBanner{MatchBannerKind::k_map_won, k_banner_good_color, "MAP WON"};
            }
            return MatchBanner{MatchBannerKind::k_map_over, k_banner_neutral_color, "MAP OVER"};
        case MatchEventKind::k_countdown:
            switch (event.value) {
                case 3:
                    return MatchBanner{MatchBannerKind::k_countdown, k_banner_neutral_color, "3"};
                case 2:
                    return MatchBanner{MatchBannerKind::k_countdown, k_banner_neutral_color, "2"};
                case 1:
                    return MatchBanner{MatchBannerKind::k_countdown, k_banner_neutral_color, "1"};
                case 0:
                    return MatchBanner{MatchBannerKind::k_countdown, k_banner_neutral_color, "GO"};
                default:
                    break;
            }
            break;
    }
    return MatchBanner{};
}

/// \brief One historical ego or projectile position, used to render a fading trail.
/// \detail `weapon` is only meaningful for a projectile's own trail -- the ego's trail never sets
///   or reads it; the trail's body is `weapon::projectile(weapon)`. Carried per-entry (rather than
///   looked up from the live projectile by id) so a trail keeps its correct color and shape even
///   after its source projectile has despawned -- trails are
///   explicitly allowed to outlive their projectile already. Shared by both render backends (the
///   2D path's own trail draw and the 3D path's projectile streak), so it lives
// here rather than in either backend's own header.
struct TrailEntry {
    std::int64_t timestamp_ns = 0;
    Vec3i position;
    /// The weapon that fired the source projectile (`ProjectileSpawn::weapon`), so
    /// `colorForProjectile(weapon)` colours the trail the same way its live body/explosion are (a
    /// grenade by its payload, a shuriken white-blue).
    weapon::WeaponType weapon = weapon::WeaponType::k_none;
    /// The source projectile's `outOfMapFade` at `timestamp_ns` (1 for the ego and for a round that
    ///   never left the map). A projectile trail's non-beam alpha is multiplied by its newest
    ///   entry's value, so the whole trail fades with its round and is gone once the round expires.
    float out_of_map_fade = 1.0f;
    /// The source projectile's owner and owner team (`ProjectileSpawn::owner`/`owner_team`), so a
    ///   trail that outlives its round keeps the round's `roundColor`; 0 when unknown.
    std::uint64_t owner = 0;
    std::uint8_t owner_team = 0;
};

/// \brief Completes `trail` (head-last, timestamps ascending) with `round`: an empty trail
///   becomes `{round.spawn_tick - k_physics_tick_ns: round.muzzle}, {round.end_tick:
///   round.end_position}`; a trail whose newest entry is older than `round.end_tick` gains
///   `{round.end_tick: round.end_position}`; otherwise (its newest entry at or after
///   `round.end_tick`) it is unchanged. Entries carry `round.spawn.weapon`. Pure.
/// \detail Positions are the rounds' fixed-point millimetres as `Vec3i`. The two entries of an
///   empty trail carry `out_of_map_fade` 1, `owner` `round.owner` and `owner_team`
///   `round.owner_team`; an appended entry carries the trail's newest entry's
///   `out_of_map_fade`, `owner` and `owner_team`, so a round already fading outside the map does
///   not flash back to full and keeps its colour.
///   Every renderer calls this for each `FrameScene::ended_rounds` entry of a non-beam kind (and
///   the 2D backend for beam kinds too), so a round that spawned and ended between two rendered
///   frames is still drawn from its muzzle to where it ended.
inline void mergeEndedRound(std::deque<TrailEntry>& trail, EndedRound const& round) {
    auto const to_vec3i = [](Vec3Point<ExactLength> const& p) {
        return Vec3i{toMillimeters(p.x), toMillimeters(p.y), toMillimeters(p.z)};
    };
    std::int64_t const end_ns = toNanos(round.end_tick);
    if (trail.empty()) {
        trail.push_back(TrailEntry{toNanos(round.spawn_tick) - k_physics_tick_ns,
                                   to_vec3i(round.muzzle), round.weapon, 1.0f, round.owner,
                                   round.owner_team});
        trail.push_back(TrailEntry{end_ns, to_vec3i(round.end_position), round.weapon, 1.0f,
                                   round.owner, round.owner_team});
        return;
    }
    if (trail.back().timestamp_ns >= end_ns) return;
    TrailEntry const newest = trail.back();
    trail.push_back(TrailEntry{end_ns, to_vec3i(round.end_position), round.weapon,
                               newest.out_of_map_fade, newest.owner, newest.owner_team});
}

}  // namespace unbound
