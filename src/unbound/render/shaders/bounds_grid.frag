#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Play-area boundary grid fragment shader. Vertex shader is terrain.vert (world-space vertices,
// v_world_pos/v_normal out) -- this pass shares that stage, only the fragment differs.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment uniform buffers
// live in set = 3, pushed per-frame via SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...).

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 focus_pos_mm;   // xyz: fade centre (ego / follow / camera); w: overview flag (>0.5 on)
    vec4 color;          // straight rgba; a = line strength
    vec4 params;         // x grid_spacing_mm, y fade_start_mm, z fade_full_mm, w unused
    vec4 camera_pos_mm;  // xyz: the render camera's own world position; w unused
    vec4 shape;          // circle centre xy, z radius (0 = rectangle), w tangent spacing
} u;

const float k_pi = 3.14159265358979;

// k_bounds_line_width_px (render/bounds_grid_tuning.hpp): AA line half-width, in screen px.
const float k_line_width_px = 1.25;
// k_bounds_glow_width_px (render/bounds_grid_tuning.hpp): the glow's AA half-width, in screen px.
// ISSUE 26-09-07-04 Fix bounds grid and beam overlay draw/readability issues
const float k_glow_width_px = 5.0;
// k_bounds_glow_strength (render/bounds_grid_tuning.hpp): halo alpha relative to the line.
const float k_glow_strength = 0.35;
// k_bounds_overview_alpha (render/bounds_grid_tuning.hpp): unfaded strength on the map-select
// camera.
const float k_overview_alpha = 0.6;
// Shader-local guard with no C++ tuning counterpart: clamps fwidth() so a degenerate derivative
// cannot divide by zero.
const float k_min_line_width_mm = 1e-3;
// Density fade (identical to structure.frag's lineMask): at a grazing viewing angle fwidth(coord)
// grows large, so without this the repeating 1m lines merge into a solid sheet instead of thinning
// out (first-person skiing along the wall, third-person at the edge).
const float k_grid_fade_start = 0.25;  // fade begins once the AA width hits this * spacing
// k_bounds_camera_clear_mm (render/bounds_grid_tuning.hpp): distance from the camera within which
// the grid fades to zero, so a camera sitting at/past the boundary plane never paints it over the
// player's own body between the camera and the suit.
const float k_camera_clear_mm = 1500.0;

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over `width_px` screen pixels via
// fwidth()-based AA, and fading toward 0 as that AA width approaches the spacing (a grazing angle
// or a wide `width_px` merges the lines into a solid band well before that; identical to
// terrain.frag/structure.frag's lineMask).
float lineMaskWithDerivative(float coord, float coord_fwidth, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float aa = coord_fwidth * width_px;
    float width = max(aa, k_min_line_width_mm);
    float line = 1.0 - smoothstep(0.0, width, dist_to_line);
    float fade = 1.0 - smoothstep(spacing * k_grid_fade_start, half_spacing, aa);
    return line * fade;
}

float lineMask(float coord, float spacing, float width_px) {
    return lineMaskWithDerivative(coord, fwidth(coord), spacing, width_px);
}

void main() {
    bool overview = u.focus_pos_mm.w > 0.5;

    // The map-select camera draws BoundsGridRenderer's flat overview ring, never the vertical
    // in-game faces (see bounds_grid_mesh.hpp's buildBoundsRingMesh): a solid, unfaded fill at
    // k_overview_alpha, no periodic grid line/glow (the ring is already a thin closed outline).
    if (overview) {
        out_color = vec4(u.color.rgb, u.color.a * k_overview_alpha);
        return;
    }

    float grid_spacing_mm = u.params.x;
    float fade_start_mm = u.params.y;
    float fade_full_mm = u.params.z;

    // Rectangle tangent coordinate: drop whichever world axis this face's normal points along --
    // the min_x/max_x faces vary in y, the min_y/max_y faces vary in x (buildBoundsGridMesh's
    // face normals are always axis-aligned, never a blend).
    // Circle tangent coordinate: the arc length from +x. Branch A (atan2 of the offset) jumps at
    // the -x axis, branch B (atan2 of the negated offset, shifted by pi) at the +x axis; each is
    // used on the side away from its own jump, and both agree modulo the circumference, which the
    // host made a whole number of tangent cells. Both derivatives are taken unconditionally and
    // the smaller one wins, so the anti-aliasing width never sees either jump.
    bool circle = u.shape.z > 0.0;
    vec2 offset = v_world_pos.xy - u.shape.xy;
    float arc_a = atan(offset.y, offset.x) * u.shape.z;
    float arc_b = (atan(-offset.y, -offset.x) + k_pi) * u.shape.z;
    float arc = abs(atan(offset.y, offset.x)) < 0.5 * k_pi ? arc_a : arc_b;
    float arc_fwidth = min(fwidth(arc_a), fwidth(arc_b));
    float flat_tangent = abs(v_normal.x) > 0.5 ? v_world_pos.y : v_world_pos.x;
    float flat_fwidth = fwidth(flat_tangent);

    float tangent = circle ? arc : flat_tangent;
    float tangent_fwidth = circle ? arc_fwidth : flat_fwidth;
    float tangent_spacing_mm = circle ? u.shape.w : grid_spacing_mm;

    float line = max(lineMaskWithDerivative(tangent, tangent_fwidth, tangent_spacing_mm,
                                            k_line_width_px),
                     lineMask(v_world_pos.z, grid_spacing_mm, k_line_width_px));
    float glow = max(lineMaskWithDerivative(tangent, tangent_fwidth, tangent_spacing_mm,
                                            k_glow_width_px),
                     lineMask(v_world_pos.z, grid_spacing_mm, k_glow_width_px)) * k_glow_strength;

    float near = 1.0 - smoothstep(fade_full_mm, fade_start_mm,
                                  length(v_world_pos - u.focus_pos_mm.xyz));

    // Fades the grid out within k_camera_clear_mm of the camera itself.
    float camera_clear = smoothstep(0.0, k_camera_clear_mm, length(v_world_pos - u.camera_pos_mm.xyz));

    out_color = vec4(u.color.rgb, u.color.a * near * camera_clear * min(1.0, line + glow * near));
}
