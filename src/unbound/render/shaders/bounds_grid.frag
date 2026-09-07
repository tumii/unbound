#version 450

// Play-area boundary grid fragment shader (PLAN-out-of-bounds-grid). Vertex shader is terrain.vert
// (world-space vertices, v_world_pos/v_normal out) -- this pass shares that stage, only the
// fragment differs.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment uniform buffers
// live in set = 3, pushed per-frame via SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...).

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 focus_pos_mm;  // xyz: fade centre (ego / follow / camera); w: overview flag (>0.5 on)
    vec4 color;         // straight rgba; a = line strength
    vec4 params;        // x grid_spacing_mm, y fade_start_mm, z fade_full_mm, w unused
} u;

// k_bounds_line_width_px (render/bounds_grid_tuning.hpp): AA line half-width, in screen px.
const float k_line_width_px = 1.25;
// k_bounds_glow_width_px (render/bounds_grid_tuning.hpp): the glow's AA half-width, in screen px.
const float k_glow_width_px = 5.0;
// k_bounds_glow_strength (render/bounds_grid_tuning.hpp): halo alpha relative to the line.
const float k_glow_strength = 0.35;
// k_bounds_overview_alpha (render/bounds_grid_tuning.hpp): unfaded strength on the map-select
// camera.
const float k_overview_alpha = 0.6;
const float k_min_line_width_mm = 1e-3;  // clamps fwidth() to avoid /0 on a degenerate derivative

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over `width_px` screen pixels via
// fwidth()-based AA (identical to terrain.frag/structure.frag's lineMask, no density fade -- the
// boundary grid is never far enough from the fade focus for its lines to be visible and merged at
// once).
float lineMask(float coord, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float aa = fwidth(coord) * width_px;
    float width = max(aa, k_min_line_width_mm);
    return 1.0 - smoothstep(0.0, width, dist_to_line);
}

void main() {
    bool overview = u.focus_pos_mm.w > 0.5;
    float grid_spacing_mm = u.params.x;
    float fade_start_mm = u.params.y;
    float fade_full_mm = u.params.z;

    // Tangent coordinates: drop whichever world axis this face's normal points along -- the
    // min_x/max_x faces vary in (y, z), the min_y/max_y faces vary in (x, z) (buildBoundsGridMesh's
    // face normals are always axis-aligned, never a blend).
    vec2 t = abs(v_normal.x) > 0.5 ? v_world_pos.yz : v_world_pos.xz;

    float line = max(lineMask(t.x, grid_spacing_mm, k_line_width_px),
                     lineMask(t.y, grid_spacing_mm, k_line_width_px));
    float glow = max(lineMask(t.x, grid_spacing_mm, k_glow_width_px),
                     lineMask(t.y, grid_spacing_mm, k_glow_width_px)) * k_glow_strength;

    float near = overview
                     ? k_overview_alpha
                     : 1.0 - smoothstep(fade_full_mm, fade_start_mm,
                                        length(v_world_pos - u.focus_pos_mm.xyz));

    out_color = vec4(u.color.rgb, u.color.a * near * min(1.0, line + glow * near));
}
