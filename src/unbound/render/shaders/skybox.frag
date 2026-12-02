#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Skybox fragment shader: one samplerCube lookup along the interpolated cube
// direction, then the map's sun blended over it as a round disc where that
// direction lies within the sun's angular radius. The cube texture's six faces
// are pre-arranged by SkyboxRenderer (see its header comment) so the hardware's own cube-face/uv selection
// reproduces exactly what map_compile_lib's bakeSkybox baked -- no per-fragment
// axis juggling needed here.
//
// SDL_GPU SPIR-V binding convention: fragment sampled textures live in set = 2,
// fragment uniform buffers in set = 3.

layout(location = 0) in vec3 in_direction;

layout(set = 2, binding = 0) uniform samplerCube skybox_sampler;

layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    // xyz: unit direction to the sun, world axes; w: sin of its angular radius
    vec4 sun_dir_sin_radius;
    vec4 sun_color;           // rgb; a: 1 with a sun, 0 without
} u;

void main() {
    vec4 sky = texture(skybox_sampler, in_direction);
    vec3 d = normalize(in_direction);
    // sin of the angle to the sun: exact for small angles, where acos(dot) loses float precision.
    float s = length(cross(d, u.sun_dir_sin_radius.xyz));
    float edge = max(fwidth(s), 1e-7);
    float disc = (1.0 - smoothstep(u.sun_dir_sin_radius.w - edge, u.sun_dir_sin_radius.w + edge, s)) *
                 step(0.0, dot(d, u.sun_dir_sin_radius.xyz)) * u.sun_color.a;
    out_color = vec4(mix(sky.rgb, u.sun_color.rgb, disc), sky.a);
}
