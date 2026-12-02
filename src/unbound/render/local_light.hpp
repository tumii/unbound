/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <array>
#include <cstddef>

#include "unbound/common/types.hpp"

// A point light the 3D view adds to terrain and structures, and the fragment uniform block the
// terrain and structure shaders read the frame's lights from. Data only.
namespace unbound::render {

/// \brief The most local lights one frame draws: the array size of `LocalLightFragUniforms` and of
///   the shaders' `LocalLights` block. 128 lights of two vec4 fill exactly SDL's 4096-byte uniform
///   section.
inline constexpr std::size_t k_max_local_lights = 128;
/// \brief The default of `FrameScene::local_lights`.
inline constexpr int k_local_lights_default = 32;

/// \brief A point light without shadow: a fragment within `radius_mm` of `position_mm` (world mm)
///   receives `color` (rgb times intensity, channels may exceed 1) times a falloff and a facing
///   weight (`localLightAt`).
struct LocalLight {
    Vec3d position_mm{};
    double radius_mm = 0.0;
    std::array<float, 3> color{};
};

/// \brief The fragment uniform block terrain.frag reads at slot 3 and structure.frag at slot 2,
///   std140-trivial (256 vec4, 4096 bytes).
/// \detail `position_radius[i]` = position in world mm (xyz) and radius in mm (w); `color[i]` =
///   (r, g, b, 0). The lights are entries `0 .. n-1`, each with radius > 0; every entry at or past
///   `n` is all zero, so the first radius <= 0 ends the list. There is no count field.
struct LocalLightFragUniforms {
    float position_radius[k_max_local_lights][4];
    float color[k_max_local_lights][4];
};
static_assert(sizeof(LocalLightFragUniforms) == 4096);

}  // namespace unbound::render
