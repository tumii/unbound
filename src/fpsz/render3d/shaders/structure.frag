#version 450

// Structure fragment shader. Height-palette + slope key light + distance fog,
// matching terrain.frag so structures sit in the same light and palette as the
// ground -- plus a moving world-space grid projected onto each face so skiing a
// wall/pipe reads speed the way the terrain grid does, and an overview mode
// (map-select camera) that goes shadeless + grayscale-by-height + fog-free so
// the whole map is legible from directly overhead.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Two vec4s keep the
// std140 layout trivially aligned. The uniform layout matches terrain.frag so
// the two share one host-side FragUniforms.

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;    // xyz: camera world position (mm); w: overview flag (>0.5 on)
    vec4 height_range_mm;  // x: min terrain height, y: max (mm); zw unused
} u;

// Height palette (shared with terrain.frag / the 2D birds-eye view), in 0..1.
const float k_shade_base = 40.0 / 255.0;
const float k_shade_span = 180.0 / 255.0;
const float k_blue_attenuation = 0.9;

// Same fixed key light as terrain.frag / entity.frag.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

// Distance fog toward the clear color, matching terrain.frag.
const vec3 k_fog_color = vec3(20.0 / 255.0, 20.0 / 255.0, 30.0 / 255.0);
const float k_fog_density_per_mm = 1.2e-6;

// ---------------------------------------------------------------------------
// Tuning constants (k_...): hand-edited between sessions -- do not silently
// revert. Grid matched to terrain.frag's look/intensity so a face reads at the
// same scale as the ground.
//
// Moving grid: bright x/y-style lines at the terrain spacing, projected onto
// whichever two world axes are tangent to the face (see main()), so a vertical
// wall gets z-axis lines you feel scroll by while skiing up it.
const float k_grid_spacing_mm = 1000.0;      // grid line every 1 m
const float k_grid_line_width_px = 1.25;     // AA line half-width, in screen px
const vec3 k_grid_line_color = vec3(0.5, 0.5, 0.6);  // bright, faint blue-white
const float k_grid_intensity = 0.20;         // mix toward line color at a line
const float k_min_line_width_mm = 1e-3;      // clamps fwidth() to avoid /0 on flat runs
// Density fade: at the terrain's 5 m spacing distant lines fog out before they
// merge, but this grid's 1 m spacing merges ~5x nearer (well inside the fog),
// so far faces would wash to a flat gray -- read by the player as the overview
// grayscale bleeding into normal play. Fade the whole line out as its AA width
// approaches the spacing: distinct scrolling lines up close, nothing (not gray)
// in the distance. Only structures need this; terrain's wider grid does not.
const float k_grid_fade_start = 0.25;        // fade begins when AA width hits this * spacing

// Overview (map-select) mode: shadeless grayscale-by-height so elevation reads
// from directly above where slope light gives no cue. g in [gray_min, gray_max]
// over the map's height span, blended into the lit color by gray_strength.
const float k_overview_gray_min = 0.14;      // darkest overview gray (lowest z)
const float k_overview_gray_max = 1.0;       // brightest overview gray (highest z)
const float k_overview_gray_strength = 0.2;  // 0=palette only, 1=pure grayscale
// ---------------------------------------------------------------------------

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over `width_px`
// screen pixels via fwidth()-based AA. (Identical to terrain.frag's lineMask.)
float lineMask(float coord, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float aa = fwidth(coord) * width_px;
    float width = max(aa, k_min_line_width_mm);
    float line = 1.0 - smoothstep(0.0, width, dist_to_line);
    // Lines fully merge once their AA half-width reaches half the spacing; fade
    // to zero over [start, 0.5] * spacing so density never washes to a gray.
    float fade = 1.0 - smoothstep(spacing * k_grid_fade_start, half_spacing, aa);
    return line * fade;
}

void main() {
    bool overview = u.camera_pos_mm.w > 0.5;

    float range = max(1.0, u.height_range_mm.y - u.height_range_mm.x);
    float t = clamp((v_world_pos.z - u.height_range_mm.x) / range, 0.0, 1.0);
    float shade = k_shade_base + k_shade_span * t;
    vec3 base = vec3(shade, shade, shade * k_blue_attenuation);

    vec3 n = normalize(v_normal);

    // Overview is shadeless (full ambient) so no face reads dark from a steep
    // top-down angle; gameplay keeps the directional key light for 3D form.
    float ambient = overview ? 1.0 : k_ambient;
    float diffuse = overview ? 0.0 : k_diffuse;
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    vec3 lit = base * (ambient + diffuse * lambert);

    if (overview) {
        float g = k_overview_gray_min + (k_overview_gray_max - k_overview_gray_min) * t;
        lit = mix(lit, vec3(g), k_overview_gray_strength);
    }

    // Project the grid onto the two world axes tangent to this face: drop the
    // axis the normal points most strongly along. Horizontal faces reduce to
    // terrain's x/y grid; vertical walls get one horizontal + the z axis, so
    // skiing up a wall scrolls lines. On a curved pipe the dropped axis flips
    // where the normal crosses 45 degrees -- a seam the AA hides, acceptable.
    vec3 an = abs(n);
    float grid_a;
    float grid_b;
    if (an.x >= an.y && an.x >= an.z) {
        grid_a = lineMask(v_world_pos.y, k_grid_spacing_mm, k_grid_line_width_px);
        grid_b = lineMask(v_world_pos.z, k_grid_spacing_mm, k_grid_line_width_px);
    } else if (an.y >= an.z) {
        grid_a = lineMask(v_world_pos.x, k_grid_spacing_mm, k_grid_line_width_px);
        grid_b = lineMask(v_world_pos.z, k_grid_spacing_mm, k_grid_line_width_px);
    } else {
        grid_a = lineMask(v_world_pos.x, k_grid_spacing_mm, k_grid_line_width_px);
        grid_b = lineMask(v_world_pos.y, k_grid_spacing_mm, k_grid_line_width_px);
    }
    float grid_mask = max(grid_a, grid_b);
    lit = mix(lit, k_grid_line_color, grid_mask * k_grid_intensity);

    // Fog is skipped in overview so the whole map stays visible, not faded to
    // the clear color.
    vec3 color = lit;
    if (!overview) {
        float dist = length(v_world_pos - u.camera_pos_mm.xyz);
        float fog = clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0);
        color = mix(k_fog_color, lit, fog);
    }

    out_color = vec4(color, 1.0);
}
