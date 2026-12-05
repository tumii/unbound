/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/unbound/render/camera3d.hpp"

// Fixed star field for the 3D render path: a relative-speed cue against the
// terrain/entities, not a simulated sky.
//
// ~k_star_count fixed pseudo-random unit directions (generateStarDirections,
// a pure function so it's gtest-able without a GPU device), uploaded once as
// a vertex buffer and drawn SDL_GPU_PRIMITIVETYPE_POINTLIST. The vertex
// shader (shaders/star.vert) places each point at camera_position +
// direction * k_star_distance_mm (the distance constant lives in the
// shader, documented there) -- translating the camera never moves a star,
// only rotating it does, exactly a skybox's parallax-free convention.
// The fragment stage writes white at the star level's alpha and the pipeline
// alpha-blends the points over the sky.
// Depth test stays ON (terrain/entities occlude stars naturally) but write
// is OFF (stars never occlude each other in a meaningful way, and skip the
// cost).
//
// Render-layer code is untyped -- no mp-units cross into render3d
// (GUIDELINES.md); this speaks only SDL and camera3d's plain-double math.

namespace unbound::render3d {

/// \brief Number of fixed star directions.
inline constexpr int k_star_count = 400;

/// \brief Deterministic seed for the star field -- fixed so the field is identical across runs
///   and machines (no wall-clock/RNG-from-time).
inline constexpr std::uint32_t k_star_seed = 1337;

/// \brief Pure direction generator: `count` unit vectors from a `std::mt19937` seeded with `seed`,
///   uniform over the upper hemisphere plus a little below the horizon (terrain occludes the true
///   lower hemisphere, so sampling it would be wasted density).
/// \detail Deterministic: the same seed produces the same sequence on every call.
[[nodiscard]] std::vector<Vec3> generateStarDirections(std::uint32_t seed, int count);

class StarRenderer {
   public:
    /// \brief Generates the fixed star field (`generateStarDirections(k_star_seed,
    ///   k_star_count)`), uploads it to a GPU vertex buffer, and creates the point-list graphics
    ///   pipeline matching `color_format` (the swapchain format) and `depth_format` (the
    ///   GpuContext depth texture format). The shaders are the embedded star.vert/.frag SPIR-V.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    StarRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                 SDL_GPUTextureFormat depth_format);
    ~StarRenderer();

    StarRenderer(StarRenderer const&) = delete;
    StarRenderer& operator=(StarRenderer const&) = delete;
    StarRenderer(StarRenderer&&) = delete;
    StarRenderer& operator=(StarRenderer&&) = delete;

    /// \brief Records the star draw into `pass`.
    /// \pre `pass` is already begun by the caller with a depth target. Call FIRST, before
    ///   terrain/entities, so it never occludes anything drawn later in the same pass (depth write
    ///   is off regardless, but drawing first keeps the ordering intent obvious).
    /// \detail `view_proj` is 16 floats, column-major (projection * view, camera3d.hpp --
    ///   upload-ready). `camera_x_mm`/`camera_y_mm`/`camera_z_mm` is the active camera's world
    ///   position in millimetres. `level` is the weight each star is blended over the sky with
    ///   (`render::starLevel`): clamped to [0, 1]; at 0 or below, and for a NaN, nothing is drawn;
    ///   at 1 the points are opaque white.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const view_proj[16],
                float camera_x_mm, float camera_y_mm, float camera_z_mm, float level);

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    std::uint32_t m_star_count = 0;
};

}  // namespace unbound::render3d
