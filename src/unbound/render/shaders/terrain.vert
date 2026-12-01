#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Terrain vertex shader. Transforms a world-space vertex (position in
// millimetres + passthrough normal) by the MVP and forwards world position +
// normal to the fragment stage for height/slope shading and distance fog.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1. The MVP is pushed per-frame via
// SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) -- std140 mat4.

layout(location = 0) in vec3 in_position;  // world millimetres (x, y, z)
layout(location = 1) in vec3 in_normal;    // unit vector, passthrough

layout(set = 1, binding = 0) uniform VertParams {
    mat4 mvp;  // projection * view (model is identity: verts are world-space)
} u;

layout(location = 0) out vec3 v_world_pos;
layout(location = 1) out vec3 v_normal;

void main() {
    v_world_pos = in_position;
    v_normal = in_normal;
    gl_Position = u.mvp * vec4(in_position, 1.0);
}
