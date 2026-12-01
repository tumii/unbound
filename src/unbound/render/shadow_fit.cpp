/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shadow_fit.hpp"

#include <algorithm>
#include <cmath>

namespace unbound::render {

namespace {

bool isEmpty(ShadowBounds const& b) {
    return b.min[0] > b.max[0] || b.min[1] > b.max[1] || b.min[2] > b.max[2];
}

}  // namespace

bool castsSunShadow(GameMap const& map, bool overview) {
    if (overview || map.sky_color.has_value() || !map.skybox.sun.has_value()) {
        return false;
    }
    SkySun const& sun = *map.skybox.sun;
    return sun.diameter_rad > 0.0 && sun.intensity > 0.0f &&
           sun.elevation_rad >= k_shadow_min_elevation_rad;
}

ShadowBounds unionBounds(ShadowBounds const& a, ShadowBounds const& b) {
    if (isEmpty(a)) {
        return b;
    }
    if (isEmpty(b)) {
        return a;
    }
    ShadowBounds out;
    for (int i = 0; i < 3; ++i) {
        out.min[i] = std::min(a.min[i], b.min[i]);
        out.max[i] = std::max(a.max[i], b.max[i]);
    }
    return out;
}

ShadowFit shadowFit(ShadowBounds const& bounds, std::array<float, 3> const& direction) {
    float const kx = direction[0] / direction[2];
    float const ky = direction[1] / direction[2];
    float const z0 = bounds.min[2] - k_shadow_height_margin_mm;
    float const range = bounds.max[2] - bounds.min[2] + 2.0f * k_shadow_height_margin_mm;

    float s_min_x = 0.0f;
    float s_max_x = 0.0f;
    float s_min_y = 0.0f;
    float s_max_y = 0.0f;
    for (int corner = 0; corner < 8; ++corner) {
        float const x = (corner & 1) != 0 ? bounds.max[0] : bounds.min[0];
        float const y = (corner & 2) != 0 ? bounds.max[1] : bounds.min[1];
        float const z = (corner & 4) != 0 ? bounds.max[2] : bounds.min[2];
        float const sx = x - kx * (z - z0);
        float const sy = y - ky * (z - z0);
        if (corner == 0) {
            s_min_x = s_max_x = sx;
            s_min_y = s_max_y = sy;
        } else {
            s_min_x = std::min(s_min_x, sx);
            s_max_x = std::max(s_max_x, sx);
            s_min_y = std::min(s_min_y, sy);
            s_max_y = std::max(s_max_y, sy);
        }
    }
    float const side = std::max(s_max_x - s_min_x, s_max_y - s_min_y);
    float const cx = 0.5f * (s_min_x + s_max_x);
    float const cy = 0.5f * (s_min_y + s_max_y);

    ShadowFit fit;
    fit.size = k_shadow_sizes.back();
    for (std::uint32_t const candidate : k_shadow_sizes) {
        if (side / static_cast<float>(candidate - 2 * k_shadow_edge_texels) <=
            k_shadow_target_texel_mm) {
            fit.size = candidate;
            break;
        }
    }
    fit.texel_mm = side / static_cast<float>(fit.size - 2 * k_shadow_edge_texels);
    fit.height_range_mm = range;

    float const inv_half = 2.0f / (fit.texel_mm * static_cast<float>(fit.size));
    fit.matrix[0] = inv_half;
    fit.matrix[8] = -kx * inv_half;
    fit.matrix[12] = (kx * z0 - cx) * inv_half;
    fit.matrix[5] = inv_half;
    fit.matrix[9] = -ky * inv_half;
    fit.matrix[13] = (ky * z0 - cy) * inv_half;
    fit.matrix[10] = 1.0f / range;
    fit.matrix[14] = -z0 / range;
    fit.matrix[15] = 1.0f;
    return fit;
}

ShadowCoord shadowCoord(ShadowFit const& fit, std::array<float, 3> const& point_mm) {
    auto const& m = fit.matrix;
    float const x = m[0] * point_mm[0] + m[4] * point_mm[1] + m[8] * point_mm[2] + m[12];
    float const y = m[1] * point_mm[0] + m[5] * point_mm[1] + m[9] * point_mm[2] + m[13];
    float const z = m[2] * point_mm[0] + m[6] * point_mm[1] + m[10] * point_mm[2] + m[14];
    ShadowCoord out;
    out.uv = {0.5f + 0.5f * x, 0.5f - 0.5f * y};
    out.depth = z;
    return out;
}

float shadowBiasMm(ShadowFit const& fit, std::array<float, 3> const& normal,
                   std::array<float, 3> const& direction) {
    float const facing =
        normal[0] * direction[0] + normal[1] * direction[1] + normal[2] * direction[2];
    float const lateral = std::sqrt(normal[0] * normal[0] + normal[1] * normal[1]);
    return k_shadow_bias_base_mm + k_shadow_bias_texels * fit.texel_mm * lateral * direction[2] /
                                       std::max(facing, k_shadow_min_facing);
}

bool shadowLit(ShadowFit const& fit, float depth, float bias_mm, float stored_depth) {
    return depth + bias_mm / fit.height_range_mm >= stored_depth;
}

ShadowFragUniforms packShadow(ShadowFit const& fit) {
    ShadowFragUniforms out{};
    std::copy(fit.matrix.begin(), fit.matrix.end(), out.matrix);
    out.params[0] = 1.0f / static_cast<float>(fit.size);
    out.params[1] = fit.texel_mm;
    out.params[2] = fit.height_range_mm;
    out.params[3] = 1.0f;
    return out;
}

ShadowFragUniforms noShadow() {
    ShadowFragUniforms out{};
    out.matrix[0] = out.matrix[5] = out.matrix[10] = out.matrix[15] = 1.0f;
    out.params[0] = 1.0f;
    out.params[1] = 0.0f;
    out.params[2] = 1.0f;
    out.params[3] = 0.0f;
    return out;
}

}  // namespace unbound::render
