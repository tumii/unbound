#version 450

// Entity vertex shader (docs/PLAN-3d-render.md, item 2b). Transforms a
// model-space vertex by the per-draw MVP and rotates its normal into world
// space for the fragment stage's lambert shading.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1. Pushed per-draw via
// SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) -- two std140 mat4s:
// `mvp` is view_proj * model (upload-ready, column-major, camera3d.hpp) and
// `model` is the model matrix alone, used ONLY to rotate the normal.
//
// Normal-transform assumption: `model` is rigid + uniform scale (the entity
// pass builds translation * uniformScale, camera3d.hpp -- no rotation shear,
// no non-uniform scale), so the upper 3x3 maps normals correctly up to
// length and the fragment stage's normalize() absorbs the uniform-scale
// factor. Non-uniform scale would need the inverse-transpose instead --
// don't introduce one silently (this is also why capsules are per-suit
// meshes rather than one unit capsule stretched per draw).

layout(location = 0) in vec3 in_position;  // model-space millimetres
layout(location = 1) in vec3 in_normal;    // unit vector, model space

layout(set = 1, binding = 0) uniform VertParams {
    mat4 mvp;    // view_proj * model
    mat4 model;  // rigid + uniform scale (see above)
} u;

layout(location = 0) out vec3 v_normal;  // world space, normalized in the fragment stage

void main() {
    v_normal = mat3(u.model) * in_normal;
    gl_Position = u.mvp * vec4(in_position, 1.0);
}
