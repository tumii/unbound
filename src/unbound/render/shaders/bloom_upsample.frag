#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Bloom upsample: a 9-tap 3x3 tent of radius one source texel, weights 1/16 * [1 2 1; 2 4 2; 1 2
// 1], reading the next-smaller bloom level. The pipeline blends additively (ONE, ONE) onto this
// level's own downsample result, so after the whole upsample chain level 0 holds the sum of every
// level.
//
// SDL_GPU SPIR-V binding convention: fragment samplers in set = 2, fragment
// uniforms in set = 3.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D source;

layout(set = 3, binding = 0) uniform UpsampleParams {
    // xy: one source texel in uv, zw: unused
    vec4 params;
} u;

vec3 tap(float dx, float dy) {
    return texture(source, v_uv + vec2(dx, dy) * u.params.xy).rgb;
}

void main() {
    vec3 sum = tap(0.0, 0.0) * 4.0;
    sum += (tap(-1.0, 0.0) + tap(1.0, 0.0) + tap(0.0, -1.0) + tap(0.0, 1.0)) * 2.0;
    sum += tap(-1.0, -1.0) + tap(1.0, -1.0) + tap(-1.0, 1.0) + tap(1.0, 1.0);
    out_color = vec4(sum * (1.0 / 16.0), 1.0);
}
