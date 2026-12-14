/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/star_renderer.hpp"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <random>
#include <stdexcept>
#include <string>

#include "src/unbound/render/depth_convention.hpp"
#include "src/unbound/render/star_frag.spv.h"
#include "src/unbound/render/star_vert.spv.h"

namespace unbound::render3d {

namespace {

// One vertex: a fixed unit direction (world space). The vertex shader turns
// this into a world position at draw time (star.vert).
struct StarVertex {
    float direction[3];
};

// std140 uniform block matching star.vert's VertParams -- mat4 then vec4, no
// vec3-straddling scalars, so no padding surprises.
struct VertUniforms {
    float view_proj[16];     // column-major, upload-ready (camera3d.hpp)
    float camera_pos_mm[4];  // xyz: camera position; w: star level
};

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len,
                            Uint32 num_uniform_buffers) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

}  // namespace

std::vector<Vec3> generateStarDirections(std::uint32_t seed, int count) {
    std::vector<Vec3> directions;
    if (count <= 0) return directions;
    directions.reserve(static_cast<std::size_t>(count));

    std::mt19937 rng(seed);
    std::uniform_real_distribution<double> theta_dist(0.0, 2.0 * std::numbers::pi_v<double>);
    // z (the world-up component) uniform over [k_min_z, 1.0]: uniform-in-z
    // sampling is uniform over the spherical cap's solid angle (standard
    // sphere-point-picking identity), covering the whole upper hemisphere
    // plus a little below the horizon.
    constexpr double k_min_z = -0.15;
    std::uniform_real_distribution<double> z_dist(k_min_z, 1.0);

    for (int i = 0; i < count; ++i) {
        double const z = z_dist(rng);
        double const theta = theta_dist(rng);
        double const r = std::sqrt(std::max(0.0, 1.0 - z * z));
        directions.push_back(Vec3{r * std::cos(theta), r * std::sin(theta), z});
    }
    return directions;
}

StarRenderer::StarRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                           SDL_GPUTextureFormat depth_format)
    : m_device(device) {
    std::vector<Vec3> const directions = generateStarDirections(k_star_seed, k_star_count);
    m_star_count = static_cast<std::uint32_t>(directions.size());

    std::vector<StarVertex> vertices;
    vertices.reserve(directions.size());
    for (Vec3 const& d : directions) {
        vertices.push_back(StarVertex{
            {static_cast<float>(d.x), static_cast<float>(d.y), static_cast<float>(d.z)}});
    }

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(StarVertex));
    if (vertex_bytes == 0) fail("StarRenderer: empty star field");

    SDL_GPUBufferCreateInfo vbuf_info = {};
    vbuf_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vbuf_info.size = vertex_bytes;
    m_vertex_buffer = SDL_CreateGPUBuffer(device, &vbuf_info);
    if (m_vertex_buffer == nullptr) fail("SDL_CreateGPUBuffer (vertex) failed");

    // One transfer buffer, one upload -- no index buffer needed (points,
    // drawn via SDL_DrawGPUPrimitives, no shared/reused vertices to index).
    SDL_GPUTransferBufferCreateInfo tbuf_info = {};
    tbuf_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbuf_info.size = vertex_bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &tbuf_info);
    if (transfer == nullptr) fail("SDL_CreateGPUTransferBuffer failed");

    void* mapped = SDL_MapGPUTransferBuffer(device, transfer, /*cycle=*/false);
    if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer failed");
    std::memcpy(mapped, vertices.data(), vertex_bytes);
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer* upload_cmd = SDL_AcquireGPUCommandBuffer(device);
    if (upload_cmd == nullptr) fail("SDL_AcquireGPUCommandBuffer (upload) failed");
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(upload_cmd);

    SDL_GPUTransferBufferLocation v_src = {};
    v_src.transfer_buffer = transfer;
    v_src.offset = 0;
    SDL_GPUBufferRegion v_dst = {};
    v_dst.buffer = m_vertex_buffer;
    v_dst.offset = 0;
    v_dst.size = vertex_bytes;
    SDL_UploadToGPUBuffer(copy, &v_src, &v_dst, /*cycle=*/false);

    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(upload_cmd);
    SDL_ReleaseGPUTransferBuffer(device, transfer);

    // --- Graphics pipeline ---
    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_star_vert_spv,
                                       k_star_vert_spv_len, /*num_uniform_buffers=*/1);
    // Fragment stage has no uniforms -- the star level arrives as a flat
    // varying from star.vert.
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_star_frag_spv,
                                       k_star_frag_spv_len, /*num_uniform_buffers=*/0);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(StarVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    SDL_GPUVertexAttribute attr = {};
    attr.location = 0;  // in_direction
    attr.buffer_slot = 0;
    attr.format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attr.offset = offsetof(StarVertex, direction);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;
    color_target.blend_state.enable_blend = true;
    color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = &attr;
    pipe.vertex_input_state.num_vertex_attributes = 1;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_POINTLIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // Points have no facing/winding -- cull mode is moot, left NONE.
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.rasterizer_state.enable_depth_clip = k_depth_clip;
    // Depth test ON (terrain/entities occlude stars), write OFF (stars never
    // need to occlude each other or anything drawn after) -- same
    // k_depth_compare_op / k_depth_clear convention as the other pipelines.
    pipe.depth_stencil_state.compare_op = k_depth_compare_op;
    pipe.depth_stencil_state.enable_depth_test = true;
    pipe.depth_stencil_state.enable_depth_write = false;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.depth_stencil_format = depth_format;
    pipe.target_info.has_depth_stencil_target = true;

    m_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    if (m_pipeline == nullptr) fail("SDL_CreateGPUGraphicsPipeline failed");
}

StarRenderer::~StarRenderer() {
    if (m_device == nullptr) return;
    if (m_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
}

void StarRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                          float const view_proj[16], float camera_x_mm, float camera_y_mm,
                          float camera_z_mm, float level) {
    if (m_pipeline == nullptr || m_star_count == 0 || !(level > 0.0f)) return;

    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.view_proj, view_proj, sizeof(vert_uniforms.view_proj));
    vert_uniforms.camera_pos_mm[0] = camera_x_mm;
    vert_uniforms.camera_pos_mm[1] = camera_y_mm;
    vert_uniforms.camera_pos_mm[2] = camera_z_mm;
    vert_uniforms.camera_pos_mm[3] = level > 1.0f ? 1.0f : level;
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));

    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_DrawGPUPrimitives(pass, m_star_count, 1, 0, 0);
}

}  // namespace unbound::render3d
