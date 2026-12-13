#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Bloom downsample: the 13-tap filter of Jimenez 2014 ("Next generation post processing in Call of
// Duty: Advanced Warfare"). The first level reads the full-size scene into a target a quarter of
// its size (4:1 per side); every later level reads the previous level, twice its size (2:1).
// Taps sit at {0, +-1, +-2} source texels around the target pixel's centre, so with the bilinear
// fetches the filter spans about +-2.5 source texels and covers the 4x4 footprint of a 4:1
// pixel. The four inner taps at +-1 (each a bilinear 2x2 box) weigh 0.125, the centre tap 0.125,
// the four edge midpoints at +-2 0.0625 and the four corners at +-2 0.03125; the weights sum to 1.
//
// params.z > 0 applies the bright-pass to every tap before weighting
// (bright(c) = c * max(maxc(c) - threshold, 0) / max(maxc(c), 1e-4)), so a
// one-pixel-wide emissive line still reaches the first level. The first
// level passes the bloom threshold; later levels pass 0 and read through.
//
// SDL_GPU SPIR-V binding convention: fragment samplers in set = 2, fragment
// uniforms in set = 3.

layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 out_color;

layout(set = 2, binding = 0) uniform sampler2D source;

layout(set = 3, binding = 0) uniform DownsampleParams {
    // xy: one source texel in uv, z: bright-pass threshold (<= 0: none), w: unused
    vec4 params;
} u;

vec3 bright(vec3 c) {
    if (u.params.z <= 0.0) {
        return c;
    }
    float peak = max(max(c.r, c.g), c.b);
    return c * (max(peak - u.params.z, 0.0) / max(peak, 1e-4));
}

vec3 tap(float dx, float dy) {
    return bright(texture(source, v_uv + vec2(dx, dy) * u.params.xy).rgb);
}

void main() {
    vec3 a = tap(-2.0, -2.0);
    vec3 b = tap(0.0, -2.0);
    vec3 c = tap(2.0, -2.0);
    vec3 d = tap(-2.0, 0.0);
    vec3 e = tap(0.0, 0.0);
    vec3 f = tap(2.0, 0.0);
    vec3 g = tap(-2.0, 2.0);
    vec3 h = tap(0.0, 2.0);
    vec3 i = tap(2.0, 2.0);
    vec3 j = tap(-1.0, -1.0);
    vec3 k = tap(1.0, -1.0);
    vec3 l = tap(-1.0, 1.0);
    vec3 m = tap(1.0, 1.0);
    vec3 sum = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 +
               (j + k + l + m) * 0.125;
    out_color = vec4(sum, 1.0);
}
