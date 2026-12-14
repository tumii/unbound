/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/bounds_grid_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/render/bounds_grid_frag.spv.h"
#include "src/unbound/render/bounds_grid_mesh.hpp"
#include "src/unbound/render/bounds_grid_tuning.hpp"
#include "src/unbound/render/depth_convention.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/terrain_vert.spv.h"

namespace unbound::render3d {

namespace {

/// \brief The vertex uniform block: the MVP matrix, column-major and upload-ready (camera3d.hpp).
struct VertUniforms {
    float mvp[16];
};

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = 1;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

}  // namespace

BoundsGridFragUniforms makeBoundsGridFragUniforms(float focus_x_mm, float focus_y_mm,
                                                  float focus_z_mm, bool overview,
                                                  BoundsStyle const& style, float camera_x_mm,
                                                  float camera_y_mm, float camera_z_mm,
                                                  PlayBoundsMm const& bounds,
                                                  double draw_distance_mm) {
    BoundsGridFragUniforms u = {};
    u.focus_pos_mm[0] = focus_x_mm;
    u.focus_pos_mm[1] = focus_y_mm;
    u.focus_pos_mm[2] = focus_z_mm;
    u.focus_pos_mm[3] = overview ? 1.0f : 0.0f;
    u.color[0] = style.color.r;
    u.color[1] = style.color.g;
    u.color[2] = style.color.b;
    u.color[3] = style.color.a;
    u.params[0] = static_cast<float>(style.grid_spacing_mm);
    u.params[1] = static_cast<float>(draw_distance_mm);
    u.params[2] = static_cast<float>(unbound::render::boundsGridFadeFullMm(draw_distance_mm));
    u.params[3] = 0.0f;
    u.camera_pos_mm[0] = camera_x_mm;
    u.camera_pos_mm[1] = camera_y_mm;
    u.camera_pos_mm[2] = camera_z_mm;
    u.camera_pos_mm[3] = 0.0f;
    if (bounds.shape == PlayBoundsShape::k_circle) {
        double const circumference_mm = 2.0 * std::numbers::pi * bounds.radius_mm;
        double const cell_count =
            std::max(1.0, std::round(circumference_mm / style.grid_spacing_mm));
        u.shape[0] = static_cast<float>(bounds.center_x_mm);
        u.shape[1] = static_cast<float>(bounds.center_y_mm);
        u.shape[2] = static_cast<float>(bounds.radius_mm);
        u.shape[3] = static_cast<float>(circumference_mm / cell_count);
    } else {
        u.shape[3] = static_cast<float>(style.grid_spacing_mm);
    }
    return u;
}

BoundsGridRenderer::BoundsGridRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                                       SDL_GPUTextureFormat depth_format, GameMap const& map,
                                       double overview_ring_width_mm)
    : m_device(device),
      m_style(map.bounds_style),
      m_inset_bounds(
          insetBounds(effectivePlayBounds(map), unbound::render::k_bounds_wall_inset_mm)) {
    PlayBoundsMm const& inset = m_inset_bounds;
    HeightRangeMm const range = heightRangeMm(map);
    BoundsGridMesh const tall_mesh =
        buildBoundsGridMesh(inset, range.min_mm - unbound::render::k_bounds_wall_below_mm,
                            range.max_mm + unbound::render::k_bounds_wall_above_mm);
    double const ring_limit_mm =
        inset.shape == PlayBoundsShape::k_circle
            ? inset.radius_mm
            : 0.5 * std::min(inset.max_x_mm - inset.min_x_mm, inset.max_y_mm - inset.min_y_mm);
    // Flat, not vertical (see the header comment): the map-select camera's own view is exactly
    // edge-on to a vertical face.
    BoundsGridMesh const overview_mesh =
        buildBoundsRingMesh(inset, range.max_mm + unbound::render::k_bounds_overview_ring_height_mm,
                            std::min(overview_ring_width_mm, ring_limit_mm));

    std::vector<TerrainVertex> vertices = tall_mesh.vertices;
    std::vector<std::uint32_t> indices = tall_mesh.indices;
    m_tall.first_index = 0;
    m_tall.num_indices = static_cast<std::uint32_t>(indices.size());
    m_tall.vertex_offset = 0;

    m_overview.first_index = static_cast<std::uint32_t>(indices.size());
    m_overview.num_indices = static_cast<std::uint32_t>(overview_mesh.indices.size());
    m_overview.vertex_offset = static_cast<std::int32_t>(vertices.size());
    vertices.insert(vertices.end(), overview_mesh.vertices.begin(), overview_mesh.vertices.end());
    indices.insert(indices.end(), overview_mesh.indices.begin(), overview_mesh.indices.end());

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(TerrainVertex));
    std::uint32_t const index_bytes =
        static_cast<std::uint32_t>(indices.size() * sizeof(std::uint32_t));

    SDL_GPUBufferCreateInfo vbuf_info = {};
    vbuf_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vbuf_info.size = vertex_bytes;
    m_vertex_buffer = SDL_CreateGPUBuffer(device, &vbuf_info);
    if (m_vertex_buffer == nullptr) fail("SDL_CreateGPUBuffer (vertex) failed");

    SDL_GPUBufferCreateInfo ibuf_info = {};
    ibuf_info.usage = SDL_GPU_BUFFERUSAGE_INDEX;
    ibuf_info.size = index_bytes;
    m_index_buffer = SDL_CreateGPUBuffer(device, &ibuf_info);
    if (m_index_buffer == nullptr) fail("SDL_CreateGPUBuffer (index) failed");

    SDL_GPUTransferBufferCreateInfo tbuf_info = {};
    tbuf_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbuf_info.size = vertex_bytes + index_bytes;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &tbuf_info);
    if (transfer == nullptr) fail("SDL_CreateGPUTransferBuffer failed");

    void* mapped = SDL_MapGPUTransferBuffer(device, transfer, /*cycle=*/false);
    if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer failed");
    std::memcpy(mapped, vertices.data(), vertex_bytes);
    std::memcpy(static_cast<unsigned char*>(mapped) + vertex_bytes, indices.data(), index_bytes);
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (cmd == nullptr) fail("SDL_AcquireGPUCommandBuffer (upload) failed");
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);

    SDL_GPUTransferBufferLocation v_src = {};
    v_src.transfer_buffer = transfer;
    v_src.offset = 0;
    SDL_GPUBufferRegion v_dst = {};
    v_dst.buffer = m_vertex_buffer;
    v_dst.offset = 0;
    v_dst.size = vertex_bytes;
    SDL_UploadToGPUBuffer(copy, &v_src, &v_dst, /*cycle=*/false);

    SDL_GPUTransferBufferLocation i_src = {};
    i_src.transfer_buffer = transfer;
    i_src.offset = vertex_bytes;
    SDL_GPUBufferRegion i_dst = {};
    i_dst.buffer = m_index_buffer;
    i_dst.offset = 0;
    i_dst.size = index_bytes;
    SDL_UploadToGPUBuffer(copy, &i_src, &i_dst, /*cycle=*/false);

    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(cmd);
    SDL_ReleaseGPUTransferBuffer(device, transfer);

    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_terrain_vert_spv,
                                       k_terrain_vert_spv_len);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_bounds_grid_frag_spv,
                                       k_bounds_grid_frag_spv_len);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(TerrainVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    // attrs[0] binds in_position, attrs[1] binds in_normal (bounds_grid.frag's vertex stage,
    // terrain.vert).
    SDL_GPUVertexAttribute attrs[2] = {};
    attrs[0].location = 0;
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = offsetof(TerrainVertex, position);
    attrs[1].location = 1;
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[1].offset = offsetof(TerrainVertex, normal);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;
    // Straight-alpha blend, matching entity_renderer.cpp's translucent pipeline.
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
    pipe.vertex_input_state.vertex_attributes = attrs;
    pipe.vertex_input_state.num_vertex_attributes = 2;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.rasterizer_state.enable_depth_clip = k_depth_clip;
    // Depth test on (occluded correctly by the opaque world), write off (overlapping faces blend
    // instead of z-fighting each other out) -- same convention as entity_renderer.cpp's
    // translucent pipeline.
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

BoundsGridRenderer::~BoundsGridRenderer() {
    if (m_device == nullptr) return;
    if (m_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
}

bool boundsGridInReach(PlayBoundsMm const& bounds, double focus_x_mm, double focus_y_mm,
                       double draw_distance_mm) {
    if (draw_distance_mm <= 0.0) return false;
    double distance_mm = 0.0;
    if (bounds.shape == PlayBoundsShape::k_circle) {
        distance_mm =
            std::abs(std::hypot(focus_x_mm - bounds.center_x_mm, focus_y_mm - bounds.center_y_mm) -
                     bounds.radius_mm);
    } else if (boundsContain(bounds, focus_x_mm, focus_y_mm)) {
        distance_mm = std::min({focus_x_mm - bounds.min_x_mm, bounds.max_x_mm - focus_x_mm,
                                focus_y_mm - bounds.min_y_mm, bounds.max_y_mm - focus_y_mm});
    } else {
        distance_mm =
            std::hypot(std::max({bounds.min_x_mm - focus_x_mm, 0.0, focus_x_mm - bounds.max_x_mm}),
                       std::max({bounds.min_y_mm - focus_y_mm, 0.0, focus_y_mm - bounds.max_y_mm}));
    }
    return distance_mm < draw_distance_mm + k_bounds_grid_reach_margin_mm;
}

void BoundsGridRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                                float const mvp[16], float focus_x_mm, float focus_y_mm,
                                float focus_z_mm, bool overview, float camera_x_mm,
                                float camera_y_mm, float camera_z_mm, float draw_distance_mm) {
    if (!overview && draw_distance_mm <= 0.0f) return;
    if (!overview && !boundsGridInReach(m_inset_bounds, static_cast<double>(focus_x_mm),
                                        static_cast<double>(focus_y_mm),
                                        static_cast<double>(draw_distance_mm))) {
        return;
    }
    DrawRange const& range = overview ? m_overview : m_tall;
    if (m_pipeline == nullptr || range.num_indices == 0) return;

    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, mvp, sizeof(vert_uniforms.mvp));
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));

    BoundsGridFragUniforms const frag_uniforms = makeBoundsGridFragUniforms(
        focus_x_mm, focus_y_mm, focus_z_mm, overview, m_style, camera_x_mm, camera_y_mm,
        camera_z_mm, m_inset_bounds, static_cast<double>(draw_distance_mm));
    SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    SDL_DrawGPUIndexedPrimitives(pass, range.num_indices, 1, range.first_index, range.vertex_offset,
                                 0);
}

}  // namespace unbound::render3d
