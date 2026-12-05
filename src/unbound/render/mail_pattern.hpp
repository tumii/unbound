/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <cstdint>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"

// The skin patterns the entity shader draws on mail-toned vertices (`mailTone`), stated on the CPU
// so they can be tested. shaders/entity.frag declares the same constants and steps.
namespace unbound::render3d {

/// \brief The skin pattern one rigid-mesh draw puts on its mail-toned vertices (`mailTone`). The
///   value is the entity shader's `view.w` (`skinPatternSwitch`). `k_none`: mail-toned vertices
///   draw as their palette tone. `k_plate_mail`: `mailPatternAt`. `k_hex_lattice`: `hexLatticeAt`.
///   `k_rough_skin`: `roughSkinAt`. `k_milk_shell`: the draw is a dome shell, every vertex a
///   luminous pale body of its palette entry with a soft edge (`EntityFragUniforms`).
///   `k_glass_orb`: the draw is a `k_twin_domes` eye, a dark glossy sphere with the hue of its
///   palette entry as an inner glow (`EntityFragUniforms`). `k_view_ramp`: the draw is the
///   camera-centred buckler view dome, every fragment unlit in `palette[0]`'s rgb at an alpha that
///   is the continuous piecewise-linear function of its polar angle from the pole through the
///   anchors `(0, 0)`, `(15, palette[0].a)`, `(30, palette[1].a)`, `(45, palette[2].a)`, `(60,
///   palette[3].a)` (degrees, alpha), held beyond 60 (`EntityFragUniforms`). `k_tube_stripe`: the
///   draw is a striped tube skin (`EntityRenderer::addSkinnedTube`); a fragment of tone
///   `MeshTone::k_emissive` fades to `palette[MeshTone::k_primary]` and loses its emissive term
///   where the tube turns away from the camera or the stripe would project narrower than about a
///   pixel face-on (`tubeStripeFacing`, `tubeStripeFaceOnPx`, render/tube_skin.hpp).
enum class SkinPattern : std::uint8_t {
    k_none = 0,
    k_plate_mail = 1,
    k_hex_lattice = 2,
    k_rough_skin = 3,
    k_milk_shell = 4,
    k_glass_orb = 5,
    k_view_ramp = 6,
    k_tube_stripe = 7
};

/// \brief The value `shaders/entity.frag` reads from `EntityFragUniforms::view[3]` for `pattern`:
///   the enumerator's integer value as a float (`k_none` 0, `k_plate_mail` 1, `k_hex_lattice` 2,
///   `k_rough_skin` 3, `k_milk_shell` 4, `k_glass_orb` 5, `k_view_ramp` 6, `k_tube_stripe` 7).
///   Pure.
[[nodiscard]] constexpr float skinPatternSwitch(SkinPattern pattern) {
    return static_cast<float>(pattern);
}

/// \brief The draw pattern of a faction's undersuit skin `skin`: the `SkinPattern` of the same
///   name. Never `k_none`. Pure.
/// \pre `skin` is a declared enumerator.
[[nodiscard]] constexpr SkinPattern drawPatternOf(render::SkinStyle skin) {
    switch (skin) {
        case render::SkinStyle::k_plate_mail:
            return SkinPattern::k_plate_mail;
        case render::SkinStyle::k_hex_lattice:
            return SkinPattern::k_hex_lattice;
        case render::SkinStyle::k_rough_skin:
            return SkinPattern::k_rough_skin;
    }
    return SkinPattern::k_plate_mail;
}

/// \brief Whether a suit whose layout has `layout_scale_mail` wears `skin` at all:
///   `layout_scale_mail` for `k_plate_mail`; true for `k_hex_lattice` and `k_rough_skin`. Pure.
/// \pre `skin` is a declared enumerator.
[[nodiscard]] constexpr bool skinOnSuit(render::SkinStyle skin, bool layout_scale_mail) {
    switch (skin) {
        case render::SkinStyle::k_plate_mail:
            return layout_scale_mail;
        case render::SkinStyle::k_hex_lattice:
        case render::SkinStyle::k_rough_skin:
            return true;
    }
    return layout_scale_mail;
}

/// \brief One sample of a skin pattern: `shade` multiplies the pattern's base colour, `tilt`
///   weights the normal's lean along the rows' axis, `tilt_around` its lean around the part
///   (positive toward increasing arc), `seam` the share of the seam colour (and its glow). The
///   plate mail's `tilt` is `-1` against the axis and `1` along it, and it leaves `tilt_around`
///   and `seam` 0.
struct MailSample {
    float shade = 1.0f;
    float tilt = 0.0f;
    float tilt_around = 0.0f;
    float seam = 0.0f;
};

/// \brief The width `W` of one plate around the part (mm of arc).
inline constexpr float k_mail_scale_width_mm = 50.0f;
/// \brief The pitch `P` of the plate rows along the mail axis (mm).
inline constexpr float k_mail_row_pitch_mm = 48.0f;
/// \brief How far (rows) a plate's lower edge rises from its centre line to its sides.
// ISSUE 26-11-01-06 The edge jumps at the row line, and DEEP mail reads weakly.
inline constexpr float k_mail_round_depth = 0.5f;
/// \brief The width of the dark seams under a plate's lip and at its sides (mm).
inline constexpr float k_mail_seam_mm = 3.0f;
/// \brief The shade at the seam just past a lower edge (the shadow under the lip).
inline constexpr float k_mail_seam_shade = 0.35f;
/// \brief The shade at a plate's side seam.
inline constexpr float k_mail_side_seam_shade = 0.7f;
/// \brief How far the normal leans along the mail axis at `|tilt| == 1`.
inline constexpr float k_mail_tilt = 0.35f;
/// \brief The mail colour's factor on the primary palette colour: below 1, above
///   `k_undersuit_tone_scale` (render/entity_visual_tuning.hpp), so scale mail draws between the
///   plates and the undersuit.
inline constexpr float k_mail_primary_shade = 0.85f;
/// \brief The footprint (cells per pixel) up to which the full pattern draws.
inline constexpr float k_mail_fade_start = 0.125f;
/// \brief The footprint (cells per pixel) from which the pattern draws flat (`{1, 0}`).
inline constexpr float k_mail_fade_end = 0.25f;

/// \brief The across-flats width `H` of one hex-lattice cell (mm).
inline constexpr float k_hex_cell_mm = 48.0f;
/// \brief Half the width of the lattice's seam line (mm).
inline constexpr float k_hex_half_line_mm = 1.5f;
/// \brief How far in from a cell's border its rim bevels (mm).
inline constexpr float k_hex_bevel_mm = 6.0f;
/// \brief The shade at a cell's border.
inline constexpr float k_hex_bevel_shade = 0.8f;
/// \brief The lean of the normal at a cell's border.
inline constexpr float k_hex_tilt = 0.3f;
/// \brief The seam's emissive share of the draw's glow peak.
inline constexpr float k_hex_seam_glow_share = 0.6f;
/// \brief The seam share of a far lattice, low enough that the undersuit holds its own colour.
inline constexpr float k_hex_far_seam_share = 0.05f;
/// \brief The share of a sub-pixel line's true coverage the seam keeps: the far share over the
///   cell's area within half a line of its border (to first order).
inline constexpr float k_hex_thin_seam_keep =
    k_hex_far_seam_share / (2.0f * k_hex_half_line_mm / (k_hex_cell_mm / 2.0f));
/// \brief The footprint (cells per pixel) up to which the full lattice draws: where a pixel
///   reaches half the line's width.
inline constexpr float k_hex_fade_start = k_hex_half_line_mm / k_hex_cell_mm;
/// \brief The footprint (cells per pixel) from which the lattice draws flat.
inline constexpr float k_hex_fade_end = 0.25f;
/// \brief The across-flats width `H` of one pebble of the rough skin (mm).
inline constexpr float k_skin_cell_mm = 10.0f;
/// \brief The lowest height share of a pebble.
inline constexpr float k_skin_bump_min = 0.4f;
/// \brief The lean of the normal at the rim of a pebble of height share 1.
// ISSUE 26-11-01-07 CORE reads as regular chainmail at 1.5 m.
inline constexpr float k_skin_tilt = 0.45f;
/// \brief How far in from a pebble's border the crevice shade reaches (mm).
inline constexpr float k_skin_crevice_mm = 1.5f;
/// \brief The share the crevice takes off the shade at a pebble's border.
inline constexpr float k_skin_crevice_shade = 0.35f;
/// \brief The footprint (cells per pixel) up to which the full rough skin draws.
inline constexpr float k_skin_fade_start = 0.25f;
/// \brief The footprint (cells per pixel) from which the rough skin draws flat.
inline constexpr float k_skin_fade_end = 0.5f;

// ISSUE 26-12-05-03 CORE yoke's rear-outer shelf under the shoulder draws plain
/// \brief The rough skin's and the plate mail's fade where the surface turns to face along the
///   mail axis, in `|dot(normal, axis)|`: full below this. Mirrored by the shader only
///   (entity.frag).
inline constexpr float k_skin_cap_fade_start = 0.5f;

/// \brief The same fade: gone above this.
inline constexpr float k_skin_cap_fade_end = 0.85f;
/// \brief The rough skin's factor on the primary tone's highlight strength.
inline constexpr float k_skin_specular_gain = 1.6f;

/// \brief How many cells of across-flats `cell` go once around a part of girth `girth_mm`: the
///   nearest whole number, at least 1. A whole number closes the lattice around the part.
/// \pre `cell > 0`, `girth_mm >= 0`.
[[nodiscard]] float skinRingCells(float girth_mm, float cell);

/// \brief The hash of pebble cell `(col, row)`: `h = col * 0x8da6b343 + row * 0xd8163841; h ^= h
///   >> 15; h *= 0x2c1b3c6d; h ^= h >> 12; h *= 0x297a2d39; h ^= h >> 15` on wrapping
///   `std::uint32_t` (a negative input converts by two's complement), the same bits the shader
///   computes. Pure.
[[nodiscard]] constexpr std::uint32_t skinCellHash(std::int32_t col, std::int32_t row) {
    std::uint32_t h = static_cast<std::uint32_t>(col) * 0x8da6b343u +
                      static_cast<std::uint32_t>(row) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

/// \brief `hash`'s top 24 bits as a share in `[0, 1]`: `(hash >> 8) / 16777215`. Pure.
[[nodiscard]] constexpr float skinHashUnit(std::uint32_t hash) {
    return static_cast<float>(hash >> 8) / 16777215.0f;
}

/// \brief The plate-mail pattern `shaders/entity.frag` draws on a mail fragment at `arc_mm` around
///   its part and `t_mm` along its mail axis, for a fragment footprint of `footprint` cells per
///   pixel. The written definition of the shader's `k_plate_mail` term. `arc_mm` and `t_mm` are the
///   skin plane's, as `hexLatticeAt`'s with `H = k_mail_scale_width_mm`: `arc_mm = n W phi / (2
///   pi)` and `t_mm = skin_t_mm n W / girth`, `n = skinRingCells(girth, W)`, `phi` the baked ring's
///   angle (`bakeSkinRing`).
/// \pre `footprint >= 0`; `arc_mm`, `t_mm` finite.
/// \detail With `P = k_mail_row_pitch_mm`, `W = k_mail_scale_width_mm`:
///   1. `row = floor(t_mm / P)`, `v = t_mm / P - row`;
///   2. `c = fract(arc_mm / W + (row odd ? 1/2 : 0)) - 1/2`; the row's lower edge lies at
///      `edge = 1 - k_mail_round_depth (1 - sqrt(max(0, 1 - 4 c^2)))`;
///   3. `s = fract(v - edge)`; when `v > edge` the point lies on row `row + 1`, and `c` is
///      recomputed with that row's offset;
///   4. `shade = mix(k_mail_seam_shade, 1, smoothstep(0, k_mail_seam_mm, s P)) *
///      mix(k_mail_side_seam_shade, 1, smoothstep(0, k_mail_seam_mm, (1/2 - |c|) W))`;
///   5. `tilt = 2 s - 1`;
///   6. `w = clamp((k_mail_fade_end - footprint) / (k_mail_fade_end - k_mail_fade_start), 0, 1)`;
///      the result is `{mix(1, shade, w), w * tilt}`.
///   Consequences:
///   - `k_mail_seam_shade * k_mail_side_seam_shade <= shade <= 1` and `-1 <= tilt <= 1`;
///   - with `footprint >= k_mail_fade_end` the sample is `{1, 0}`;
///   - with `footprint <= k_mail_fade_start` the full pattern;
///   - away from the cell edges the pattern repeats with period `2 P` in `t_mm` and with period
///     `W` in `arc_mm` on a row; at a cell edge float rounding in `fract` may put the shifted
///     point in the neighbouring row or column;
///   - a plate's lower edge is lowest on its centre line (`c = 0`, `edge = 1`), rises
///     monotonically with `|c|` and reaches `1 - k_mail_round_depth` at `|c| = 1/2`; so at the
///     same `v` between `1 - k_mail_round_depth` and 1 a point on a plate's centre line is still
///     on that plate while a point near its side already lies past the edge (on the next row);
///   - a point just past the lower edge is darker than a point mid-plate;
///   - `arc_mm` and `arc_mm + n W` give the same sample for every whole `n`, on every row (away
///     from the cell edges), so the pattern closes around a part with no wrap line;
///   - negating `arc_mm` gives the same sample away from the cell edges.
///   Pure, deterministic.
/// \todo ISSUE 26-10-21-16 Scale mail reads as ribs at 5 m and shows on the chest plate's top face
/// \todo ISSUE 26-11-16-09 Upper-arm plate mail converges to a fan above the elbow
[[nodiscard]] MailSample mailPatternAt(float arc_mm, float t_mm, float footprint);

// ISSUE 26-12-05-02 MERC limb seam lines smear into a teal wash at grazing angles
/// \brief The MERC hex lattice at `arc_mm` around a part and `t_mm` along its mail axis, for
///   footprints `footprint_arc` and `footprint_t` cells per pixel along each. The written
///   definition of the shader's `k_hex_lattice` term, whose `arc_mm` is `n H phi / (2 pi)` and
///   whose `t_mm` is `skin_t_mm n H / girth`, with `n = skinRingCells(girth, H)` and `phi`,
///   `girth`, `skin_t_mm` of the vertex (`bakeSkinRing`).
/// \pre footprints `>= 0`; `arc_mm`, `t_mm` finite.
/// \detail `q = (arc_mm, t_mm)`; `H = k_hex_cell_mm`:
///   1. the cells are pointy, across flats `H`, centres on the lattice spanned by `(H, 0)` and
///      `(H/2, H sqrt(3)/2)`. With `r = (H, H sqrt(3))`, `h = r / 2`, `g1 = mod(q, r) - h`, `g2 =
///      mod(q - h, r) - h` (`mod` the floored remainder, per component), `g` is the shorter of
///      the two (`g1` on a tie), the offset from the nearest centre;
///   2. `d = H/2 - max(|g.x|, |g.x|/2 + |g.y| sqrt(3)/2)`, the distance to the cell's border, in
///      `[0, H/2]`;
///   3. the line widens with the pixel across it and thins to match, so every edge direction reads
///      alike: `m` the nearest edge's normal, `(1, 0)` when `|g.x| >= |g.x|/2 + |g.y| sqrt(3)/2`,
///      else `(1/2, sqrt(3)/2)`; `half = max(k_hex_half_line_mm, H hypot(m.x footprint_arc, m.y
///      footprint_t))`, `c = k_hex_half_line_mm / half`, `seam = c mix(k_hex_thin_seam_keep, 1, c)
///      (1 - smoothstep(0, half, d))`;
///   4. `shade = mix(k_hex_bevel_shade, 1, smoothstep(0, k_hex_bevel_mm, d))`;
///   5. `lean = k_hex_tilt (1 - smoothstep(0, k_hex_bevel_mm, d))`, `u = g / |g|` (zero at the
///      centre), `tilt = lean u.y`, `tilt_around = lean u.x`: each cell's rim leans outward;
///   6. `w = clamp((k_hex_fade_end - f) / (k_hex_fade_end - k_hex_fade_start), 0, 1)` with `f =
///      max(footprint_arc, footprint_t)`; the result is `{mix(1, shade, w), w tilt, w tilt_around,
///      mix(k_hex_far_seam_share, seam, w)}`.
///   Consequences:
///   - `0 <= seam <= 1`, `k_hex_bevel_shade <= shade <= 1`, `|tilt|, |tilt_around| <= k_hex_tilt`;
///   - a cell centre (`g = 0`) gives `{1, 0, 0, 0}` at full detail; a point on a cell border
///     (`d = 0`) gives `seam = 1` at full detail;
///   - `f >= k_hex_fade_end` gives `{1, 0, 0, k_hex_far_seam_share}`; `f <= k_hex_fade_start` the
///     full pattern;
///   - translating `q` by a lattice vector (`(H, 0)` or `(H/2, H sqrt(3)/2)`) gives the same
///     sample (away from float rounding at cell borders);
///   - point symmetry about a cell centre: `q = c + g` and `c - g` give the same `shade` and
///     `seam` and opposite `tilt` and `tilt_around`.
///   Pure, deterministic.
[[nodiscard]] MailSample hexLatticeAt(float arc_mm, float t_mm, float footprint_arc,
                                      float footprint_t);

/// \brief The CORE rough skin at `arc_mm` around a part of girth `girth_mm` and `t_mm` along its
///   mail axis, for a footprint of `footprint` cells per pixel. The written definition of the
///   shader's `k_rough_skin` term (`arc_mm`, `t_mm` as `hexLatticeAt`'s, with `H =
///   k_skin_cell_mm`).
///   The shader's `footprint` is the larger of its arc and t footprints.
/// \pre `footprint >= 0`; `arc_mm`, `t_mm` finite; `girth_mm > 0`.
/// \detail `q`, `g`, `d`, `u` as `hexLatticeAt`'s with `H = k_skin_cell_mm`; each cell is a pebble:
///   1. its centre `c = q - g`, its cell indices `(col, row) = (round(2 c.x / H), round(c.y /
///      (H sqrt(3) / 2)))`, `col` taken modulo `2 skinRingCells(girth_mm, H)` into `[0, period)`,
///      so a pebble across the ring's wrap is one pebble;
///   2. `b = k_skin_bump_min + (1 - k_skin_bump_min) skinHashUnit(skinCellHash(col, row))`, its
///      height share;
///   3. `lean = k_skin_tilt b min(1, |g| / (H / 2))`, `tilt = lean u.y`, `tilt_around = lean u.x`;
///   4. `shade = 1 - k_skin_crevice_shade (1 - smoothstep(0, k_skin_crevice_mm, d))`;
///   5. `w = clamp((k_skin_fade_end - footprint) / (k_skin_fade_end - k_skin_fade_start), 0, 1)`;
///      the result is `{mix(1, shade, w), w tilt, w tilt_around, 0}`.
///   Consequences:
///   - `seam == 0`; `1 - k_skin_crevice_shade <= shade <= 1`; `|tilt|, |tilt_around| <=
///     k_skin_tilt`;
///   - a pebble's centre gives no lean; two points at the same offset from the centres of two
///     pebbles of different hash lean by amounts in the ratio of their `b`;
///   - `footprint >= k_skin_fade_end` gives `{1, 0, 0, 0}`;
///   - deterministic, and the same at every call for the same point (no state).
///   Pure.
/// \todo ISSUE 26-11-02-06 CORE rough skin is mapped around a part's axis
[[nodiscard]] MailSample roughSkinAt(float arc_mm, float t_mm, float footprint, float girth_mm);

}  // namespace unbound::render3d
