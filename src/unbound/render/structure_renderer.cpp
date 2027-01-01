/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/structure_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

#include "src/unbound/render/cutaway.hpp"
#include "src/unbound/render/depth_convention.hpp"
#include "src/unbound/render/depth_only_frag.spv.h"
#include "src/unbound/render/distance_fog.hpp"
#include "src/unbound/render/feature_mesh.hpp"
#include "src/unbound/render/structure_frag.spv.h"
#include "src/unbound/render/structure_outline.hpp"
#include "src/unbound/render/structure_outline_surface_frag.spv.h"
#include "src/unbound/render/structure_vert.spv.h"
#include "src/unbound/render/styled_region_wall_mesh.hpp"
#include "src/unbound/render/team_outline.hpp"

namespace unbound::render3d {

namespace {

// std140 vertex uniform block: matches structure.vert's VertParams (one mat4).
struct VertUniforms {
    float mvp[16];
};

// std140 fragment uniform block of structure_outline_surface.frag: the camera world position.
struct OutlineSurfaceFragUniforms {
    float camera_pos_mm[4];
};

/// \brief The format of the outline position target: full floats, so a surface point a few
///   kilometres from the camera keeps sub-millimetre steps.
constexpr SDL_GPUTextureFormat k_outline_position_format = SDL_GPU_TEXTUREFORMAT_R32G32B32A32_FLOAT;
/// \brief The format of the outline normal target.
constexpr SDL_GPUTextureFormat k_outline_normal_format = SDL_GPU_TEXTUREFORMAT_R16G16B16A16_FLOAT;

// The overview camera's substitute rim when `style.outline_color` has no alpha of its own: the
// same fill-darkened rule overview/overview_structures.hpp's buildOverviewStructures uses for the
// flat HUD minimap/2D bird's-eye, so a map-select structure with no authored outline still shows
// its edges instead of reading as a flat, edgeless slab.
LayerRgba overviewFallbackRim(LayerRgba const& fill) {
    return {fill.r * unbound::k_overview_structure_rim_darken,
            fill.g * unbound::k_overview_structure_rim_darken,
            fill.b * unbound::k_overview_structure_rim_darken, 1.0f};
}

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len,
                            Uint32 num_fragment_uniform_buffers = 3,
                            Uint32 num_fragment_samplers = 3) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    // Fragment slots: 0 fog/palette params, 1 rubber patches, 2 local lights; the fragment stage
    // also reads three samplers (set = 2): the sun shadow map and the outline position and normal
    // targets.
    // The depth-only fragment stage reads nothing and is created with 0; the outline surface
    // stage reads one uniform block and no sampler.
    info.num_uniform_buffers =
        stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? num_fragment_uniform_buffers : 1;
    info.num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? num_fragment_samplers : 0;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

/// \brief A single-level 2D texture of `width` x `height`; null when SDL cannot create it.
SDL_GPUTexture* createTargetTexture(SDL_GPUDevice* device, SDL_GPUTextureFormat format,
                                    SDL_GPUTextureUsageFlags usage, std::uint32_t width,
                                    std::uint32_t height) {
    SDL_GPUTextureCreateInfo info = {};
    info.type = SDL_GPU_TEXTURETYPE_2D;
    info.format = format;
    info.usage = usage;
    info.width = width;
    info.height = height;
    info.layer_count_or_depth = 1;
    info.num_levels = 1;
    info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    return SDL_CreateGPUTexture(device, &info);
}

}  // namespace

bool structureOutlinesWanted(std::span<StructureBatch const> batches, bool overview,
                             std::span<std::uint8_t const> spawn_zone_teams) {
    return std::ranges::any_of(batches, [overview, spawn_zone_teams](StructureBatch const& b) {
        return !b.feature && (overview || b.style.outline_color.a > 0.0f ||
                              render::outlineTeam(b.style, spawn_zone_teams) != 0);
    });
}

StructureOutlineParams structureOutlineParams(std::uint32_t height_px, DetailScale const& scale) {
    bool const ortho = scale.ortho_px_per_mm > 0.0;
    StructureOutlineParams params;
    params.radius_px = static_cast<float>(outlineRadiusPx(height_px));
    params.footprint_per_mm =
        !ortho && scale.px_per_radian > 0.0 ? static_cast<float>(1.0 / scale.px_per_radian) : 0.0f;
    params.footprint_ortho_mm = ortho ? static_cast<float>(1.0 / scale.ortho_px_per_mm) : 0.0f;
    params.crease_cos =
        static_cast<float>(std::cos(k_outline_crease_deg * std::numbers::pi / 180.0));
    return params;
}

StructureFragUniforms makeStructureFragUniforms(
    float camera_x_mm, float camera_y_mm, float camera_z_mm, bool overview,
    HeightRangeMm const& range, StructureStyle const& style, render::SceneLight const& light,
    render::ShadowFragUniforms const& shadow, bool feature, float emissive, std::uint8_t look,
    StructureOutlineParams const& outline) {
    StructureFragUniforms u = {};
    u.camera_pos_mm[0] = camera_x_mm;
    u.camera_pos_mm[1] = camera_y_mm;
    u.camera_pos_mm[2] = camera_z_mm;
    u.camera_pos_mm[3] = overview ? 0.0f : render::distanceFogWeight(camera_z_mm - range.max_mm);
    u.height_range_mm[0] = range.min_mm;
    u.height_range_mm[1] = range.max_mm;
    u.fill_color[0] = style.fill_color.r;
    u.fill_color[1] = style.fill_color.g;
    u.fill_color[2] = style.fill_color.b;
    u.fill_color[3] = style.fill_color.a;
    u.grid_color[0] = style.grid_color.r;
    u.grid_color[1] = style.grid_color.g;
    u.grid_color[2] = style.grid_color.b;
    u.grid_color[3] = overview ? 0.0f : style.grid_color.a;
    LayerRgba const outline_rgba = (overview && style.outline_color.a == 0.0f)
                                       ? overviewFallbackRim(style.fill_color)
                                       : style.outline_color;
    u.outline_color[0] = outline_rgba.r;
    u.outline_color[1] = outline_rgba.g;
    u.outline_color[2] = outline_rgba.b;
    u.outline_color[3] = outline_rgba.a;
    for (std::size_t c = 0; c < 3; ++c) {
        u.light_dir[c] = light.direction[c];
        u.light_key[c] = light.key[c];
        u.light_ambient[c] = light.ambient[c];
    }
    u.shadow = shadow;
    u.feature[0] = feature ? 1.0f : 0.0f;
    u.feature[1] = overview ? 0.0f : emissive;
    u.feature[2] = static_cast<float>(look);
    u.outline_params[0] = outline.radius_px;
    u.outline_params[1] = outline.footprint_per_mm;
    u.outline_params[2] = outline.footprint_ortho_mm;
    u.outline_params[3] = outline.crease_cos;
    return u;
}

std::vector<StructureBatch> mergeStructureBatches(std::vector<StructureBatch> const& batches) {
    std::vector<StructureBatch> out;
    for (StructureBatch const& b : batches) {
        if (b.index_count == 0) continue;
        if (!out.empty() && out.back().style == b.style && out.back().feature == b.feature &&
            out.back().look == b.look && out.back().emissive == b.emissive &&
            out.back().first_index + out.back().index_count == b.first_index) {
            out.back().index_count += b.index_count;
        } else {
            out.push_back(b);
        }
    }
    return out;
}

StructureRenderer::StructureRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                                     SDL_GPUTextureFormat depth_format, GameMap const& map)
    : m_device(device) {
    // Height range for the shared palette (same source as TerrainRenderer).
    HeightRangeMm const range = heightRangeMm(map);
    m_min_height_mm = range.min_mm;
    m_max_height_mm = range.max_mm;

    StructureMesh mesh = buildStructureMesh(map);
    appendFeatureMeshes(map, &mesh);
    StructureMesh const walls = buildStyledRegionWallMesh(map);
    std::uint32_t const vertex_offset = static_cast<std::uint32_t>(mesh.vertices.size());
    std::uint32_t const index_offset = static_cast<std::uint32_t>(mesh.indices.size());
    mesh.vertices.insert(mesh.vertices.end(), walls.vertices.begin(), walls.vertices.end());
    for (std::uint32_t i : walls.indices) mesh.indices.push_back(vertex_offset + i);
    std::vector<StructureBatch> wall_batches;
    wall_batches.reserve(walls.batches.size());
    for (StructureBatch b : walls.batches) {
        b.first_index += index_offset;
        wall_batches.push_back(b);
    }
    m_draws = mergeStructureBatches(mesh.batches);
    m_wall_draws = mergeStructureBatches(wall_batches);

    // The cutaway runs: the batches without the structures and features the cutaway hides, and
    // the styled walls of the regions not lying wholly above the cutaway layer, in the same upload.
    if (std::optional<std::size_t> const g = cutawayLayer(map); g.has_value()) {
        m_has_cutaway = true;
        std::vector<bool> const structures_hidden = structuresHiddenInCutaway(map, *g);
        std::vector<bool> const features_hidden = featuresHiddenInCutaway(map, structures_hidden);
        std::vector<StructureBatch> cut_batches = mesh.batches;
        for (std::size_t i = 0; i < structures_hidden.size(); ++i) {
            if (structures_hidden[i]) cut_batches[i].index_count = 0;
        }
        for (std::size_t j = 0; j < features_hidden.size(); ++j) {
            if (features_hidden[j]) cut_batches[structures_hidden.size() + j].index_count = 0;
        }
        m_cutaway_draws = mergeStructureBatches(cut_batches);
        StructureMesh const cut_walls = buildStyledRegionWallMesh(cutawayWallMap(map, *g));
        std::uint32_t const cut_vertex_offset = static_cast<std::uint32_t>(mesh.vertices.size());
        std::uint32_t const cut_index_offset = static_cast<std::uint32_t>(mesh.indices.size());
        mesh.vertices.insert(mesh.vertices.end(), cut_walls.vertices.begin(),
                             cut_walls.vertices.end());
        for (std::uint32_t i : cut_walls.indices) mesh.indices.push_back(cut_vertex_offset + i);
        std::vector<StructureBatch> cut_wall_batches;
        cut_wall_batches.reserve(cut_walls.batches.size());
        for (StructureBatch b : cut_walls.batches) {
            b.first_index += cut_index_offset;
            cut_wall_batches.push_back(b);
        }
        m_cutaway_wall_draws = mergeStructureBatches(cut_wall_batches);
    }

    constexpr float k_inf = std::numeric_limits<float>::infinity();
    m_bounds.min = {k_inf, k_inf, k_inf};
    m_bounds.max = {-k_inf, -k_inf, -k_inf};
    for (StructureVertex const& v : mesh.vertices) {
        for (std::size_t c = 0; c < 3; ++c) {
            m_bounds.min[c] = std::min(m_bounds.min[c], v.position[c]);
            m_bounds.max[c] = std::max(m_bounds.max[c], v.position[c]);
        }
    }

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(mesh.vertices.size() * sizeof(StructureVertex));
    std::uint32_t const index_bytes =
        static_cast<std::uint32_t>(mesh.indices.size() * sizeof(std::uint32_t));

    if (vertex_bytes > 0 && index_bytes > 0) {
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
        std::memcpy(mapped, mesh.vertices.data(), vertex_bytes);
        std::memcpy(static_cast<unsigned char*>(mapped) + vertex_bytes, mesh.indices.data(),
                    index_bytes);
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
    }

    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_structure_vert_spv,
                                       k_structure_vert_spv_len);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_structure_frag_spv,
                                       k_structure_frag_spv_len);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(StructureVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    SDL_GPUVertexAttribute attrs[4] = {};
    attrs[0].location = 0;
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = offsetof(StructureVertex, position);
    attrs[1].location = 1;
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[1].offset = offsetof(StructureVertex, normal);
    attrs[2].location = 2;
    attrs[2].buffer_slot = 0;
    attrs[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[2].offset = offsetof(StructureVertex, local_position);
    attrs[3].location = 4;
    attrs[3].buffer_slot = 0;
    attrs[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[3].offset = offsetof(StructureVertex, smooth_normal);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attrs;
    pipe.vertex_input_state.num_vertex_attributes = 4;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // Cull NONE: both sides of a structure face draw -- an arc's concave ride
    // and its back are equally visible.
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    pipe.depth_stencil_state.compare_op = k_depth_compare_op;
    pipe.depth_stencil_state.enable_depth_test = true;
    pipe.depth_stencil_state.enable_depth_write = true;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.depth_stencil_format = depth_format;
    pipe.target_info.has_depth_stencil_target = true;

    m_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);

    // Styled region walls: the same pipeline with the back side culled. A
    // region wall or cap is counter-clockwise seen from its stored normal's
    // side, the side open to air (styled_region_wall_mesh.hpp), so BACK is the
    // side in rock; drawn, it would take pixels beside a shared edge from a
    // terrain ceiling that ends at the wall. Built before the shader handles
    // are released below.
    SDL_GPUGraphicsPipelineCreateInfo pipe_walls = pipe;
    pipe_walls.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    m_pipeline_walls = SDL_CreateGPUGraphicsPipeline(device, &pipe_walls);

    // Shadow-map pipeline: the vertex stage and layout above with the empty depth-only fragment
    // stage, no colour target and no culling, for the sun shadow map (renderDepth).
    SDL_GPUShader* depth_frag =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_depth_only_frag_spv,
                     k_depth_only_frag_spv_len, 0, 0);
    SDL_GPUGraphicsPipelineCreateInfo pipe_shadow = pipe;
    pipe_shadow.fragment_shader = depth_frag;
    pipe_shadow.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe_shadow.target_info.color_target_descriptions = nullptr;
    pipe_shadow.target_info.num_color_targets = 0;
    pipe_shadow.target_info.depth_stencil_format = k_depth_format;
    m_pipeline_shadow = SDL_CreateGPUGraphicsPipeline(device, &pipe_shadow);

    // Outline surface pipelines: the vertex stage, layout, depth test and the two cull modes
    // above, with the outline surface fragment stage writing the position and normal targets
    // unblended (renderOutlineSurfaces).
    SDL_GPUShader* outline_frag =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_structure_outline_surface_frag_spv,
                     k_structure_outline_surface_frag_spv_len, 1, 0);
    SDL_GPUColorTargetDescription outline_targets[2] = {};
    outline_targets[0].format = k_outline_position_format;
    outline_targets[1].format = k_outline_normal_format;
    SDL_GPUGraphicsPipelineCreateInfo pipe_outline = pipe;
    pipe_outline.fragment_shader = outline_frag;
    pipe_outline.target_info.color_target_descriptions = outline_targets;
    pipe_outline.target_info.num_color_targets = 2;
    pipe_outline.target_info.depth_stencil_format = k_depth_format;
    m_pipeline_outline = SDL_CreateGPUGraphicsPipeline(device, &pipe_outline);
    pipe_outline.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    m_pipeline_outline_walls = SDL_CreateGPUGraphicsPipeline(device, &pipe_outline);

    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    SDL_ReleaseGPUShader(device, depth_frag);
    SDL_ReleaseGPUShader(device, outline_frag);
    if (m_pipeline == nullptr) fail("SDL_CreateGPUGraphicsPipeline failed");
    if (m_pipeline_walls == nullptr) fail("SDL_CreateGPUGraphicsPipeline (walls) failed");
    if (m_pipeline_shadow == nullptr) fail("SDL_CreateGPUGraphicsPipeline (shadow) failed");
    if (m_pipeline_outline == nullptr) fail("SDL_CreateGPUGraphicsPipeline (outline) failed");
    if (m_pipeline_outline_walls == nullptr) {
        fail("SDL_CreateGPUGraphicsPipeline (outline walls) failed");
    }

    SDL_GPUSamplerCreateInfo sampler_info = {};
    sampler_info.min_filter = SDL_GPU_FILTER_NEAREST;
    sampler_info.mag_filter = SDL_GPU_FILTER_NEAREST;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_NEAREST;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    m_outline_sampler = SDL_CreateGPUSampler(device, &sampler_info);
    if (m_outline_sampler == nullptr) fail("SDL_CreateGPUSampler (outline) failed");
    if (!ensureOutlineTargets(1, 1)) fail("SDL_CreateGPUTexture (outline) failed");
}

StructureRenderer::~StructureRenderer() {
    if (m_device == nullptr) return;
    if (m_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    if (m_pipeline_walls != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_walls);
    if (m_pipeline_shadow != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_shadow);
    if (m_pipeline_outline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_outline);
    }
    if (m_pipeline_outline_walls != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_outline_walls);
    }
    if (m_outline_sampler != nullptr) SDL_ReleaseGPUSampler(m_device, m_outline_sampler);
    releaseOutlineTargets();
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
}

void StructureRenderer::releaseOutlineTargets() {
    if (m_outline_position != nullptr) SDL_ReleaseGPUTexture(m_device, m_outline_position);
    if (m_outline_normal != nullptr) SDL_ReleaseGPUTexture(m_device, m_outline_normal);
    if (m_outline_depth != nullptr) SDL_ReleaseGPUTexture(m_device, m_outline_depth);
    m_outline_position = nullptr;
    m_outline_normal = nullptr;
    m_outline_depth = nullptr;
    m_outline_width = 0;
    m_outline_height = 0;
}

bool StructureRenderer::ensureOutlineTargets(std::uint32_t width_px, std::uint32_t height_px) {
    if (m_outline_position != nullptr && m_outline_width == width_px &&
        m_outline_height == height_px) {
        return true;
    }
    SDL_GPUTextureUsageFlags const sampled_target =
        SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    SDL_GPUTexture* const position = createTargetTexture(m_device, k_outline_position_format,
                                                         sampled_target, width_px, height_px);
    SDL_GPUTexture* const normal =
        createTargetTexture(m_device, k_outline_normal_format, sampled_target, width_px, height_px);
    SDL_GPUTexture* const depth = createTargetTexture(
        m_device, k_depth_format, SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET, width_px, height_px);
    if (position == nullptr || normal == nullptr || depth == nullptr) {
        if (position != nullptr) SDL_ReleaseGPUTexture(m_device, position);
        if (normal != nullptr) SDL_ReleaseGPUTexture(m_device, normal);
        if (depth != nullptr) SDL_ReleaseGPUTexture(m_device, depth);
        return false;
    }
    releaseOutlineTargets();
    m_outline_position = position;
    m_outline_normal = normal;
    m_outline_depth = depth;
    m_outline_width = width_px;
    m_outline_height = height_px;
    return true;
}

void StructureRenderer::renderOutlineSurfaces(SDL_GPUCommandBuffer* cmd, float const mvp[16],
                                              float camera_x_mm, float camera_y_mm,
                                              float camera_z_mm, bool overview,
                                              std::uint32_t width_px, std::uint32_t height_px,
                                              DetailScale const& scale, bool cutaway,
                                              std::span<std::uint8_t const> spawn_zone_teams) {
    m_outline_ready = false;
    if (width_px == 0 || height_px == 0) return;
    bool const cut = cutaway && m_has_cutaway;
    std::vector<StructureBatch> const& runs = cut ? m_cutaway_draws : m_draws;
    std::vector<StructureBatch> const& wall_runs = cut ? m_cutaway_wall_draws : m_wall_draws;
    if (!structureOutlinesWanted(runs, overview, spawn_zone_teams) &&
        !structureOutlinesWanted(wall_runs, overview, spawn_zone_teams)) {
        return;
    }
    if (!ensureOutlineTargets(width_px, height_px)) return;

    SDL_GPUColorTargetInfo color_targets[2] = {};
    color_targets[0].texture = m_outline_position;
    color_targets[1].texture = m_outline_normal;
    for (SDL_GPUColorTargetInfo& target : color_targets) {
        target.clear_color = SDL_FColor{0.0f, 0.0f, 0.0f, 0.0f};
        target.load_op = SDL_GPU_LOADOP_CLEAR;
        target.store_op = SDL_GPU_STOREOP_STORE;
        target.cycle = true;
    }
    SDL_GPUDepthStencilTargetInfo depth_info = {};
    depth_info.texture = m_outline_depth;
    depth_info.clear_depth = k_depth_clear;
    depth_info.load_op = SDL_GPU_LOADOP_CLEAR;
    depth_info.store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    depth_info.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    depth_info.cycle = true;

    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, mvp, sizeof(vert_uniforms.mvp));
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));
    OutlineSurfaceFragUniforms const frag_uniforms{{camera_x_mm, camera_y_mm, camera_z_mm, 0.0f}};
    SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));

    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, color_targets, 2, &depth_info);
    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    auto const draw_runs = [&](SDL_GPUGraphicsPipeline* pipeline,
                               std::vector<StructureBatch> const& draws) {
        if (draws.empty()) return;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        for (StructureBatch const& draw : draws) {
            SDL_DrawGPUIndexedPrimitives(pass, draw.index_count, 1, draw.first_index, 0, 0);
        }
    };
    draw_runs(m_pipeline_outline, runs);
    draw_runs(m_pipeline_outline_walls, wall_runs);
    SDL_EndGPURenderPass(pass);

    m_outline_params = structureOutlineParams(height_px, scale);
    m_outline_ready = true;
}

void StructureRenderer::renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                                    float const matrix[16]) {
    if (m_pipeline_shadow == nullptr || (m_draws.empty() && m_wall_draws.empty())) return;
    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, matrix, sizeof(vert_uniforms.mvp));
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline_shadow);
    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    for (std::vector<StructureBatch> const* draws : {&m_draws, &m_wall_draws}) {
        for (StructureBatch const& draw : *draws) {
            SDL_DrawGPUIndexedPrimitives(pass, draw.index_count, 1, draw.first_index, 0, 0);
        }
    }
}

void StructureRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                               float const mvp[16], float camera_x_mm, float camera_y_mm,
                               float camera_z_mm, bool overview,
                               render::RubberPatchFragUniforms const& rubber,
                               render::LocalLightFragUniforms const& lights,
                               render::SceneLight const& light, ShadowBinding const& shadow,
                               bool cutaway, std::span<std::uint8_t const> spawn_zone_teams,
                               ColorPalette const& palette) {
    StructureOutlineParams const outline =
        m_outline_ready ? m_outline_params : StructureOutlineParams{};
    m_outline_ready = false;
    bool const cut = cutaway && m_has_cutaway;
    std::vector<StructureBatch> const& runs = cut ? m_cutaway_draws : m_draws;
    std::vector<StructureBatch> const& wall_runs = cut ? m_cutaway_wall_draws : m_wall_draws;
    if (m_pipeline == nullptr || (runs.empty() && wall_runs.empty())) return;

    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, mvp, sizeof(vert_uniforms.mvp));
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    HeightRangeMm const range{m_min_height_mm, m_max_height_mm};
    SDL_GPUTextureSamplerBinding sampler_binds[3] = {};
    sampler_binds[0].texture = shadow.texture;
    sampler_binds[0].sampler = shadow.sampler;
    sampler_binds[1].texture = m_outline_position;
    sampler_binds[1].sampler = m_outline_sampler;
    sampler_binds[2].texture = m_outline_normal;
    sampler_binds[2].sampler = m_outline_sampler;
    // Two passes over the one buffer pair: structures from both sides, then
    // the styled region walls with their back side culled. A pipeline with
    // nothing to draw is not bound.
    auto const draw_runs = [&](SDL_GPUGraphicsPipeline* pipeline,
                               std::vector<StructureBatch> const& draws) {
        if (draws.empty()) return;
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_BindGPUFragmentSamplers(pass, 0, sampler_binds, 3);
        SDL_PushGPUFragmentUniformData(cmd, 1, &rubber, sizeof(rubber));
        SDL_PushGPUFragmentUniformData(cmd, 2, &lights, sizeof(lights));
        for (StructureBatch const& draw : draws) {
            StructureStyle const style =
                draw.feature ? draw.style
                             : render::drawnStructureStyle(draw.style, spawn_zone_teams, palette);
            StructureFragUniforms const frag_uniforms = makeStructureFragUniforms(
                camera_x_mm, camera_y_mm, camera_z_mm, overview, range, style, light,
                shadow.uniforms, draw.feature, draw.emissive, draw.look, outline);
            SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));
            SDL_DrawGPUIndexedPrimitives(pass, draw.index_count, 1, draw.first_index, 0, 0);
        }
    };
    draw_runs(m_pipeline, runs);
    draw_runs(m_pipeline_walls, wall_runs);
}

}  // namespace unbound::render3d
