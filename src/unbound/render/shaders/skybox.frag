#version 450

// Skybox fragment shader: one samplerCube lookup along the interpolated cube
// direction. The cube texture's six faces are pre-arranged by SkyboxRenderer
// (see its header comment) so the hardware's own cube-face/uv selection
// reproduces exactly what map_compile_lib's bakeSkybox baked -- no per-fragment
// axis juggling needed here.
//
// SDL_GPU SPIR-V binding convention: fragment sampled textures live in set = 2.

layout(location = 0) in vec3 in_direction;

layout(set = 2, binding = 0) uniform samplerCube skybox_sampler;

layout(location = 0) out vec4 out_color;

void main() {
    out_color = texture(skybox_sampler, in_direction);
}
