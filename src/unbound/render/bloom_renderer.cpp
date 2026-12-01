/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bloom_renderer.hpp"

#include <cstddef>
#include <stdexcept>
#include <string>

#include "src/unbound/render/bloom_composite_frag.spv.h"
#include "src/unbound/render/bloom_downsample_frag.spv.h"
#include "src/unbound/render/bloom_upsample_frag.spv.h"
#include "src/unbound/render/fullscreen_vert.spv.h"
#include "src/unbound/render/glow_tuning.hpp"

namespace unbound::render3d {

namespace {

constexpr std::uint32_t k_fullscreen_vertex_count = 3;
constexpr std::uint32_t k_black_texel_bytes = 8;

struct PassParams {
    float params[4];
};
static_assert(sizeof(PassParams) == 16);

/// \brief Throws `std::runtime_error` carrying `what` and `SDL_GetError()`.
[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

/// \brief Creates a SPIR-V `stage` shader (entrypoint `main`) from `code`/`code_len` with the
/// given uniform-buffer and sampler counts.
/// \detail Throws `std::runtime_error` when SDL cannot create it.
SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len,
                            Uint32 num_uniform_buffers, Uint32 num_samplers) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;
    info.num_samplers = num_samplers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader (bloom) failed");
    return shader;
}

/// \brief Creates the fullscreen-triangle pipeline for `vert`/`frag` into one colour target of
/// `target_format`, no culling and no depth; `additive` blends source plus destination.
/// \detail Throws `std::runtime_error` when SDL cannot create it.
SDL_GPUGraphicsPipeline* createFullscreenPipeline(SDL_GPUDevice* device, SDL_GPUShader* vert,
                                                  SDL_GPUShader* frag,
                                                  SDL_GPUTextureFormat target_format,
                                                  bool additive) {
    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = target_format;
    if (additive) {
        color_target.blend_state.enable_blend = true;
        color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
        color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.depth_stencil_state.enable_depth_test = false;
    pipe.depth_stencil_state.enable_depth_write = false;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.has_depth_stencil_target = false;
    SDL_GPUGraphicsPipeline* pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);
    if (pipeline == nullptr) fail("SDL_CreateGPUGraphicsPipeline (bloom) failed");
    return pipeline;
}

/// \brief Creates a single-level 2D `k_scene_color_format` texture of `width` x `height` with
/// `usage`; null when SDL cannot create it.
SDL_GPUTexture* createLevelTexture(SDL_GPUDevice* device, std::uint32_t width, std::uint32_t height,
                                   SDL_GPUTextureUsageFlags usage) {
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = k_scene_color_format;
    info.usage = usage;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(device, &info);
}

/// \brief Records one fullscreen-triangle pass into `target` with `pipeline`, sampling `source`
/// and pushing `params` as fragment uniforms; `load_op` other than load cycles the target.
void drawFullscreen(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* target, SDL_GPULoadOp load_op,
                    SDL_GPUGraphicsPipeline* pipeline, SDL_GPUTextureSamplerBinding const& source,
                    PassParams const& params) {
    SDL_GPUColorTargetInfo target_info = {};
    target_info.texture = target;
    target_info.load_op = load_op;
    target_info.store_op = SDL_GPU_STOREOP_STORE;
    target_info.cycle = load_op != SDL_GPU_LOADOP_LOAD;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &target_info, 1, nullptr);
    SDL_BindGPUGraphicsPipeline(pass, pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, &source, 1);
    SDL_PushGPUFragmentUniformData(cmd, 0, &params, sizeof(params));
    SDL_DrawGPUPrimitives(pass, k_fullscreen_vertex_count, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
}

/// \brief The pass parameters for sampling `source`: its texel size and `threshold`.
PassParams texelParams(render::BloomMipSize const& source, float threshold) {
    return PassParams{{1.0f / static_cast<float>(source.width),
                       1.0f / static_cast<float>(source.height), threshold, 0.0f}};
}

}  // namespace

BloomRenderer::BloomRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat output_format)
    : m_device(device) {
    SDL_GPUShader* vert =
        createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_fullscreen_vert_spv,
                     k_fullscreen_vert_spv_len, /*num_uniform_buffers=*/0, /*num_samplers=*/0);
    SDL_GPUShader* downsample_frag = createShader(
        device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_bloom_downsample_frag_spv,
        k_bloom_downsample_frag_spv_len, /*num_uniform_buffers=*/1, /*num_samplers=*/1);
    SDL_GPUShader* upsample_frag =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_bloom_upsample_frag_spv,
                     k_bloom_upsample_frag_spv_len, /*num_uniform_buffers=*/1, /*num_samplers=*/1);
    SDL_GPUShader* composite_frag =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_bloom_composite_frag_spv,
                     k_bloom_composite_frag_spv_len, /*num_uniform_buffers=*/1, /*num_samplers=*/2);

    m_downsample_pipeline =
        createFullscreenPipeline(device, vert, downsample_frag, k_scene_color_format, false);
    m_upsample_pipeline =
        createFullscreenPipeline(device, vert, upsample_frag, k_scene_color_format, true);
    m_composite_pipeline =
        createFullscreenPipeline(device, vert, composite_frag, output_format, false);
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, downsample_frag);
    SDL_ReleaseGPUShader(device, upsample_frag);
    SDL_ReleaseGPUShader(device, composite_frag);

    SDL_GPUSamplerCreateInfo sampler_info = {};
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    m_sampler = SDL_CreateGPUSampler(device, &sampler_info);
    if (m_sampler == nullptr) fail("SDL_CreateGPUSampler (bloom) failed");

    m_black_texture = createLevelTexture(device, 1, 1, SDL_GPU_TEXTUREUSAGE_SAMPLER);
    if (m_black_texture == nullptr) fail("SDL_CreateGPUTexture (bloom black) failed");
    SDL_GPUTransferBufferCreateInfo transfer_info = {};
    transfer_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    transfer_info.size = k_black_texel_bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &transfer_info);
    if (transfer == nullptr) fail("SDL_CreateGPUTransferBuffer (bloom black) failed");
    auto* mapped = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device, transfer, false));
    if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer (bloom black) failed");
    for (std::uint32_t i = 0; i < k_black_texel_bytes; ++i) mapped[i] = 0;
    SDL_UnmapGPUTransferBuffer(device, transfer);
    SDL_GPUCommandBuffer* upload_cmd = SDL_AcquireGPUCommandBuffer(device);
    if (upload_cmd == nullptr) fail("SDL_AcquireGPUCommandBuffer (bloom black) failed");
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(upload_cmd);
    SDL_GPUTextureTransferInfo src = {};
    src.transfer_buffer = transfer;
    src.pixels_per_row = 1;
    src.rows_per_layer = 1;
    SDL_GPUTextureRegion dst = {};
    dst.texture = m_black_texture;
    dst.w = 1;
    dst.h = 1;
    dst.d = 1;
    SDL_UploadToGPUTexture(copy, &src, &dst, false);
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(upload_cmd);
    SDL_ReleaseGPUTransferBuffer(device, transfer);
}

BloomRenderer::~BloomRenderer() {
    if (m_device == nullptr) return;
    releaseLevels();
    if (m_black_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_black_texture);
    if (m_sampler != nullptr) SDL_ReleaseGPUSampler(m_device, m_sampler);
    if (m_composite_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_composite_pipeline);
    }
    if (m_upsample_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_upsample_pipeline);
    }
    if (m_downsample_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_downsample_pipeline);
    }
}

void BloomRenderer::releaseLevels() {
    for (SDL_GPUTexture* level : m_levels) SDL_ReleaseGPUTexture(m_device, level);
    m_levels.clear();
    m_level_sizes.clear();
}

bool BloomRenderer::ensureLevels(std::vector<render::BloomMipSize> const& chain) {
    if (chain == m_level_sizes && m_levels.size() == chain.size()) return true;
    releaseLevels();
    for (render::BloomMipSize const& size : chain) {
        SDL_GPUTexture* level =
            createLevelTexture(m_device, static_cast<std::uint32_t>(size.width),
                               static_cast<std::uint32_t>(size.height),
                               SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER);
        if (level == nullptr) {
            releaseLevels();
            return false;
        }
        m_levels.push_back(level);
    }
    m_level_sizes = chain;
    return true;
}

SDL_GPUTexture* BloomRenderer::renderBloom(SDL_GPUCommandBuffer* cmd, SDL_GPUTexture* scene_hdr,
                                           std::uint32_t width, std::uint32_t height) {
    m_level_count = 0;
    std::vector<render::BloomMipSize> const chain =
        render::bloomMipChain(static_cast<int>(width), static_cast<int>(height));
    if (chain.empty() || !ensureLevels(chain)) return nullptr;

    std::size_t const count = chain.size();
    render::BloomMipSize const scene_size{static_cast<int>(width), static_cast<int>(height)};
    for (std::size_t i = 0; i < count; ++i) {
        bool const first = i == 0;
        SDL_GPUTextureSamplerBinding const source{first ? scene_hdr : m_levels[i - 1], m_sampler};
        PassParams const params = texelParams(first ? scene_size : chain[i - 1],
                                              first ? render::k_bloom_threshold : 0.0f);
        drawFullscreen(cmd, m_levels[i], SDL_GPU_LOADOP_DONT_CARE, m_downsample_pipeline, source,
                       params);
    }
    for (std::size_t i = count - 1; i > 0; --i) {
        SDL_GPUTextureSamplerBinding const source{m_levels[i], m_sampler};
        drawFullscreen(cmd, m_levels[i - 1], SDL_GPU_LOADOP_LOAD, m_upsample_pipeline, source,
                       texelParams(chain[i], 0.0f));
    }
    m_level_count = static_cast<int>(count);
    return m_levels.front();
}

void BloomRenderer::composite(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                              SDL_GPUTexture* scene_hdr, SDL_GPUTexture* bloom, float bloom_gain) {
    SDL_GPUTextureSamplerBinding const bindings[2] = {
        {scene_hdr, m_sampler}, {bloom != nullptr ? bloom : m_black_texture, m_sampler}};
    PassParams const params{{bloom_gain, 0.0f, 0.0f, 0.0f}};
    SDL_BindGPUGraphicsPipeline(pass, m_composite_pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, bindings, 2);
    SDL_PushGPUFragmentUniformData(cmd, 0, &params, sizeof(params));
    SDL_DrawGPUPrimitives(pass, k_fullscreen_vertex_count, 1, 0, 0);
}

int BloomRenderer::levelCount() const { return m_level_count; }

}  // namespace unbound::render3d
