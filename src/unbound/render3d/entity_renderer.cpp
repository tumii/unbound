#include "src/unbound/render3d/entity_renderer.hpp"

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

#include "src/unbound/render3d/entity_frag.spv.h"
#include "src/unbound/render3d/entity_vert.spv.h"
#include "src/unbound/render3d/primitives.hpp"
#include "src/unbound/render3d/terrain_mesh.hpp"

namespace unbound::render3d {

namespace {

// Mesh tessellation -- visual smoothness only (collision uses the physics
// shapes, never these meshes). Chosen so the largest on-screen entities (a
// 2.2 m heavy capsule up close, a 6 m mortar-blast sphere) still read as
// round without over-tessellating the mostly-small meshes.
constexpr int k_capsule_rings = 8;      // latitude bands per hemisphere cap
constexpr int k_capsule_segments = 24;  // subdivisions around the z axis
constexpr int k_sphere_rings = 16;      // latitude bands pole-to-pole
constexpr int k_sphere_segments = 24;   // subdivisions around the z axis

// Model-space radius of the shared sphere mesh (mm). Per-draw model matrices
// scale it uniformly to the requested world radius -- uniform scale keeps
// the upper-3x3 normal transform valid (see shaders/entity.vert).
constexpr float k_unit_sphere_radius_mm = 1.0f;

// std140 uniform blocks matching the GLSL declarations (two mat4s for the
// vertex block, one vec4 for the fragment block -- trivially aligned, no
// vec3-straddling scalars, so no padding surprises).
struct VertUniforms {
    float mvp[16];    // view_proj * model, column-major (camera3d.hpp)
    float model[16];  // model alone, rotates the normal (entity.vert)
};
struct FragUniforms {
    float color[4];  // rgba, straight alpha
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
    // One uniform buffer per stage: vertex set = 1 (mvp + model), fragment
    // set = 3 (color). SDL infers the set from the stage; num_uniform_buffers
    // is the count within that stage's uniform set.
    info.num_uniform_buffers = 1;
    SDL_GPUShader* shader = SDL_CreateGPUShader(device, &info);
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

}  // namespace

EntityRenderer::EntityRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                               SDL_GPUTextureFormat depth_format,
                               std::array<CapsuleDims, k_suit_mesh_count> const& suit_capsules)
    : m_device(device) {
    // --- Build + flatten the shared meshes into one vertex + one index
    // buffer --- (same base-vertex-offset scheme as TerrainRenderer). One
    // canonical capsule per suit plus one unit sphere; see the header for
    // why capsules are per-suit meshes instead of a scaled unit capsule.
    std::vector<TerrainVertex> vertices;
    std::vector<std::uint32_t> indices;
    auto const append = [&vertices, &indices](MeshData const& mesh) {
        MeshRange range;
        range.first_index = static_cast<std::uint32_t>(indices.size());
        range.num_indices = static_cast<std::uint32_t>(mesh.indices.size());
        range.vertex_offset = static_cast<std::int32_t>(vertices.size());
        vertices.insert(vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        indices.insert(indices.end(), mesh.indices.begin(), mesh.indices.end());
        return range;
    };
    for (int i = 0; i < k_suit_mesh_count; ++i) {
        CapsuleDims const& dims = suit_capsules[static_cast<std::size_t>(i)];
        m_capsule_meshes[static_cast<std::size_t>(i)] = append(buildCapsule(
            dims.radius_mm, dims.cylinder_height_mm, k_capsule_rings, k_capsule_segments));
        // Mesh is origin-centered with poles at +-(cylinder/2 + radius);
        // the feet anchor sits half a total height below the center.
        m_capsule_half_height_mm[static_cast<std::size_t>(i)] =
            static_cast<double>(dims.cylinder_height_mm) / 2.0 +
            static_cast<double>(dims.radius_mm);
    }
    m_sphere_mesh =
        append(buildUvSphere(k_unit_sphere_radius_mm, k_sphere_rings, k_sphere_segments));

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(TerrainVertex));
    std::uint32_t const index_bytes =
        static_cast<std::uint32_t>(indices.size() * sizeof(std::uint32_t));
    if (vertex_bytes == 0 || index_bytes == 0) fail("EntityRenderer: empty meshes");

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

    // One transfer buffer holds vertices then indices, uploaded to both GPU
    // buffers in a single copy pass (same shape as TerrainRenderer's upload).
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

    SDL_GPUTransferBufferLocation i_src = {};
    i_src.transfer_buffer = transfer;
    i_src.offset = vertex_bytes;
    SDL_GPUBufferRegion i_dst = {};
    i_dst.buffer = m_index_buffer;
    i_dst.offset = 0;
    i_dst.size = index_bytes;
    SDL_UploadToGPUBuffer(copy, &i_src, &i_dst, /*cycle=*/false);

    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(upload_cmd);
    SDL_ReleaseGPUTransferBuffer(device, transfer);

    // --- Graphics pipelines (two, sharing the shaders) ---
    SDL_GPUShader* vert =
        createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_entity_vert_spv, k_entity_vert_spv_len);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_entity_frag_spv,
                                       k_entity_frag_spv_len);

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

    auto const make_pipeline = [&](bool translucent, SDL_GPUCullMode cull_mode) {
        SDL_GPUColorTargetDescription color_target = {};
        color_target.format = color_format;
        if (translucent) {
            // Standard straight-alpha blend: color = src.rgb * src.a +
            // dst.rgb * (1 - src.a); destination alpha keeps the usual
            // ONE / ONE_MINUS_SRC_ALPHA composition (the swapchain's alpha
            // is unused, but keep it well-defined).
            color_target.blend_state.enable_blend = true;
            color_target.blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_SRC_ALPHA;
            color_target.blend_state.dst_color_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            color_target.blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
            color_target.blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
            color_target.blend_state.dst_alpha_blendfactor =
                SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
            color_target.blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
        }

        SDL_GPUGraphicsPipelineCreateInfo pipe = {};
        pipe.vertex_shader = vert;
        pipe.fragment_shader = frag;
        pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
        pipe.vertex_input_state.num_vertex_buffers = 1;
        pipe.vertex_input_state.vertex_attributes = attrs;
        pipe.vertex_input_state.num_vertex_attributes = 2;
        pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
        // Back-face culling ON for the opaque/translucent pipelines (unlike
        // the terrain milestone): the primitive meshes are closed solids
        // with guaranteed outward-CCW winding (primitives.hpp), and
        // camera3d's no-y-flip projection keeps world CCW on screen, so
        // culling is safe and halves the fragment work. The ghost-shell
        // pipeline passes NONE instead (see header comment).
        pipe.rasterizer_state.cull_mode = cull_mode;
        pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        // Depth: near->0, far->1 (camera3d.hpp), compare LESS, cleared to
        // 1.0 by GpuContext -- same convention as the terrain pipeline.
        // Translucents test against the opaque scene but do NOT write, so
        // overlapping effects blend instead of z-fighting each other out.
        pipe.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
        pipe.depth_stencil_state.enable_depth_test = true;
        pipe.depth_stencil_state.enable_depth_write = !translucent;
        pipe.target_info.color_target_descriptions = &color_target;
        pipe.target_info.num_color_targets = 1;
        pipe.target_info.depth_stencil_format = depth_format;
        pipe.target_info.has_depth_stencil_target = true;
        return SDL_CreateGPUGraphicsPipeline(device, &pipe);
    };

    m_opaque_pipeline = make_pipeline(/*translucent=*/false, SDL_GPU_CULLMODE_BACK);
    m_translucent_pipeline = make_pipeline(/*translucent=*/true, SDL_GPU_CULLMODE_BACK);
    m_ghost_shell_pipeline = make_pipeline(/*translucent=*/true, SDL_GPU_CULLMODE_NONE);
    // Shaders are baked into the pipelines; release the standalone handles.
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    if (m_opaque_pipeline == nullptr || m_translucent_pipeline == nullptr ||
        m_ghost_shell_pipeline == nullptr) {
        fail("SDL_CreateGPUGraphicsPipeline failed");
    }
}

EntityRenderer::~EntityRenderer() {
    if (m_device == nullptr) return;
    if (m_opaque_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_opaque_pipeline);
    if (m_translucent_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_translucent_pipeline);
    }
    if (m_ghost_shell_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_ghost_shell_pipeline);
    }
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
}

void EntityRenderer::begin(Mat4 const& view_proj, Vec3 const& camera_pos_mm,
                           Vec3 const& camera_forward) {
    m_view_proj = view_proj;
    m_camera_pos_mm = camera_pos_mm;
    m_camera_forward = normalized(camera_forward);
    m_opaque.clear();
    m_translucent.clear();
    m_ghost_shell.clear();
}

void EntityRenderer::addDraw(std::vector<PendingDraw>* list, MeshRange const& mesh,
                             Vec3 const& center_mm, double scale, SDL_FColor const& color) {
    // Model = translate to the entity center, uniform-scale about it (double
    // math from camera3d, narrowed to float32 here -- the upload boundary).
    Mat4 const model = translation(center_mm) * uniformScale(scale);
    Mat4 const mvp = m_view_proj * model;

    PendingDraw draw;
    draw.mesh = mesh;
    for (int i = 0; i < 16; ++i) {
        draw.mvp[i] = static_cast<float>(mvp.data[static_cast<std::size_t>(i)]);
        draw.model[i] = static_cast<float>(model.data[static_cast<std::size_t>(i)]);
    }
    draw.color[0] = color.r;
    draw.color[1] = color.g;
    draw.color[2] = color.b;
    draw.color[3] = color.a;
    draw.view_depth_mm = dot(m_camera_forward, center_mm - m_camera_pos_mm);
    list->push_back(draw);
}

void EntityRenderer::addCapsule(int suit_index, Vec3 const& feet_pos_mm, SDL_FColor const& color) {
    if (suit_index < 0 || suit_index >= k_suit_mesh_count) return;
    // Feet anchor -> mesh center: the capsule mesh is origin-centered, the
    // game anchors players at the ground-contact point (lowest point).
    Vec3 center = feet_pos_mm;
    center.z += m_capsule_half_height_mm[static_cast<std::size_t>(suit_index)];
    addDraw(&m_opaque, m_capsule_meshes[static_cast<std::size_t>(suit_index)], center,
            /*scale=*/1.0, color);
}

void EntityRenderer::addTranslucentCapsule(int suit_index, Vec3 const& feet_pos_mm,
                                           double inflate_scale, SDL_FColor const& color) {
    if (suit_index < 0 || suit_index >= k_suit_mesh_count) return;
    // Same feet -> mesh-center offset as addCapsule; addDraw's
    // translation(center) * uniformScale(inflate_scale) then scales the
    // origin-centered mesh about that center before placing it.
    Vec3 center = feet_pos_mm;
    center.z += m_capsule_half_height_mm[static_cast<std::size_t>(suit_index)];
    addDraw(&m_translucent, m_capsule_meshes[static_cast<std::size_t>(suit_index)], center,
            inflate_scale, color);
}

void EntityRenderer::addSphere(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color) {
    if (radius_mm <= 0.0) return;
    addDraw(&m_opaque, m_sphere_mesh, center_mm, radius_mm / k_unit_sphere_radius_mm, color);
}

void EntityRenderer::addTranslucentSphere(Vec3 const& center_mm, double radius_mm,
                                          SDL_FColor const& color) {
    if (radius_mm <= 0.0) return;
    addDraw(&m_translucent, m_sphere_mesh, center_mm, radius_mm / k_unit_sphere_radius_mm, color);
}

void EntityRenderer::addGhostShell(Vec3 const& center_mm, double radius_mm,
                                   SDL_FColor const& color) {
    if (radius_mm <= 0.0) return;
    addDraw(&m_ghost_shell, m_sphere_mesh, center_mm, radius_mm / k_unit_sphere_radius_mm, color);
}

void EntityRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass) {
    if (m_opaque.empty() && m_translucent.empty() && m_ghost_shell.empty()) return;

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    auto const record = [&](std::vector<PendingDraw> const& draws) {
        for (PendingDraw const& draw : draws) {
            VertUniforms vert_uniforms;
            std::memcpy(vert_uniforms.mvp, draw.mvp, sizeof(vert_uniforms.mvp));
            std::memcpy(vert_uniforms.model, draw.model, sizeof(vert_uniforms.model));
            FragUniforms frag_uniforms;
            std::memcpy(frag_uniforms.color, draw.color, sizeof(frag_uniforms.color));
            SDL_PushGPUVertexUniformData(cmd, 0, &vert_uniforms, sizeof(vert_uniforms));
            SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));
            SDL_DrawGPUIndexedPrimitives(pass, draw.mesh.num_indices, 1, draw.mesh.first_index,
                                         draw.mesh.vertex_offset, 0);
        }
    };

    if (!m_opaque.empty()) {
        SDL_BindGPUGraphicsPipeline(pass, m_opaque_pipeline);
        record(m_opaque);
    }
    if (!m_translucent.empty()) {
        // Back-to-front by view depth so alpha blending composes correctly
        // (plan risk note: one sorted pass, no OIT). stable_sort keeps
        // submission order for equal depths (e.g. concentric explosions).
        std::stable_sort(m_translucent.begin(), m_translucent.end(),
                         [](PendingDraw const& a, PendingDraw const& b) {
                             return a.view_depth_mm > b.view_depth_mm;
                         });
        SDL_BindGPUGraphicsPipeline(pass, m_translucent_pipeline);
        record(m_translucent);
    }
    if (!m_ghost_shell.empty()) {
        // Own pipeline (cull NONE, see header comment): drawn last so an
        // enclosing shell composites over everything else already resolved.
        std::stable_sort(m_ghost_shell.begin(), m_ghost_shell.end(),
                         [](PendingDraw const& a, PendingDraw const& b) {
                             return a.view_depth_mm > b.view_depth_mm;
                         });
        SDL_BindGPUGraphicsPipeline(pass, m_ghost_shell_pipeline);
        record(m_ghost_shell);
    }
}

}  // namespace unbound::render3d
