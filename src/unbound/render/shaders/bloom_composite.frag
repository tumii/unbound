#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Bloom composite: writes clamp(scene + bloom * gain, 0, 1) with alpha 1 into the output target
// (swapchain or screenshot texture). The scene is read texel-exact at this pixel (gl_FragCoord,
// origin upper left like texture row 0), so a pixel without bloom leaves the HDR scene value
// unchanged apart from the clamp. The bloom is the quarter-resolution level 0, sampled
// bilinearly at v_uv. gain = glow strength * k_bloom_intensity / chain length; 0 (with a black
// bloom texture) when bloom is off.
//
// SDL_GPU SPIR-V binding convention: fragment samplers in set = 2, fragment
// uniforms in set = 3.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D scene;
layout(set = 2, binding = 1) uniform sampler2D bloom;

layout(set = 3, binding = 0) uniform CompositeParams {
    // x: bloom gain, yzw: unused
    vec4 params;
} u;

void main() {
    vec3 scene_rgb = texelFetch(scene, ivec2(gl_FragCoord.xy), 0).rgb;
    vec3 bloom_rgb = texture(bloom, v_uv).rgb;
    out_color = vec4(clamp(scene_rgb + bloom_rgb * u.params.x, 0.0, 1.0), 1.0);
}
