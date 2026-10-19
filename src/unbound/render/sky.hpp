#pragma once

#include <SDL3/SDL.h>

#include "src/unbound/world/map_data.hpp"

// The 3D frame's sky rule: a map with a sky colour is cleared to it and draws neither stars nor
// skybox; any other map keeps the default clear colour, the stars and its skybox. Pure, no GPU.
namespace unbound::render {

/// \brief The 3D frame's clear colour for `map`: its `sky_color` (r, g, b, a as stored) when set,
///   else {20, 20, 30, 255} / 255.
[[nodiscard]] SDL_FColor skyClearColor(GameMap const& map);

/// \brief Whether the 3D frame draws the stars and the skybox for `map`: true iff `sky_color` is
///   empty.
[[nodiscard]] bool drawsStarsAndSkybox(GameMap const& map);

}  // namespace unbound::render
