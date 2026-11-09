#pragma once

#include <SDL3/SDL.h>

#include "src/unbound/world/map_data.hpp"

// The 3D frame's sky rule: a map with a sky colour is cleared to it and draws neither stars nor
// skybox; any other map keeps the default clear colour and its skybox, and draws the stars unless
// its skybox switches them off. Pure, no GPU.
namespace unbound::render {

/// \brief The 3D frame's clear colour for `map`: its `sky_color` (r, g, b, a as stored) when set,
///   else {20, 20, 30, 255} / 255.
[[nodiscard]] SDL_FColor skyClearColor(GameMap const& map);

/// \brief Whether the 3D frame draws `map`'s skybox: true iff `map.sky_color` is empty.
/// \detail Says nothing about whether the map has baked faces and ignores `map.skybox.stars`; the
///   caller draws only when it holds a skybox renderer.
[[nodiscard]] bool drawsSkybox(GameMap const& map);

/// \brief Whether the 3D frame draws the star field for `map`: true iff `map.sky_color` is empty
///   and `map.skybox.stars` is true.
/// \detail Independent of `map.skybox.face_size`: a map without a skybox and without a sky colour
///   draws stars.
[[nodiscard]] bool drawsStars(GameMap const& map);

}  // namespace unbound::render
