#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "src/unbound/world/map_data.hpp"

// Structure draw pass for the 3D render path.
//
// Owns the structure graphics pipeline plus one vertex + one index GPU buffer
// holding the whole buildStructureMesh(map) (structures are few -- no chunking),
// uploaded once at construction. render() records a single indexed draw into a
// caller-provided render pass. Shares the terrain vertex shader and the same
// FragUniforms layout as TerrainRenderer; the fragment shader is structure.frag
// (terrain palette/light/fog, no grid lines yet).
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

class StructureRenderer {
   public:
    /// \brief Builds the structure mesh from `map`, uploads it, and creates the pipeline matching
    ///   `color_format`/`depth_format`. A map with no structures yields an empty renderer whose
    ///   render() is a no-op.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object failure.
    StructureRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                      SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~StructureRenderer();

    StructureRenderer(StructureRenderer const&) = delete;
    StructureRenderer& operator=(StructureRenderer const&) = delete;
    StructureRenderer(StructureRenderer&&) = delete;
    StructureRenderer& operator=(StructureRenderer&&) = delete;

    /// \brief Records the structure draw into `pass`.
    /// \detail `mvp` is 16 floats, column-major (projection * view). `camera_x_mm`/`camera_y_mm`/
    ///   `camera_z_mm` is the camera world position for fog. `overview` selects the shadeless
    ///   grayscale-by-height, fog-free look for the map-select camera (matches TerrainRenderer).
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview = false);

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::uint32_t m_index_count = 0;

    // Terrain height range in mm, for the shared height palette (from the map).
    float m_min_height_mm = 0.0f;
    float m_max_height_mm = 0.0f;
};

}  // namespace unbound::render3d
