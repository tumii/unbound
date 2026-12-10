#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Skybox cube vertex shader. Each vertex is a corner of a unit cube (world
// space, camera3d.hpp convention: right-handed, z-up); the fragment shader
// samples the cube texture along that same direction, so the skybox never
// translates with the camera (only rotates) -- the star field's
// parallax-free convention, applied to a real cube map instead of points.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1.

// unit-cube corner, world-space axes
layout(location = 0) in vec3 in_position;

layout(set = 1, binding = 0) uniform VertParams {
    // camera rotation only, translation stripped
    mat4 view_rotation;
    mat4 projection;
} u;

layout(location = 0) out vec3 out_direction;

void main() {
    out_direction = in_position;
    vec4 clip_pos = u.projection * u.view_rotation * vec4(in_position, 1.0);
    // The cube's own radius (~1 mm, skybox_renderer.cpp's unit-cube corners)
    // sits well inside any camera's near plane (100 mm, camera3d.hpp), so
    // the raw projected z would fail the near-plane clip test on every
    // vertex and the skybox would never rasterize at all. Only rotation
    // ever reaches this vertex (translation is stripped from view_rotation),
    // so the direction out_direction carries is exact regardless of the
    // cube's radius -- overriding just z (never x/y/w) re-places the
    // surviving geometry inside the depth range at depth 0.9999 instead of at
    // its true tiny distance: an "infinite" background cube. Under reversed Z
    // (near -> 1, far -> 0, camera3d.hpp) that depth sits next to the near
    // plane, not the far one. Depth test AND write are both off
    // (skybox_renderer.cpp), so nothing here has to win a depth compare; with
    // them on, the cube would cover the scene.
    clip_pos.z = clip_pos.w * 0.9999;
    gl_Position = clip_pos;
}
