/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

// The one per-draw data layout of the ENTITY shaders (shaders/entity.vert / entity.frag): the two
// halves of the draw record (render/entity_instances.hpp EntityInstance) every draw pass built on
// them writes -- today entity_renderer.cpp (EntityRenderer::prepare) and spawn_zone_renderer.cpp
// (SpawnZoneRenderer::prepare). Having one copy keeps the passes from diverging (a stale 128-byte
// vertex part would shift the record and read `radius_range` as zero, collapsing every zone vertex
// onto x=y=0). Header-only, no deps: a leaf both render3d draw passes can depend on without
// pulling in either one's own translation unit. The fragment part carries a four-tone palette plus
// per-tone emissive weights, the per-draw lighting, the view direction and a model-space
// half-space clip. Both passes write it through this one struct.

#include <array>

namespace unbound::render3d {

/// \brief Mirrors the vertex part of the entity shaders' `EntityInstance` record byte-for-byte
///   (std430): two mat4s (`mvp`, `normal_matrix`) plus one vec4 (`radius_range`), no
///   vec3-straddling scalars so no implicit padding.
struct EntityVertUniforms {
    float mvp[16];
    float normal_matrix[16];
    float radius_range[4];
};
static_assert(sizeof(EntityVertUniforms) == 144);

/// \brief How an entity draw is lit: the ambient for a face turned straight to the ground
///   (`ambient_ground`) and for one turned straight to the sky (`ambient_sky`), the weight of the
///   key light's Lambert term (`diffuse`), the highlight's exponent (`shininess`) and its strength
///   per tone (`tone_specular`, indexed by `MeshTone`), the gain on the lit colour (`exposure`)
///   and the lit value the soft cap maps to 1 (`white`; 0 or less: no soft cap). `entityLitColor`
///   (render/entity_lighting.hpp) is the formula. `scene_lit` says whether the frame's scene light
///   (render/scene_light.hpp) colours the draw: its key colour multiplies the Lambert term and
///   the highlight, its ambient colour the ambient term. False: the draw takes only the scene
///   light's direction.
/// \pre `exposure > 0`.
struct EntityLighting {
    float ambient_ground;
    float ambient_sky;
    float diffuse;
    float shininess;
    float tone_specular[4];
    float exposure = 1.0f;
    float white = 0.0f;
    bool scene_lit = false;
};

/// \brief The flat lighting, not scene-lit: equal ground and sky ambient, no highlight, no
///   exposure gain, no soft cap. With it the shader's output equals `colour * (0.65 + 0.35 *
///   lambert) + emissive` for every colour within [0, 1].
inline constexpr EntityLighting k_flat_entity_lighting{0.65f, 0.65f, 0.35f, 1.0f, {0, 0, 0, 0}};

/// \brief The unlit lighting, not scene-lit: full ambient from every side, no diffuse, no
///   highlight, no exposure gain, no soft cap. With it the shader's output equals `colour +
///   emissive` for every colour within [0, 1], whatever the face.
inline constexpr EntityLighting k_unlit_entity_lighting{1.0f, 1.0f, 0.0f, 1.0f, {0, 0, 0, 0}};

/// \brief The lighting of suit-owned draws in the mesh suit model, scene-lit.
/// \detail Relations, under the neutral scene light: `ambient_ground < ambient_sky <
///   k_flat_entity_lighting.ambient_sky`; `ambient_sky + diffuse <= 1`; the primary and secondary
///   highlights are positive and at most 0.5; the undersuit and emissive highlights are zero;
///   `exposure > 1`; `white > 0` and `exposure * (ambient_sky + diffuse) <= white`, so without a
///   highlight no channel of a colour within [0, 1] exceeds 1 on any face. A colour whose peak
///   channel lies between 1/4 and 1/3 (the `TeamColors::team` of CORE and DEEP) draws, on a
///   vertical face (`normal.z == 0`) with `lambert` 0.65 (the default light direction
///   (`render::k_default_light_direction`) gives 0.649 on a vertical face turned to its heading)
///   and without a highlight, at between 1.0 and 1.2 times itself.
/// \todo ISSUE 26-11-14-15 Suit-lit colour leftovers after the exposure gain
inline constexpr EntityLighting k_suit_lighting{0.30f, 0.55f, 0.45f, 24.0f, {0.35f, 0.30f, 0, 0},
                                                2.0f,  2.0f,  true};

/// \brief The flat lighting of a body standing in the scene: the numbers of
///   `k_flat_entity_lighting` with `scene_lit` true. Under the neutral scene light it draws
///   exactly as `k_flat_entity_lighting`.
inline constexpr EntityLighting k_lit_entity_lighting{0.65f,        0.65f, 0.35f, 1.0f,
                                                      {0, 0, 0, 0}, 1.0f,  0.0f,  true};

/// \brief Mirrors `shaders/entity.frag`'s `EntityFragBlock` byte-for-byte (std430: a
///   `vec4[4]` and seven `vec4`): `palette` (four rgba colours, straight alpha, indexed by the
///   vertex tone's palette index, `paletteToneOf(EntityVertex::tone)`), `glow` (x: emissive peak
///   before alpha, the value `glowForAlpha` returns; yzw: the rim falloff, the unit
///   camera-to-object direction times the rim exponent, or zero for a uniform emissive),
///   `tone_glow` (the emissive weight of each tone), `light` (`EntityLighting`'s ambient_ground,
///   ambient_sky, diffuse, shininess), `tone_specular` (`EntityLighting::tone_specular`) and `view`
///   (xyz: the unit direction from the draw's centre to the camera, zero when unknown; w:
///   `skinPatternSwitch` of the draw's `SkinPattern`, the pattern on mail-toned vertices
///   (`mailTone`), or for `k_milk_shell` and `k_glass_orb` the shading of every fragment of the
///   draw), `clip`, and `exposure` (x: `EntityLighting::exposure`, y: `EntityLighting::white`, z: 1
///   when `EntityLighting::scene_lit`, else 0, w: 0).
/// \detail The fragment colour is `entityLitColor(lighting, palette[tone].rgb, tone, n,
///   light_dir, view.xyz) + hue(palette[tone]) * glow.x * tone_glow[tone] * rim_weight`
///   (render/entity_lighting.hpp; `hue(c)` is `c.rgb / max(c.r, c.g, c.b)`, zero for a black
///   colour), alpha `palette[tone].a`. With four equal palette entries, `tone_glow == (1, 1, 1,
///   1)` and `k_flat_entity_lighting` the output equals the one-colour shader's for every colour
///   within [0, 1]; with `glow[0] == 0` it equals the unlit-plus-key-light colour.
///   A fragment of a draw whose `view.w` is `skinPatternSwitch(SkinPattern::k_milk_shell)` ignores
///   the lights: with `P` its palette entry barely paled toward white, `f = |dot(n, view)|`, `ρ`
///   the vertex's `skin_t_mm`, its colour is `P` times a body brightness rising with `glow.x`,
///   capped at 1 and shaded down as `f` falls, plus one broad faint white sheen, so before blending
///   a white core peaks about 1 and blended stays below clipping; its alpha is the palette's, times
///   a fade to a faint floor, never 0, as `ρ` nears 1 and a fade toward the silhouette as `f` nears
///   0. `glow.x` is 0 only with glow off (`glow_percent` 0) and otherwise the draw's peak whatever
///   the percent, the rest being bloom; at 0 the body stays at its base brightness: the shell
///   glows of itself. A fragment of a draw whose `view.w` is
///   `skinPatternSwitch(SkinPattern::k_glass_orb)`: with `h` its palette entry scaled to peak 1
///   (zero for black), `f` as above, a dark gloss base, the key light's shading across the sphere,
///   the inner glow `h`, weaker on an unsaturated `h`, weighted toward `f = 1` (rising with
///   `glow.x`, saturating at `glow.x` 1, so its peak channel stays well under 1 and the hue holds
///   with glow on or off), a pale edge reflection as `f` nears 0 and one small white highlight,
///   the only term that may reach 1. Alpha the palette's. A mail fragment of a draw whose `view.w`
///   is `skinPatternSwitch(SkinPattern::k_plate_mail)` takes `palette[k_primary].rgb *
///   k_mail_primary_shade * shade`, its normal leaned by `k_mail_tilt * tilt` along the mail axis,
///   the `k_primary` highlight times `cap` (so an end cap, where the pattern has faded, is matte)
///   and no emissive term, with `{shade, tilt} = mailPatternAt(arc, t,
///   footprint)` (render/mail_pattern.hpp; arc and t as the lattices' below with `H =
///   k_mail_scale_width_mm`, the footprint the larger of the ring's derivative in plates per pixel
///   and `fwidth(t / P)`) times the end-cap fade: `{mix(1, shade, cap), cap tilt}`, `cap` as the
///   rough skin's below. With `SkinPattern::k_hex_lattice`, and `{shade, tilt, tilt_around, seam} =
///   hexLatticeAt(arc, t, footprint_arc, footprint_t)`, it takes colour
///   `mix(palette[k_undersuit].rgb * shade, palette[k_secondary].rgb, seam)` and alpha
///   `palette[k_undersuit].a`, its normal leaned by `tilt` along the mail axis and by `tilt_around`
///   toward increasing arc (model `cross(axis, normal)` through the normal matrix, normalised; no
///   lean when shorter than 1e-3), the `k_primary` highlight times `1 - seam`, and the emissive
///   term `hue(palette[k_secondary]) * glow.x * k_hex_seam_glow_share * seam`, independent of
///   `tone_glow`. With `SkinPattern::k_rough_skin`, and the sample of `roughSkinAt`, it takes
///   colour `palette[k_undersuit].rgb * shade`, alpha and lean as the hex lattice's, the
///   `k_primary` highlight times `k_skin_specular_gain * cap` and no emissive term, on every rough
///   skin fragment of every part, so a surface turned toward the axis loses its gloss with its
///   pattern. With `cap = 1 - smoothstep(k_skin_cap_fade_start, k_skin_cap_fade_end, |dot(n,
///   axis)|)` the sample `{shade,
///   tilt, tilt_around, seam}` first becomes `{mix(1, shade, cap), cap tilt, cap tilt_around,
///   seam}`. Their
///   arc is `n H phi / (2 pi)` and their t `skin_t_mm n H / girth`, `n = skinRingCells(girth, H)`;
///   the arc's footprint comes from the ring's derivative, the t's from `fwidth(t / H)`.
///   With `view.w` 0 a mail fragment draws as its palette tone. A fragment of a draw whose
///   `view.w` is `skinPatternSwitch(SkinPattern::k_tube_stripe)` and whose palette index is
///   `MeshTone::k_emissive` takes, with `w = tubeStripeEdgeWeight(tubeStripeFaceOnPx(n, p, c, dx,
///   dy)) * tubeStripeFacingWeight(tubeStripeFacing(n, p, c))` (render/tube_skin.hpp; `n` the
///   interpolated tube normal, of length 1 / radius; `p` the model position; `c` the camera in
///   that frame, `v_camera` from the vertex stage; `dx`, `dy` the screen-space derivatives of `p`;
///   `view.xyz` plays no part), the colour
///   `mix(palette[k_primary], palette[k_emissive], w)`, the highlight strength
///   `mix(tone_specular[k_primary], tone_specular[k_emissive], w)` and the emissive term
///   `mix(E(k_primary), E(k_emissive), w)`, `E(t)` the emissive term a tone-`t` fragment at that
///   point would have (in `hue(palette[t])`), so at `w` 0 it shades exactly as a
///   `k_primary` fragment; every other
///   fragment of that draw is unchanged. A fragment whose vertex tone has `k_tone_self_glow_bit`
///   (render/entity_vertex.hpp) adds `hue(palette[tone]) * glow.x * k_tone_self_glow_weight *
///   rim_weight` to its emissive term, whatever `tone_glow[tone]`; a mail fragment drawn as a skin
///   pattern adds nothing.
struct EntityFragUniforms {
    float palette[16];
    float glow[4];
    float tone_glow[4];
    float light[4];
    float tone_specular[4];
    float view[4];
    float clip[4];      ///< xyz: model-space half-space normal; w > 0.5: discard where dot < 0
    float exposure[4];  ///< x: exposure, y: white (0 or less: no soft cap); z: scene_lit; w: 0
};
static_assert(sizeof(EntityFragUniforms) == 176);

/// \brief Whether entity.frag keeps a fragment at model-space `model_position_mm` under `clip`
///   (the written definition of the shader's half-space branch): true when `clip[3] <= 0.5`;
///   otherwise true iff `dot(model_position_mm, (clip[0], clip[1], clip[2])) >= 0`. The
///   boundary plane is kept. Pure, constexpr.
/// \todo ISSUE 26-11-19-03 Buckler half-capsule draw path has no caller
[[nodiscard]] constexpr bool halfSpaceKeeps(std::array<float, 3> const& model_position_mm,
                                            float const clip[4]) {
    if (!(clip[3] > 0.5f)) return true;
    float const side = model_position_mm[0] * clip[0] + model_position_mm[1] * clip[1] +
                       model_position_mm[2] * clip[2];
    return !(side < 0.0f);
}

/// \brief Writes `lighting` into `uniforms`' `light` (ambient_ground, ambient_sky, diffuse,
///   shininess), `tone_specular` and `exposure` (x: exposure, y: white, z: 1 when `scene_lit`, else
///   0, w: 0); every other field is left as it is. Usable in constant expressions.
constexpr void setFragLighting(EntityFragUniforms& uniforms, EntityLighting const& lighting) {
    uniforms.light[0] = lighting.ambient_ground;
    uniforms.light[1] = lighting.ambient_sky;
    uniforms.light[2] = lighting.diffuse;
    uniforms.light[3] = lighting.shininess;
    for (int tone = 0; tone < 4; ++tone) {
        uniforms.tone_specular[tone] = lighting.tone_specular[tone];
    }
    uniforms.exposure[0] = lighting.exposure;
    uniforms.exposure[1] = lighting.white;
    uniforms.exposure[2] = lighting.scene_lit ? 1.0f : 0.0f;
    uniforms.exposure[3] = 0.0f;
}

/// \brief The fragment uniforms of a one-colour, flat-lit draw: `palette` four copies of `color`
///   (rgba), `glow` a copy of `glow`, `tone_glow` all 1, `light` and `tone_specular` those of
///   `k_flat_entity_lighting`, `exposure` that of `k_flat_entity_lighting`, `view` and `clip` zero.
///   Usable in constant expressions.
[[nodiscard]] constexpr EntityFragUniforms uniformColorFragUniforms(float const color[4],
                                                                    float const glow[4]) {
    EntityFragUniforms uniforms{};
    for (int tone = 0; tone < 4; ++tone) {
        for (int channel = 0; channel < 4; ++channel) {
            uniforms.palette[tone * 4 + channel] = color[channel];
        }
        uniforms.glow[tone] = glow[tone];
        uniforms.tone_glow[tone] = 1.0f;
    }
    setFragLighting(uniforms, k_flat_entity_lighting);
    return uniforms;
}

/// \brief The no-op `radius_range` every entity-shader draw carries except the chaingun tracer's
///   truncated-cone segments (`EntityRenderer::addTranslucentOrientedCone`'s 6-argument overload,
///   see `entity_renderer.hpp`): start and end ring both scale `in_position.xy` by 1, `z`/`w`
///   unused.
inline constexpr float k_entity_unit_radius_range[4] = {1.0f, 1.0f, 0.0f, 0.0f};

}  // namespace unbound::render3d
