/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/terrain_renderer.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

#include "src/unbound/render/cutaway.hpp"
#include "src/unbound/render/depth_convention.hpp"
#include "src/unbound/render/depth_only_frag.spv.h"
#include "src/unbound/render/distance_fog.hpp"
#include "src/unbound/render/region_wall_mesh.hpp"
#include "src/unbound/render/terrain_chunk_cull.hpp"
#include "src/unbound/render/terrain_frag.spv.h"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/terrain_paint_uniforms.hpp"
#include "src/unbound/render/terrain_vert.spv.h"

namespace unbound::render3d {

namespace {

// std140 uniform blocks. Kept as trivially-aligned float arrays so the layout
// matches the GLSL declarations (mat4 for the vertex block; fifteen vec4s for
// the fragment block -- see TerrainFragUniforms -- no vec3-straddling
// scalars, so no padding surprises).
struct VertUniforms {
    float mvp[16];  // column-major, upload-ready (camera3d.hpp)
};

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

SDL_GPUShader* createShader(SDL_GPUDevice* device, SDL_GPUShaderStage stage,
                            unsigned char const* code, std::size_t code_len,
                            Uint32 num_fragment_uniform_buffers = 4,
                            Uint32 num_fragment_samplers = 1) {
    SDL_GPUShaderCreateInfo info = {};
    info.code = code;
    info.code_size = code_len;
    info.entrypoint = "main";
    info.format = SDL_GPU_SHADERFORMAT_SPIRV;
    info.stage = stage;
    // Vertex set = 1 holds one uniform buffer (MVP); fragment set = 3 holds four (slot 0
    // fog/palette params, slot 1 rubber patches, slot 2 terrain paints, slot 3 local lights): all
    // four uniform slots SDL allows per stage. SDL infers the set from the stage;
    // num_uniform_buffers is the count within that stage's uniform set. The terrain fragment
    // stage also reads one sampler (set = 2), the sun shadow map.
    // The depth-only fragment stage reads nothing and is created with 0.
    info.num_uniform_buffers =
        stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? num_fragment_uniform_buffers : 1;
    info.num_samplers = stage == SDL_GPU_SHADERSTAGE_FRAGMENT ? num_fragment_samplers : 0;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

}  // namespace

TerrainFragUniforms makeTerrainFragUniforms(float camera_x_mm, float camera_y_mm, float camera_z_mm,
                                            bool overview, HeightRangeMm range,
                                            LayerStyle const& style,
                                            render::SceneLight const& light,
                                            render::ShadowFragUniforms const& shadow) {
    TerrainFragUniforms u = {};
    u.camera_pos_mm[0] = camera_x_mm;
    u.camera_pos_mm[1] = camera_y_mm;
    u.camera_pos_mm[2] = camera_z_mm;
    float const high_view_weight =
        overview ? 0.0f : render::distanceFogWeight(camera_z_mm - range.max_mm);
    u.camera_pos_mm[3] = high_view_weight;
    u.height_range_mm[0] = range.min_mm;
    u.height_range_mm[1] = range.max_mm;
    u.fill_color[0] = style.fill_color.r;
    u.fill_color[1] = style.fill_color.g;
    u.fill_color[2] = style.fill_color.b;
    u.fill_color[3] = style.fill_color.a;
    u.grid_color[0] = style.grid_color.r;
    u.grid_color[1] = style.grid_color.g;
    u.grid_color[2] = style.grid_color.b;
    u.grid_color[3] = style.grid_color.a * high_view_weight;
    u.height_line_color[0] = style.height_line_color.r;
    u.height_line_color[1] = style.height_line_color.g;
    u.height_line_color[2] = style.height_line_color.b;
    u.height_line_color[3] = style.height_line_color.a * high_view_weight;
    for (std::size_t c = 0; c < 3; ++c) {
        u.light_dir[c] = light.direction[c];
        u.light_key[c] = light.key[c];
        u.light_ambient[c] = light.ambient[c];
    }
    u.shadow = shadow;
    u.fade_color[0] = style.fade_color.r;
    u.fade_color[1] = style.fade_color.g;
    u.fade_color[2] = style.fade_color.b;
    u.fade_color[3] = style.fade_color.a;
    u.fade_range_mm[0] = style.fade_start_mm;
    u.fade_range_mm[1] = style.fade_full_mm;
    return u;
}

TerrainRenderer::TerrainRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                                 SDL_GPUTextureFormat depth_format, GameMap const& map)
    : m_device(device) {
    // --- Terrain height range (fragment palette), from the map directly ---
    // (matches drawBirdsEyeView, which normalizes against the map's own
    // min/max height).
    HeightRangeMm const range = heightRangeMm(map);
    m_min_height_mm = range.min_mm;
    m_max_height_mm = range.max_mm;

    m_layer_styles.reserve(map.layers.size());
    for (MapLayer const& layer : map.layers) m_layer_styles.push_back(layer.style);
    m_paints = map.terrain_paints;

    // --- Build + flatten the mesh into one vertex + one index buffer ---
    // Chunk indices are chunk-local; each chunk draws with a base vertex
    // offset so a single pair of buffers holds the whole terrain.
    std::vector<TerrainChunk> const chunks = buildTerrainChunks(map);
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
    for (TerrainChunk const& chunk : chunks) {
        if (chunk.indices.empty()) continue;
        ChunkDraw draw;
        draw.first_index = static_cast<std::uint32_t>(indices.size());
        draw.num_indices = static_cast<std::uint32_t>(chunk.indices.size());
        draw.vertex_offset = static_cast<std::int32_t>(vertices.size());
        // Layer-above-0 chunks draw through the depth-biased pipeline (see
        // header comment) -- geometry itself is untouched.
        draw.biased = needsDepthBiasPipeline(chunk.layer);
        draw.ceiling = cullsUpperSide(chunk.layer);
        draw.layer = chunk.layer;
        draw.sphere = terrainChunkSphere(chunk);
        m_chunks.push_back(draw);
        vertices.insert(vertices.end(), chunk.vertices.begin(), chunk.vertices.end());
        indices.insert(indices.end(), chunk.indices.begin(), chunk.indices.end());
    }

    // Every region's vertical face, drawn through the wall pipeline: it is the
    // extrusion of the region's own boundary loop, the analytic curve the sim
    // and terrain_mesh's surface clip both consume (see region_wall_mesh.hpp).
    // Always unbiased -- it reaches layer surfaces (biased or not) at their
    // real, unmoved position, so it must never be offset itself.
    RegionWallMesh const walls = buildRegionWallMesh(map);
    if (!walls.indices.empty()) {
        ChunkDraw draw;
        draw.first_index = static_cast<std::uint32_t>(indices.size());
        draw.num_indices = static_cast<std::uint32_t>(walls.indices.size());
        draw.vertex_offset = static_cast<std::int32_t>(vertices.size());
        draw.wall = true;
        m_chunks.push_back(draw);
        vertices.insert(vertices.end(), walls.vertices.begin(), walls.vertices.end());
        indices.insert(indices.end(), walls.indices.begin(), walls.indices.end());
    }

    // The cut floor of the cutaway layer and the walls of the regions not lying wholly above it,
    // in the same buffers: render() draws them instead of layers g and above and the full walls.
    m_cutaway_layer = cutawayLayer(map);
    if (m_cutaway_layer.has_value()) {
        for (TerrainChunk const& chunk : buildCutawayChunks(map, *m_cutaway_layer)) {
            if (chunk.indices.empty()) continue;
            ChunkDraw draw;
            draw.first_index = static_cast<std::uint32_t>(indices.size());
            draw.num_indices = static_cast<std::uint32_t>(chunk.indices.size());
            draw.vertex_offset = static_cast<std::int32_t>(vertices.size());
            draw.biased = needsDepthBiasPipeline(chunk.layer);
            draw.ceiling = cullsUpperSide(chunk.layer);
            draw.layer = chunk.layer;
            draw.sphere = terrainChunkSphere(chunk);
            m_cutaway_chunks.push_back(draw);
            vertices.insert(vertices.end(), chunk.vertices.begin(), chunk.vertices.end());
            indices.insert(indices.end(), chunk.indices.begin(), chunk.indices.end());
        }
        RegionWallMesh const cut_walls = buildRegionWallMesh(cutawayWallMap(map, *m_cutaway_layer));
        if (!cut_walls.indices.empty()) {
            ChunkDraw draw;
            draw.first_index = static_cast<std::uint32_t>(indices.size());
            draw.num_indices = static_cast<std::uint32_t>(cut_walls.indices.size());
            draw.vertex_offset = static_cast<std::int32_t>(vertices.size());
            draw.wall = true;
            m_cutaway_chunks.push_back(draw);
            vertices.insert(vertices.end(), cut_walls.vertices.begin(), cut_walls.vertices.end());
            indices.insert(indices.end(), cut_walls.indices.begin(), cut_walls.indices.end());
        }
    }

    constexpr float k_inf = std::numeric_limits<float>::infinity();
    m_bounds.min = {k_inf, k_inf, k_inf};
    m_bounds.max = {-k_inf, -k_inf, -k_inf};
    for (TerrainVertex const& v : vertices) {
        for (std::size_t c = 0; c < 3; ++c) {
            m_bounds.min[c] = std::min(m_bounds.min[c], v.position[c]);
            m_bounds.max[c] = std::max(m_bounds.max[c], v.position[c]);
        }
    }

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(TerrainVertex));
    std::uint32_t const index_bytes =
        static_cast<std::uint32_t>(indices.size() * sizeof(std::uint32_t));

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

        // One transfer buffer holds vertices then indices, uploaded to both
        // GPU buffers in a single copy pass.
        SDL_GPUTransferBufferCreateInfo tbuf_info = {};
        tbuf_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        tbuf_info.size = vertex_bytes + index_bytes;
        SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &tbuf_info);
        if (transfer == nullptr) fail("SDL_CreateGPUTransferBuffer failed");

        void* mapped = SDL_MapGPUTransferBuffer(device, transfer, /*cycle=*/false);
        if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer failed");
        std::memcpy(mapped, vertices.data(), vertex_bytes);
        std::memcpy(static_cast<unsigned char*>(mapped) + vertex_bytes, indices.data(),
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

    // --- Graphics pipeline ---
    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_terrain_vert_spv,
                                       k_terrain_vert_spv_len);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_terrain_frag_spv,
                                       k_terrain_frag_spv_len);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(TerrainVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    SDL_GPUVertexAttribute attrs[2] = {};
    attrs[0].location = 0;  // in_position
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = offsetof(TerrainVertex, position);
    attrs[1].location = 1;  // in_normal
    attrs[1].buffer_slot = 0;
    attrs[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[1].offset = offsetof(TerrainVertex, normal);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = attrs;
    pipe.vertex_input_state.num_vertex_attributes = 2;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // Cull NONE: a wrongly-configured cull would silently blank the frame,
    // and ground layers are seen from both sides. Ceilings and region walls
    // are the exceptions. Every terrain triangle is counter-clockwise seen
    // from +z and front_face is counter-clockwise, so FRONT is a ceiling's
    // upper side, which lies inside its slab (m_pipeline_ceiling below). A
    // region wall or cap is counter-clockwise seen from its stored normal's
    // side, the side open to air, so BACK is the side in rock
    // (m_pipeline_walls below). (No winding inversion to
    // worry about -- SDL_GPU NDC is y-up and the projection bakes no flip,
    // so world-space CCW stays CCW on screen; EntityRenderer's closed solids
    // do enable back-face culling.)
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    // Depth: reversed Z, near->1, far->0 (camera3d.hpp), so nearer fragments
    // have larger depth -> k_depth_compare_op (GREATER), cleared to
    // k_depth_clear (0) by GpuContext.
    pipe.depth_stencil_state.compare_op = k_depth_compare_op;
    pipe.depth_stencil_state.enable_depth_test = true;
    pipe.depth_stencil_state.enable_depth_write = true;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.depth_stencil_format = depth_format;
    pipe.target_info.has_depth_stencil_target = true;

    m_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);

    // Region-wall pipeline: the unbiased one with the back side culled (see
    // header comment). A wall's back side lies in rock; drawn, it would take
    // pixels beside a shared edge from a ceiling that ends at the wall.
    SDL_GPUGraphicsPipelineCreateInfo pipe_walls = pipe;
    pipe_walls.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_BACK;
    m_pipeline_walls = SDL_CreateGPUGraphicsPipeline(device, &pipe_walls);

    // Depth-biased pipeline, the unbiased one plus a rasterizer depth bias (see
    // header comment): layer>0 chunks that are not ceilings draw through this
    // one instead of moving any geometry (ceilings take the opposite bias in
    // m_pipeline_ceiling below). Built from the same shader handles as
    // m_pipeline -- every pipeline must exist before the handles are released
    // below.
    SDL_GPUGraphicsPipelineCreateInfo pipe_biased = pipe;
    pipe_biased.rasterizer_state.enable_depth_bias = true;
    pipe_biased.rasterizer_state.depth_bias_constant_factor = layerDepthBiasConstantFactor(2);
    pipe_biased.rasterizer_state.depth_bias_slope_factor = 0.0f;  // seam is near-parallel, no
                                                                  // slope-scaling needed
    pipe_biased.rasterizer_state.depth_bias_clamp = 0.0f;  // 0 means unclamped (Vulkan dbclamp),
                                                           // not "no bias"
    m_pipeline_biased = SDL_CreateGPUGraphicsPipeline(device, &pipe_biased);

    // Ceiling pipeline: the biased one with the bias
    // reversed (away from the camera) and the upper (front) side culled (see
    // header comment).
    SDL_GPUGraphicsPipelineCreateInfo pipe_ceiling = pipe_biased;
    pipe_ceiling.rasterizer_state.depth_bias_constant_factor = layerDepthBiasConstantFactor(1);
    pipe_ceiling.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_FRONT;
    m_pipeline_ceiling = SDL_CreateGPUGraphicsPipeline(device, &pipe_ceiling);

    // Shadow-map pipeline: the vertex stage and layout above with the empty depth-only fragment
    // stage, no colour target, nothing culled and no bias, so both sides of every surface reach
    // the sun shadow map (renderDepth).
    SDL_GPUShader* depth_frag =
        createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_depth_only_frag_spv,
                     k_depth_only_frag_spv_len, 0, 0);
    SDL_GPUGraphicsPipelineCreateInfo pipe_shadow = pipe;
    pipe_shadow.fragment_shader = depth_frag;
    pipe_shadow.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe_shadow.rasterizer_state.enable_depth_bias = false;
    pipe_shadow.target_info.color_target_descriptions = nullptr;
    pipe_shadow.target_info.num_color_targets = 0;
    pipe_shadow.target_info.depth_stencil_format = k_depth_format;
    m_pipeline_shadow = SDL_CreateGPUGraphicsPipeline(device, &pipe_shadow);

    // Shaders are baked into every pipeline; release the standalone handles.
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    SDL_ReleaseGPUShader(device, depth_frag);
    if (m_pipeline == nullptr) fail("SDL_CreateGPUGraphicsPipeline failed");
    if (m_pipeline_walls == nullptr) fail("SDL_CreateGPUGraphicsPipeline (walls) failed");
    if (m_pipeline_biased == nullptr) fail("SDL_CreateGPUGraphicsPipeline (biased) failed");
    if (m_pipeline_ceiling == nullptr) fail("SDL_CreateGPUGraphicsPipeline (ceiling) failed");
    if (m_pipeline_shadow == nullptr) fail("SDL_CreateGPUGraphicsPipeline (shadow) failed");
}

TerrainRenderer::~TerrainRenderer() {
    if (m_device == nullptr) return;
    if (m_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    if (m_pipeline_walls != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_walls);
    if (m_pipeline_biased != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_biased);
    if (m_pipeline_ceiling != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_ceiling);
    if (m_pipeline_shadow != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline_shadow);
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
}

void TerrainRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                             float const mvp[16], ViewFrustum const& frustum, float camera_x_mm,
                             float camera_y_mm, float camera_z_mm, bool overview,
                             render::RubberPatchFragUniforms const& rubber,
                             render::LocalLightFragUniforms const& lights,
                             render::SceneLight const& light, ShadowBinding const& shadow,
                             bool cutaway) {
    if (m_pipeline == nullptr || m_chunks.empty()) return;
    bool const cut = cutaway && m_cutaway_layer.has_value();
    // Calls `draw` for every chunk this frame records: all of m_chunks, or with the cutaway on
    // the terrain chunks below the cutaway layer followed by the cutaway draws.
    auto const for_each_draw = [&](auto const& draw) {
        for (ChunkDraw const& chunk : m_chunks) {
            if (cut && (chunk.wall || chunk.layer >= *m_cutaway_layer)) continue;
            draw(chunk);
        }
        if (!cut) return;
        for (ChunkDraw const& chunk : m_cutaway_chunks) draw(chunk);
    };

    VertUniforms vert_uniforms;
    std::memcpy(vert_uniforms.mvp, mvp, sizeof(vert_uniforms.mvp));
    SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));

    HeightRangeMm const range{m_min_height_mm, m_max_height_mm};
    static LayerStyle const k_default_style;
    // Whichever layer's style was pushed most recently in the current pass;
    // pushGpuFragmentUniformData applies to every draw recorded after it, so
    // each pass re-pushes on its first chunk (no style pushed yet) and again
    // whenever the next chunk names a different layer. `paints` also pushes
    // that layer's terrain paints at slot 2; the walls pass leaves its own
    // empty slot-2 block in place.
    auto const push_for_layer = [&](std::optional<std::size_t>* last_layer, std::size_t layer,
                                    bool paints) {
        if (last_layer->has_value() && **last_layer == layer) return;
        LayerStyle const& style =
            layer < m_layer_styles.size() ? m_layer_styles[layer] : k_default_style;
        TerrainFragUniforms const frag_uniforms = makeTerrainFragUniforms(
            camera_x_mm, camera_y_mm, camera_z_mm, overview, range, style, light, shadow.uniforms);
        SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));
        if (paints) {
            TerrainPaintFragUniforms const paint_uniforms =
                makeTerrainPaintFragUniforms(m_paints, layer, overview);
            SDL_PushGPUFragmentUniformData(cmd, 2, &paint_uniforms, sizeof(paint_uniforms));
        }
        *last_layer = layer;
    };

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    // A terrain chunk whose bounding sphere is outside `frustum` is skipped in the
    // unbiased, ceiling and biased passes; the region walls are always drawn.
    // Four passes, one pipeline bind each, rather than binding per draw: layer 0,
    // the region walls with their back side culled, ceiling layers through the
    // ceiling pipeline, then the other layers above 0 through the depth-biased
    // pipeline (see header comment). Ties are decided by the biases and the
    // culls, not by this order. Vertex/index buffer bindings above persist
    // across the pipeline switch within this render pass.
    SDL_GPUTextureSamplerBinding shadow_bind = {};
    shadow_bind.texture = shadow.texture;
    shadow_bind.sampler = shadow.sampler;
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    SDL_BindGPUFragmentSamplers(pass, 0, &shadow_bind, 1);
    SDL_PushGPUFragmentUniformData(cmd, 1, &rubber, sizeof(rubber));
    SDL_PushGPUFragmentUniformData(cmd, 3, &lights, sizeof(lights));
    std::optional<std::size_t> last_unbiased_layer;
    for_each_draw([&](ChunkDraw const& chunk) {
        if (chunk.biased || chunk.wall) return;
        if (sphereOutside(frustum, chunk.sphere.center_mm, chunk.sphere.radius_mm)) return;
        push_for_layer(&last_unbiased_layer, chunk.layer, true);
        SDL_DrawGPUIndexedPrimitives(pass, chunk.num_indices, 1, chunk.first_index,
                                     chunk.vertex_offset, 0);
    });
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline_walls);
    SDL_BindGPUFragmentSamplers(pass, 0, &shadow_bind, 1);
    SDL_PushGPUFragmentUniformData(cmd, 1, &rubber, sizeof(rubber));
    SDL_PushGPUFragmentUniformData(cmd, 3, &lights, sizeof(lights));
    TerrainPaintFragUniforms const no_paints = makeTerrainPaintFragUniforms({}, 0, overview);
    SDL_PushGPUFragmentUniformData(cmd, 2, &no_paints, sizeof(no_paints));
    std::optional<std::size_t> last_wall_layer;
    for_each_draw([&](ChunkDraw const& chunk) {
        if (!chunk.wall) return;
        push_for_layer(&last_wall_layer, chunk.layer, false);
        SDL_DrawGPUIndexedPrimitives(pass, chunk.num_indices, 1, chunk.first_index,
                                     chunk.vertex_offset, 0);
    });
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline_ceiling);
    SDL_BindGPUFragmentSamplers(pass, 0, &shadow_bind, 1);
    SDL_PushGPUFragmentUniformData(cmd, 1, &rubber, sizeof(rubber));
    SDL_PushGPUFragmentUniformData(cmd, 3, &lights, sizeof(lights));
    std::optional<std::size_t> last_ceiling_layer;
    for_each_draw([&](ChunkDraw const& chunk) {
        if (!chunk.ceiling) return;
        if (sphereOutside(frustum, chunk.sphere.center_mm, chunk.sphere.radius_mm)) return;
        push_for_layer(&last_ceiling_layer, chunk.layer, true);
        SDL_DrawGPUIndexedPrimitives(pass, chunk.num_indices, 1, chunk.first_index,
                                     chunk.vertex_offset, 0);
    });
    // ISSUE 26-11-10-13 a slab of no thickness shows this pass's underside from below
    SDL_BindGPUGraphicsPipeline(pass, m_pipeline_biased);
    SDL_BindGPUFragmentSamplers(pass, 0, &shadow_bind, 1);
    SDL_PushGPUFragmentUniformData(cmd, 1, &rubber, sizeof(rubber));
    SDL_PushGPUFragmentUniformData(cmd, 3, &lights, sizeof(lights));
    std::optional<std::size_t> last_biased_layer;
    for_each_draw([&](ChunkDraw const& chunk) {
        if (!chunk.biased || chunk.ceiling) return;
        if (sphereOutside(frustum, chunk.sphere.center_mm, chunk.sphere.radius_mm)) return;
        push_for_layer(&last_biased_layer, chunk.layer, true);
        SDL_DrawGPUIndexedPrimitives(pass, chunk.num_indices, 1, chunk.first_index,
                                     chunk.vertex_offset, 0);
    });
}

void TerrainRenderer::renderDepth(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                                  float const matrix[16]) {
    if (m_pipeline_shadow == nullptr || m_chunks.empty()) return;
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
    for (ChunkDraw const& chunk : m_chunks) {
        SDL_DrawGPUIndexedPrimitives(pass, chunk.num_indices, 1, chunk.first_index,
                                     chunk.vertex_offset, 0);
    }
}

}  // namespace unbound::render3d
