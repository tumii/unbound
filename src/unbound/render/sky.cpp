#include "src/unbound/render/sky.hpp"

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

/// \brief True iff the map has no sky colour and its skybox keeps the stars.
bool drawsStars(GameMap const& map) { return !map.sky_color.has_value() && map.skybox.stars; }

}  // namespace unbound::render
