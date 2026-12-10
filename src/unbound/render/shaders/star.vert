#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Star field vertex shader. Each vertex is a fixed unit direction (world
// space, camera3d.hpp convention: right-handed, z-up); the star's position
// is camera_position + direction * k_star_distance_mm, so translating the
// camera never moves a star (they read as infinitely distant) but rotating
// it does -- a skybox's parallax-free convention. gl_PointSize is fixed;
// SDL_GPU_PRIMITIVETYPE_POINTLIST draws each vertex as a single point.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1. Pushed per-frame via
// SDL_PushGPUVertexUniformData(cmd, /*slot=*/0, ...) -- std140 mat4 + vec4.

// unit vector, world space
layout(location = 0) in vec3 in_direction;

layout(location = 0) flat out float v_level;

layout(set = 1, binding = 0) uniform VertParams {
    // projection * view (camera3d.hpp, upload-ready)
    mat4 view_proj;
    // xyz: camera world position (mm); w: star level in (0, 1]
    vec4 camera_pos_mm;
} u;

// 0.8 * the 3 km far plane the game's cameras use (main.cpp's
// k_chase_far_mm et al.) -- close enough to draw over/behind distant terrain
// without clipping into the far plane itself.
const float k_star_distance_mm = 2400000.0;

void main() {
    vec3 world_pos = u.camera_pos_mm.xyz + in_direction * k_star_distance_mm;
    gl_Position = u.view_proj * vec4(world_pos, 1.0);
    gl_PointSize = 2.0;
    v_level = u.camera_pos_mm.w;
}
