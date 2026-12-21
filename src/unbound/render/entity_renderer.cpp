/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/entity_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <string>

#include "src/unbound/render/depth_convention.hpp"
#include "src/unbound/render/entity_frag.spv.h"
#include "src/unbound/render/entity_instances.hpp"
#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/entity_vert.spv.h"
#include "src/unbound/render/entity_vertex.hpp"
#include "src/unbound/render/hemisphere_mesh.hpp"
#include "src/unbound/render/mail_pattern.hpp"
#include "src/unbound/render/mesh_view_uniforms.hpp"
#include "src/unbound/render/primitives.hpp"
#include "src/unbound/render/scene_light.hpp"
#include "src/unbound/render/ski_dish_tuning.hpp"
#include "src/unbound/render/terrain_mesh.hpp"
#include "src/unbound/render/tube_skin.hpp"
#include "src/unbound/render/tube_vert.spv.h"
#include "src/unbound/render/view_cull.hpp"

namespace unbound::render3d {

namespace {

// Margin added to a rigid draw's bounding radius before the view test: covers the float32
// narrowing of the matrix and the vertices (below 0.1 mm at 1 km from the origin), so the
// double-precision test never drops a triangle the GPU would rasterise.
constexpr double k_rigid_cull_slack_mm = 1.0;

// Mesh tessellation -- visual smoothness only (collision uses the physics
// shapes, never these meshes). Chosen so the largest on-screen entities (a
// 2.2 m heavy capsule up close, a 6 m mortar-blast sphere) still read as
// round without over-tessellating the mostly-small meshes.
constexpr int k_capsule_rings = 8;      // latitude bands per hemisphere cap
constexpr int k_capsule_segments = 24;  // subdivisions around the z axis
constexpr int k_dish_rings = 6;         // ski dish bands, pole to rim

// Model-space radius of the shared sphere mesh (mm). Per-draw model matrices
// scale it uniformly to the requested world radius -- uniform scale keeps
// the upper-3x3 normal transform valid (see shaders/entity.vert).
constexpr float k_unit_sphere_radius_mm = 1.0f;

// Model-space half extent of the shared unit box mesh (mm). addOrientedBox scales it
// non-uniformly per draw to the requested world half extents via its own basis matrix.
constexpr float k_unit_box_half_extent_mm = 1.0f;

// Model-space base radius and height of the shared unit cone mesh (mm, buildCone's own unit
// convention). addOrientedCone/addTranslucentOrientedCone scale it non-uniformly per draw via
// their own basis matrix.
constexpr float k_unit_cone_base_radius_mm = 1.0f;
constexpr float k_unit_cone_height_mm = 1.0f;

// Model-space radius and half length of the shared unit cylinder mesh (mm). addOrientedCylinder
// scales it non-uniformly per draw via its own basis matrix.
constexpr float k_unit_cylinder_radius_mm = 1.0f;
constexpr float k_unit_cylinder_half_length_mm = 1.0f;

// Model-space distance from the mesh origin to the farthest point of each shared unit mesh (mm),
// the local radius modelOutsideView bounds a draw with: a box or wedge corner (1, 1, 1); a
// cylinder rim point (radius 1 at z = +-1); the cone's base rim and apex (both 1 from its base
// centre); the hemisphere's unit surface.
constexpr double k_unit_box_corner_radius_mm = 1.7320508075688772;
constexpr double k_unit_cylinder_rim_radius_mm = 1.4142135623730951;
constexpr double k_unit_cone_reach_mm = 1.0;
constexpr double k_unit_hemisphere_radius_mm = 1.0;

// Builds a model matrix (column-vector convention, matching translation()/uniformScale() in
// camera3d.hpp) from three explicit basis columns plus a translation -- what addOrientedBox needs
// and neither of camera3d.hpp's two builders (rigid translate, uniform scale) can express.
Mat4 basisModel(Vec3 const& col_x, Vec3 const& col_y, Vec3 const& col_z, Vec3 const& translate) {
    Mat4 m = Mat4::identity();
    m.at(0, 0) = col_x.x;
    m.at(1, 0) = col_x.y;
    m.at(2, 0) = col_x.z;
    m.at(0, 1) = col_y.x;
    m.at(1, 1) = col_y.y;
    m.at(2, 1) = col_y.z;
    m.at(0, 2) = col_z.x;
    m.at(1, 2) = col_z.y;
    m.at(2, 2) = col_z.z;
    m.at(0, 3) = translate.x;
    m.at(1, 3) = translate.y;
    m.at(2, 3) = translate.z;
    return m;
}
// The (model, normal_matrix) pair addOrientedBox/addTranslucentOrientedBox need: same basis/
// handedness handling for both (see addOrientedBox's own doc comment for the winding-correction
// rationale) -- shared here so the translucent twin doesn't duplicate it.
struct OrientedBoxMatrices {
    Mat4 model;
    Mat4 normal_matrix;
};

OrientedBoxMatrices orientedBoxMatrices(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                                        Vec3 const& forward, Vec3 const& right, Vec3 const& up) {
    bool const left_handed = dot(right, cross(up, forward)) < 0.0;
    Vec3 const corrected_right = left_handed ? right * -1.0 : right;
    Mat4 const model = basisModel(corrected_right * half_extents_mm.x, up * half_extents_mm.y,
                                  forward * half_extents_mm.z, center_mm);
    Mat4 const normal_matrix =
        basisModel(corrected_right * (1.0 / half_extents_mm.x), up * (1.0 / half_extents_mm.y),
                   forward * (1.0 / half_extents_mm.z), Vec3{});
    return {model, normal_matrix};
}

// The (model, normal_matrix) pair addOrientedCone/addTranslucentOrientedCone need: places the
// shared unit cone (apex at model +z, base at model z = 0) so its axis runs from base_center_mm to
// apex_mm and its circular cross-section scales to base_radius_mm. `right`/`up` are built here
// (not caller-supplied, unlike addOrientedBox) from an arbitrary world reference perpendicular to
// the axis -- right-handed by construction (up = cross(axis, right), so right x up = axis), so
// unlike addOrientedBox there is no winding correction to make.
struct OrientedConeMatrices {
    Mat4 model;
    Mat4 normal_matrix;
};

OrientedConeMatrices orientedConeMatrices(Vec3 const& apex_mm, Vec3 const& base_center_mm,
                                          double base_radius_mm) {
    Vec3 const axis_vec = apex_mm - base_center_mm;
    double const height_mm = std::sqrt(dot(axis_vec, axis_vec));
    Vec3 const axis = axis_vec * (1.0 / height_mm);
    Vec3 const reference = std::fabs(axis.z) > 0.999 ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 0.0, 1.0};
    Vec3 const right = normalized(cross(reference, axis));
    Vec3 const up = cross(axis, right);
    Mat4 const model =
        basisModel(right * base_radius_mm, up * base_radius_mm, axis * height_mm, base_center_mm);
    Mat4 const normal_matrix =
        basisModel(right * (1.0 / base_radius_mm), up * (1.0 / base_radius_mm),
                   axis * (1.0 / height_mm), Vec3{});
    return {model, normal_matrix};
}

// The (model, normal_matrix) pair addOrientedCylinder needs: places the shared unit cylinder
// (axis along model z, radius 1mm, half length 1mm) so its axis is `axis` (caller-supplied, unlike
// addOrientedCone's derived-from-two-points axis) and its span is `half_length_mm` either way from
// `center_mm`. `right`/`up` are built the same arbitrary-reference construction as
// orientedConeMatrices (right-handed, so no winding correction is needed).
struct OrientedCylinderMatrices {
    Mat4 model;
    Mat4 normal_matrix;
};

OrientedCylinderMatrices orientedCylinderMatrices(Vec3 const& center_mm, Vec3 const& axis,
                                                  double radius_mm, double half_length_mm) {
    Vec3 const reference = std::fabs(axis.z) > 0.999 ? Vec3{1.0, 0.0, 0.0} : Vec3{0.0, 0.0, 1.0};
    Vec3 const right = normalized(cross(reference, axis));
    Vec3 const up = cross(axis, right);
    Mat4 const model =
        basisModel(right * radius_mm, up * radius_mm, axis * half_length_mm, center_mm);
    Mat4 const normal_matrix = basisModel(right * (1.0 / radius_mm), up * (1.0 / radius_mm),
                                          axis * (1.0 / half_length_mm), Vec3{});
    return {model, normal_matrix};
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

EntityRenderer::EntityRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                               SDL_GPUTextureFormat depth_format,
                               std::array<CapsuleDims, k_suit_mesh_count> const& suit_capsules,
                               std::span<EntityMeshData const> extra_meshes)
    : m_device(device) {
    // --- Build + flatten the shared meshes into one vertex + one index
    // buffer --- (same base-vertex-offset scheme as TerrainRenderer). One
    // canonical capsule per suit plus one unit sphere; see the header for
    // why capsules are per-suit meshes instead of a scaled unit capsule.
    std::vector<EntityVertex> vertices;
    std::vector<std::uint32_t> indices;
    auto const append = [&vertices, &indices](MeshData const& mesh) {
        MeshRange range;
        range.first_index = static_cast<std::uint32_t>(indices.size());
        range.num_indices = static_cast<std::uint32_t>(mesh.indices.size());
        range.vertex_offset = static_cast<std::int32_t>(vertices.size());
        for (TerrainVertex const& vertex : mesh.vertices) {
            vertices.push_back(
                EntityVertex{.position = vertex.position,
                             .normal = vertex.normal,
                             .tone = static_cast<std::uint32_t>(MeshTone::k_primary)});
        }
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
    for (std::size_t level = 0; level < k_round_level_count; ++level) {
        m_sphere_meshes[level] = append(buildUvSphere(
            k_unit_sphere_radius_mm, roundLevelRings(level), k_round_level_segments[level]));
    }
    m_box_mesh = append(buildBoxMesh(k_unit_box_half_extent_mm, k_unit_box_half_extent_mm,
                                     k_unit_box_half_extent_mm));
    m_wedge_mesh = append(buildWedgeMesh(k_unit_box_half_extent_mm, k_unit_box_half_extent_mm,
                                         k_unit_box_half_extent_mm));
    for (std::size_t level = 0; level < k_round_level_count; ++level) {
        int const segments = k_round_level_segments[level];
        m_cone_meshes[level] =
            append(buildCone(k_unit_cone_base_radius_mm, k_unit_cone_height_mm, segments));
        m_cylinder_meshes[level] = append(
            buildCylinder(k_unit_cylinder_radius_mm, k_unit_cylinder_half_length_mm, segments));
        m_cylinder_side_meshes[level] = m_cylinder_meshes[level];
        m_cylinder_side_meshes[level].num_indices = static_cast<std::uint32_t>(6 * segments);
    }
    m_dish_mesh =
        append(buildSphericalCapMesh(static_cast<float>(unbound::render::k_ski_dish_mesh_height),
                                     k_capsule_segments, k_dish_rings));
    auto const append_toned = [&vertices, &indices](EntityMeshData const& mesh) {
        MeshRange range;
        range.first_index = static_cast<std::uint32_t>(indices.size());
        range.num_indices = static_cast<std::uint32_t>(mesh.indices.size());
        range.vertex_offset = static_cast<std::int32_t>(vertices.size());
        vertices.insert(vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        indices.insert(indices.end(), mesh.indices.begin(), mesh.indices.end());
        return range;
    };
    m_hemisphere_mesh = append_toned(buildHemisphereMesh());
    m_tube_mesh = append_toned(buildTubeSkinMesh());
    m_rigid_meshes.reserve(extra_meshes.size());
    for (EntityMeshData const& mesh : extra_meshes) {
        RigidMeshRanges ranges;
        ranges.outward.first_index = static_cast<std::uint32_t>(indices.size());
        ranges.outward.num_indices = static_cast<std::uint32_t>(mesh.indices.size());
        ranges.outward.vertex_offset = static_cast<std::int32_t>(vertices.size());
        vertices.insert(vertices.end(), mesh.vertices.begin(), mesh.vertices.end());
        indices.insert(indices.end(), mesh.indices.begin(), mesh.indices.end());
        ranges.bound = meshBoundingSphere(mesh);
        ranges.reversed = ranges.outward;
        ranges.reversed.first_index = static_cast<std::uint32_t>(indices.size());
        for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            indices.push_back(mesh.indices[i]);
            indices.push_back(mesh.indices[i + 2]);
            indices.push_back(mesh.indices[i + 1]);
        }
        m_rigid_meshes.push_back(ranges);
    }

    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(EntityVertex));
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

    // --- Graphics pipelines: four on the entity shaders, the tube skin pipeline on tube.vert and
    // the entity fragment shader ---
    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_entity_vert_spv,
                                       k_entity_vert_spv_len, 1, 1);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_entity_frag_spv,
                                       k_entity_frag_spv_len, 1, 1);
    SDL_GPUShader* tube_vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_tube_vert_spv,
                                            k_tube_vert_spv_len, 2, 0);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(EntityVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vbuf_desc.instance_step_rate = 0;

    SDL_GPUVertexAttribute attrs[6] = {};
    attrs[0].location = 0;  // in_position
    attrs[0].buffer_slot = 0;
    attrs[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attrs[0].offset = offsetof(EntityVertex, position);
    attrs[1].location = 1;  // in_normal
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

    auto const make_pipeline = [&](SDL_GPUShader* vertex_shader, bool translucent,
                                   SDL_GPUCullMode cull_mode,
                                   SDL_GPUFillMode fill_mode = SDL_GPU_FILLMODE_FILL) {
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
        pipe.vertex_shader = vertex_shader;
        pipe.fragment_shader = frag;
        pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
        pipe.vertex_input_state.num_vertex_buffers = 1;
        pipe.vertex_input_state.vertex_attributes = attrs;
        pipe.vertex_input_state.num_vertex_attributes = 6;
        pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
        pipe.rasterizer_state.fill_mode = fill_mode;
        // Back-face culling ON for the opaque/translucent pipelines (unlike
        // the terrain milestone): the primitive meshes are closed solids
        // with guaranteed outward-CCW winding (primitives.hpp), and
        // camera3d's no-y-flip projection keeps world CCW on screen, so
        // culling is safe and halves the fragment work. The ghost-shell
        // pipeline passes NONE instead (see header comment).
        pipe.rasterizer_state.cull_mode = cull_mode;
        pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
        // Depth: reversed Z (camera3d.hpp), k_depth_compare_op and
        // k_depth_clear (depth_convention.hpp) -- same convention as the terrain pipeline.
        // Translucents test against the opaque scene but do NOT write, so
        // overlapping effects blend instead of z-fighting each other out.
        pipe.depth_stencil_state.compare_op = k_depth_compare_op;
        pipe.depth_stencil_state.enable_depth_test = true;
        pipe.depth_stencil_state.enable_depth_write = !translucent;
        pipe.target_info.color_target_descriptions = &color_target;
        pipe.target_info.num_color_targets = 1;
        pipe.target_info.depth_stencil_format = depth_format;
        pipe.target_info.has_depth_stencil_target = true;
        return SDL_CreateGPUGraphicsPipeline(device, &pipe);
    };

    m_opaque_pipeline = make_pipeline(vert, /*translucent=*/false, SDL_GPU_CULLMODE_BACK);
    m_translucent_pipeline = make_pipeline(vert, /*translucent=*/true, SDL_GPU_CULLMODE_BACK);
    m_ghost_shell_pipeline = make_pipeline(vert, /*translucent=*/true, SDL_GPU_CULLMODE_NONE);
    // Front-face cull: see addOutlineCapsule's own doc -- only its back faces ever rasterize
    // outside the base opaque mesh's own depth, concentrating an enlarged shell's colour at the
    // silhouette ring instead of tinting the whole face.
    m_outline_pipeline = make_pipeline(vert, /*translucent=*/true, SDL_GPU_CULLMODE_FRONT);
    m_tube_pipeline = make_pipeline(tube_vert, /*translucent=*/false, SDL_GPU_CULLMODE_BACK);
    m_opaque_wire_pipeline =
        make_pipeline(vert, /*translucent=*/false, SDL_GPU_CULLMODE_BACK, SDL_GPU_FILLMODE_LINE);
    m_tube_wire_pipeline = make_pipeline(tube_vert, /*translucent=*/false, SDL_GPU_CULLMODE_BACK,
                                         SDL_GPU_FILLMODE_LINE);
    // Shaders are baked into the pipelines; release the standalone handles.
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, tube_vert);
    SDL_ReleaseGPUShader(device, frag);
    if (m_opaque_pipeline == nullptr || m_translucent_pipeline == nullptr ||
        m_ghost_shell_pipeline == nullptr || m_outline_pipeline == nullptr ||
        m_tube_pipeline == nullptr || m_opaque_wire_pipeline == nullptr ||
        m_tube_wire_pipeline == nullptr) {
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
    if (m_outline_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_outline_pipeline);
    }
    if (m_tube_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_tube_pipeline);
    if (m_opaque_wire_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_opaque_wire_pipeline);
    }
    if (m_tube_wire_pipeline != nullptr) {
        SDL_ReleaseGPUGraphicsPipeline(m_device, m_tube_wire_pipeline);
    }
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
    if (m_index_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_index_buffer);
    if (m_instance_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_instance_buffer);
    if (m_instance_upload != nullptr) SDL_ReleaseGPUTransferBuffer(m_device, m_instance_upload);
}

void EntityRenderer::begin(Mat4 const& view_proj, Vec3 const& camera_pos_mm,
                           Vec3 const& camera_forward, bool emissive) {
    m_view_proj = view_proj;
    m_frustum = viewFrustum(view_proj);
    m_emissive = emissive;
    m_camera_pos_mm = camera_pos_mm;
    m_camera_forward = normalized(camera_forward);
    m_lighting = k_flat_entity_lighting;
    m_detail_scale = DetailScale{};
    m_mesh_view = render::MeshView::k_shaded;
    m_opaque.clear();
    m_translucent.clear();
    m_ghost_shell.clear();
    m_outline.clear();
    m_carries.clear();
    m_tubes.clear();
    m_prepared = false;
}

void EntityRenderer::setDetailScale(DetailScale const& scale) { m_detail_scale = scale; }

void EntityRenderer::setMeshView(render::MeshView view) { m_mesh_view = view; }

double EntityRenderer::projectedSizePx(Vec3 const& at_mm, double size_mm) const {
    return render3d::projectedSizePx(m_detail_scale, m_camera_pos_mm, at_mm, size_mm);
}

std::size_t EntityRenderer::roundLevel(Vec3 const& at_mm, double radius_mm) const {
    return roundDetailLevel(projectedSizePx(at_mm, radius_mm));
}

void EntityRenderer::setLighting(EntityLighting const& lighting) { m_lighting = lighting; }

void EntityRenderer::addDraw(std::vector<PendingDraw>* list, MeshRange const& mesh,
                             Mat4 const& model, Mat4 const& normal_matrix, SDL_FColor const& color,
                             float glow, double radius_start_mm, double radius_end_mm) {
    Mat4 const mvp = m_view_proj * model;
    Vec3 const center_mm{model.at(0, 3), model.at(1, 3), model.at(2, 3)};

    PendingDraw draw;
    draw.mesh = mesh;
    for (int i = 0; i < 16; ++i) {
        draw.mvp[i] = static_cast<float>(mvp.data[static_cast<std::size_t>(i)]);
        draw.normal_matrix[i] = static_cast<float>(normal_matrix.data[static_cast<std::size_t>(i)]);
    }
    for (std::size_t tone = 0; tone < 4; ++tone) {
        draw.palette[tone * 4 + 0] = color.r;
        draw.palette[tone * 4 + 1] = color.g;
        draw.palette[tone * 4 + 2] = color.b;
        draw.palette[tone * 4 + 3] = color.a;
        draw.tone_glow[tone] = 1.0f;
    }
    draw.glow = glow > 0.0f ? glow : 0.0f;
    draw.radius_start_mm = static_cast<float>(radius_start_mm);
    draw.radius_end_mm = static_cast<float>(radius_end_mm);
    draw.view_depth_mm = dot(m_camera_forward, center_mm - m_camera_pos_mm);
    draw.lighting = m_lighting;
    Vec3 const to_camera = m_camera_pos_mm - center_mm;
    double const camera_distance_mm = std::sqrt(dot(to_camera, to_camera));
    if (camera_distance_mm > 0.0) {
        Vec3 const view = to_camera * (1.0 / camera_distance_mm);
        draw.view[0] = static_cast<float>(view.x);
        draw.view[1] = static_cast<float>(view.y);
        draw.view[2] = static_cast<float>(view.z);
    }
    list->push_back(draw);
}

bool EntityRenderer::modelOutsideView(Mat4 const& model, double local_radius_mm,
                                      double radial_scale) const {
    BoundingSphere const bound = modelSphere(model, local_radius_mm, radial_scale);
    return sphereOutside(m_frustum, bound.center_mm, bound.radius_mm + k_rigid_cull_slack_mm);
}

void EntityRenderer::addCapsule(int suit_index, Vec3 const& feet_pos_mm, SDL_FColor const& color,
                                float glow) {
    if (suit_index < 0 || suit_index >= k_suit_mesh_count) return;
    // Feet anchor -> mesh center: the capsule mesh is origin-centered, the
    // game anchors players at the ground-contact point (lowest point).
    Vec3 center = feet_pos_mm;
    center.z += m_capsule_half_height_mm[static_cast<std::size_t>(suit_index)];
    // Model = translate to the entity center, uniform-scale about it (double math from camera3d,
    // narrowed to float32 in addDraw -- the upload boundary). Uniform scale, so the normal
    // matrix is the model matrix itself (see addDraw's own doc comment).
    Mat4 const model = translation(center) * uniformScale(1.0);
    addDraw(&m_opaque, m_capsule_meshes[static_cast<std::size_t>(suit_index)], model, model, color,
            glow);
}

void EntityRenderer::applyRimFalloff(PendingDraw* draw, Vec3 const& center_mm,
                                     float rim_exponent) const {
    if (!(rim_exponent > 0.0f)) return;
    Vec3 const to_center = center_mm - m_camera_pos_mm;
    double const distance_mm = std::sqrt(dot(to_center, to_center));
    if (distance_mm <= 0.0) return;
    Vec3 const scaled = to_center * (static_cast<double>(rim_exponent) / distance_mm);
    draw->rim[0] = static_cast<float>(scaled.x);
    draw->rim[1] = static_cast<float>(scaled.y);
    draw->rim[2] = static_cast<float>(scaled.z);
}

void EntityRenderer::addTranslucentCapsule(int suit_index, Vec3 const& feet_pos_mm,
                                           double inflate_scale, SDL_FColor const& color,
                                           float glow, float rim_exponent) {
    if (suit_index < 0 || suit_index >= k_suit_mesh_count) return;
    // Same feet -> mesh-center offset as addCapsule; translation(center) *
    // uniformScale(inflate_scale) then scales the origin-centered mesh about that center before
    // placing it.
    Vec3 center = feet_pos_mm;
    center.z += m_capsule_half_height_mm[static_cast<std::size_t>(suit_index)];
    Mat4 const model = translation(center) * uniformScale(inflate_scale);
    addDraw(&m_translucent, m_capsule_meshes[static_cast<std::size_t>(suit_index)], model, model,
            color, glow);
    applyRimFalloff(&m_translucent.back(), center, rim_exponent);
}

void EntityRenderer::addOutlineCapsule(int suit_index, Vec3 const& feet_pos_mm,
                                       double inflate_scale, SDL_FColor const& color, float glow,
                                       float rim_exponent) {
    if (suit_index < 0 || suit_index >= k_suit_mesh_count) return;
    // Identical placement math to addTranslucentCapsule -- only the target list (and therefore the
    // front-face-culled pipeline render() binds for it) differs.
    Vec3 center = feet_pos_mm;
    center.z += m_capsule_half_height_mm[static_cast<std::size_t>(suit_index)];
    Mat4 const model = translation(center) * uniformScale(inflate_scale);
    addDraw(&m_outline, m_capsule_meshes[static_cast<std::size_t>(suit_index)], model, model, color,
            glow);
    applyRimFalloff(&m_outline.back(), center, rim_exponent);
}

void EntityRenderer::addSphere(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color,
                               float glow) {
    if (radius_mm <= 0.0) return;
    Mat4 const model = translation(center_mm) * uniformScale(radius_mm / k_unit_sphere_radius_mm);
    if (modelOutsideView(model, k_unit_sphere_radius_mm)) return;
    addDraw(&m_opaque, m_sphere_meshes[roundLevel(center_mm, radius_mm)], model, model, color,
            glow);
}

void EntityRenderer::addTranslucentSphere(Vec3 const& center_mm, double radius_mm,
                                          SDL_FColor const& color, float glow) {
    if (radius_mm <= 0.0) return;
    Mat4 const model = translation(center_mm) * uniformScale(radius_mm / k_unit_sphere_radius_mm);
    if (modelOutsideView(model, k_unit_sphere_radius_mm)) return;
    addDraw(&m_translucent, m_sphere_meshes[roundLevel(center_mm, radius_mm)], model, model, color,
            glow);
}

void EntityRenderer::addGhostShell(Vec3 const& center_mm, double radius_mm, SDL_FColor const& color,
                                   float glow) {
    if (radius_mm <= 0.0) return;
    Mat4 const model = translation(center_mm) * uniformScale(radius_mm / k_unit_sphere_radius_mm);
    if (modelOutsideView(model, k_unit_sphere_radius_mm)) return;
    addDraw(&m_ghost_shell, m_sphere_meshes[roundLevel(center_mm, radius_mm)], model, model, color,
            glow);
}

void EntityRenderer::addTranslucentDish(Vec3 const& bottom_mm, Vec3 const& up,
                                        Vec3 const& long_axis, double long_radius_mm,
                                        double short_radius_mm, double height_mm,
                                        SDL_FColor const& color, float glow) {
    if (long_radius_mm <= 0.0 || short_radius_mm <= 0.0 || height_mm <= 0.0) return;
    Vec3 const short_axis = cross(up, long_axis);
    OrientedBoxMatrices const matrices = orientedBoxMatrices(
        bottom_mm,
        Vec3{long_radius_mm, short_radius_mm, height_mm / unbound::render::k_ski_dish_mesh_height},
        up, long_axis, short_axis);
    addDraw(&m_ghost_shell, m_dish_mesh, matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentHemisphere(Vec3 const& center_mm, Vec3 const& pole,
                                              double radius_mm, SDL_FColor const& color, float glow,
                                              float rim_exponent) {
    if (radius_mm <= 0.0 || !(color.a > 0.0f)) return;
    Mat4 const model = hemisphereModel(center_mm, pole, radius_mm);
    if (modelOutsideView(model, k_unit_hemisphere_radius_mm)) return;
    addDraw(&m_ghost_shell, m_hemisphere_mesh, model, model, color, glow);
    applyRimFalloff(&m_ghost_shell.back(), center_mm, rim_exponent);
}

void EntityRenderer::addTranslucentHemisphereRamp(Vec3 const& center_mm, Vec3 const& pole,
                                                  double radius_mm,
                                                  std::array<SDL_FColor, 4> const& palette) {
    if (radius_mm <= 0.0) return;
    if (std::ranges::none_of(palette, [](SDL_FColor const& c) { return c.a > 0.0f; })) return;
    Mat4 const model = hemisphereModel(center_mm, pole, radius_mm);
    if (modelOutsideView(model, k_unit_hemisphere_radius_mm)) return;
    addDraw(&m_ghost_shell, m_hemisphere_mesh, model, model, palette[0], 0.0f);
    PendingDraw& draw = m_ghost_shell.back();
    for (std::size_t tone = 0; tone < palette.size(); ++tone) {
        draw.palette[tone * 4 + 0] = palette[tone].r;
        draw.palette[tone * 4 + 1] = palette[tone].g;
        draw.palette[tone * 4 + 2] = palette[tone].b;
        draw.palette[tone * 4 + 3] = palette[tone].a;
    }
    draw.lighting = k_unlit_entity_lighting;
    draw.skin = SkinPattern::k_view_ramp;
}

Mat4 EntityRenderer::hemisphereModel(Vec3 const& center_mm, Vec3 const& pole, double radius_mm) {
    Vec3 const helper = std::abs(pole.z) < 0.9 ? Vec3{0.0, 0.0, 1.0} : Vec3{1.0, 0.0, 0.0};
    Vec3 const e1 = normalized(cross(helper, pole));
    Vec3 const e2 = cross(pole, e1);
    return basisModel(e1 * radius_mm, e2 * radius_mm, pole * radius_mm, center_mm);
}

void EntityRenderer::addOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                                    Vec3 const& forward, Vec3 const& right, Vec3 const& up,
                                    SDL_FColor const& color, float glow) {
    if (half_extents_mm.x <= 0.0 || half_extents_mm.y <= 0.0 || half_extents_mm.z <= 0.0) return;
    // Accept either handedness (see the header's own doc comment): a box is symmetric under
    // mirroring any one local axis, so negating `right` when the input basis is left-handed
    // describes the identical solid while restoring the right-handed winding the shared mesh's
    // baked CCW-outward triangles (primitives.hpp) need to stay front-facing under back-face cull.
    OrientedBoxMatrices const matrices =
        orientedBoxMatrices(center_mm, half_extents_mm, forward, right, up);
    if (modelOutsideView(matrices.model, k_unit_box_corner_radius_mm)) return;
    addDraw(&m_opaque, m_box_mesh, matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addOrientedWedge(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                                      Vec3 const& forward, Vec3 const& right, Vec3 const& up,
                                      SDL_FColor const& color, float glow) {
    if (half_extents_mm.x <= 0.0 || half_extents_mm.y <= 0.0 || half_extents_mm.z <= 0.0) return;
    bool const left_handed = dot(right, cross(up, forward)) < 0.0;
    Vec3 const corrected_forward = left_handed ? forward * -1.0 : forward;
    Mat4 const model = basisModel(right * half_extents_mm.x, up * half_extents_mm.y,
                                  corrected_forward * half_extents_mm.z, center_mm);
    Mat4 const normal_matrix =
        basisModel(right * (1.0 / half_extents_mm.x), up * (1.0 / half_extents_mm.y),
                   corrected_forward * (1.0 / half_extents_mm.z), Vec3{});
    if (modelOutsideView(model, k_unit_box_corner_radius_mm)) return;
    addDraw(&m_opaque, m_wedge_mesh, model, normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentOrientedBox(Vec3 const& center_mm, Vec3 const& half_extents_mm,
                                               Vec3 const& forward, Vec3 const& right,
                                               Vec3 const& up, SDL_FColor const& color,
                                               float glow) {
    if (half_extents_mm.x <= 0.0 || half_extents_mm.y <= 0.0 || half_extents_mm.z <= 0.0) return;
    OrientedBoxMatrices const matrices =
        orientedBoxMatrices(center_mm, half_extents_mm, forward, right, up);
    if (modelOutsideView(matrices.model, k_unit_box_corner_radius_mm)) return;
    addDraw(&m_translucent, m_box_mesh, matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm,
                                     double base_radius_mm, SDL_FColor const& color, float glow) {
    if (base_radius_mm <= 0.0) return;
    Vec3 const axis_vec = apex_mm - base_center_mm;
    if (dot(axis_vec, axis_vec) <= 0.0) return;
    OrientedConeMatrices const matrices =
        orientedConeMatrices(apex_mm, base_center_mm, base_radius_mm);
    if (modelOutsideView(matrices.model, k_unit_cone_reach_mm)) return;
    addDraw(&m_opaque, m_cone_meshes[roundLevel((apex_mm + base_center_mm) * 0.5, base_radius_mm)],
            matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentOrientedCone(Vec3 const& apex_mm, Vec3 const& base_center_mm,
                                                double base_radius_mm, SDL_FColor const& color,
                                                float glow) {
    if (base_radius_mm <= 0.0) return;
    Vec3 const axis_vec = apex_mm - base_center_mm;
    if (dot(axis_vec, axis_vec) <= 0.0) return;
    OrientedConeMatrices const matrices =
        orientedConeMatrices(apex_mm, base_center_mm, base_radius_mm);
    if (modelOutsideView(matrices.model, k_unit_cone_reach_mm)) return;
    addDraw(&m_translucent,
            m_cone_meshes[roundLevel((apex_mm + base_center_mm) * 0.5, base_radius_mm)],
            matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentOrientedCone(Vec3 const& start_mm, Vec3 const& end_mm,
                                                double start_radius_mm, double end_radius_mm,
                                                SDL_FColor const& start_color,
                                                SDL_FColor const& end_color, float glow) {
    if (start_radius_mm <= 0.0 && end_radius_mm <= 0.0) return;
    Vec3 const axis_vec = end_mm - start_mm;
    double const length_mm = std::sqrt(dot(axis_vec, axis_vec));
    if (length_mm <= 0.0) return;
    Vec3 const axis = axis_vec * (1.0 / length_mm);
    // Unlike orientedCylinderMatrices' own callers, the basis's x/y columns stay at unit length
    // here (radius_mm = 1.0): the two end radii are applied per-ring in the shader instead (see
    // the header's own doc comment).
    OrientedCylinderMatrices const matrices = orientedCylinderMatrices(
        (start_mm + end_mm) * 0.5, axis, /*radius_mm=*/1.0, length_mm * 0.5);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm,
                         std::max(std::abs(start_radius_mm), std::abs(end_radius_mm)))) {
        return;
    }
    SDL_FColor const mean_color{
        (start_color.r + end_color.r) * 0.5f, (start_color.g + end_color.g) * 0.5f,
        (start_color.b + end_color.b) * 0.5f, (start_color.a + end_color.a) * 0.5f};
    std::size_t const level =
        roundLevel((start_mm + end_mm) * 0.5, std::max(start_radius_mm, end_radius_mm));
    addDraw(&m_translucent, m_cylinder_meshes[level], matrices.model, matrices.normal_matrix,
            mean_color, glow, start_radius_mm, end_radius_mm);
}

void EntityRenderer::addOrientedFrustum(Vec3 const& start_mm, Vec3 const& end_mm,
                                        double start_radius_mm, double end_radius_mm,
                                        SDL_FColor const& color, float glow) {
    if (start_radius_mm <= 0.0 && end_radius_mm <= 0.0) return;
    Vec3 const axis_vec = end_mm - start_mm;
    double const length_mm = std::sqrt(dot(axis_vec, axis_vec));
    if (length_mm <= 0.0) return;
    Vec3 const axis = axis_vec * (1.0 / length_mm);
    OrientedCylinderMatrices const matrices =
        orientedCylinderMatrices((start_mm + end_mm) * 0.5, axis, 1.0, length_mm * 0.5);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm,
                         std::max(std::abs(start_radius_mm), std::abs(end_radius_mm)))) {
        return;
    }
    std::size_t const level =
        roundLevel((start_mm + end_mm) * 0.5, std::max(start_radius_mm, end_radius_mm));
    addDraw(&m_opaque, m_cylinder_meshes[level], matrices.model, matrices.normal_matrix, color,
            glow, start_radius_mm, end_radius_mm);
}

void EntityRenderer::addTranslucentFrustumSide(Vec3 const& start_mm, Vec3 const& end_mm,
                                               double start_radius_mm, double end_radius_mm,
                                               SDL_FColor const& color, float glow) {
    if (start_radius_mm <= 0.0 && end_radius_mm <= 0.0) return;
    Vec3 const axis_vec = end_mm - start_mm;
    double const length_mm = std::sqrt(dot(axis_vec, axis_vec));
    if (length_mm <= 0.0) return;
    Vec3 const axis = axis_vec * (1.0 / length_mm);
    OrientedCylinderMatrices const matrices =
        orientedCylinderMatrices((start_mm + end_mm) * 0.5, axis, 1.0, length_mm * 0.5);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm,
                         std::max(std::abs(start_radius_mm), std::abs(end_radius_mm)))) {
        return;
    }
    std::size_t const level =
        roundLevel((start_mm + end_mm) * 0.5, std::max(start_radius_mm, end_radius_mm));
    addDraw(&m_translucent, m_cylinder_side_meshes[level], matrices.model, matrices.normal_matrix,
            color, glow, start_radius_mm, end_radius_mm);
}

void EntityRenderer::addOrientedCylinder(Vec3 const& center_mm, Vec3 const& axis, double radius_mm,
                                         double half_length_mm, SDL_FColor const& color,
                                         float glow) {
    if (radius_mm <= 0.0 || half_length_mm <= 0.0) return;
    double const axis_len = std::sqrt(dot(axis, axis));
    if (axis_len < 0.999 || axis_len > 1.001) return;
    OrientedCylinderMatrices const matrices =
        orientedCylinderMatrices(center_mm, axis, radius_mm, half_length_mm);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm)) return;
    addDraw(&m_opaque, m_cylinder_meshes[roundLevel(center_mm, radius_mm)], matrices.model,
            matrices.normal_matrix, color, glow);
}

void EntityRenderer::addOrientedEllipticCylinder(Vec3 const& center_mm, Vec3 const& axis,
                                                 Vec3 const& across, Vec3 const& normal,
                                                 double half_width_mm, double half_depth_mm,
                                                 double half_length_mm, SDL_FColor const& color,
                                                 float glow) {
    if (half_width_mm <= 0.0 || half_depth_mm <= 0.0 || half_length_mm <= 0.0) return;
    double const axis_len = std::sqrt(dot(axis, axis));
    if (axis_len < 0.999 || axis_len > 1.001) return;
    OrientedBoxMatrices const matrices = orientedBoxMatrices(
        center_mm, Vec3{half_width_mm, half_depth_mm, half_length_mm}, axis, across, normal);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm)) return;
    addDraw(&m_opaque,
            m_cylinder_meshes[roundLevel(center_mm, std::max(half_width_mm, half_depth_mm))],
            matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentOrientedCylinder(Vec3 const& center_mm, Vec3 const& axis,
                                                    double radius_mm, double half_length_mm,
                                                    SDL_FColor const& color, float glow) {
    if (radius_mm <= 0.0 || half_length_mm <= 0.0) return;
    double const axis_len = std::sqrt(dot(axis, axis));
    if (axis_len < 0.999 || axis_len > 1.001) return;
    OrientedCylinderMatrices const matrices =
        orientedCylinderMatrices(center_mm, axis, radius_mm, half_length_mm);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm)) return;
    addDraw(&m_translucent, m_cylinder_meshes[roundLevel(center_mm, radius_mm)], matrices.model,
            matrices.normal_matrix, color, glow);
}

void EntityRenderer::addTranslucentOrientedTube(Vec3 const& center_mm, Vec3 const& axis,
                                                double radius_mm, double half_length_mm,
                                                SDL_FColor const& color, float glow) {
    if (radius_mm <= 0.0 || half_length_mm <= 0.0) return;
    double const axis_len = std::sqrt(dot(axis, axis));
    if (axis_len < 0.999 || axis_len > 1.001) return;
    OrientedCylinderMatrices const matrices =
        orientedCylinderMatrices(center_mm, axis, radius_mm, half_length_mm);
    if (modelOutsideView(matrices.model, k_unit_cylinder_rim_radius_mm)) return;
    addDraw(&m_translucent, m_cylinder_side_meshes[roundLevel(center_mm, radius_mm)],
            matrices.model, matrices.normal_matrix, color, glow);
}

void EntityRenderer::addRigidDraw(std::vector<PendingDraw>* list, std::size_t mesh_index,
                                  RigidFrame const& frame, CarryFrames const* carry,
                                  std::array<SDL_FColor, 4> const& palette, float alpha,
                                  float emissive_glow, SkinPattern skin) {
    if (mesh_index >= m_rigid_meshes.size()) return;
    RigidMeshRanges const& ranges = m_rigid_meshes[mesh_index];
    if (ranges.outward.num_indices == 0) return;
    BoundingSphere const placed =
        carry != nullptr
            ? blendedPlacedSphere(ranges.bound, frame, *carry)
            : placedSphere(ranges.bound, frame.origin_mm, frame.right, frame.up, frame.forward);
    if (sphereOutside(m_frustum, placed.center_mm, placed.radius_mm + k_rigid_cull_slack_mm)) {
        return;
    }
    bool const left_handed = dot(frame.right, cross(frame.up, frame.forward)) < 0.0;
    Mat4 const model = basisModel(frame.right, frame.up, frame.forward, frame.origin_mm);
    addDraw(list, left_handed ? ranges.reversed : ranges.outward, model, model, palette[0],
            emissive_glow);
    PendingDraw& draw = list->back();
    for (std::size_t tone = 0; tone < palette.size(); ++tone) {
        draw.palette[tone * 4 + 0] = palette[tone].r;
        draw.palette[tone * 4 + 1] = palette[tone].g;
        draw.palette[tone * 4 + 2] = palette[tone].b;
        draw.palette[tone * 4 + 3] = palette[tone].a * alpha;
        draw.tone_glow[tone] = 0.0f;
    }
    draw.tone_glow[static_cast<std::size_t>(MeshTone::k_emissive)] = 1.0f;
    draw.skin = skin;
    if (carry == nullptr) return;
    PendingCarry pending;
    std::array<RigidFrame const*, 2> const sides{&carry->right, &carry->left};
    for (std::size_t side = 0; side < sides.size(); ++side) {
        RigidFrame const& carried = *sides[side];
        Mat4 const carry_model =
            basisModel(carried.right, carried.up, carried.forward, carried.origin_mm);
        Mat4 const carry_mvp = m_view_proj * carry_model;
        for (std::size_t i = 0; i < 16; ++i) {
            pending.mvp[side][i] = static_cast<float>(carry_mvp.data[i]);
            pending.normal_matrix[side][i] = static_cast<float>(carry_model.data[i]);
        }
    }
    draw.carry = static_cast<std::int32_t>(m_carries.size());
    m_carries.push_back(pending);
}

void EntityRenderer::addRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm, Vec3 const& right,
                                  Vec3 const& up, Vec3 const& forward,
                                  std::array<SDL_FColor, 4> const& palette, float emissive_glow,
                                  SkinPattern skin) {
    addRigidDraw(&m_opaque, mesh_index, RigidFrame{origin_mm, right, up, forward}, nullptr, palette,
                 1.0f, emissive_glow, skin);
}

void EntityRenderer::addTranslucentRigidMesh(std::size_t mesh_index, Vec3 const& origin_mm,
                                             Vec3 const& right, Vec3 const& up, Vec3 const& forward,
                                             std::array<SDL_FColor, 4> const& palette, float alpha,
                                             float emissive_glow, SkinPattern skin) {
    if (!(alpha > 0.0f)) return;
    addRigidDraw(&m_translucent, mesh_index, RigidFrame{origin_mm, right, up, forward}, nullptr,
                 palette, alpha, emissive_glow, skin);
}

void EntityRenderer::addBlendedRigidMesh(std::size_t mesh_index, RigidFrame const& frame,
                                         CarryFrames const& carry,
                                         std::array<SDL_FColor, 4> const& palette,
                                         float emissive_glow, SkinPattern skin) {
    addRigidDraw(&m_opaque, mesh_index, frame, &carry, palette, 1.0f, emissive_glow, skin);
}

void EntityRenderer::addTranslucentBlendedRigidMesh(std::size_t mesh_index, RigidFrame const& frame,
                                                    CarryFrames const& carry,
                                                    std::array<SDL_FColor, 4> const& palette,
                                                    float alpha, float emissive_glow,
                                                    SkinPattern skin) {
    if (!(alpha > 0.0f)) return;
    addRigidDraw(&m_translucent, mesh_index, frame, &carry, palette, alpha, emissive_glow, skin);
}

void EntityRenderer::addSkinnedTube(std::span<TubeRing const> rings,
                                    std::array<SDL_FColor, 4> const& palette, float emissive_glow) {
    for (std::size_t first = 0; first + 1 < rings.size(); first += k_tube_skin_max_rings - 1) {
        std::span<TubeRing const> const piece =
            rings.subspan(first, std::min(k_tube_skin_max_rings, rings.size() - first));
        Vec3 sum_mm{};
        for (TubeRing const& ring : piece) sum_mm = sum_mm + ring.center_mm;
        Vec3 const mean_mm = sum_mm * (1.0 / static_cast<double>(piece.size()));
        double spread_mm = 0.0;
        double half_axis_mm = 0.0;
        for (TubeRing const& ring : piece) {
            spread_mm = std::max(spread_mm, length(ring.center_mm - mean_mm));
            half_axis_mm = std::max({half_axis_mm, length(ring.across_mm), length(ring.normal_mm)});
        }
        if (sphereOutside(m_frustum, mean_mm, spread_mm + half_axis_mm + k_rigid_cull_slack_mm)) {
            continue;
        }
        TubeDraw draw;
        draw.uniforms = tubeVertUniforms(m_view_proj, piece);
        draw.index_count = static_cast<std::uint32_t>(tubeSkinIndexCount(piece.size()));
        for (std::size_t tone = 0; tone < palette.size(); ++tone) {
            draw.palette[tone * 4 + 0] = palette[tone].r;
            draw.palette[tone * 4 + 1] = palette[tone].g;
            draw.palette[tone * 4 + 2] = palette[tone].b;
            draw.palette[tone * 4 + 3] = palette[tone].a;
        }
        draw.tone_glow[static_cast<std::size_t>(MeshTone::k_emissive)] = 1.0f;
        draw.glow = emissive_glow > 0.0f ? emissive_glow : 0.0f;
        draw.lighting = m_lighting;
        Vec3 const to_camera = m_camera_pos_mm - mean_mm;
        double const camera_distance_mm = length(to_camera);
        if (camera_distance_mm > 0.0) {
            Vec3 const view = to_camera * (1.0 / camera_distance_mm);
            draw.view[0] = static_cast<float>(view.x);
            draw.view[1] = static_cast<float>(view.y);
            draw.view[2] = static_cast<float>(view.z);
        }
        m_tubes.push_back(draw);
    }
}

EntityInstance EntityRenderer::drawRecord(PendingDraw const& draw) const {
    EntityInstance record{};
    std::memcpy(record.vert.mvp, draw.mvp, sizeof(record.vert.mvp));
    std::memcpy(record.vert.normal_matrix, draw.normal_matrix, sizeof(record.vert.normal_matrix));
    record.vert.radius_range[0] = draw.radius_start_mm;
    record.vert.radius_range[1] = draw.radius_end_mm;
    record.vert.radius_range[2] = draw.carry >= 0 ? static_cast<float>(draw.carry_record) : 0.0f;
    record.vert.radius_range[3] = draw.carry >= 0 ? 1.0f : 0.0f;
    EntityFragUniforms& frag = record.frag;
    std::memcpy(frag.palette, draw.palette, sizeof(frag.palette));
    frag.glow[0] = m_emissive ? draw.glow : 0.0f;
    frag.glow[1] = m_emissive ? draw.rim[0] : 0.0f;
    frag.glow[2] = m_emissive ? draw.rim[1] : 0.0f;
    frag.glow[3] = m_emissive ? draw.rim[2] : 0.0f;
    std::memcpy(frag.tone_glow, draw.tone_glow, sizeof(frag.tone_glow));
    setFragLighting(frag, draw.lighting);
    frag.view[0] = draw.view[0];
    frag.view[1] = draw.view[1];
    frag.view[2] = draw.view[2];
    frag.view[3] = skinPatternSwitch(draw.skin);
    applyMeshView(frag, m_mesh_view);
    return record;
}

EntityInstance EntityRenderer::tubeRecord(TubeDraw const& draw) const {
    EntityInstance record{};
    EntityFragUniforms& frag = record.frag;
    std::memcpy(frag.palette, draw.palette, sizeof(frag.palette));
    frag.glow[0] = m_emissive ? draw.glow : 0.0f;
    std::memcpy(frag.tone_glow, draw.tone_glow, sizeof(frag.tone_glow));
    setFragLighting(frag, draw.lighting);
    frag.view[0] = draw.view[0];
    frag.view[1] = draw.view[1];
    frag.view[2] = draw.view[2];
    frag.view[3] = skinPatternSwitch(SkinPattern::k_tube_stripe);
    applyMeshView(frag, m_mesh_view);
    return record;
}

void EntityRenderer::prepare(SDL_GPUCommandBuffer* cmd) {
    std::vector<MeshRange> list_meshes;
    list_meshes.reserve(m_opaque.size());
    for (PendingDraw const& draw : m_opaque) list_meshes.push_back(draw.mesh);
    std::vector<std::uint32_t> const opaque_order = opaqueRecordOrder(list_meshes);

    std::size_t const drawn_records = m_opaque.size() + m_tubes.size() + m_translucent.size() +
                                      m_outline.size() + m_ghost_shell.size();
    std::size_t const needed_records = drawn_records + 2 * m_carries.size();
    std::vector<std::int32_t> carry_order;
    carry_order.reserve(m_carries.size());
    for (std::vector<PendingDraw>* list : {&m_opaque, &m_translucent}) {
        for (PendingDraw& draw : *list) {
            if (draw.carry < 0) continue;
            draw.carry_record = static_cast<std::uint32_t>(drawn_records + 2 * carry_order.size());
            carry_order.push_back(draw.carry);
        }
    }
    void* mapped = nullptr;
    if (needed_records > 0) {
        auto const needed = static_cast<std::uint32_t>(needed_records);
        std::uint32_t const capacity = entityInstanceCapacity(needed, m_instance_capacity);
        if (capacity != m_instance_capacity) {
            if (static_cast<std::uint64_t>(capacity) * sizeof(EntityInstance) >
                std::numeric_limits<std::uint32_t>::max()) {
                fail("entity record buffer size exceeds 32 bits");
            }
            if (m_instance_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_instance_buffer);
            if (m_instance_upload != nullptr) {
                SDL_ReleaseGPUTransferBuffer(m_device, m_instance_upload);
            }
            m_instance_buffer = nullptr;
            m_instance_upload = nullptr;
            m_instance_capacity = 0;
            auto const capacity_bytes =
                static_cast<std::uint32_t>(capacity * sizeof(EntityInstance));
            SDL_GPUBufferCreateInfo buffer_info = {};
            buffer_info.usage = SDL_GPU_BUFFERUSAGE_GRAPHICS_STORAGE_READ;
            buffer_info.size = capacity_bytes;
            m_instance_buffer = SDL_CreateGPUBuffer(m_device, &buffer_info);
            if (m_instance_buffer == nullptr) fail("SDL_CreateGPUBuffer (entity records) failed");
            SDL_GPUTransferBufferCreateInfo upload_info = {};
            upload_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            upload_info.size = capacity_bytes;
            m_instance_upload = SDL_CreateGPUTransferBuffer(m_device, &upload_info);
            if (m_instance_upload == nullptr) {
                fail("SDL_CreateGPUTransferBuffer (entity records) failed");
            }
            m_instance_capacity = capacity;
        }
        mapped = SDL_MapGPUTransferBuffer(m_device, m_instance_upload, /*cycle=*/true);
        if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer (entity records) failed");
    }

    std::size_t written = 0;
    auto const put = [&](EntityInstance const& record) {
        std::memcpy(static_cast<std::byte*>(mapped) + written * sizeof(EntityInstance), &record,
                    sizeof(EntityInstance));
        ++written;
    };

    list_meshes.clear();
    for (std::uint32_t const index : opaque_order) {
        put(drawRecord(m_opaque[index]));
        list_meshes.push_back(m_opaque[index].mesh);
    }
    m_opaque_batches = runBatches(list_meshes, 0);

    m_tube_first_record = static_cast<std::uint32_t>(written);
    for (TubeDraw const& draw : m_tubes) put(tubeRecord(draw));

    // Writes `draws` back to front (by key, so the draws themselves never move), or in
    // submission order when `sorted` is false.
    auto const pack = [&](std::vector<PendingDraw> const& draws, bool sorted) {
        auto const first_record = static_cast<std::uint32_t>(written);
        m_depth_keys.clear();
        for (std::size_t i = 0; i < draws.size(); ++i) {
            m_depth_keys.push_back({draws[i].view_depth_mm, static_cast<std::uint32_t>(i)});
        }
        if (sorted) sortBackToFront(m_depth_keys);
        list_meshes.clear();
        for (DepthOrderKey const& key : m_depth_keys) {
            PendingDraw const& draw = draws[key.index];
            put(drawRecord(draw));
            list_meshes.push_back(draw.mesh);
        }
        return runBatches(list_meshes, first_record);
    };
    m_translucent_batches = pack(m_translucent, m_mesh_view != render::MeshView::k_wireframe);
    m_outline_batches = pack(m_outline, true);
    m_ghost_shell_batches = pack(m_ghost_shell, true);
    for (std::int32_t const carry : carry_order) {
        PendingCarry const& pending = m_carries[static_cast<std::size_t>(carry)];
        for (std::size_t side = 0; side < 2; ++side) {
            EntityInstance record{};
            std::memcpy(record.vert.mvp, pending.mvp[side], sizeof(record.vert.mvp));
            std::memcpy(record.vert.normal_matrix, pending.normal_matrix[side],
                        sizeof(record.vert.normal_matrix));
            record.vert.radius_range[0] = 1.0f;
            record.vert.radius_range[1] = 1.0f;
            put(record);
        }
    }
    m_prepared = true;

    if (needed_records == 0) return;
    SDL_UnmapGPUTransferBuffer(m_device, m_instance_upload);
    auto const record_bytes = static_cast<std::uint32_t>(written * sizeof(EntityInstance));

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
}

void EntityRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                            render::SceneLight const& light) {
    if (!m_prepared || m_instance_buffer == nullptr) return;
    if (m_opaque.empty() && m_translucent.empty() && m_ghost_shell.empty() && m_outline.empty() &&
        m_tubes.empty()) {
        return;
    }

    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    vbind.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUBufferBinding ibind = {};
    ibind.buffer = m_index_buffer;
    ibind.offset = 0;
    SDL_BindGPUIndexBuffer(pass, &ibind, SDL_GPU_INDEXELEMENTSIZE_32BIT);

    render::SceneLightFragUniforms const scene_light = render::packSceneLight(light);
    auto const bind_pipeline = [&](SDL_GPUGraphicsPipeline* pipeline) {
        SDL_BindGPUGraphicsPipeline(pass, pipeline);
        SDL_BindGPUVertexStorageBuffers(pass, 0, &m_instance_buffer, 1);
        SDL_BindGPUFragmentStorageBuffers(pass, 0, &m_instance_buffer, 1);
        SDL_PushGPUFragmentUniformData(cmd, 0, &scene_light, sizeof(scene_light));
    };
    auto const draw_batches = [&](std::vector<EntityDrawBatch> const& batches) {
        for (EntityDrawBatch const& batch : batches) {
            EntityDrawParams const params{batch.first_record};
            SDL_PushGPUVertexUniformData(cmd, 0, &params, sizeof(params));
            SDL_DrawGPUIndexedPrimitives(pass, batch.mesh.num_indices, batch.record_count,
                                         batch.mesh.first_index, batch.mesh.vertex_offset, 0);
        }
    };

    bool const wire = m_mesh_view == render::MeshView::k_wireframe;
    if (!m_opaque_batches.empty()) {
        bind_pipeline(wire ? m_opaque_wire_pipeline : m_opaque_pipeline);
        draw_batches(m_opaque_batches);
    }
    if (!m_tubes.empty()) {
        bind_pipeline(wire ? m_tube_wire_pipeline : m_tube_pipeline);
        for (std::size_t piece = 0; piece < m_tubes.size(); ++piece) {
            TubeDraw const& draw = m_tubes[piece];
            EntityDrawParams const params{m_tube_first_record + static_cast<std::uint32_t>(piece)};
            SDL_PushGPUVertexUniformData(cmd, 0, &draw.uniforms, sizeof(draw.uniforms));
            SDL_PushGPUVertexUniformData(cmd, 1, &params, sizeof(params));
            SDL_DrawGPUIndexedPrimitives(pass, draw.index_count, 1, m_tube_mesh.first_index,
                                         m_tube_mesh.vertex_offset, 0);
        }
    }
    if (m_mesh_view == render::MeshView::k_clay) return;
    if (wire) {
        if (!m_translucent_batches.empty()) {
            bind_pipeline(m_opaque_wire_pipeline);
            draw_batches(m_translucent_batches);
        }
        return;
    }
    if (!m_translucent_batches.empty()) {
        bind_pipeline(m_translucent_pipeline);
        draw_batches(m_translucent_batches);
    }
    if (!m_outline_batches.empty()) {
        // Own pipeline (cull FRONT, see addOutlineCapsule's doc): recorded after the ordinary
        // translucent pass so a near-opaque rim colour composites on top of e.g. the shield shell
        // within that same ring, but before the ghost-shell pass below (which must stay last).
        bind_pipeline(m_outline_pipeline);
        draw_batches(m_outline_batches);
    }
    if (!m_ghost_shell_batches.empty()) {
        // Own pipeline (cull NONE, see header comment): drawn last so an
        // enclosing shell composites over everything else already resolved.
        bind_pipeline(m_ghost_shell_pipeline);
        draw_batches(m_ghost_shell_batches);
    }
}

}  // namespace unbound::render3d
