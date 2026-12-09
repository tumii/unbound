/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <array>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"
#include "src/unbound/render/glow_tuning.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/mesh_quality.hpp"
#include "unbound/common/units.hpp"
#include "unbound/game/flag.hpp"

// Each faction's flag model: the pole, the T-bar and the faction marks as one rigid mesh in the
// flag's frame, and the skin and glow it is drawn with. The cloth is drawn apart. Pure.
namespace unbound::render3d {

/// \todo ISSUE 26-12-06-28 A flag grabbed at speed hangs metres behind its carrier
/// \brief Side (mm) of the square section of a MERC flag's glowing edge strips.
inline constexpr float k_merc_flag_edge_mm = 6.0f;
/// \brief Radius (mm) of the ball on top of a MERC flag's T.
inline constexpr float k_merc_flag_ball_radius_mm = 90.0f;
/// \brief Latitude rings of the MERC flag's faceted ball.
inline constexpr int k_merc_flag_ball_rings = 8;

/// \brief Radius (mm) of the bend by which each CORE flag arm turns from the pole into the bar.
inline constexpr float k_core_flag_bend_radius_mm = 60.0f;
/// \brief Gap (mm) between a CORE flag's two arms where they leave the pole.
inline constexpr float k_core_flag_split_gap_mm = 4.0f;
/// \brief Half-width (mm) of a CORE flag arm's elliptical section in its bend plane (x at the
///   root, y along the bar): with the split gap it fills the pole's top, |x| from
///   k_core_flag_split_gap_mm / 2 to k_flag_pole_radius_mm.
inline constexpr float k_core_flag_arm_half_width_mm =
    (static_cast<float>(toMillimetersF64(k_flag_pole_radius_mm)) -
     k_core_flag_split_gap_mm / 2.0f) /
    2.0f;
/// \brief Half-depth (mm) of a CORE flag arm's elliptical section along z: deeper than the cloth
///   (k_flag_patch_half_thickness_mm), so the arms stand out of both its faces.
inline constexpr float k_core_flag_arm_half_depth_mm = 28.0f;
static_assert(k_core_flag_arm_half_depth_mm >
              static_cast<float>(toMillimetersF64(k_flag_patch_half_thickness_mm)));
/// \brief Steps along which a CORE flag arm's quarter-circle bend is sampled.
inline constexpr int k_core_flag_bend_steps = 8;
/// \brief Radius (mm) of a CORE flag's glowing stripes.
inline constexpr float k_core_flag_stripe_radius_mm = 4.0f;
/// \brief Glowing stripes along a CORE flag's pole.
inline constexpr int k_core_flag_pole_stripes = 6;
/// \brief Glowing stripes along each CORE flag arm.
inline constexpr int k_core_flag_arm_stripes = 3;

/// \brief Radii (mm) of a DEEP flag bar arm's two telescoping sleeves, inner then outer.
inline constexpr std::array<float, 2> k_deep_flag_sleeve_radius_mm{36.0f, 28.0f};
/// \brief How far (mm) a DEEP flag's glowing rings stand proud of their sleeve.
inline constexpr float k_deep_flag_ring_proud_mm = 4.0f;
/// \brief Length (mm) of a DEEP flag's glowing rings along the bar.
inline constexpr float k_deep_flag_ring_length_mm = 20.0f;
/// \brief Half span (mm) along the bar of a DEEP flag's chevron plates.
inline constexpr float k_deep_flag_chevron_half_span_mm = 130.0f;
/// \brief Height (mm) of a DEEP flag chevron's band, from its top edge to its bottom edge.
inline constexpr float k_deep_flag_chevron_band_mm = 70.0f;
/// \brief Gap (mm) between the pole's surface and a DEEP flag chevron plate's inner face.
inline constexpr float k_deep_flag_chevron_standoff_mm = 20.0f;
/// \brief Thickness (mm) of a DEEP flag's chevron plates.
inline constexpr float k_deep_flag_chevron_thickness_mm = 12.0f;

/// \brief The pole, the T-bar and the faction marks of a flag drawn as `faction`, as one rigid mesh
///   in the flag frame: mm, x along the T-bar, y up the pole from the pole base (y = 0), z along
///   the patch normal; the bar's centre line is y = k_flag_pole_height_mm, z = 0, |x| <=
///   k_flag_tbar_width_mm / 2. The cloth is not part of it. Every vertex lies within |x| <=
///   k_flag_tbar_width_mm / 2 + 10, -10 <= y <= k_flag_pole_height_mm + 100, |z| <= 100. The pole
///   reaches its base (some vertex with y <= 1 within k_flag_pole_radius_mm + 10 of the y axis) and
///   the bar both tips (some vertex with x >= W/2 - 1 and some with x <= -(W/2 - 1), each within
///   2 k_flag_pole_radius_mm of the bar's centre line). Every faction has emissive
///   (`MeshTone::k_emissive`) vertices. The smooth lofts of the CORE and DEEP flags (the CORE
///   pole, arms and stripe rods, the DEEP rod, sleeves and rings) have `loftSegments(rings,
///   quality)` points per ring, `rings` the loft's own, so a circular tube of radius `r` has
///   `segmentsAround(r, quality)`; the MERC flag is the same mesh at every `quality`. Closure, for
///   every faction and `quality`: the mesh is a concatenation (`appendMesh`) of pieces (lofts,
///   faceted lofts and faceted prisms), each closed on its own and wound counter-clockwise seen
///   from outside, which interpenetrate and touch; it is not one manifold surface and not closed
///   by index across pieces. With vertices welded by position, every directed edge occurs as
///   often as its reverse, and the enclosed signed volume is positive.
/// \detail By faction (H = k_flag_pole_height_mm, W = k_flag_tbar_width_mm):
///   - `k_merc`: hard-edged throughout (every triangle's three vertices carry that triangle's flat
///     normal). Tones `k_primary` and `k_emissive` only, no mail bit. The pole and bar are
///     hexagonal prisms of circumradius k_flag_pole_radius_mm; every vertex of an emissive
///     triangle that crosses y = H/2 lies within k_merc_flag_edge_mm of one of the six edge lines
///     (parallel to +y) at angles 30° + k·60° around +y (from +x toward +z), and each of the six
///     has such a triangle. A ball of radius k_merc_flag_ball_radius_mm is centred on
///     (0, H, 0): some vertex lies at y >= H + 0.9 k_merc_flag_ball_radius_mm.
///   - `k_core`: every non-emissive vertex has tone `mailTone(k_primary, MeshAxis::k_pos_y)` and a
///     baked skin ring (`bakeSkinRing`: the pole about +y, each arm about +x). The pole ends at
///     y = H - k_core_flag_bend_radius_mm; two arms of elliptical section (half-width
///     k_core_flag_arm_half_width_mm in the bend plane, half-depth k_core_flag_arm_half_depth_mm
///     along z) leave its top side by side, inside |x| <= k_flag_pole_radius_mm, and bend out into
///     the bar, with a gap between them: no vertex with |x| < k_core_flag_split_gap_mm / 2 lies
///     above y = H - k_core_flag_bend_radius_mm + 1. Each arm starts in a straight root sunk into
///     the pole's top: on each side some non-emissive vertex with |x| >= k_core_flag_split_gap_mm /
///     2 has H - 2 k_core_flag_bend_radius_mm <= y < H - k_core_flag_bend_radius_mm - 1, and every
///     non-emissive vertex below y = H - k_core_flag_bend_radius_mm lies within |x| <=
///     k_flag_pole_radius_mm. Along the bar (|x| >= W/4) the arms reach
///     |z| = k_core_flag_arm_half_depth_mm, beyond the cloth's faces. The vertices of the emissive
///     triangles that cross y = H/2 fall into exactly 6 angular groups around +y centred on
///     30° + k·60° (each within 10°). On each arm, the vertices of the emissive triangles that
///     cross |x| = W/4 fall into exactly 3 groups around the bar's centre line (y = H, z = 0)
///     centred on 90°, 210° and 330° from +z toward +y, each within 13°: the stripes sit on the
///     elliptical surface at those polar angles.
///   - `k_deep`: tones `k_primary` and `k_emissive` only, no mail bit. The pole is a round rod of
///     radius k_flag_pole_radius_mm to y = H. Emissive rings sit on each bar arm: one centred
///     on |x| = W/4, its vertices within |x| in [W/4 - k_deep_flag_ring_length_mm / 2, W/4 +
///     k_deep_flag_ring_length_mm / 2], and one at the tip, within |x| in [W/2 -
///     k_deep_flag_ring_length_mm, W/2]. A standoff block between the pole and each plate overlaps
///     the plate's polygon seen along z: some vertex of the block lies strictly inside the plate's
///     outer face projected along z. A chevron plate covers the joint in front and behind:
///     vertices exist with z >= k_flag_pole_radius_mm + k_deep_flag_chevron_standoff_mm and with z
///     <= -(that), all of them within |x| <= k_deep_flag_chevron_half_span_mm and H - 150 <= y <= H
///     + 70; every emissive vertex with |z| > k_flag_pole_radius_mm +
///     k_deep_flag_chevron_standoff_mm / 2 has a normal whose z points toward the pole
///     (sign(normal.z) == -sign(z)): the plates glow inward.
///   Deterministic: the same faction gives the same mesh. Pure.
/// \pre `faction` is one of the three enumerators; `quality` a declared enumerator.
[[nodiscard]] EntityMeshData buildFlagMesh(
    render::Faction faction, render::MeshQuality quality = render::MeshQuality::k_high);

/// \brief The skin pattern a flag of `faction` is drawn with: `SkinPattern::k_rough_skin` for
///   `k_core`, `SkinPattern::k_none` for `k_merc` and `k_deep`. Pure.
/// \pre `faction` is one of the three enumerators.
[[nodiscard]] constexpr SkinPattern flagSkinPattern(render::Faction faction) {
    switch (faction) {
        case render::Faction::k_merc:
        case render::Faction::k_deep:
            return SkinPattern::k_none;
        case render::Faction::k_core:
            return SkinPattern::k_rough_skin;
    }
    return SkinPattern::k_none;
}

/// \brief The emissive glow a flag of `faction` is drawn with, its suit counterpart's:
///   `k_glow_peak_suit_seam` for `k_merc` (the hex seams), `k_glow_peak_tentacle_stripe` for
///   `k_core` (the tentacle stripes), `k_glow_peak_telescope_ring` for `k_deep` (the antenna
///   rings). Pure.
/// \pre `faction` is one of the three enumerators.
/// \todo ISSUE 26-12-06-20 Flag marks clip to a 255 channel and drift in hue
[[nodiscard]] constexpr float flagMarkGlow(render::Faction faction) {
    switch (faction) {
        case render::Faction::k_merc:
            return render::k_glow_peak_suit_seam;
        case render::Faction::k_core:
            return render::k_glow_peak_tentacle_stripe;
        case render::Faction::k_deep:
            return render::k_glow_peak_telescope_ring;
    }
    return 0.0f;
}

/// \brief The share of the team effect colour a flag's patch is drawn in (`flagPatchColor`):
///   dark, so the lit colour stays small under the patch's emissive term. Engineering.
inline constexpr float k_flag_patch_shade = 0.25f;

/// \brief The emissive peak a flag's patch is drawn with: below the bloom threshold, so the
///   patch is self-lit in its hue and draws no halo. Engineering.
inline constexpr float k_glow_peak_flag_patch = 0.75f;
static_assert(k_flag_patch_shade + k_glow_peak_flag_patch <= render::k_bloom_threshold,
              "a flag patch neither clips nor blooms");

/// \brief The colour a flag's patch is drawn in: `effect` with RGB scaled by
///   `k_flag_patch_shade`, alpha kept. Pure. A black `effect` stays black (and then glows not
///   at all).
/// \detail The entity shader adds `color.rgb / max(color.rgb) * glow` to the lit colour. Drawn
///   in this shade with glow `k_glow_peak_flag_patch`, under flat lighting each channel is
///   `effect_i / max(effect) * (k_flag_patch_shade * max(effect) * L + k_glow_peak_flag_patch)`
///   with L in [0.65, 1]. That is at most 1 by the static_assert, so the output has the exact
///   ratio between channels of `effect`, clips no channel and never blooms.
[[nodiscard]] constexpr SDL_FColor flagPatchColor(SDL_FColor effect) {
    return SDL_FColor{effect.r * k_flag_patch_shade, effect.g * k_flag_patch_shade,
                      effect.b * k_flag_patch_shade, effect.a};
}

}  // namespace unbound::render3d
