#version 450

// Entity fragment shader (docs/PLAN-3d-render.md, item 2b): one flat RGBA
// color per draw, lit by the SAME fixed directional key light as
// terrain.frag (identical k_light_dir / k_ambient / k_diffuse) so entities
// sit in the same light as the ground under them. Alpha passes through from
// the pushed color -- the translucent pipeline blends it, the opaque
// pipeline ignores it. Deliberately no distance fog: entities are gameplay
// signals and must stay readable at range (the terrain behind them still
// fogs, which reads as depth all the same).
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader):
// fragment uniform buffers live in set = 3. Pushed per-draw via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...) -- one std140 vec4.

layout(location = 0) in vec3 v_normal;  // world space, not yet unit length
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 color;  // rgba, straight (unpremultiplied) alpha
} u;

// Same key light as terrain.frag -- keep the two in sync so entities and
// terrain share one light direction and ambient/diffuse balance.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);  // normalized in main()
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

void main() {
    vec3 n = normalize(v_normal);
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    out_color = vec4(u.color.rgb * (k_ambient + k_diffuse * lambert), u.color.a);
}
