/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <optional>
#include <vector>

#include "src/unbound/render/camera3d.hpp"
#include "src/unbound/render/sky.hpp"
#include "src/unbound/world/map_data.hpp"

// A map's static skybox for the 3D render path: a real SDL_GPU cube texture,
// drawn as the far background before the star field and terrain, with the
// map's sun as a disc in the same pass (depth test
// and write both off, so it never occludes anything and nothing needs to
// occlude it).
//
// map_compile_lib's bakeSkybox (world/map_compile_lib.hpp) bakes each face
// with its own (normal, right, up) basis, independent of the real cubemap
// hardware's own face/uv-selection formula (which ties a cube face's "row"
// to whichever of the OTHER two world axes the hardware convention happens
// to pick -- for a z-up world that is world Y on the +-X faces and world Z
// on the +-Y/+-Z faces, an asymmetry baked into every cubemap implementation,
// not a bug here). SkyboxRenderer's upload step (buildFaceUploadBuffer, pure
// and gtest-able without a GPU device) re-indexes each face's pixels with a
// small, exact, per-face 2D permutation (identity is never it on the +-X
// faces; +-Y and +-Z alternate identity/180-degree rotation) so that a plain
// "position IS the sample direction" vertex/fragment pair (shaders/
// skybox.vert, shaders/skybox.frag) samples the hardware-native cube
// texture (the real Vulkan/SDL_GPU cube face-selection table, texel row 0 =
// top) and reproduces bakeSkybox's intended face content exactly. See
// skybox_renderer.cpp's buildFaceUploadBuffer for the derivation comment.
//
// Render-layer code is untyped -- no mp-units cross into render3d
// (GUIDELINES.md); this speaks only SDL and camera3d's plain-double math.

namespace unbound::render3d {

/// \brief Re-indexes one face_size x face_size RGBA8 face from `Skybox::rgba`'s bake-time layout
///   into the layout a literal "position IS the cube sample direction" hardware cubemap expects.
/// \pre `src.size() == face_size * face_size * 4`; `face_index` is in [0, 6).
/// \detail Pure. `face_index` follows the `Skybox` struct's own order (+X,-X,+Y,-Y,+Z,-Z). The
///   permutation per face (destination (row, col) as a function of the source (row, col), 0-based,
///   N = face_size): +X (N-1-col, row); -X (col, N-1-row); +Y 180-degree rotation
///   (N-1-row, N-1-col); -Y identity (row, col); +Z identity (row, col); -Z 180-degree rotation
///   (N-1-row, N-1-col).
[[nodiscard]] std::vector<std::uint8_t> buildFaceUploadBuffer(std::vector<std::uint8_t> const& src,
                                                              std::uint32_t face_size,
                                                              int face_index);

class SkyboxRenderer {
   public:
    /// \brief Uploads `skybox` as an SDL_GPU_TEXTURETYPE_CUBE texture (re-indexed per face via
    ///   `buildFaceUploadBuffer`) and creates the graphics pipeline matching `color_format` (the
    ///   swapchain format) and `depth_format` (the GpuContext depth texture format). The shaders
    ///   are the embedded skybox.vert/.frag SPIR-V.
    /// \pre `device` must outlive this renderer; `skybox.face_size > 0` and
    ///   `skybox.rgba.size() == 6 * face_size * face_size * 4`.
    /// \throws std::runtime_error on any GPU-object creation failure.
    SkyboxRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                   SDL_GPUTextureFormat depth_format, Skybox const& skybox);
    ~SkyboxRenderer();

    SkyboxRenderer(SkyboxRenderer const&) = delete;
    SkyboxRenderer& operator=(SkyboxRenderer const&) = delete;
    SkyboxRenderer(SkyboxRenderer&&) = delete;
    SkyboxRenderer& operator=(SkyboxRenderer&&) = delete;

    /// \brief Draws the cube around the camera and, with `sun`, a round disc of `sun->color` where
    ///   the view direction lies within the sun's angular radius of `sun->direction`.
    /// \pre `pass` is already begun by the caller with a depth target. `sun->direction`, when set,
    ///   is a unit vector.
    /// \detail `view_rotation` is the camera's rotation only (translation stripped), `projection`
    ///   the active projection. Depth test and write are both off, so this never occludes
    ///   anything drawn later in the same pass and nothing drawn earlier occludes it either; call
    ///   first, before the stars, terrain and entities. The disc's edge is smoothed over about one
    ///   pixel; without `sun` the frame equals the cube alone.
    void render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, Mat4 const& view_rotation,
                Mat4 const& projection, std::optional<render::SunDisc> const& sun);

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_pipeline = nullptr;
    SDL_GPUBuffer* m_vertex_buffer = nullptr;
    SDL_GPUTexture* m_texture = nullptr;
    SDL_GPUSampler* m_sampler = nullptr;
    std::uint32_t m_vertex_count = 0;
};

}  // namespace unbound::render3d
