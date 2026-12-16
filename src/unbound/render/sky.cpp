/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/sky.hpp"

// ISSUE 26-12-17-04 Concentric banding in the grey sky gradient near the zenith

#include <cmath>

namespace unbound::render {

/// \brief The map's sky colour, else the default night clear colour.
SDL_FColor skyClearColor(GameMap const& map) {
    if (map.sky_color) {
        return SDL_FColor{map.sky_color->r, map.sky_color->g, map.sky_color->b, map.sky_color->a};
    }
    return SDL_FColor{20.0f / 255.0f, 20.0f / 255.0f, 30.0f / 255.0f, 1.0f};
}

/// \brief True iff the map has no sky colour.
bool drawsSkybox(GameMap const& map) { return !map.sky_color.has_value(); }

/// \brief 0 with a sky colour, else the skybox's star level clamped to [0, 1]; NaN gives 0.
float starLevel(GameMap const& map) {
    if (map.sky_color.has_value()) return 0.0f;
    float const stars = map.skybox.stars;
    if (!(stars > 0.0f)) return 0.0f;
    return stars > 1.0f ? 1.0f : stars;
}

/// \brief True iff `starLevel(map)` is positive.
bool drawsStars(GameMap const& map) { return starLevel(map) > 0.0f; }

/// \brief (cos(e) cos(a), cos(e) sin(a), sin(e)) of the sun's elevation e and azimuth a.
std::array<float, 3> sunDirection(SkySun const& sun) {
    double const cos_e = std::cos(sun.elevation_rad);
    return {static_cast<float>(cos_e * std::cos(sun.azimuth_rad)),
            static_cast<float>(cos_e * std::sin(sun.azimuth_rad)),
            static_cast<float>(std::sin(sun.elevation_rad))};
}

/// \brief The skybox's sun as a world-axis unit direction, angular radius sine and colour.
std::optional<SunDisc> sunDisc(GameMap const& map) {
    if (map.sky_color.has_value() || !map.skybox.sun.has_value() || map.skybox.face_size == 0 ||
        map.skybox.sun->diameter_rad <= 0.0) {
        return std::nullopt;
    }
    SkySun const& sun = *map.skybox.sun;
    SunDisc disc;
    disc.direction = sunDirection(sun);
    disc.sin_radius = static_cast<float>(std::sin(sun.diameter_rad / 2.0));
    disc.color = sun.color;
    return disc;
}

}  // namespace unbound::render
