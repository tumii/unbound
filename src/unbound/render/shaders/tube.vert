#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Tube skin vertex shader. Places one vertex of the static grid mesh
// (render/tube_skin.hpp buildTubeSkinMesh: position = (cos, sin, ring)) on
// the path ring its z names, as the point `center + across * x + normal * y`
// of that ring's ellipse; render/tube_skin.hpp tubeSkinPoint is its CPU
// statement. Feeds entity.frag with the same outputs as entity.vert.
//
// SDL_GPU SPIR-V binding convention: vertex uniform buffers live in set = 1,
// pushed per draw via SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) as
// render/tube_skin.hpp TubeVertUniforms (std140): `mvp` is view_proj times
// the translation to the first ring's centre; `ring_count.x` the number of
// rings (a grid ring at or beyond it lands on the last ring); per ring the
// centre relative to the first ring and the two half axes, xyz each. The
// normal is the ellipse's outward normal in world space, of length 1 / radius
// on a round ring, which entity.frag's stripe fade reads before it normalizes
// it; the skin carries no mail, so the mail axis and the arc direction are
// zero, and the skin ring is the grid vertex's (cos, sin).
// v_camera is the point the draw's mvp maps to clip x = y = w = 0, the camera in the frame of
// v_model_position.
//
// Slot 1 (binding 1) is the DrawParams block (render/entity_instances.hpp
// EntityDrawParams), pushed next to it: `first_record.x` is the record of the
// entity record buffer whose fragment part entity.frag reads, passed on as
// v_instance.

layout(location = 0) in vec3 in_position;
layout(location = 2) in uint in_tone;
layout(location = 3) in vec2 in_skin_ring;
layout(location = 4) in float in_skin_girth_mm;
layout(location = 5) in float in_skin_t_mm;

layout(set = 1, binding = 0) uniform TubeParams {
    mat4 mvp;
    vec4 ring_count;
    vec4 center[24];
    vec4 across[24];
    vec4 normal[24];
} u;

layout(set = 1, binding = 1) uniform DrawParams {
    // x: the record entity.frag reads
    uvec4 first_record;
} d;

layout(location = 0) out vec3 v_normal;
layout(location = 1) flat out uint v_tone;
layout(location = 2) out vec3 v_model_position;
layout(location = 3) flat out vec3 v_mail_axis;
layout(location = 4) out vec2 v_skin_ring;
layout(location = 5) flat out float v_skin_girth_mm;
layout(location = 6) out vec3 v_around;
layout(location = 7) out float v_skin_t_mm;
layout(location = 8) flat out uint v_instance;
// the camera, in v_model_position's frame
layout(location = 9) flat out vec3 v_camera;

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
    int ring = int(clamp(in_position.z, 0.0, u.ring_count.x - 1.0) + 0.5);
    vec3 a = u.across[ring].xyz;
    vec3 b = u.normal[ring].xyz;
    vec3 local = u.center[ring].xyz + a * in_position.x + b * in_position.y;
    gl_Position = u.mvp * vec4(local, 1.0);
    v_camera = cameraPosition(u.mvp);
    v_normal = a * (in_position.x / max(dot(a, a), 1e-12)) +
               b * (in_position.y / max(dot(b, b), 1e-12));
    v_tone = in_tone;
    v_model_position = local;
    v_mail_axis = vec3(0.0);
    v_around = vec3(0.0);
    v_skin_ring = in_position.xy;
    v_skin_girth_mm = in_skin_girth_mm;
    v_skin_t_mm = in_skin_t_mm;
    v_instance = d.first_record.x;
}
