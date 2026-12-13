/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <vector>

#include "src/unbound/render/glow.hpp"

// The 3D bloom chain: a bright-pass/downsample over the HDR scene target into a chain of levels,
// each half the size of the one before, from a quarter of the window (render/glow.hpp
// bloomMipChain), an additive tent upsample back up to level 0, and the fullscreen composite
// `clamp(scene + bloom * gain, 0, 1)` into the output target. Every level is its own texture,
// never a mip of one texture, so no pass samples the texture it renders into.
// GpuContext owns one; this file does not include gpu_context.hpp (it takes the output format as a
// parameter) so the two do not cycle.
//
// Render-layer code is untyped -- no mp-units cross into render3d (GUIDELINES.md).

namespace unbound::render3d {

/// \brief Format of the HDR scene target and every bloom level: every scene pipeline is built
///   against it, never against the swapchain format.
inline constexpr SDL_GPUTextureFormat k_scene_color_format =
    SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

/// \todo ISSUE 26-09-29-17 Debris, disc glow and bloom test/doc gaps
class BloomRenderer {
   public:
    /// \brief Creates the downsample, upsample (additive) and composite pipelines, the linear
    ///   clamp sampler and a 1x1 black texture. The composite pipeline targets `output_format`
    ///   (the swapchain format).
    /// \pre `device` outlives this renderer.
    /// \throws std::runtime_error on any GPU-object creation failure.
    BloomRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat output_format);
    ~BloomRenderer();

    BloomRenderer(BloomRenderer const&) = delete;
    BloomRenderer& operator=(BloomRenderer const&) = delete;
    BloomRenderer(BloomRenderer&&) = delete;
    BloomRenderer& operator=(BloomRenderer&&) = delete;

    /// \brief Records the bright-pass/downsample and upsample passes over `scene_hdr`
    ///   (`width` x `height`, format k_scene_color_format) into `cmd`, outside any render pass.
    ///   Returns the level-0 texture holding the bloom, or nullptr when
    ///   `render::bloomMipChain(width, height)` is empty (nothing recorded).
    /// \detail Level textures are (re)created when the chain for this size differs from the last
    ///   one. Level 0 uses threshold `k_bloom_threshold` per tap; later levels pass through. The
    ///   upsample then adds each level, tent-filtered, onto the next larger one, so level 0 ends
    ///   up holding the sum of every level. Returns nullptr (nothing recorded) as well when a
    ///   level texture cannot be created.
    SDL_GPUTexture* renderBloom(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene_hdr,
                                std::uint32_t width, std::uint32_t height);

    /// \brief Draws the fullscreen composite into `pass` (already begun on the output target):
    ///   `clamp(scene + bloom * bloom_gain, 0, 1)`, alpha 1. `bloom == nullptr` uses the black
    ///   texture.
    /// \detail The scene is read texel-exact at each output pixel, so `pass`'s target must be
    ///   the scene's size.
    void composite(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass, SDL_GPUTexture* scene_hdr,
                   SDL_GPUTexture* bloom, float bloom_gain);

    /// \brief Number of levels of the most recent renderBloom call (0 if it recorded nothing).
    [[nodiscard]] int levelCount() const;

   private:
    /// \brief Makes `m_levels` hold one k_scene_color_format texture per entry of `chain`,
    ///   recreating all of them when `chain` differs from the sizes they were made for.
    /// \detail Returns false (and holds no levels) when a texture cannot be created.
    bool ensureLevels(std::vector<render::BloomMipSize> const& chain);

    /// \brief Releases every level texture and forgets their sizes.
    void releaseLevels();

    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUGraphicsPipeline* m_downsample_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_upsample_pipeline = nullptr;
    SDL_GPUGraphicsPipeline* m_composite_pipeline = nullptr;
    SDL_GPUSampler* m_sampler = nullptr;
    SDL_GPUTexture* m_black_texture = nullptr;
    std::vector<render::BloomMipSize> m_level_sizes;
    std::vector<SDL_GPUTexture*> m_levels;
    int m_level_count = 0;
};

}  // namespace unbound::render3d
