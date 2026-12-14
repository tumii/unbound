/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

// The scene pass's depth convention (reversed Z, render/camera3d.hpp projectionMatrix): the depth
// format, the compare op and the clear value every depth-testing scene pipeline and GpuContext
// share. A leaf: SDL's enums only.
namespace unbound::render3d {

/// \brief Depth format for the scene pass. D32_FLOAT is broadly supported and matches the pipeline
///   created by TerrainRenderer. Exposed so scene pipelines can be built against the same format
///   the GpuContext clears each frame.
inline constexpr SDL_GPUTextureFormat k_depth_format = SDL_GPU_TEXTUREFORMAT_D32_FLOAT;

/// \brief The scene pass's depth compare (reversed Z, render/camera3d.hpp projectionMatrix): a
///   fragment passes when its depth is GREATER than the stored one, since a larger depth is
///   nearer. Every depth-testing scene pipeline uses it.
inline constexpr SDL_GPUCompareOp k_depth_compare_op = SDL_GPU_COMPAREOP_GREATER;

/// \brief The value the scene pass clears depth to: 0, the far plane under reversed Z.
inline constexpr float k_depth_clear = 0.0f;

/// \brief Whether the depth-testing scene pipelines clip fragments outside the [near, far] depth
///   range (true) or clamp their depth into it (false, SDL's default
///   `SDL_GPURasterizerState::enable_depth_clip`). Shadow-map pipelines always clamp.
/// \detail Under clamp, a fragment nearer than the near plane gets depth 1 (the nearest), so among
///   several such fragments the first one drawn wins. Under clip it is not drawn.
inline constexpr bool k_depth_clip = false;

}  // namespace unbound::render3d
