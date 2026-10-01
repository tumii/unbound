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
// PLAN-suit-mesh-pipeline: the colour is a four-entry palette indexed by the
// vertex tone (clamped to 0..3), and the emissive term is weighted per tone
// by tone_glow. A one-colour draw pushes four equal entries and tone_glow
// (1, 1, 1, 1), so its output is exactly the one-colour shader's of before.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader):
// fragment uniform buffers live in set = 3. Pushed per-draw via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...) -- a std140 vec4[4]
// and two vec4s (render/entity_shader_uniforms.hpp EntityFragUniforms).

layout(location = 0) in vec3 v_normal;  // world space, not yet unit length
layout(location = 1) flat in uint v_tone;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 palette[4];  // rgba per tone, straight (unpremultiplied) alpha
    vec4 glow;        // x: emissive peak before alpha; yzw: view dir * rim exponent, or 0
    vec4 tone_glow;   // emissive weight per tone
} u;

// Same key light as terrain.frag -- keep the two in sync so entities and
// terrain share one light direction and ambient/diffuse balance.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);  // normalized in main()
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

void main() {
    uint tone = min(v_tone, 3u);
    vec4 color = u.palette[tone];
    vec3 n = normalize(v_normal);
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    float peak_channel = max(max(color.r, color.g), color.b);
    float rim_exponent = length(u.glow.yzw);
    float rim_weight = 1.0;
    if (rim_exponent > 0.0) {
        rim_weight =
            pow(max(1.0 - abs(dot(n, u.glow.yzw / rim_exponent)), 0.0), rim_exponent);
    }
    vec3 emissive = peak_channel > 0.0
                        ? color.rgb / peak_channel * (u.glow.x * u.tone_glow[tone] * rim_weight)
                        : vec3(0.0);
    out_color = vec4(color.rgb * (k_ambient + k_diffuse * lambert) + emissive, color.a);
}
