#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/faction_style.hpp"

// The skin patterns the entity shader draws on mail-toned vertices (`mailTone`), stated on the CPU
// so they can be tested. shaders/entity.frag declares the same constants and steps.
namespace unbound::render3d {

/// \brief The skin pattern one rigid-mesh draw puts on its mail-toned vertices (`mailTone`). The
///   value is the entity shader's `view.w` (`skinPatternSwitch`). `k_none`: mail-toned vertices
///   draw as their palette tone. `k_plate_mail`: `mailPatternAt`.
enum class SkinPattern : std::uint8_t { k_none = 0, k_plate_mail = 1 };

/// \brief The value `shaders/entity.frag` reads from `EntityFragUniforms::view[3]` for `pattern`:
///   the enumerator's integer value as a float (`k_none` 0, `k_plate_mail` 1). Pure.
[[nodiscard]] constexpr float skinPatternSwitch(SkinPattern pattern) {
    return static_cast<float>(pattern);
}

/// \brief The draw pattern of a faction's undersuit skin `skin`: `k_plate_mail` for
///   `SkinStyle::k_plate_mail`. Never `k_none`. Pure.
/// \pre `skin` is a declared enumerator.
[[nodiscard]] constexpr SkinPattern drawPatternOf(render::SkinStyle skin) {
    switch (skin) {
        case render::SkinStyle::k_plate_mail:
            return SkinPattern::k_plate_mail;
    }
    return SkinPattern::k_plate_mail;
}

/// \brief One sample of the plate-mail pattern: `shade` multiplies the mail colour, `tilt`
///   weights how far the normal leans along the rows' axis (`-1` against it, `1` along it).
struct MailSample {
    float shade = 1.0f;
    float tilt = 0.0f;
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
/// \brief The mail colour's factor on the primary palette colour.
inline constexpr float k_mail_primary_shade = 0.6f;
/// \brief The footprint (cells per pixel) up to which the full pattern draws.
inline constexpr float k_mail_fade_start = 0.125f;
/// \brief The footprint (cells per pixel) from which the pattern draws flat (`{1, 0}`).
inline constexpr float k_mail_fade_end = 0.25f;

/// \brief The plate-mail pattern `shaders/entity.frag` draws on a mail fragment at model-space
///   point `point_mm` whose rows run along `along`, for a fragment footprint of `footprint`
///   cells per pixel. The written definition of the shader's `k_plate_mail` term.
/// \pre `footprint >= 0`; `point_mm` finite.
/// \detail With `a = meshAxisVector(along)`, the cross pair `(e1, e2)` = `(x, z)` for `±y`,
///   `(x, y)` for `±z`, `(z, y)` for `±x`, `P = k_mail_row_pitch_mm`, `W = k_mail_scale_width_mm`:
///   1. `t = dot(p, a)`, `arc = hypot(p.e1, p.e2) * atan2(p.e1, p.e2)` (mm);
///   2. `row = floor(t / P)`, `v = t / P - row`;
///   3. `c = fract(arc / W + (row odd ? 1/2 : 0)) - 1/2`; the row's lower edge lies at
///      `edge = 1 - k_mail_round_depth (1 - sqrt(max(0, 1 - 4 c^2)))`;
///   4. `s = fract(v - edge)`; when `v > edge` the point lies on row `row + 1`, and `c` is
///      recomputed with that row's offset;
///   5. `shade = mix(k_mail_seam_shade, 1, smoothstep(0, k_mail_seam_mm, s P)) *
///      mix(k_mail_side_seam_shade, 1, smoothstep(0, k_mail_seam_mm, (1/2 - |c|) W))`;
///   6. `tilt = 2 s - 1`;
///   7. `w = clamp((k_mail_fade_end - footprint) / (k_mail_fade_end - k_mail_fade_start), 0, 1)`;
///      the result is `{mix(1, shade, w), w * tilt}`.
///   Consequences:
///   - `k_mail_seam_shade * k_mail_side_seam_shade <= shade <= 1` and `-1 <= tilt <= 1`;
///   - with `footprint >= k_mail_fade_end` the sample is `{1, 0}`;
///   - with `footprint <= k_mail_fade_start` the full pattern;
///   - away from the cell edges, the pattern repeats with period `2 P` along `a`, and (also away
///     from the branch cut) with period `2 W` of arc at a fixed radius; at a cell edge float
///     rounding in `fract` may put the shifted point in the neighbouring row or column;
///   - a plate's lower edge is lowest on its centre line (`c = 0`, `edge = 1`), rises
///     monotonically with `|c|` and reaches `1 - k_mail_round_depth` at `|c| = 1/2`; so at the
///     same `v` between `1 - k_mail_round_depth` and 1 a point on a plate's centre line is still
///     on that plate while a point near its side already lies past the edge (on the next row);
///   - a point just past the lower edge is darker than a point mid-plate;
///   - mirroring `point_mm` in the plane through the axis that holds `e2` (negating `e1`) gives
///     the same sample, away from the branch cut (`e1 = 0`, `e2 < 0`) and the cell edges.
///   Pure, deterministic.
/// \todo ISSUE 26-10-21-16 Scale mail reads as ribs at 5 m and shows on the chest plate's top face
[[nodiscard]] MailSample mailPatternAt(std::array<float, 3> const& point_mm, MeshAxis along,
                                       float footprint);

}  // namespace unbound::render3d
