/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "src/unbound/world/map_data.hpp"

// The light terrain and structures share in a 3D frame: a key direction, a key colour and an
// ambient colour, read from the map's authored sun. Nothing bounds the authored levels: a surface
// exceeds 1, the bloom threshold, where `k_world_ambient_weight * ambient + k_world_diffuse_weight
// * key` does. Pure, no GPU.
namespace unbound::render {

/// \brief The key light direction of a map without a sun: unit within 1e-6, parallel to
///   (0.4, 0.5, 0.75).
inline constexpr std::array<float, 3> k_default_light_direction = {0.405616f, 0.507020f, 0.760530f};
/// \brief The ambient weight of shaders/terrain.frag and structure.frag (`k_ambient`).
inline constexpr float k_world_ambient_weight = 0.65f;
/// \brief The key light weight of shaders/terrain.frag and structure.frag (`k_diffuse`).
inline constexpr float k_world_diffuse_weight = 0.35f;
/// \brief The light every lit surface of a frame shares: `direction` is the unit vector from a
///   surface to the key light (world axes, z up); `key` multiplies a shader's key light weight and
///   `ambient` its ambient weight, per channel.
/// \detail With `key` and `ambient` (1, 1, 1) and `direction` `k_default_light_direction` a
///   surface draws as it does without a scene light. Channels may exceed 1.
struct SceneLight {
    std::array<float, 3> direction = k_default_light_direction;
    std::array<float, 3> key = {1.0f, 1.0f, 1.0f};
    std::array<float, 3> ambient = {1.0f, 1.0f, 1.0f};
};

/// \brief The scene light that changes nothing: a default-constructed `SceneLight`.
inline constexpr SceneLight k_neutral_scene_light{};

/// \brief Mirrors `shaders/entity.frag`'s `SceneLight` block, std140-trivial (three vec4, 48
///   bytes): `light_dir` (xyz direction, w 0), `light_key` (rgb, a 0), `light_ambient` (rgb, a 0).
struct SceneLightFragUniforms {
    float light_dir[4];
    float light_key[4];
    float light_ambient[4];
};
static_assert(sizeof(SceneLightFragUniforms) == 48);

/// \brief `light` as the block: each member's first three floats are the field's, the fourth 0.
///   Usable in constant expressions.
[[nodiscard]] constexpr SceneLightFragUniforms packSceneLight(SceneLight const& light) {
    SceneLightFragUniforms block{};
    for (std::size_t axis = 0; axis < 3; ++axis) {
        block.light_dir[axis] = light.direction[axis];
        block.light_key[axis] = light.key[axis];
        block.light_ambient[axis] = light.ambient[axis];
    }
    return block;
}

/// \brief The scene light of `map` for a frame, for every camera (play, follow, death zoom,
///   spectator and the map-select overview alike).
/// \pre When `map.skybox.sun` has a value: its azimuth and elevation are finite and its `color`,
///   `intensity` and `ambient` are finite and not negative.
/// \detail `k_neutral_scene_light` when `map.sky_color` is set and when
///   `map.skybox.sun` is empty. Otherwise `direction = sunDirection(*map.skybox.sun)`
///   (render/sky.hpp), `key = sun.color * sun.intensity` per channel and `ambient = (sun.ambient,
///   sun.ambient, sun.ambient)`, whatever the sun's diameter (0 included), `map.skybox.face_size`
///   and `map.skybox.stars`. So a white sun with intensity 1 and ambient 1 differs from the
///   neutral light in its direction alone; intensity 0 leaves the ambient part only; nothing is
///   clamped. Pure.
[[nodiscard]] SceneLight sceneLight(GameMap const& map);

/// \brief The light factor terrain.frag and structure.frag multiply a surface colour with, before
///   local lights: the written definition of their `light` term.
/// \pre `normal` unit; `light.direction` unit.
/// \detail Per channel `k_world_ambient_weight * light.ambient + k_world_diffuse_weight *
///   max(dot(normal, light.direction), 0) * light.key`. So a normal turned away from the light
///   gets the ambient part alone, the result is non-decreasing in `dot(normal, direction)`, and
///   with `k_neutral_scene_light` every channel equals `0.65 + 0.35 * max(dot(normal,
///   k_default_light_direction), 0)`. The shaders use this term in every mode; overview differs
///   only in having no sun shadow and no local lights. Pure.
[[nodiscard]] std::array<float, 3> worldLightAt(SceneLight const& light,
                                                std::array<float, 3> const& normal);

}  // namespace unbound::render
