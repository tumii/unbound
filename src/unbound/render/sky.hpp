/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <array>
#include <optional>

#include "src/unbound/world/map_data.hpp"

// The 3D frame's sky rule: a map with a sky colour is cleared to it and draws neither stars nor
// skybox; any other map keeps the default clear colour and its skybox, and draws the stars unless
// its skybox switches them off; the skybox pass draws the map's sun, if any. Pure, no GPU.
namespace unbound::render {

/// \brief The 3D frame's clear colour for `map`: its `sky_color` (r, g, b, a as stored) when set,
///   else {20, 20, 30, 255} / 255.
[[nodiscard]] SDL_FColor skyClearColor(GameMap const& map);

/// \brief Whether the 3D frame draws `map`'s skybox: true iff `map.sky_color` is empty.
/// \detail Says nothing about whether the map has baked faces and ignores `map.skybox.stars`; the
///   caller draws only when it holds a skybox renderer.
[[nodiscard]] bool drawsSkybox(GameMap const& map);

/// \brief How strongly the 3D frame draws the star field for `map`, in [0, 1]: 0 when
///   `map.sky_color` is set; otherwise `map.skybox.stars` clamped to [0, 1] (a NaN gives 0).
/// \detail 0 draws no star; 1 draws each star as an opaque white point; between, each star is
///   white blended over the sky by this weight. Independent of `map.skybox.face_size` and of the
///   sun. Pure.
[[nodiscard]] float starLevel(GameMap const& map);

/// \brief Whether the 3D frame draws the star field for `map`: `starLevel(map) > 0`.
[[nodiscard]] bool drawsStars(GameMap const& map);

/// \brief What the skybox pass needs to draw a sun.
struct SunDisc {
    std::array<float, 3>
        direction{};               ///< unit vector from the camera to the sun, world axes (z up)
    float sin_radius = 0.0f;       ///< sin of half the apparent diameter
    std::array<float, 3> color{};  ///< r, g, b in 0..1
};

/// \brief The sun the 3D frame draws for `map`, if any.
/// \detail Empty when `map.sky_color` is set, when `map.skybox.sun` is empty, when
///   `map.skybox.face_size == 0` (the disc is part of the skybox pass) or when the sun's
///   `diameter_rad <= 0`. Otherwise `direction` is `sunDirection(*map.skybox.sun)`;
///   `sin_radius` is sin(diameter / 2); `color` is the sun's `color`, whatever its `intensity`
///   and `ambient`. Independent of `map.skybox.stars`.
[[nodiscard]] std::optional<SunDisc> sunDisc(GameMap const& map);

/// \brief The unit direction from the ground to `sun`, world axes (z up):
///   (cos(e) cos(a), cos(e) sin(a), sin(e)) for azimuth a and elevation e.
/// \pre `sun.azimuth_rad` and `sun.elevation_rad` finite.
/// \detail No clamp: an elevation of 0 gives a horizontal direction, pi / 2 gives (0, 0, 1) within
///   float rounding. `sunDisc(map)->direction` equals `sunDirection(*map.skybox.sun)` whenever
///   `sunDisc(map)` has a value. Pure.
[[nodiscard]] std::array<float, 3> sunDirection(SkySun const& sun);

}  // namespace unbound::render
