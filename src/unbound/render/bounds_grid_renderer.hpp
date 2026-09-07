#pragma once

#include <SDL3/SDL.h>

#include <cstdint>

#include "src/unbound/world/map_data.hpp"
#include "src/unbound/world/play_bounds.hpp"

// Play-area boundary grid draw pass for the 3D render path (PLAN-out-of-bounds-grid).
//
// Owns one translucent graphics pipeline (terrain.vert + bounds_grid.frag) plus one vertex/index
// buffer holding the four faces of insetBounds(effectivePlayBounds(map), k_bounds_wall_inset_mm),
// spanning z from heightRangeMm(map).min - k_bounds_wall_below_mm to .max + k_bounds_wall_above_mm
// -- uploaded once at construction, since the play area is static map data. render() draws it
// after every opaque pass (structures, terrain, entities): depth test on (so terrain/structures
// occlude it correctly) but depth write off (so overlapping faces blend rather than z-fighting each
// other out), straight-alpha blend -- the same state entity_renderer.cpp's translucent pipeline
// uses.
//
// Render-layer code is untyped -- no mp-units cross into render3d.

namespace unbound::render3d {

/// \brief The boundary-grid fragment uniform block, std140-trivial (three vec4, 48 bytes): the
///   fade focus xyz plus the overview flag in w, the style colour, then
///   {grid_spacing_mm, fade_start_mm, fade_full_mm, 0}.
struct BoundsGridFragUniforms {
    float focus_pos_mm[4];
    float color[4];
    float params[4];
};
static_assert(sizeof(BoundsGridFragUniforms) == 48);

/// \brief Packs the block: focus = {x, y, z, overview ? 1 : 0}, colour copied r, g, b, a,
///   params = {style.grid_spacing_mm, k_bounds_fade_start_mm, k_bounds_fade_full_mm, 0}.
/// \detail Pure; the only place the host-side order is decided, so a gtest pins it against the
///   GLSL declaration without a GPU.
[[nodiscard]] BoundsGridFragUniforms makeBoundsGridFragUniforms(float focus_x_mm, float focus_y_mm,
                                                                float focus_z_mm, bool overview,
                                                                BoundsStyle const& style);

class BoundsGridRenderer {
   public:
    /// \brief Builds the four faces of insetBounds(effectivePlayBounds(map),
    /// k_bounds_wall_inset_mm)
    ///   from heightRangeMm(map).min - k_bounds_wall_below_mm to .max + k_bounds_wall_above_mm,
    ///   uploads them, and creates the translucent pipeline (terrain.vert + bounds_grid.frag,
    ///   cull none, depth test on, depth write off, straight-alpha blend) matching
    ///   `color_format`/`depth_format`.
    /// \pre `device` must outlive this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    BoundsGridRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                       SDL_GPUTextureFormat depth_format, GameMap const& map);
    ~BoundsGridRenderer();

    BoundsGridRenderer(BoundsGridRenderer const&) = delete;
    BoundsGridRenderer& operator=(BoundsGridRenderer const&) = delete;
    BoundsGridRenderer(BoundsGridRenderer&&) = delete;
    BoundsGridRenderer& operator=(BoundsGridRenderer&&) = delete;

    /// \brief Records the four-face draw into `pass`.
    /// \pre `pass` is already begun with a depth target; call after every opaque pass.
    /// \detail `mvp` is 16 floats, column-major (projection * view). `focus_*_mm` is the point the
    ///   fade is measured from (the ego, else the followed agent, else the camera). `overview`
    ///   replaces the distance fade with the constant k_bounds_overview_alpha (map-select camera).
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, float const mvp[16],
                float focus_x_mm, float focus_y_mm, float focus_z_mm, bool overview);

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUBuffer* m_index_buffer = nullptr;
    std::uint32_t m_index_count = 0;
    BoundsStyle m_style;
};

}  // namespace unbound::render3d
