#version 450

// Entity vertex shader. Transforms a model-space vertex by the per-draw MVP
// and rotates its normal into world space for the fragment stage's lambert
// shading.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1. Pushed per-draw via
// SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) -- two std140 mat4s:
// `mvp` is view_proj * model (upload-ready, column-major, camera3d.hpp),
// placing the vertex; `normal_matrix` is a SEPARATE matrix used ONLY to
// rotate the normal.
//
// For every rigid + uniform-scale draw (capsules, spheres -- entity_renderer.cpp's
// addCapsule/addSphere/etc.), `normal_matrix` is simply the model matrix
// itself: its upper 3x3 maps normals correctly up to length, and the
// fragment stage's normalize() absorbs the uniform-scale factor. A
// non-uniform-scale draw (addOrientedBox's weapon-box basis, right/up/forward
// scaled independently by its own half extents) instead needs the
// inverse-transpose of the model's upper 3x3 -- entity_renderer.cpp
// precomputes that matrix on the CPU (right/half_extents.x, up/half_extents.y,
// forward/half_extents.z as columns) and pushes it here instead, so this
// shader never has to invert a matrix itself.

layout(location = 0) in vec3 in_position;  // model-space millimetres
layout(location = 1) in vec3 in_normal;    // unit vector, model space

layout(set = 1, binding = 0) uniform VertParams {
    mat4 mvp;             // view_proj * model
    mat4 normal_matrix;   // see above
} u;

layout(location = 0) out vec3 v_normal;  // world space, normalized in the fragment stage

void main() {
    v_normal = mat3(u.normal_matrix) * in_normal;
    gl_Position = u.mvp * vec4(in_position, 1.0);
}
