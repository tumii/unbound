/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include <SDL3/SDL.h>

#include <cstdint>
#include <functional>

#include "src/unbound/render/shadow_fit.hpp"

// A map's sun shadow map on the GPU: one depth texture drawn once when the map loads, and the
// comparison sampler a fragment reads it through. render/shadow_fit.hpp decides where the map
// lies, its size and how a fragment's lookup is biased; this file only owns the GPU objects.

namespace unbound::render3d {

/// \todo ISSUE 26-12-20-05 Wall shadows on the cave plaza have a staircase edge with dotted streaks
/// \brief What a pass that reads the sun shadow map binds and pushes: the texture and its
///   comparison sampler (fragment sampler slot 0) and the shadow part of its `FragParams`.
struct ShadowBinding {
    SDL_GPUTexture* texture = nullptr;
    SDL_GPUSampler* sampler = nullptr;
    render::ShadowFragUniforms uniforms{};
};

/// \todo ISSUE 26-11-23-06 Sunlit tilted faces show fine stripes
/// \brief A map's sun shadow map on the GPU: a depth texture drawn once and its sampler.
class ShadowMap {
   public:
    /// \brief Creates the comparison sampler (linear min and mag filter, clamp to edge on u and v,
    ///   compare `SDL_GPU_COMPAREOP_GREATER_OR_EQUAL`) and a 1 x 1 depth texture of
    ///   `k_depth_format` cleared to `k_depth_clear`.
    /// \pre `device` outlives this object.
    /// \throws std::runtime_error when the depth format cannot be both a depth target and
    ///   sampled, or on any GPU-object failure.
    explicit ShadowMap(SDL_GPUDevice* device);
    ~ShadowMap();

    ShadowMap(ShadowMap const&) = delete;
    ShadowMap& operator=(ShadowMap const&) = delete;
    ShadowMap(ShadowMap&&) = delete;
    ShadowMap& operator=(ShadowMap&&) = delete;

    /// \brief Draws the map: replaces the texture by one of `size` x `size` texels, clears it to
    ///   `k_depth_clear` and runs `draw` inside a pass whose only target is that texture, on a
    ///   command buffer of its own, submitted before returning.
    /// \pre `size >= 1`; called outside any pass of another command buffer.
    /// \detail `draw` records depth-only draws whose clip depth rises toward the light; with the
    ///   pipelines' `k_depth_compare_op` the texture then holds, per texel, the depth nearest the
    ///   light. An empty `draw` leaves every texel at `k_depth_clear`.
    /// \throws std::runtime_error on any GPU-object failure; the previous texture is kept then.
    void render(std::uint32_t size,
                std::function<void(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)> const& draw);

    /// \brief The current depth texture (1 x 1 until `render` replaced it); never null.
    [[nodiscard]] SDL_GPUTexture* texture() const { return m_texture; }

    /// \brief The comparison sampler the texture is read through; never null.
    [[nodiscard]] SDL_GPUSampler* sampler() const { return m_sampler; }

   private:
    SDL_GPUDevice* m_device = nullptr;
    SDL_GPUTexture* m_texture = nullptr;
    SDL_GPUSampler* m_sampler = nullptr;
};

}  // namespace unbound::render3d
