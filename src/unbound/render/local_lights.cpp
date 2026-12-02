/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/local_lights.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace unbound::render {

namespace {

/// \brief Whether `light` is drawn at all: radius > 0, largest colour channel > 0, every field
///   finite.
bool drawable(LocalLight const& light) {
    Vec3d const& p = light.position_mm;
    if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z) ||
        !std::isfinite(light.radius_mm) || !(light.radius_mm > 0.0)) {
        return false;
    }
    float peak = 0.0f;
    for (float const c : light.color) {
        if (!std::isfinite(c)) return false;
        peak = std::max(peak, c);
    }
    return peak > 0.0f;
}

/// \brief `hue` times `scale`, per channel.
std::array<float, 3> scaled(std::array<float, 3> const& hue, float scale) {
    return {hue[0] * scale, hue[1] * scale, hue[2] * scale};
}

}  // namespace

std::optional<std::array<float, 3>> lightHue(std::array<float, 3> const& rgb) {
    float peak = rgb[0];
    for (float const c : rgb) {
        if (!std::isfinite(c)) return std::nullopt;
        peak = std::max(peak, c);
    }
    if (!(peak > 0.0f)) return std::nullopt;
    return scaled(rgb, 1.0f / peak);
}

std::optional<LocalLight> explosionLight(Vec3d const& centre_mm, std::array<float, 3> const& rgb,
                                         double blast_radius_mm, float age_fraction) {
    if (!std::isfinite(age_fraction) || age_fraction < 0.0f || age_fraction >= 1.0f) {
        return std::nullopt;
    }
    if (!(blast_radius_mm > 0.0)) return std::nullopt;
    std::optional<std::array<float, 3>> const hue = lightHue(rgb);
    if (!hue) return std::nullopt;
    return LocalLight{.position_mm = centre_mm,
                      .radius_mm = k_explosion_light_reach * blast_radius_mm,
                      .color = scaled(*hue, k_explosion_light_intensity * (1.0f - age_fraction))};
}

std::optional<LocalLight> projectileLight(Vec3d const& head_mm, std::array<float, 3> const& rgb,
                                          double drawn_radius_mm, float fade) {
    if (!std::isfinite(fade) || fade <= 0.0f) return std::nullopt;
    if (!(drawn_radius_mm > 0.0)) return std::nullopt;
    std::optional<std::array<float, 3>> const hue = lightHue(rgb);
    if (!hue) return std::nullopt;
    double const radius =
        std::clamp(k_projectile_light_reach * drawn_radius_mm, k_projectile_light_min_radius_mm,
                   k_projectile_light_max_radius_mm);
    return LocalLight{.position_mm = head_mm,
                      .radius_mm = radius,
                      .color = scaled(*hue, k_projectile_light_intensity * std::min(fade, 1.0f))};
}

std::optional<LocalLight> thrusterLight(std::span<Vec3d const> firing_mm,
                                        std::array<float, 3> const& rgb, bool dash) {
    if (firing_mm.empty()) return std::nullopt;
    Vec3d sum{0.0, 0.0, 0.0};
    for (Vec3d const& p : firing_mm) {
        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return std::nullopt;
        sum = sum + p;
    }
    std::optional<std::array<float, 3>> const hue = lightHue(rgb);
    if (!hue) return std::nullopt;
    double const count = static_cast<double>(firing_mm.size());
    std::size_t const lit = std::min(firing_mm.size(), k_thruster_light_full_flames);
    float const share =
        std::sqrt(static_cast<float>(lit) / static_cast<float>(k_thruster_light_full_flames));
    float const gain = dash ? k_thruster_light_dash_gain : 1.0f;
    return LocalLight{.position_mm = {sum.x / count, sum.y / count, sum.z / count},
                      .radius_mm = k_thruster_light_radius_mm,
                      .color = scaled(*hue, k_thruster_light_intensity * share * gain)};
}

double localLightImportance(LocalLight const& light, Vec3d const& camera_mm) {
    double const peak =
        static_cast<double>(std::max({light.color[0], light.color[1], light.color[2]}));
    Vec3d const to = light.position_mm - camera_mm;
    double const distance = std::sqrt(dot(to, to));
    return peak * light.radius_mm / std::max(distance, light.radius_mm);
}

LocalLightFragUniforms packLocalLights(std::span<LocalLight const> lights, Vec3d const& camera_mm,
                                       int limit, bool overview) {
    LocalLightFragUniforms block{};
    if (overview) return block;
    std::size_t const cap =
        static_cast<std::size_t>(std::clamp(limit, 0, static_cast<int>(k_max_local_lights)));
    if (cap == 0) return block;
    std::vector<std::size_t> kept;
    kept.reserve(lights.size());
    for (std::size_t i = 0; i < lights.size(); ++i) {
        if (drawable(lights[i])) kept.push_back(i);
    }
    if (kept.size() > cap) {
        std::vector<double> importance(lights.size(), 0.0);
        for (std::size_t const i : kept) importance[i] = localLightImportance(lights[i], camera_mm);
        std::stable_sort(kept.begin(), kept.end(), [&](std::size_t a, std::size_t b) {
            return importance[a] > importance[b];
        });
        kept.resize(cap);
    }
    for (std::size_t slot = 0; slot < kept.size(); ++slot) {
        LocalLight const& light = lights[kept[slot]];
        block.position_radius[slot][0] = static_cast<float>(light.position_mm.x);
        block.position_radius[slot][1] = static_cast<float>(light.position_mm.y);
        block.position_radius[slot][2] = static_cast<float>(light.position_mm.z);
        block.position_radius[slot][3] = static_cast<float>(light.radius_mm);
        block.color[slot][0] = light.color[0];
        block.color[slot][1] = light.color[1];
        block.color[slot][2] = light.color[2];
    }
    return block;
}

std::array<float, 3> localLightAt(LocalLightFragUniforms const& block, Vec3d const& point_mm,
                                  Vec3d const& normal, Vec3d const& camera_mm) {
    float const px = static_cast<float>(point_mm.x);
    float const py = static_cast<float>(point_mm.y);
    float const pz = static_cast<float>(point_mm.z);
    float mx = static_cast<float>(normal.x);
    float my = static_cast<float>(normal.y);
    float mz = static_cast<float>(normal.z);
    float const seen = mx * (static_cast<float>(camera_mm.x) - px) +
                       my * (static_cast<float>(camera_mm.y) - py) +
                       mz * (static_cast<float>(camera_mm.z) - pz);
    if (seen < 0.0f) {
        mx = -mx;
        my = -my;
        mz = -mz;
    }
    std::array<float, 3> sum{};
    for (std::size_t i = 0; i < k_max_local_lights; ++i) {
        float const r = block.position_radius[i][3];
        if (r <= 0.0f) break;
        float const tx = block.position_radius[i][0] - px;
        float const ty = block.position_radius[i][1] - py;
        float const tz = block.position_radius[i][2] - pz;
        float const d = std::sqrt(tx * tx + ty * ty + tz * tz);
        if (d >= r) continue;
        float const q = d / r;
        float const falloff = (1.0f - q * q) * (1.0f - q * q);
        float const facing = d > 0.0f ? 0.5f + 0.5f * (mx * tx + my * ty + mz * tz) / d : 1.0f;
        for (std::size_t c = 0; c < 3; ++c) sum[c] += block.color[i][c] * (falloff * facing);
    }
    return sum;
}

int testLightCount(char const* value) {
    if (value == nullptr || value[0] == '\0') return 0;
    int n = 0;
    for (char const* c = value; *c != '\0'; ++c) {
        if (*c < '0' || *c > '9') return 0;
        n = n * 10 + (*c - '0');
        if (n > static_cast<int>(k_max_local_lights)) return 0;
    }
    return n;
}

std::vector<LocalLight> testLightGrid(int count, Vec3d const& centre_mm) {
    static constexpr std::array<std::array<float, 3>, 3> k_colors{{
        {1.0f, 0.25f, 0.1f},
        {0.2f, 1.0f, 0.3f},
        {0.2f, 0.4f, 1.0f},
    }};
    int const n = std::clamp(count, 0, static_cast<int>(k_max_local_lights));
    std::vector<LocalLight> grid;
    grid.reserve(static_cast<std::size_t>(n));
    int const rows = (n + k_test_light_side - 1) / k_test_light_side;
    for (int i = 0; i < n; ++i) {
        int const row = i / k_test_light_side;
        int const width = std::min(k_test_light_side, n - row * k_test_light_side);
        double const column_offset =
            static_cast<double>(i % k_test_light_side) - static_cast<double>(width - 1) / 2.0;
        double const row_offset = static_cast<double>(row) - static_cast<double>(rows - 1) / 2.0;
        grid.push_back(LocalLight{
            .position_mm =
                centre_mm + Vec3d{column_offset * k_test_light_spacing_mm,
                                  row_offset * k_test_light_spacing_mm, k_test_light_height_mm},
            .radius_mm = k_test_light_radius_mm,
            .color = k_colors[static_cast<std::size_t>(i % 3)]});
    }
    return grid;
}

}  // namespace unbound::render
