/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/shadow_map.hpp"

#include <stdexcept>
#include <string>

#include "src/unbound/render/depth_convention.hpp"

namespace unbound::render3d {

namespace {

/// \brief Throws std::runtime_error naming `what` and SDL's last error.
[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

constexpr SDL_GPUTextureUsageFlags k_shadow_usage =
    SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;

}  // namespace

ShadowMap::ShadowMap(SDL_GPUDevice* device) : m_device(device) {
    if (!SDL_GPUTextureSupportsFormat(device, k_depth_format, SDL_GPU_TEXTURETYPE_2D,
                                      k_shadow_usage)) {
        throw std::runtime_error("shadow map: depth format cannot be a sampled depth target");
    }
    SDL_GPUSamplerCreateInfo info = {};
    info.min_filter = SDL_GPU_FILTER_LINEAR;
    info.mag_filter = SDL_GPU_FILTER_LINEAR;
    info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    info.enable_compare = true;
    info.compare_op = SDL_GPU_COMPAREOP_GREATER_OR_EQUAL;
    m_sampler = SDL_CreateGPUSampler(device, &info);
    if (m_sampler == nullptr) fail("SDL_CreateGPUSampler (shadow) failed");
    try {
        render(1, [](SDL_GPUCommandBuffer*, SDL_GPURenderPass*) {});
    } catch (...) {
        SDL_ReleaseGPUSampler(device, m_sampler);
        throw;
    }
}

ShadowMap::~ShadowMap() {
    if (m_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_texture);
    if (m_sampler != nullptr) SDL_ReleaseGPUSampler(m_device, m_sampler);
}

void ShadowMap::render(std::uint32_t size,
                       std::function<void(SDL_GPUCommandBuffer*, SDL_GPURenderPass*)> const& draw) {
    SDL_GPUTextureCreateInfo tex_info = {};
    tex_info.type = SDL_GPU_TEXTURETYPE_2D;
    tex_info.format = k_depth_format;
    tex_info.usage = k_shadow_usage;
    tex_info.width = size;
    tex_info.height = size;
    tex_info.layer_count_or_depth = 1;
    tex_info.num_levels = 1;
    tex_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    SDL_GPUTexture* texture = SDL_CreateGPUTexture(m_device, &tex_info);
    if (texture == nullptr) fail("SDL_CreateGPUTexture (shadow) failed");

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(m_device);
    if (cmd == nullptr) {
        SDL_ReleaseGPUTexture(m_device, texture);
        fail("SDL_AcquireGPUCommandBuffer (shadow) failed");
    }
    SDL_GPUDepthStencilTargetInfo depth = {};
    depth.texture = texture;
    depth.clear_depth = k_depth_clear;
    depth.load_op = SDL_GPU_LOADOP_CLEAR;
    depth.store_op = SDL_GPU_STOREOP_STORE;
    depth.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, nullptr, 0, &depth);
    if (pass == nullptr) {
        SDL_CancelGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTexture(m_device, texture);
        fail("SDL_BeginGPURenderPass (shadow) failed");
    }
    draw(cmd, pass);
    SDL_EndGPURenderPass(pass);
    if (!SDL_SubmitGPUCommandBuffer(cmd)) {
        SDL_ReleaseGPUTexture(m_device, texture);
        fail("SDL_SubmitGPUCommandBuffer (shadow) failed");
    }
    if (m_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_texture);
    m_texture = texture;
}

}  // namespace unbound::render3d
