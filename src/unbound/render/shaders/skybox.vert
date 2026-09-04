#version 450

// Skybox cube vertex shader. Each vertex is a corner of a unit cube (world
// space, camera3d.hpp convention: right-handed, z-up); the fragment shader
// samples the cube texture along that same direction, so the skybox never
// translates with the camera (only rotates) -- the star field's
// parallax-free convention, applied to a real cube map instead of points.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): vertex
// uniform buffers live in set = 1.

layout(location = 0) in vec3 in_position;  // unit-cube corner, world-space axes

layout(set = 1, binding = 0) uniform VertParams {
    mat4 view_rotation;  // camera rotation only, translation stripped
    mat4 projection;
} u;

layout(location = 0) out vec3 out_direction;

void main() {
    out_direction = in_position;
    gl_Position = u.projection * u.view_rotation * vec4(in_position, 1.0);
}
