#include "src/unbound/render/mail_pattern.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::render3d {

namespace {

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

}  // namespace

MailSample mailPatternAt(std::array<float, 3> const& point_mm, MeshAxis along, float footprint) {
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
    float const arc = std::hypot(e1, e2) * std::atan2(e1, e2);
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
    float const w = std::clamp(
        (k_mail_fade_end - footprint) / (k_mail_fade_end - k_mail_fade_start), 0.0f, 1.0f);
    return MailSample{mix(1.0f, lip * side, w), w * (2.0f * s - 1.0f)};
}

}  // namespace unbound::render3d
