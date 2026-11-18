#include "src/unbound/render/scene_light.hpp"

#include <algorithm>
#include <cstddef>

#include "src/unbound/render/sky.hpp"

namespace unbound::render {

namespace {

/// \brief `color` with every channel multiplied by `level`.
std::array<float, 3> scaled(std::array<float, 3> const& color, float level) {
    return {color[0] * level, color[1] * level, color[2] * level};
}

}  // namespace

/// \brief Neutral for overview or a sky colour, then sun, moon (stars) and overcast.
SkyLightKind skyLightKind(GameMap const& map, bool overview) {
    if (overview || map.sky_color.has_value()) {
        return SkyLightKind::k_neutral;
    }
    if (map.skybox.sun.has_value()) {
        return SkyLightKind::k_sun;
    }
    if (drawsStars(map)) {
        return SkyLightKind::k_moon;
    }
    return SkyLightKind::k_overcast;
}

/// \brief The direction and colours of the map's light kind.
SceneLight sceneLight(GameMap const& map, bool overview) {
    switch (skyLightKind(map, overview)) {
        case SkyLightKind::k_sun:
            return SceneLight{sunDirection(*map.skybox.sun),
                              scaled(map.skybox.sun->color, k_sun_key_level),
                              scaled(k_sun_ambient_tint, k_sun_ambient_level)};
        case SkyLightKind::k_moon:
            return SceneLight{k_default_light_direction, scaled(k_moon_tint, k_moon_key_level),
                              scaled(k_moon_tint, k_moon_ambient_level)};
        case SkyLightKind::k_neutral:
        case SkyLightKind::k_overcast:
            break;
    }
    return k_neutral_scene_light;
}

/// \brief Ambient weight times ambient plus key weight times the clamped Lambert term times key.
std::array<float, 3> worldLightAt(SceneLight const& light, std::array<float, 3> const& normal) {
    float const lambert = std::max(normal[0] * light.direction[0] + normal[1] * light.direction[1] +
                                       normal[2] * light.direction[2],
                                   0.0f);
    std::array<float, 3> out{};
    for (std::size_t c = 0; c < 3; ++c) {
        out[c] = k_world_ambient_weight * light.ambient[c] +
                 k_world_diffuse_weight * lambert * light.key[c];
    }
    return out;
}

}  // namespace unbound::render
