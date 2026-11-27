#include "src/unbound/render/structure_outline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>

namespace unbound::render3d {

namespace {

/// \brief The dot product of two float triples.
float dot3(std::array<float, 3> const& a, std::array<float, 3> const& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// \brief `a - b`, componentwise.
std::array<float, 3> sub3(std::array<float, 3> const& a, std::array<float, 3> const& b) {
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

}  // namespace

int outlineRadiusPx(std::uint32_t height_px) {
    double const scaled =
        static_cast<double>(height_px) / static_cast<double>(k_outline_reference_height_px);
    return std::max(1, static_cast<int>(std::floor(scaled + 0.5)));
}

float outlineFootprintMm(DetailScale const& scale, float distance_mm) {
    if (scale.ortho_px_per_mm > 0.0) return static_cast<float>(1.0 / scale.ortho_px_per_mm);
    if (scale.px_per_radian > 0.0) {
        return static_cast<float>(std::max(static_cast<double>(distance_mm), 1.0) /
                                  scale.px_per_radian);
    }
    return 0.0f;
}

bool outlineSurfacesJoin(OutlineSample const& p, OutlineSample const& q, float footprint_mm,
                         int radius_px) {
    static float const k_crease_cos =
        static_cast<float>(std::cos(k_outline_crease_deg * std::numbers::pi / 180.0));
    if (dot3(p.normal, q.normal) < k_crease_cos) return false;
    float const step = std::max(std::abs(dot3(p.normal, sub3(q.offset_mm, p.offset_mm))),
                                std::abs(dot3(q.normal, sub3(p.offset_mm, q.offset_mm))));
    float const tolerance = std::max(
        k_outline_min_step_mm, k_outline_step_px * static_cast<float>(radius_px) * footprint_mm);
    return step <= tolerance;
}

bool outlineEdgeAt(OutlineSample const& p, std::span<OutlineSample const, 4> neighbours,
                   float footprint_mm, int radius_px) {
    if (!p.covered) return false;
    float const p_distance_sq = dot3(p.offset_mm, p.offset_mm);
    return std::ranges::any_of(neighbours, [&](OutlineSample const& q) {
        if (!q.covered) return true;
        return !outlineSurfacesJoin(p, q, footprint_mm, radius_px) &&
               p_distance_sq <= dot3(q.offset_mm, q.offset_mm);
    });
}

}  // namespace unbound::render3d
