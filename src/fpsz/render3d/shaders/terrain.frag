#version 450

// Terrain fragment shader (docs/PLAN-3d-render.md, item 1c). Shades by height
// (reproducing the 2D birds-eye palette in render/renderer.cpp's
// drawBirdsEyeView) plus a slope/relief key light for 3D form the flat
// top-down view lacks, then blends toward the clear color with distance fog.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Two vec4s keep the
// std140 layout trivially aligned (no vec3-straddling scalars).

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;    // xyz: camera world position (mm); w unused
    vec4 height_range_mm;  // x: min terrain height, y: max (mm); zw unused
} u;

// ---------------------------------------------------------------------------
// Tuning constants (k_...): hand-edited between sessions -- do not silently
// revert. Calibrated for the 800 m rolling-hills map (maps/rolling_hills).
//
// Birds-eye palette: drawBirdsEyeView maps normalized height t in [0,1] to
// shade = 40 + 180*t over 0..255, with the blue channel attenuated to 0.9x.
// Reproduced here in 0..1.
const float k_shade_base = 40.0 / 255.0;
const float k_shade_span = 180.0 / 255.0;
const float k_blue_attenuation = 0.9;

// Slope/relief key light: a fixed directional light (pointing down-ish from
// the +x/+y/+z octant) so hillsides read as 3D. Ambient keeps shadowed slopes
// legible; diffuse is deliberately gentle so the height palette still leads.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);  // normalized in main()
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

// Distance fog: blend toward the clear color (20,20,30)/255, exponential in
// world-space view distance (mm). Density picked so the far hills of the
// 800 m map wash out gently: ~40% fog at 400 m, ~62% at 800 m, ~83% at 1.5 km.
const vec3 k_fog_color = vec3(20.0 / 255.0, 20.0 / 255.0, 30.0 / 255.0);
const float k_fog_density_per_mm = 1.2e-6;
// ---------------------------------------------------------------------------

void main() {
    float range = max(1.0, u.height_range_mm.y - u.height_range_mm.x);
    float t = clamp((v_world_pos.z - u.height_range_mm.x) / range, 0.0, 1.0);
    float shade = k_shade_base + k_shade_span * t;
    vec3 base = vec3(shade, shade, shade * k_blue_attenuation);

    vec3 n = normalize(v_normal);
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    vec3 lit = base * (k_ambient + k_diffuse * lambert);

    float dist = length(v_world_pos - u.camera_pos_mm.xyz);
    float fog = clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0);
    vec3 color = mix(k_fog_color, lit, fog);

    out_color = vec4(color, 1.0);
}
