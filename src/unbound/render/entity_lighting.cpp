/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_lighting.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace unbound::render3d {

namespace {

float dot3(std::array<float, 3> const& a, std::array<float, 3> const& b) {
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// \brief `strength * pow(max(dot(normal, normalize(light_dir + view_dir)), 0), shininess)`, 0
///   when `strength <= 0`, `view_dir` is zero or `light_dir + view_dir` is zero.
float highlight(float strength, float shininess, std::array<float, 3> const& normal,
                std::array<float, 3> const& light_dir, std::array<float, 3> const& view_dir) {
    if (!(strength > 0.0f) || !(dot3(view_dir, view_dir) > 0.0f)) return 0.0f;
    std::array<float, 3> const half_sum{light_dir[0] + view_dir[0], light_dir[1] + view_dir[1],
                                        light_dir[2] + view_dir[2]};
    float const half_length = std::sqrt(dot3(half_sum, half_sum));
    if (!(half_length > 0.0f)) return 0.0f;
    float const cosine = std::max(dot3(normal, half_sum) / half_length, 0.0f);
    return strength * std::pow(cosine, shininess);
}

}  // namespace

float softCapScale(float peak, float white) {
    return (1.0f + peak / (white * white)) / (1.0f + peak);
}

std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                    std::array<float, 3> const& color, int tone,
                                    std::array<float, 3> const& normal,
                                    std::array<float, 3> const& light_dir,
                                    std::array<float, 3> const& view_dir) {
    std::array<float, 3> const white{1.0f, 1.0f, 1.0f};
    return entityLitColor(lighting, color, tone, normal, light_dir, view_dir, white, white);
}

std::array<float, 3> entityLitColor(EntityLighting const& lighting,
                                    std::array<float, 3> const& color, int tone,
                                    std::array<float, 3> const& normal,
                                    std::array<float, 3> const& light_dir,
                                    std::array<float, 3> const& view_dir,
                                    std::array<float, 3> const& scene_key,
                                    std::array<float, 3> const& scene_ambient) {
    std::array<float, 3> const white{1.0f, 1.0f, 1.0f};
    std::array<float, 3> const& key = lighting.scene_lit ? scene_key : white;
    std::array<float, 3> const& fill = lighting.scene_lit ? scene_ambient : white;
    float const sky_weight = normal[2] * 0.5f + 0.5f;
    float const ambient =
        lighting.ambient_ground + (lighting.ambient_sky - lighting.ambient_ground) * sky_weight;
    float const lambert = std::max(dot3(normal, light_dir), 0.0f);
    float const added = highlight(lighting.tone_specular[static_cast<std::size_t>(tone)],
                                  lighting.shininess, normal, light_dir, view_dir);
    std::array<float, 3> exposed{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        exposed[channel] = color[channel] *
                           (ambient * fill[channel] + lighting.diffuse * lambert * key[channel]) *
                           lighting.exposure;
    }
    float const peak = std::max({exposed[0], exposed[1], exposed[2]});
    float const scale =
        lighting.white > 0.0f && peak > 0.0f ? softCapScale(peak, lighting.white) : 1.0f;
    std::array<float, 3> lit{};
    for (std::size_t channel = 0; channel < 3; ++channel) {
        lit[channel] = std::min(exposed[channel] * scale + added * key[channel], 1.0f);
    }
    return lit;
}

}  // namespace unbound::render3d
