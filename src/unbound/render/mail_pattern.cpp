#include "src/unbound/render/mail_pattern.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::render3d {

namespace {

/// \brief `sqrt(3)`.
constexpr float k_sqrt3 = 1.7320508f;

/// \brief `x - floor(x)`, in `[0, 1)`.
float fract(float x) { return x - std::floor(x); }

/// \brief GLSL `smoothstep(edge0, edge1, x)`.
/// \pre `edge0 < edge1`.
float smoothstep(float edge0, float edge1, float x) {
    float const u = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return u * u * (3.0f - 2.0f * u);
}

/// \brief GLSL `mix(a, b, w)`.
float mix(float a, float b, float w) { return a + (b - a) * w; }

/// \brief The plate column coordinate `c` in `[-1/2, 1/2)` at `arc_cells` (arc / W) in row
///   `row`; odd rows are offset by half a plate.
float columnOffset(float arc_cells, float row) {
    bool const odd = std::fmod(std::abs(row), 2.0f) == 1.0f;
    return fract(arc_cells + (odd ? 0.5f : 0.0f)) - 0.5f;
}

/// \brief The pattern plane's point: `t` along the axis, `arc` around it (mm).
struct PatternPoint {
    float t = 0.0f;
    float arc = 0.0f;
};

/// \brief `point_mm` in the pattern plane of axis `along` (`mailPatternAt`'s step 1).
PatternPoint patternPoint(std::array<float, 3> const& point_mm, MeshAxis along) {
    std::array<float, 3> const a = meshAxisVector(along);
    float const t = point_mm[0] * a[0] + point_mm[1] * a[1] + point_mm[2] * a[2];
    float e1 = point_mm[0];
    float e2 = point_mm[2];
    if (along == MeshAxis::k_pos_z || along == MeshAxis::k_neg_z) {
        e2 = point_mm[1];
    } else if (along == MeshAxis::k_pos_x || along == MeshAxis::k_neg_x) {
        e1 = point_mm[2];
        e2 = point_mm[1];
    }
    return PatternPoint{t, std::hypot(e1, e2) * std::atan2(e1, e2)};
}

/// \brief The fade weight of `footprint` between `fade_start` and `fade_end`.
/// \pre `fade_start < fade_end`.
float fadeWeight(float footprint, float fade_start, float fade_end) {
    return std::clamp((fade_end - footprint) / (fade_end - fade_start), 0.0f, 1.0f);
}

/// \brief The floored remainder of `x` by `r`.
/// \pre `r > 0`.
float floorMod(float x, float r) { return x - r * std::floor(x / r); }

/// \brief A point's place in a hex lattice: offset `(gx, gy)` from its cell's centre and distance
///   `d` to the cell's border (mm).
struct HexPlace {
    float gx = 0.0f;
    float gy = 0.0f;
    float d = 0.0f;
};

/// \brief The place of `(qx, qy)` in the lattice of across-flats `cell` (`hexLatticeAt`'s steps 1
///   and 2).
/// \pre `cell > 0`.
HexPlace hexPlace(float qx, float qy, float cell) {
    float const rx = cell;
    float const ry = cell * k_sqrt3;
    float const hx = rx / 2.0f;
    float const hy = ry / 2.0f;
    float gx = floorMod(qx, rx) - hx;
    float gy = floorMod(qy, ry) - hy;
    float const g2x = floorMod(qx - hx, rx) - hx;
    float const g2y = floorMod(qy - hy, ry) - hy;
    if (g2x * g2x + g2y * g2y < gx * gx + gy * gy) {
        gx = g2x;
        gy = g2y;
    }
    float const ax = std::abs(gx);
    float const ay = std::abs(gy);
    return HexPlace{gx, gy, cell / 2.0f - std::max(ax, ax / 2.0f + ay * k_sqrt3 / 2.0f)};
}

}  // namespace

MailSample mailPatternAt(std::array<float, 3> const& point_mm, MeshAxis along, float footprint) {
    auto const [t, arc] = patternPoint(point_mm, along);
    float const row_pos = t / k_mail_row_pitch_mm;
    float row = std::floor(row_pos);
    float const v = row_pos - row;
    float const arc_cells = arc / k_mail_scale_width_mm;
    float c = columnOffset(arc_cells, row);
    float const edge =
        1.0f - k_mail_round_depth * (1.0f - std::sqrt(std::max(0.0f, 1.0f - 4.0f * c * c)));
    float const s = fract(v - edge);
    if (v > edge) {
        row += 1.0f;
        c = columnOffset(arc_cells, row);
    }
    float const lip =
        mix(k_mail_seam_shade, 1.0f, smoothstep(0.0f, k_mail_seam_mm, s * k_mail_row_pitch_mm));
    float const side =
        mix(k_mail_side_seam_shade, 1.0f,
            smoothstep(0.0f, k_mail_seam_mm, (0.5f - std::abs(c)) * k_mail_scale_width_mm));
    float const w = fadeWeight(footprint, k_mail_fade_start, k_mail_fade_end);
    return MailSample{mix(1.0f, lip * side, w), w * (2.0f * s - 1.0f)};
}

float skinRingCells(float girth_mm, float cell) {
    return std::max(1.0f, std::round(girth_mm / cell));
}

MailSample hexLatticeAt(float arc_mm, float t_mm, float footprint_arc, float footprint_t) {
    HexPlace const place = hexPlace(arc_mm, t_mm, k_hex_cell_mm);
    float const ax = std::abs(place.gx);
    bool const flank = ax >= ax / 2.0f + std::abs(place.gy) * k_sqrt3 / 2.0f;
    float const normal_x = flank ? 1.0f : 0.5f;
    float const normal_y = flank ? 0.0f : k_sqrt3 / 2.0f;
    float const half_width =
        std::max(k_hex_half_line_mm,
                 k_hex_cell_mm * std::hypot(normal_x * footprint_arc, normal_y * footprint_t));
    float const coverage = k_hex_half_line_mm / half_width;
    float const seam = coverage * mix(k_hex_thin_seam_keep, 1.0f, coverage) *
                       (1.0f - smoothstep(0.0f, half_width, place.d));
    float const bevel = smoothstep(0.0f, k_hex_bevel_mm, place.d);
    float const shade = mix(k_hex_bevel_shade, 1.0f, bevel);
    float const length = std::hypot(place.gx, place.gy);
    float const lean_per_mm = length > 0.0f ? k_hex_tilt * (1.0f - bevel) / length : 0.0f;
    float const w =
        fadeWeight(std::max(footprint_arc, footprint_t), k_hex_fade_start, k_hex_fade_end);
    return MailSample{mix(1.0f, shade, w), w * lean_per_mm * place.gy, w * lean_per_mm * place.gx,
                      mix(k_hex_far_seam_share, seam, w)};
}

MailSample roughSkinAt(float arc_mm, float t_mm, float footprint, float girth_mm) {
    HexPlace const place = hexPlace(arc_mm, t_mm, k_skin_cell_mm);
    float const centre_x = arc_mm - place.gx;
    float const centre_y = t_mm - place.gy;
    auto col = static_cast<std::int32_t>(std::round(2.0f * centre_x / k_skin_cell_mm));
    auto const period = static_cast<std::int32_t>(2.0f * skinRingCells(girth_mm, k_skin_cell_mm));
    col = ((col % period) + period) % period;
    auto const row =
        static_cast<std::int32_t>(std::round(centre_y / (k_skin_cell_mm * k_sqrt3 / 2.0f)));
    float const height =
        k_skin_bump_min + (1.0f - k_skin_bump_min) * skinHashUnit(skinCellHash(col, row));
    float const length = std::hypot(place.gx, place.gy);
    float const lean_per_mm =
        length > 0.0f
            ? k_skin_tilt * height * std::min(1.0f, length / (k_skin_cell_mm / 2.0f)) / length
            : 0.0f;
    float const shade =
        1.0f - k_skin_crevice_shade * (1.0f - smoothstep(0.0f, k_skin_crevice_mm, place.d));
    float const w = fadeWeight(footprint, k_skin_fade_start, k_skin_fade_end);
    return MailSample{mix(1.0f, shade, w), w * lean_per_mm * place.gy, w * lean_per_mm * place.gx,
                      0.0f};
}

}  // namespace unbound::render3d
