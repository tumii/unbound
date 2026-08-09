#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/unbound/world/map_data.hpp"

// Terrain draw pass for the 3D render path.
//
// Owns the terrain graphics pipeline plus one vertex + one index GPU buffer
// holding every chunk from buildTerrainChunks(map), uploaded once at
// construction. render() records the per-chunk indexed draws into a caller-
// provided render pass (the GpuContext owns the pass/depth lifecycle).
//
// Render-layer code is untyped -- no mp-units cross into render3d
// (GUIDELINES.md); this speaks only SDL and plain numbers.

namespace unbound::render3d {

class TerrainRenderer {
   public:
    // Builds the terrain mesh from `map`, uploads it to GPU buffers, and
    // creates the graphics pipeline matching `color_format` (the swapchain
    // format) and `depth_format` (the GpuContext depth texture format). The
    // shaders are the embedded terrain.vert/.frag SPIR-V. Throws
    // std::runtime_error on any GPU-object creation failure. `device` must
    // outlive this renderer.
    TerrainRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                    SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~TerrainRenderer();

    TerrainRenderer(TerrainRenderer const&) = delete;
    TerrainRenderer& operator=(TerrainRenderer const&) = delete;
    TerrainRenderer(TerrainRenderer&&) = delete;
    TerrainRenderer& operator=(TerrainRenderer&&) = delete;

    // Records the terrain draws into `pass` (already begun by the caller with a
    // depth target). `mvp` is 16 floats, column-major (projection * view, as
    // laid out by camera3d.hpp -- upload-ready). `camera_pos_mm` is the camera
    // world position in millimetres (x, y, z), used for distance fog. Pushes
    // the vertex + fragment uniforms on `cmd`, binds the pipeline/buffers, and
    // issues one indexed draw per chunk. `overview` selects the shadeless
    // grayscale-by-height, fog-free look for the map-select camera.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview = false);

   private:
    // A contiguous index range within the shared buffers, drawn with a base
    // vertex offset (chunk indices are chunk-local; see terrain_mesh.hpp).
    struct ChunkDraw {
        std::uint32_t first_index = 0;
        std::uint32_t num_indices = 0;
        std::int32_t vertex_offset = 0;
    };

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::vector<ChunkDraw> m_chunks;

    // Min/max terrain height in millimetres, passed to the fragment shader for
    // the height palette (computed once from the map at construction).
    float m_min_height_mm = 0.0f;
    float m_max_height_mm = 0.0f;
};

}  // namespace unbound::render3d
