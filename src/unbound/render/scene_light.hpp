#pragma once

#include <array>
#include <cstdint>

#include "src/unbound/world/map_data.hpp"

// The light terrain and structures share in a 3D frame: a key direction, a key colour and an
// ambient colour, derived from the map's sky (sun, moon, overcast or neutral). Pure, no GPU.
namespace unbound::render {

/// \brief The key light direction of a map without a sun: unit within 1e-6, parallel to
///   (0.4, 0.5, 0.75).
inline constexpr std::array<float, 3> k_default_light_direction = {0.405616f, 0.507020f, 0.760530f};
/// \brief The ambient weight of shaders/terrain.frag and structure.frag (`k_ambient`).
inline constexpr float k_world_ambient_weight = 0.65f;
/// \brief The key light weight of shaders/terrain.frag and structure.frag (`k_diffuse`).
inline constexpr float k_world_diffuse_weight = 0.35f;
/// \brief The peak channel of a sun's key colour.
inline constexpr float k_sun_key_level = 1.35f;
/// \brief The peak channel of the ambient colour under a sun.
inline constexpr float k_sun_ambient_level = 0.8f;
/// \brief The hue of the ambient colour under a sun, peak channel 1.
inline constexpr std::array<float, 3> k_sun_ambient_tint = {0.86f, 0.92f, 1.0f};
/// \brief The peak channel of the moon's key colour.
inline constexpr float k_moon_key_level = 0.5f;
/// \brief The peak channel of the ambient colour under the moon.
inline constexpr float k_moon_ambient_level = 0.55f;
/// \brief The hue of the moon's key and ambient colour, peak channel 1.
inline constexpr std::array<float, 3> k_moon_tint = {0.80f, 0.88f, 1.0f};

static_assert(k_world_ambient_weight * k_sun_ambient_level +
                      k_world_diffuse_weight * k_sun_key_level <=
                  1.0f,
              "a surface lit by the sun alone stays at or below the bloom threshold");
static_assert(k_world_ambient_weight * k_moon_ambient_level +
                      k_world_diffuse_weight * k_moon_key_level <=
                  1.0f,
              "a surface lit by the moon alone stays at or below the bloom threshold");

/// \brief The light every lit surface of a frame shares: `direction` is the unit vector from a
///   surface to the key light (world axes, z up); `key` multiplies a shader's key light weight and
///   `ambient` its ambient weight, per channel.
/// \detail With `key` and `ambient` (1, 1, 1) and `direction` `k_default_light_direction` a
///   surface draws as it does without a scene light. Channels of `key` may exceed 1.
struct SceneLight {
    std::array<float, 3> direction = k_default_light_direction;
    std::array<float, 3> key = {1.0f, 1.0f, 1.0f};
    std::array<float, 3> ambient = {1.0f, 1.0f, 1.0f};
};

/// \brief The scene light that changes nothing: a default-constructed `SceneLight`.
inline constexpr SceneLight k_neutral_scene_light{};

/// \brief What lights a map.
enum class SkyLightKind : std::uint8_t { k_neutral, k_sun, k_moon, k_overcast };

/// \brief The kind of light `map` gets, first match: `k_neutral` when `overview` or when
///   `map.sky_color` is set; `k_sun` when `map.skybox.sun` has a value (with or without baked
///   faces, whatever `skybox.stars`); `k_moon` when `drawsStars(map)` (render/sky.hpp);
///   `k_overcast` otherwise. Pure.
[[nodiscard]] SkyLightKind skyLightKind(GameMap const& map, bool overview);

/// \brief The scene light of `map` for a frame; `overview` is the map-select camera.
/// \pre When `map.skybox.sun` has a value, its azimuth and elevation are finite.
/// \detail By `skyLightKind(map, overview)`:
///   `k_neutral` and `k_overcast`: `k_neutral_scene_light`.
///   `k_sun`: `direction = sunDirection(*map.skybox.sun)`, `key = sun.color * k_sun_key_level`
///   (the sun's `color`, world/map_data.hpp), `ambient = k_sun_ambient_tint * k_sun_ambient_level`.
///   `k_moon`: `direction = k_default_light_direction`, `key = k_moon_tint * k_moon_key_level`,
///   `ambient = k_moon_tint * k_moon_ambient_level`.
///   So for every map `k_world_ambient_weight * max(ambient) + k_world_diffuse_weight * max(key)
///   <= 1`; the moon's key and ambient are below the neutral ones in every channel; the sun's
///   ambient is below the neutral one in every channel and with the default sun colour its key's
///   peak above 1. Pure.
[[nodiscard]] SceneLight sceneLight(GameMap const& map, bool overview);

/// \brief The light factor terrain.frag and structure.frag multiply a surface colour with, before
///   local lights: the written definition of their `light` term outside overview.
/// \pre `normal` unit; `light.direction` unit.
/// \detail Per channel `k_world_ambient_weight * light.ambient + k_world_diffuse_weight *
///   max(dot(normal, light.direction), 0) * light.key`. So a normal turned away from the light
///   gets the ambient part alone, the result is non-decreasing in `dot(normal, direction)`, and
///   with `k_neutral_scene_light` every channel equals `0.65 + 0.35 * max(dot(normal,
///   k_default_light_direction), 0)`. In overview the shaders use (1, 1, 1) instead. Pure.
[[nodiscard]] std::array<float, 3> worldLightAt(SceneLight const& light,
                                                std::array<float, 3> const& normal);

}  // namespace unbound::render
