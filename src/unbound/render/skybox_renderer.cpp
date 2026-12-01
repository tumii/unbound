/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#include "src/unbound/render/skybox_renderer.hpp"

#include <array>
#include <cstddef>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>

#include "src/unbound/render/skybox_frag.spv.h"
#include "src/unbound/render/skybox_vert.spv.h"

namespace unbound::render3d {

namespace {

// std140 uniform block matching skybox.vert's VertParams: two mat4s, no
// vec3-straddling scalars, so no padding surprises.
struct VertUniforms {
    float view_rotation[16];  // column-major, upload-ready (camera3d.hpp)
    float projection[16];
};

// skybox.frag's FragParams (std140): xyz direction + w sin radius, then rgb colour + a on/off.
struct FragUniforms {
    float sun_dir_sin_radius[4];
    float sun_color[4];
};

struct SkyboxVertex {
    float position[3];
};

[[noreturn]] void fail(char const* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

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
    if (shader == nullptr) fail("SDL_CreateGPUShader failed");
    return shader;
}

// One unit-cube corner per (face, local x in {-1,1}, local y in {-1,1}) in
// the SAME per-face (normal, right, up) basis map_compile_lib's bakeSkybox
// uses (world/map_compile_lib.cpp's k_skybox_face_basis) -- for every one of
// the six faces the two non-normal axes are world-axis-aligned regardless of
// which is called "right" and which "up", so this is a literal axis-aligned
// unit cube, just faces enumerated in Skybox's own +X,-X,+Y,-Y,+Z,-Z order.
constexpr std::array<std::array<double, 3>, 6> const k_face_normal = {{
    {1, 0, 0},
    {-1, 0, 0},
    {0, 1, 0},
    {0, -1, 0},
    {0, 0, 1},
    {0, 0, -1},
}};
constexpr std::array<std::array<double, 3>, 6> const k_face_right = {{
    {0, 1, 0},
    {0, -1, 0},
    {-1, 0, 0},
    {1, 0, 0},
    {1, 0, 0},
    {1, 0, 0},
}};
constexpr std::array<std::array<double, 3>, 6> const k_face_up = {{
    {0, 0, 1},
    {0, 0, 1},
    {0, 0, 1},
    {0, 0, 1},
    {0, 1, 0},
    {0, -1, 0},
}};

std::vector<SkyboxVertex> buildCubeVertices() {
    std::vector<SkyboxVertex> vertices;
    vertices.reserve(36);
    for (int face = 0; face < 6; ++face) {
        auto const corner = [&](double sc, double tc) {
            SkyboxVertex v;
            for (int c = 0; c < 3; ++c) {
                v.position[c] = static_cast<float>(
                    k_face_normal[face][c] + sc * k_face_right[face][c] + tc * k_face_up[face][c]);
            }
            return v;
        };
        SkyboxVertex const bl = corner(-1, -1);
        SkyboxVertex const br = corner(1, -1);
        SkyboxVertex const tl = corner(-1, 1);
        SkyboxVertex const tr = corner(1, 1);
        // Two triangles, counter-clockwise as seen from inside the cube (the
        // camera sits at the origin, looking out): bl,br,tr and bl,tr,tl.
        vertices.push_back(bl);
        vertices.push_back(br);
        vertices.push_back(tr);
        vertices.push_back(bl);
        vertices.push_back(tr);
        vertices.push_back(tl);
    }
    return vertices;
}

}  // namespace

// Derivation (matches skybox_renderer.hpp's documented table): for face f, a
// source texel (row, col) carries the direction
// D = normalize(basis.normal + sc*basis.right + tc*basis.up), sc = 2*(col +
// 0.5)/N - 1, tc = 1 - 2*(row + 0.5)/N (bakeSkybox's own formula,
// map_compile_lib.cpp). Feeding D straight to a real cube sampler, the
// hardware picks face/uv from the Vulkan/SDL_GPU cube face-selection table
// (major axis by largest |component|; e.g. +X: hw_sc = -D.z/D.x,
// hw_tc = -D.y/D.x; texel row 0 = top, i.e. hw_t = 0 there). Substituting
// each face's basis and solving hw_s/hw_t back to a texel index gives the
// six permutations below; e.g. for +X, hw_sc = -tc and hw_tc = -sc resolve
// to hardware row = N-1-col, hardware col = row.
std::vector<std::uint8_t> buildFaceUploadBuffer(std::vector<std::uint8_t> const& src,
                                                std::uint32_t face_size, int face_index) {
    std::uint32_t const n = face_size;
    std::vector<std::uint8_t> dst(src.size());
    for (std::uint32_t row = 0; row < n; ++row) {
        for (std::uint32_t col = 0; col < n; ++col) {
            std::uint32_t row_hw = row;
            std::uint32_t col_hw = col;
            switch (face_index) {
                case 0:  // +X: (row, col) -> (N-1-col, row)
                    row_hw = n - 1 - col;
                    col_hw = row;
                    break;
                case 1:  // -X: (row, col) -> (col, N-1-row)
                    row_hw = col;
                    col_hw = n - 1 - row;
                    break;
                case 2:  // +Y: 180-degree rotation
                    row_hw = n - 1 - row;
                    col_hw = n - 1 - col;
                    break;
                case 3:  // -Y: identity
                    row_hw = row;
                    col_hw = col;
                    break;
                case 4:  // +Z: identity
                    row_hw = row;
                    col_hw = col;
                    break;
                case 5:  // -Z: 180-degree rotation
                default:
                    row_hw = n - 1 - row;
                    col_hw = n - 1 - col;
                    break;
            }
            std::size_t const src_idx = (static_cast<std::size_t>(row) * n + col) * 4;
            std::size_t const dst_idx = (static_cast<std::size_t>(row_hw) * n + col_hw) * 4;
            std::memcpy(&dst[dst_idx], &src[src_idx], 4);
        }
    }
    return dst;
}

SkyboxRenderer::SkyboxRenderer(SDL_GPUDevice* device, SDL_GPUTextureFormat color_format,
                               SDL_GPUTextureFormat depth_format, Skybox const& skybox)
    : m_device(device) {
    std::uint32_t const face_size = skybox.face_size;

    SDL_GPUTextureCreateInfo tex_info = {};
    tex_info.type = SDL_GPU_TEXTURETYPE_CUBE;
    tex_info.format = SDL_GPU_TEXTUREFORMAT_R8G8B8A8_UNORM;
    tex_info.usage = SDL_GPU_TEXTUREUSAGE_SAMPLER;
    tex_info.width = face_size;
    tex_info.height = face_size;
    tex_info.layer_count_or_depth = 6;
    tex_info.num_levels = 1;
    tex_info.sample_count = SDL_GPU_SAMPLECOUNT_1;
    m_texture = SDL_CreateGPUTexture(device, &tex_info);
    if (m_texture == nullptr) fail("SDL_CreateGPUTexture (skybox cube) failed");

    std::uint32_t const face_bytes = face_size * face_size * 4;
    SDL_GPUTransferBufferCreateInfo tbuf_info = {};
    tbuf_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    tbuf_info.size = face_bytes * 6;
    SDL_GPUTransferBuffer* transfer = SDL_CreateGPUTransferBuffer(device, &tbuf_info);
    if (transfer == nullptr) fail("SDL_CreateGPUTransferBuffer (skybox) failed");

    auto* mapped = static_cast<std::uint8_t*>(SDL_MapGPUTransferBuffer(device, transfer, false));
    if (mapped == nullptr) fail("SDL_MapGPUTransferBuffer (skybox) failed");
    for (int face = 0; face < 6; ++face) {
        std::vector<std::uint8_t> const face_src(
            skybox.rgba.begin() + static_cast<std::ptrdiff_t>(face) * face_bytes,
            skybox.rgba.begin() + static_cast<std::ptrdiff_t>(face + 1) * face_bytes);
        std::vector<std::uint8_t> const face_dst = buildFaceUploadBuffer(face_src, face_size, face);
        std::memcpy(mapped + static_cast<std::size_t>(face) * face_bytes, face_dst.data(),
                    face_bytes);
    }
    SDL_UnmapGPUTransferBuffer(device, transfer);

    SDL_GPUCommandBuffer* upload_cmd = SDL_AcquireGPUCommandBuffer(device);
    if (upload_cmd == nullptr) fail("SDL_AcquireGPUCommandBuffer (skybox upload) failed");
    SDL_GPUCopyPass* copy = SDL_BeginGPUCopyPass(upload_cmd);
    for (int face = 0; face < 6; ++face) {
        SDL_GPUTextureTransferInfo src = {};
        src.transfer_buffer = transfer;
        src.offset = static_cast<Uint32>(face) * face_bytes;
        src.pixels_per_row = face_size;
        src.rows_per_layer = face_size;
        SDL_GPUTextureRegion dst = {};
        dst.texture = m_texture;
        dst.layer = static_cast<Uint32>(face);
        dst.w = face_size;
        dst.h = face_size;
        dst.d = 1;
        SDL_UploadToGPUTexture(copy, &src, &dst, false);
    }
    SDL_EndGPUCopyPass(copy);
    SDL_SubmitGPUCommandBuffer(upload_cmd);
    SDL_ReleaseGPUTransferBuffer(device, transfer);

    SDL_GPUSamplerCreateInfo sampler_info = {};
    sampler_info.min_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mag_filter = SDL_GPU_FILTER_LINEAR;
    sampler_info.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
    sampler_info.address_mode_u = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_v = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    sampler_info.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
    m_sampler = SDL_CreateGPUSampler(device, &sampler_info);
    if (m_sampler == nullptr) fail("SDL_CreateGPUSampler (skybox) failed");

    std::vector<SkyboxVertex> const vertices = buildCubeVertices();
    m_vertex_count = static_cast<std::uint32_t>(vertices.size());
    std::uint32_t const vertex_bytes =
        static_cast<std::uint32_t>(vertices.size() * sizeof(SkyboxVertex));

    SDL_GPUBufferCreateInfo vbuf_info = {};
    vbuf_info.usage = SDL_GPU_BUFFERUSAGE_VERTEX;
    vbuf_info.size = vertex_bytes;
    m_vertex_buffer = SDL_CreateGPUBuffer(device, &vbuf_info);
    if (m_vertex_buffer == nullptr) fail("SDL_CreateGPUBuffer (skybox vertex) failed");

    SDL_GPUTransferBufferCreateInfo vtbuf_info = {};
    vtbuf_info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    vtbuf_info.size = vertex_bytes;
    SDL_GPUTransferBuffer* vtransfer = SDL_CreateGPUTransferBuffer(device, &vtbuf_info);
    if (vtransfer == nullptr) fail("SDL_CreateGPUTransferBuffer (skybox vertex) failed");
    void* vmapped = SDL_MapGPUTransferBuffer(device, vtransfer, false);
    if (vmapped == nullptr) fail("SDL_MapGPUTransferBuffer (skybox vertex) failed");
    std::memcpy(vmapped, vertices.data(), vertex_bytes);
    SDL_UnmapGPUTransferBuffer(device, vtransfer);

    SDL_GPUCommandBuffer* vupload_cmd = SDL_AcquireGPUCommandBuffer(device);
    if (vupload_cmd == nullptr) fail("SDL_AcquireGPUCommandBuffer (skybox vertex upload) failed");
    SDL_GPUCopyPass* vcopy = SDL_BeginGPUCopyPass(vupload_cmd);
    SDL_GPUTransferBufferLocation v_src = {};
    v_src.transfer_buffer = vtransfer;
    SDL_GPUBufferRegion v_dst = {};
    v_dst.buffer = m_vertex_buffer;
    v_dst.size = vertex_bytes;
    SDL_UploadToGPUBuffer(vcopy, &v_src, &v_dst, false);
    SDL_EndGPUCopyPass(vcopy);
    SDL_SubmitGPUCommandBuffer(vupload_cmd);
    SDL_ReleaseGPUTransferBuffer(device, vtransfer);

    SDL_GPUShader* vert = createShader(device, SDL_GPU_SHADERSTAGE_VERTEX, k_skybox_vert_spv,
                                       k_skybox_vert_spv_len, /*num_uniform_buffers=*/1,
                                       /*num_samplers=*/0);
    SDL_GPUShader* frag = createShader(device, SDL_GPU_SHADERSTAGE_FRAGMENT, k_skybox_frag_spv,
                                       k_skybox_frag_spv_len, /*num_uniform_buffers=*/1,
                                       /*num_samplers=*/1);

    SDL_GPUVertexBufferDescription vbuf_desc = {};
    vbuf_desc.slot = 0;
    vbuf_desc.pitch = sizeof(SkyboxVertex);
    vbuf_desc.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;

    SDL_GPUVertexAttribute attr = {};
    attr.location = 0;
    attr.buffer_slot = 0;
    attr.format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    attr.offset = offsetof(SkyboxVertex, position);

    SDL_GPUColorTargetDescription color_target = {};
    color_target.format = color_format;

    SDL_GPUGraphicsPipelineCreateInfo pipe = {};
    pipe.vertex_shader = vert;
    pipe.fragment_shader = frag;
    pipe.vertex_input_state.vertex_buffer_descriptions = &vbuf_desc;
    pipe.vertex_input_state.num_vertex_buffers = 1;
    pipe.vertex_input_state.vertex_attributes = &attr;
    pipe.vertex_input_state.num_vertex_attributes = 1;
    pipe.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    pipe.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    // The camera sits at the cube's centre, so only each face's inward side
    // is ever visible -- cull mode is moot either way; left NONE rather than
    // depend on getting the inward winding exactly right (12 triangles, the
    // cost is negligible).
    pipe.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    pipe.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    // Depth test AND write both off: the skybox is the far background, drawn
    // first, and must never occlude or be occluded via the depth buffer.
    pipe.depth_stencil_state.enable_depth_test = false;
    pipe.depth_stencil_state.enable_depth_write = false;
    pipe.target_info.color_target_descriptions = &color_target;
    pipe.target_info.num_color_targets = 1;
    pipe.target_info.depth_stencil_format = depth_format;
    pipe.target_info.has_depth_stencil_target = true;

    m_pipeline = SDL_CreateGPUGraphicsPipeline(device, &pipe);
    SDL_ReleaseGPUShader(device, vert);
    SDL_ReleaseGPUShader(device, frag);
    if (m_pipeline == nullptr) fail("SDL_CreateGPUGraphicsPipeline (skybox) failed");
}

SkyboxRenderer::~SkyboxRenderer() {
    if (m_device == nullptr) return;
    if (m_pipeline != nullptr) SDL_ReleaseGPUGraphicsPipeline(m_device, m_pipeline);
    if (m_sampler != nullptr) SDL_ReleaseGPUSampler(m_device, m_sampler);
    if (m_texture != nullptr) SDL_ReleaseGPUTexture(m_device, m_texture);
    if (m_vertex_buffer != nullptr) SDL_ReleaseGPUBuffer(m_device, m_vertex_buffer);
}

void SkyboxRenderer::render(SDL_GPUCommandBuffer* cmd, SDL_GPURenderPass* pass,
                            Mat4 const& view_rotation, Mat4 const& projection,
                            std::optional<render::SunDisc> const& sun) {
    if (m_pipeline == nullptr) return;

    VertUniforms uniforms;
    for (int i = 0; i < 16; ++i) {
        uniforms.view_rotation[i] = static_cast<float>(view_rotation.data[i]);
        uniforms.projection[i] = static_cast<float>(projection.data[i]);
    }
    SDL_PushGPUVertexUniformData(cmd, 0, &uniforms, sizeof(uniforms));

    FragUniforms frag_uniforms = {};
    if (sun.has_value()) {
        frag_uniforms.sun_dir_sin_radius[0] = sun->direction[0];
        frag_uniforms.sun_dir_sin_radius[1] = sun->direction[1];
        frag_uniforms.sun_dir_sin_radius[2] = sun->direction[2];
        frag_uniforms.sun_dir_sin_radius[3] = sun->sin_radius;
        frag_uniforms.sun_color[0] = sun->color[0];
        frag_uniforms.sun_color[1] = sun->color[1];
        frag_uniforms.sun_color[2] = sun->color[2];
        frag_uniforms.sun_color[3] = 1.0f;
    }
    SDL_PushGPUFragmentUniformData(cmd, 0, &frag_uniforms, sizeof(frag_uniforms));

    SDL_BindGPUGraphicsPipeline(pass, m_pipeline);
    SDL_GPUBufferBinding vbind = {};
    vbind.buffer = m_vertex_buffer;
    SDL_BindGPUVertexBuffers(pass, 0, &vbind, 1);
    SDL_GPUTextureSamplerBinding tbind = {};
    tbind.texture = m_texture;
    tbind.sampler = m_sampler;
    SDL_BindGPUFragmentSamplers(pass, 0, &tbind, 1);
    SDL_DrawGPUPrimitives(pass, m_vertex_count, 1, 0, 0);
}

}  // namespace unbound::render3d
