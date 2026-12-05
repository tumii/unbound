#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Entity vertex shader. Transforms a model-space vertex by the per-draw MVP
// and rotates its normal into world space for the fragment stage's lambert
// shading.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// storage buffers live in set = 0, vertex uniform buffers in set = 1. The
// draw's data is one record of the storage buffer `inst`
// (render/entity_instances.hpp EntityInstance, std430, 320 bytes). Its index
// is `first_record.x` of the DrawParams block, pushed once per batch via
// SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) (EntityDrawParams), plus
// the instance index, so the instances of one instanced draw read consecutive
// records. The index goes on to the fragment stage as v_instance, which reads
// the record's fragment part. The record starts with two mat4s plus one vec4:
// `mvp` is view_proj * model (upload-ready, column-major,
// camera3d.hpp), placing the vertex; `normal_matrix` is a SEPARATE matrix
// used ONLY to rotate the normal; `radius_range` is a per-ring radial scale applied to
// `in_position.xy` BEFORE `mvp`, in model space.
//
// For every rigid + uniform-scale draw (capsules, spheres -- entity_renderer.cpp's
// addCapsule/addSphere/etc.), `normal_matrix` is simply the model matrix
// itself: its upper 3x3 maps normals correctly up to length, and the
// fragment stage's normalize() absorbs the uniform-scale factor. A
// non-uniform-scale draw (addOrientedBox's weapon-box basis, right/up/forward
// scaled independently by its own half extents) instead needs the
// inverse-transpose of the model's upper 3x3 -- entity_renderer.cpp
// precomputes that matrix on the CPU (right/half_extents.x, up/half_extents.y,
// forward/half_extents.z as columns) and writes it into the record instead, so this
// shader never has to invert a matrix itself.
//
// `radius_range.x`/`.y` (entity_renderer.cpp's PendingDraw::radius_start_mm/
// radius_end_mm) are `{1, 1}` for every draw except the chaingun tracer's
// truncated-cone segments (EntityRenderer::addTranslucentOrientedCone's
// 6-argument overload): a single affine model matrix cannot give the shared
// unit cylinder mesh's two end rings (in_position.z < 0, the "start" ring;
// >= 0, the "end" ring) independent radii, so that ONE case scales
// `in_position.xy` per-ring here instead. `{1, 1}` is a no-op regardless of
// `in_position.z`'s sign or range, so every other mesh (whose own radius is
// already baked into `mvp`'s basis columns) is unaffected.
//
// Every vertex carries a tone (render/entity_vertex.hpp MeshTone, 0 for every primitive and
// spawn-zone vertex), passed on unchanged and unblended to the fragment stage, which picks its
// palette entry with it. Bits 0-1 of the tone are the palette index; bit 2 marks a skin-pattern
// vertex and bits 3-5 hold its axis (render/entity_vertex.hpp mailTone). The model-space
// position and the mail axis rotated into world space go on to the fragment stage, which draws
// the pattern there, with the skin ring and the world direction of increasing arc: the mesh's
// ring turns positively about the mail axis, so that is cross(axis, normal), carried through
// normal_matrix so a mirroring draw keeps it.
// v_camera is the point the draw's mvp maps to clip x = y = w = 0, the camera in the frame of
// v_model_position.

layout(location = 0) in vec3 in_position;  // model-space millimetres
layout(location = 1) in vec3 in_normal;    // unit vector, model space
layout(location = 2) in uint in_tone;      // palette index and mail bits
layout(location = 3) in vec2 in_skin_ring;  // (cos, sin) of the angle around the part
layout(location = 4) in float in_skin_girth_mm;
layout(location = 5) in float in_skin_t_mm;

struct EntityInstance {
    mat4 mvp;             // view_proj * model
    mat4 normal_matrix;   // see above
    vec4 radius_range;    // x = start-ring radius, y = end-ring radius, zw unused
    vec4 frag[11];        // entity.frag's block, not read here
};

layout(std430, set = 0, binding = 0) readonly buffer EntityInstances {
    EntityInstance inst[];
};

layout(set = 1, binding = 0) uniform DrawParams {
    uvec4 first_record;  // x: the record of instance 0
} d;

layout(location = 0) out vec3 v_normal;  // world space, normalized in the fragment stage
layout(location = 1) flat out uint v_tone;
layout(location = 2) out vec3 v_model_position;  // model-space millimetres
layout(location = 3) flat out vec3 v_mail_axis;  // world space, unit; zero off mail vertices
layout(location = 4) out vec2 v_skin_ring;
layout(location = 5) flat out float v_skin_girth_mm;
layout(location = 6) out vec3 v_around;  // world space, not unit; zero off mail vertices
layout(location = 7) out float v_skin_t_mm;
layout(location = 8) flat out uint v_instance;  // the record entity.frag reads
layout(location = 9) flat out vec3 v_camera;  // the camera, in v_model_position's frame

// render/entity_vertex.hpp meshAxisVector, indexed by MeshAxis.
const vec3 k_mesh_axes[6] = vec3[6](vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0),
                                    vec3(0.0, 1.0, 0.0), vec3(0.0, -1.0, 0.0),
                                    vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, -1.0));

// render/tube_skin.hpp tubeCameraPosition.
vec3 cameraPosition(mat4 m) {
    vec4 r0 = vec4(m[0][0], m[1][0], m[2][0], m[3][0]);
    vec4 r1 = vec4(m[0][1], m[1][1], m[2][1], m[3][1]);
    vec4 r3 = vec4(m[0][3], m[1][3], m[2][3], m[3][3]);
    vec3 a = cross(r1.xyz, r3.xyz);
    vec3 b = cross(r3.xyz, r0.xyz);
    vec3 c = cross(r0.xyz, r1.xyz);
    return -(a * r0.w + b * r1.w + c * r3.w) / dot(r0.xyz, a);
}

void main() {
    uint record = d.first_record.x + uint(gl_InstanceIndex);
    mat4 mvp = inst[record].mvp;
    mat4 normal_matrix = inst[record].normal_matrix;
    vec4 radius_range = inst[record].radius_range;
    v_instance = record;
    v_normal = mat3(normal_matrix) * in_normal;
    v_tone = in_tone;
    float radial_scale = in_position.z < 0.0 ? radius_range.x : radius_range.y;
    vec3 scaled_position = vec3(in_position.xy * radial_scale, in_position.z);
    gl_Position = mvp * vec4(scaled_position, 1.0);
    v_camera = cameraPosition(mvp);
    v_model_position = scaled_position;
    v_mail_axis = vec3(0.0);
    v_around = vec3(0.0);
    v_skin_ring = in_skin_ring;
    v_skin_girth_mm = in_skin_girth_mm;
    v_skin_t_mm = in_skin_t_mm;
    if ((in_tone & 4u) != 0u) {
        vec3 axis = k_mesh_axes[min((in_tone >> 3) & 7u, 5u)];
        v_mail_axis = normalize(mat3(normal_matrix) * axis);
        v_around = mat3(normal_matrix) * cross(axis, in_normal);
    }
}
