/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/spawn_zone_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "src/unbound/render/entity_frag.spv.h"
#include "src/unbound/render/entity_instances.hpp"
#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/entity_vert.spv.h"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/spawn_zone_mesh.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/visuals.hpp"
#include "src/unbound/world/spawn_zone.hpp"
#include "src/unbound/world/structure_footprint.hpp"

namespace unbound::render3d {

namespace {

constexpr float k_no_emissive[4] = {0.0f, 0.0f, 0.0f, 0.0f};

constexpr float k_identity[16] = {1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f,
                                  0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 1.0f};

/// \brief How far the veil reaches past the map edge on every side: 100 km, far past the edge of
///   the map-select orthographic view on any shipped map at any window aspect the funnel lays out
///   (about 14 km on a 4 km map at 32:9). Exact in float, and the view is straight down, so the
///   quad's depth is the same everywhere.
constexpr float k_veil_margin_mm = 100'000'000.0f;
constexpr float k_veil_lift_mm = 1'000.0f;

/// \brief The records of a pass over `zone_count` zones: the veil, then one fill and one outline
///   per zone.
constexpr std::uint32_t recordCount(std::size_t zone_count) {
    return 1 + 2 * static_cast<std::uint32_t>(zone_count);
}

/// \brief The fragment uniforms of a one-colour draw whose output is exactly `color`: unlit
///   (k_unlit_entity_lighting), no emissive.
EntityFragUniforms unlitColorFragUniforms(SDL_FColor color) {
    float const rgba[4] = {color.r, color.g, color.b, color.a};
    EntityFragUniforms uniforms = uniformColorFragUniforms(rgba, k_no_emissive);
    setFragLighting(uniforms, k_unlit_entity_lighting);
    return uniforms;
}

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

/// \brief Creates the SPIR-V shader `code` for `stage` with `num_uniform_buffers` uniform buffers
///   and `num_storage_buffers` storage buffers in that stage's sets.
/// \throws std::runtime_error when SDL cannot create it.
SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len,
                            std::uint32_t num_uniform_buffers, std::uint32_t num_storage_buffers) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    info.num_uniform_buffers = num_uniform_buffers;
    info.num_storage_buffers = num_storage_buffers;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

}  // namespace

SpawnZoneRenderer::SpawnZoneRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                                     SDL_GPUTextureFormat depth_format, GameMap const& map)
    : m_device(device) {
    std::vector<EntityVertex> vertices;
    std::vector<std::uint32_t> indices;
    std::vector<SpawnZoneFill> const fills = buildSpawnZoneFills(map);
    for (SpawnZoneFill const& fill : fills) {
        if (fill.indices.empty()) continue;
        ZoneDraw draw;
        draw.first_index = static_cast<std::uint32_t>(indices.size());
        draw.num_indices = static_cast<std::uint32_t>(fill.indices.size());
        draw.vertex_offset = static_cast<std::int32_t>(vertices.size());
        draw.team_id = fill.team_id;
        draw.spawn_zone_index = fill.zone_index;
        m_zones.push_back(draw);
        for (TerrainVertex const& vertex : fill.vertices) {
            vertices.push_back(
                EntityVertex{.position = vertex.position,
                             .normal = vertex.normal,
                             .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
        }
        indices.insert(indices.end(), fill.indices.begin(), fill.indices.end());
    }
    if (m_zones.empty()) return;  // no zones authored: nothing to own, render() is a no-op

    float top_mm = heightRangeMm(map).max_mm;
    for (StructurePrimitive const& s : map.structures) {
        top_mm = std::max(top_mm, static_cast<float>(structureFootprint(s).top_z_mm));
    }
    float const veil_z = top_mm + k_veil_lift_mm;
    float const hx = static_cast<float>(map.width_m * 1000.0 / 2.0) + k_veil_margin_mm;
    float const hy = static_cast<float>(map.depth_m * 1000.0 / 2.0) + k_veil_margin_mm;
    m_veil.first_index = static_cast<std::uint32_t>(indices.size());
    m_veil.num_indices = 6;
    m_veil.vertex_offset = static_cast<std::int32_t>(vertices.size());
    for (auto const& [x, y] :
         {std::pair{-hx, -hy}, std::pair{hx, -hy}, std::pair{hx, hy}, std::pair{-hx, hy}}) {
        vertices.push_back(EntityVertex{.position = {x, y, veil_z},
                                        .normal = {0.0f, 0.0f, 1.0f},
                                        .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
    }
    for (std::uint32_t const i : {0U, 1U, 2U, 0U, 2U, 3U}) indices.push_back(i);

    std::size_t zone = 0;
    for (SpawnZoneFill const& fill : fills) {
        if (fill.indices.empty()) continue;
        ZoneDraw& draw = m_zones[zone++];
        draw.outline_first_vertex = static_cast<std::uint32_t>(vertices.size());
        draw.outline_vertex_count = static_cast<std::uint32_t>(fill.boundary_xy_mm.size());
        for (std::array<double, 2> const& point : fill.boundary_xy_mm) {
            vertices.push_back(EntityVertex{
                .position = {static_cast<float>(point[0]), static_cast<float>(point[1]), veil_z},
                .normal = {0.0f, 0.0f, 1.0f},
                .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
        }
    }

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(EntityVertex));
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

    std::uint32_t const record_bytes = recordCount(m_zones.size()) * sizeof(EntityInstance);
    SDL_GPUBufferCreateInfo record_info = {};
    record_info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
    record_info.size = record_bytes;
    m_instance_buffer = SDL_CreateGPUBuffer(device, &record_info);
    if (m_instance_buffer == nullptr) fail("SDL_CreateGPUBuffer (spawn zone records) failed");
    SDL_GPUTransferBufferCreateInfo record_upload_info = {};
    record_upload_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    record_upload_info.size = record_bytes;
    m_instance_upload = SDL_CreateGPUTransferBuffer(device, &record_upload_info);
    if (m_instance_upload == nullptr) {
        fail("SDL_CreateGPUTransferBuffer (spawn zone records) failed");
    }

    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_entity_vert_spv,
                                       k_entity_vert_spv_len, 1, 1);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_entity_frag_spv,
                                       k_entity_frag_spv_len, 1, 1);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(EntityVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    SDL_GPUVertexAttribute attrs[6] = {};
    attrs[0].location = 0;
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = offsetof(EntityVertex, position);
    attrs[1].location = 1;
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[1].offset = offsetof(EntityVertex, normal);
    attrs[2].location = 2;
    attrs[2].buffer_slot = 0;
    attrs[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UINT;
    attrs[2].offset = offsetof(EntityVertex, tone);
    attrs[3].location = 3;
    attrs[3].buffer_slot = 0;
    attrs[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    attrs[3].offset = offsetof(EntityVertex, skin_ring);
    attrs[4].location = 4;
    attrs[4].buffer_slot = 0;
    attrs[4].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attrs[4].offset = offsetof(EntityVertex, skin_girth_mm);
    attrs[5].location = 5;
    attrs[5].buffer_slot = 0;
    attrs[5].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT;
    attrs[5].offset = offsetof(EntityVertex, skin_t_mm);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attrs;
    pipe.vertex_input_state.num_vertex_attributes = 6;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // Cull NONE: the overlay is a flat sheet with no volume, and the map camera
    // may look at a steep slope's fill from either side.
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    // ALWAYS-ON-TOP overlay: no depth test (the fill lies on the cave floor of
    // a multi-layer map, under slabs the overview camera sees through) and no
    // depth write (the markers drawn after must not be occluded by paint).
    // This is why the pass is picker-only -- see the header.
    pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
    pipe.depth_stencil_state.enable_depth_test = false;
    pipe.depth_stencil_state.enable_depth_write = false;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.depth_stencil_format = depth_format;
    pipe.target_info.has_depth_stencil_target = true;

    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_LINESTRIP;
    m_outline_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;

    color_target.blend_state.enable_blend = true;
    color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_DST_COLOR;
    color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
    color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ZERO;
    color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    m_multiply_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);

    color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
    color_target.blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
    color_target.blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
    m_blend_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);

    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    if (m_multiply_pipeline == nullptr || m_outline_pipeline == nullptr ||
        m_blend_pipeline == nullptr) {
        fail("SDL_CreateGPUGraphicsPipeline failed");
    }
}

SpawnZoneRenderer::~SpawnZoneRenderer() {
    if (m_device == nullptr) return;
    if (m_multiply_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_multiply_pipeline);
    }
    if (m_outline_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_outline_pipeline);
    }
    if (m_blend_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_blend_pipeline);
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
    if (m_instance_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_instance_buffer);
    if (m_instance_upload != nullptr) SDL_ReleaseGPUTransferBuffer(m_device, m_instance_upload);
}

void SpawnZoneRenderer::prepare(SDL_GPUCommandBuffer* cmd, float const mvp[16],
                                ColorPalette const& palette, std::uint8_t viewer_team,
                                std::span<std::uint8_t const> effective_teams, bool own_dimmed,
                                float veil_alpha) {
    if (m_multiply_pipeline == nullptr || m_zones.empty()) return;

    EntityVertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, mvp, sizeof(vert_uniforms.mvp));
    // The fills are already world-space, so the normal matrix is the identity (entity.vert uses it
    // only to rotate the normal).
    std::memcpy(vert_uniforms.normal_matrix, k_identity, sizeof(vert_uniforms.normal_matrix));
    // Every zone fill is an ordinary flat mesh, not a tracer's truncated-cone segment: the no-op
    // radial scale (a zero field would collapse every zone's in_position.xy onto 0).
    std::memcpy(vert_uniforms.radius_range, k_entity_unit_radius_range,
                sizeof(vert_uniforms.radius_range));

    auto const colors_of = [&](ZoneDraw const& zone) {
        std::uint8_t const dim_team =
            teamOfFill(zone.team_id, effective_teams, zone.spawn_zone_index);
        bool const serves_viewer = !own_dimmed && zoneTeamServes(dim_team, viewer_team);
        SDL_FColor const effect = opaqueSdlColor(paletteTeam(palette, dim_team).effect);
        return std::pair{spawnZoneTint(effect, serves_viewer),
                         spawnZoneOutlineColor(effect, serves_viewer)};
    };

    std::uint32_t const record_count = recordCount(m_zones.size());
    std::vector<EntityInstance> records(record_count, EntityInstance{vert_uniforms, {}});
    float const veil_color[4] = {k_spawn_veil_rgb.r, k_spawn_veil_rgb.g, k_spawn_veil_rgb.b,
                                 veil_alpha};
    records[0].frag = uniformColorFragUniforms(veil_color, k_no_emissive);
    for (std::size_t zone = 0; zone < m_zones.size(); ++zone) {
        auto const [tint, outline] = colors_of(m_zones[zone]);
        records[1 + zone].frag = unlitColorFragUniforms(tint);
        records[1 + m_zones.size() + zone].frag = unlitColorFragUniforms(outline);
    }

    std::uint32_t const record_bytes = record_count * sizeof(EntityInstance);
    void* mapped = SDL_MapGPUTransferBuffer(m_device, m_instance_upload, /*cycle=*/true);
    if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer (spawn zone records) failed");
    std::memcpy(mapped, records.data(), record_bytes);
    SDL_UnmapGPUTransferBuffer(m_device, m_instance_upload);

    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTransferBufferLocation source = {};
    source.transfer_buffer = m_instance_upload;
    source.offset = 0;
    SDL_GPUBufferRegion destination = {};
    destination.buffer = m_instance_buffer;
    destination.offset = 0;
    destination.size = record_bytes;
    SDL_UploadToGPUBuffer(copy, &source, &destination, /*cycle=*/true);
    SDL_EndGPUCopyPass(copy);

    m_zone_shown.assign(m_zones.size(), false);
    for (std::size_t zone = 0; zone < m_zones.size(); ++zone) {
        std::uint8_t const zone_team =
            teamOfFill(m_zones[zone].team_id, effective_teams, m_zones[zone].spawn_zone_index);
        m_zone_shown[zone] = spawnZoneShown(zone_team, viewer_team);
    }
    m_draw_veil = veil_alpha > 0.0f;
    m_prepared = true;
}

void SpawnZoneRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
    if (!m_prepared) return;
    m_prepared = false;

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;

    render::SceneLightFragUniforms const scene_light =
        render::packSceneLight(render::k_neutral_scene_light);
    auto const bind_pipeline = [&](SDL_GPUGraphicsPipeline* pipeline) {
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instance_buffer, 1);
        SDL_BindGPUFragmentStorageBuffers(pass, 0, &m_instance_buffer, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &scene_light, sizeof(scene_light));
    };
    auto const push_record = [&](std::size_t record) {
        EntityDrawParams const params{static_cast<std::uint32_t>(record)};
        SDL_PushGPUVertexUniformData(cmd, 0, &params, sizeof(params));
    };

    if (m_draw_veil) {
        bind_pipeline(m_blend_pipeline);
        SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
        SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        push_record(0);
        SDL_DrawGPUIndexedPrimitives(pass, m_veil.num_indices, 1, m_veil.first_index,
                                     m_veil.vertex_offset, 0);
    }

    bind_pipeline(m_multiply_pipeline);
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    for (std::size_t zone = 0; zone < m_zones.size(); ++zone) {
        if (!m_zone_shown[zone]) continue;
        push_record(1 + zone);
        SDL_DrawGPUIndexedPrimitives(pass, m_zones[zone].num_indices, 1, m_zones[zone].first_index,
                                     m_zones[zone].vertex_offset, 0);
    }

    bind_pipeline(m_outline_pipeline);
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    for (std::size_t zone = 0; zone < m_zones.size(); ++zone) {
        if (!m_zone_shown[zone] || m_zones[zone].outline_vertex_count < 2) continue;
        push_record(1 + m_zones.size() + zone);
        SDL_DrawGPUPrimitives(pass, m_zones[zone].outline_vertex_count, 1,
                              m_zones[zone].outline_first_vertex, 0);
    }
}

}  // namespace unbound::render3d
