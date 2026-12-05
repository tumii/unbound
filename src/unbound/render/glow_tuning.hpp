/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// Glow tuning: the bloom chain's constants, the emissive peak of each glow level and the level each
// glowing 3D element uses. Plain data, apart from render/glow.hpp's functions, so the call sites
// and the pure helpers name the same values without a cycle.
#include <cstdint>

namespace unbound::render {

/// \brief How strongly a draw glows: none, a faint halo, a bright halo, or a short-lived flash.
enum class GlowLevel : std::uint8_t { k_none, k_faint, k_bright, k_flash };

/// The bright-pass threshold: the most any non-emissive scene pixel reaches under the key light
/// alone (ambient plus diffuse is at most 1, every colour is in [0, 1]). Terrain and structures
/// under a local light (render/local_lights.hpp) may exceed it and bloom; everything else that
/// blooms is emissive.
inline constexpr float k_bloom_threshold = 1.0f;
/// Emissive peak of `GlowLevel::k_faint`: a quarter unit over the threshold, a small halo
/// ("slightly glowing").
/// \todo ISSUE 26-09-29-02 Fix add-glow look issues at high glow levels
inline constexpr float k_glow_peak_faint = 1.25f;
/// Emissive peak of `GlowLevel::k_bright`: one full unit over the threshold ("brightly when
/// active").
inline constexpr float k_glow_peak_bright = 2.0f;
/// Emissive peak of `GlowLevel::k_flash`: two units over the threshold, for short-lived flashes.
inline constexpr float k_glow_peak_flash = 3.0f;
/// Gain of the bloom added back in the composite, before the `glow_percent` strength and the
/// division by the chain length. Engineering starting point, tuned in playtest.
inline constexpr float k_bloom_intensity = 1.0f;
/// The smallest side, in pixels, a bloom level may have: below it a level adds no visible spread.
inline constexpr int k_bloom_min_mip_side_px = 8;
/// The most bloom levels: the last one at 1/64 of the window gives a halo tail of roughly 1/10 of
/// the screen height, the same at 720p and 1080p.
inline constexpr int k_bloom_max_mips = 6;
/// Default of the graphics key `glow_percent`.
inline constexpr int k_glow_percent_default = 100;
/// Maximum of the graphics key `glow_percent`.
inline constexpr int k_glow_percent_max = 200;

/// The emissive peak of a thruster orb's dish while the orb is dark ("slightly glowing when
/// inactive"): well below `k_bloom_threshold`, so an idle dish (its colour dimmed by
/// `k_thruster_dish_idle_scale`, render/entity_visual_tuning.hpp) is a faint self-lit tint with no
/// halo, clearly below a firing dish (`k_glow_thruster_outlet_firing`).
/// \todo ISSUE 26-10-05-07 Thruster orbs, layout search and arm-ready nits
inline constexpr float k_glow_peak_thruster_dish_idle = 0.3f;
/// A thruster outlet while its thruster fires ("brightly when active").
inline constexpr GlowLevel k_glow_thruster_outlet_firing = GlowLevel::k_bright;
/// A thruster flame cone.
inline constexpr GlowLevel k_glow_thruster_flame = GlowLevel::k_bright;
/// A thruster flame cone while the dash flash is active.
inline constexpr GlowLevel k_glow_thruster_dash_flame = GlowLevel::k_flash;
/// Every projectile head draw.
inline constexpr GlowLevel k_glow_projectile_head = GlowLevel::k_bright;
/// A projectile tracer's cones and streak spheres.
inline constexpr GlowLevel k_glow_projectile_tracer = GlowLevel::k_bright;
/// The body of a flying disc/shuriken: faint, so its bulk does not bloom into a ball.
inline constexpr GlowLevel k_glow_disc_body = GlowLevel::k_faint;
/// The plate around a flying disc: bright, so the bloom spreads in the disc's plane.
inline constexpr GlowLevel k_glow_disc_halo = GlowLevel::k_bright;
/// The streak behind a disc: faint, so a round trail does not dominate the flat plate.
inline constexpr GlowLevel k_glow_disc_tracer = GlowLevel::k_faint;
/// A hitscan beam trail.
inline constexpr GlowLevel k_glow_beam_trail = GlowLevel::k_bright;
/// A laser beam's (wrist laser or marker turret) emissive peak: the core draws the owner's player
/// colour normalised to full value, and this small emissive lift on top brightens it while the
/// core keeps its hue (the brightest channel rises slightly past full value; a peak at or above a
/// GlowLevel's would push the 2 px core toward white).
inline constexpr float k_glow_peak_marker_beam = 0.15f;
/// An explosion sphere. Bright, not flash: the sphere engulfs the agent it hits, and a flash
/// level bleaches that agent's silhouette and colour.
inline constexpr GlowLevel k_glow_explosion = GlowLevel::k_bright;
/// The shield flash shell around an agent. Faint: the shell covers the whole body, so a stronger
/// level bleaches the suit inside it.
inline constexpr GlowLevel k_glow_shield_flash = GlowLevel::k_faint;
/// The emissive peak of the buckler dome's rim seen from outside, below `k_bloom_threshold`: the
/// rim reads in the effect hue without clamping to white or blooming into a halo, and the dome
/// covers the whole body without bleaching the suit. Engineering, tuned in playtest.
inline constexpr float k_glow_peak_buckler_rim = 0.45f;
static_assert(k_glow_peak_buckler_rim < k_bloom_threshold, "the buckler rim never blooms");
/// The exponent of the buckler dome's rim falloff (EntityRenderer's `rim_exponent`): steeper than
/// `k_glow_rim_exponent`, so the glow is a thin line at the dome's silhouette. Engineering.
inline constexpr float k_glow_buckler_rim_exponent = 6.0f;
/// \brief The buckler emitter's glow: it blooms, so the lens reads as the shell's light source.
inline constexpr GlowLevel k_glow_buckler_emitter = GlowLevel::k_bright;
/// The exponent of the rim falloff the shield flash shell and the overcharge rim glow with
/// (EntityRenderer::addTranslucentCapsule's `rim_exponent`): their emissive term is weighted by
/// `pow(1 - |cos(view angle)|, k_glow_rim_exponent)`, so the halo sits at the silhouette and the
/// suit inside keeps its colour. Engineering choice.
inline constexpr float k_glow_rim_exponent = 3.0f;
/// The overcharge outline rim around an agent. Faint: the rim hugs the whole silhouette, so a
/// stronger level blooms over the suit and hides its colour.
inline constexpr GlowLevel k_glow_overcharge_rim = GlowLevel::k_faint;
/// The ski dish under a skiing agent ("round glowing 'shild' below feet").
inline constexpr GlowLevel k_glow_ski_dish = GlowLevel::k_faint;
/// \brief The emissive peak of the suit meshes' glowing lips (`k_emissive` tone of the mesh-mode
///   suit and utility-arm draws): below `k_bloom_threshold`, so a lip is a self-lit line with no
///   halo and does not glitter at range.
inline constexpr float k_glow_peak_suit_seam = 0.6f;
static_assert(k_glow_peak_suit_seam < k_bloom_threshold);
/// The stripes along the tube arms glow faintly in the body colour, so the bloom pass picks them
/// up.
inline constexpr GlowLevel k_glow_tube_stripe = GlowLevel::k_faint;
/// The emissive peak of the stripes along a tentacle: a thin line in a dark shade of the player
/// colour. Below the bloom threshold and below the clip, so the line has no halo and two player
/// colours stay apart.
// ISSUE 26-11-02-02 Suit and aux tube stripes still clip beside this.
inline constexpr float k_glow_peak_tentacle_stripe = 0.75f;
static_assert(k_glow_peak_tentacle_stripe < k_bloom_threshold);
/// The emissive peak of a telescope's rings: a band in a dark shade of the player colour, below
/// the bloom threshold and below the clip, so it reads as lit metal in that hue and not as a
/// white line.
inline constexpr float k_glow_peak_telescope_ring = 0.75f;
static_assert(k_glow_peak_telescope_ring < k_bloom_threshold);
/// The suit's optics (the eye orbs). Faint: a small halo in the player's colour around each orb.
/// The orb's core keeps that colour because it is drawn in a dark shade of it (`eyeOrbColor`,
/// entity_visual_tuning.hpp), not because of this level: drawn in the full colour, the lit colour
/// plus any glow clipped every channel to white.
inline constexpr GlowLevel k_glow_suit_optics = GlowLevel::k_faint;
/// The glowing rim of a rubber patch while it is steady; its blinks scale this peak down.
inline constexpr GlowLevel k_glow_rubber_rim = GlowLevel::k_bright;

}  // namespace unbound::render
