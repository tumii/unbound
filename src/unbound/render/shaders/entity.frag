#version 450

// Entity fragment shader: one flat RGBA color per draw, lit by the SAME
// fixed directional key light as terrain.frag (identical k_light_dir /
// k_ambient / k_diffuse) so entities sit in the same light as the ground
// under them. Alpha passes through from the pushed color -- the translucent
// pipeline blends it, the opaque pipeline ignores it. Deliberately no
// distance fog: entities are gameplay signals and must stay readable at
// range (the terrain behind them still fogs, which reads as depth all the
// same).
//
// PLAN-add-glow: a per-draw emissive term. glow.x is the emissive peak
// before alpha; the emissive colour is the draw's hue normalised to its
// brightest channel, so a dark effect colour glows as strongly as a bright
// one. With glow.x == 0 the output is exactly the lit colour of before.
// glow.yzw, when non-zero, is the camera-to-object direction scaled by a
// rim exponent: the emissive term is then weighted by
// pow(1 - |dot(n, view_dir)|, exponent), so a shell glows at its silhouette
// rather than over the face that covers the body.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader):
// fragment uniform buffers live in set = 3. Pushed per-draw via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...) -- two std140 vec4s
// (render/entity_shader_uniforms.hpp EntityFragUniforms).

layout(location = 0) in vec3 v_normal;  // world space, not yet unit length
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 color;  // rgba, straight (unpremultiplied) alpha
    vec4 glow;   // x: emissive peak before alpha; yzw: view dir * rim exponent, or 0
} u;

// Same key light as terrain.frag -- keep the two in sync so entities and
// terrain share one light direction and ambient/diffuse balance.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);  // normalized in main()
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

void main() {
    vec3 n = normalize(v_normal);
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    float peak_channel = max(max(u.color.r, u.color.g), u.color.b);
    float rim_exponent = length(u.glow.yzw);
    float rim_weight = 1.0;
    if (rim_exponent > 0.0) {
        rim_weight =
            pow(max(1.0 - abs(dot(n, u.glow.yzw / rim_exponent)), 0.0), rim_exponent);
    }
    vec3 emissive =
        peak_channel > 0.0 ? u.color.rgb / peak_channel * (u.glow.x * rim_weight) : vec3(0.0);
    out_color = vec4(u.color.rgb * (k_ambient + k_diffuse * lambert) + emissive, u.color.a);
}
