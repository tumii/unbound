#version 450

// Terrain fragment shader. Shades by height (reproducing the 2D birds-eye
// palette in render/renderer.cpp's drawBirdsEyeView) plus a slope/relief key
// light for 3D form the flat top-down view lacks, then blends toward the
// clear color with distance fog.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame (once per layer
// change) via SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Five vec4s
// keep the std140 layout trivially aligned (no vec3-straddling scalars).

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;       // xyz: camera world position (mm); w: overview flag (>0.5 on)
    vec4 height_range_mm;     // x: min terrain height, y: max (mm); zw unused
    vec4 fill_color;          // straight rgba, blended over the height palette by its alpha
    vec4 grid_color;          // straight rgba, x/y grid line colour; alpha is line strength
    vec4 height_line_color;   // straight rgba, topographic height-line colour; alpha is strength
} u;

// Rubber patches, pushed at slot 1 (render/rubber_patch_visual.hpp RubberPatchFragUniforms). A
// fragment is painted when it lies within a patch's radius of its centre and faces the centre,
// the same rule the simulation bounces on; the outer rim band adds the patch's emissive glow.
layout(set = 3, binding = 1) uniform RubberParams {
    vec4 center_radius[16];  // xyz: centre (mm); w: radius (mm)
    vec4 rim[16];            // x: rim emissive amount
    vec4 color;              // rgb: payload colour
    vec4 params;             // x: count, y: rim width (mm), z: fill strength
} rubber;
// The rim band is never narrower than this many screen pixels (fwidth of the distance to the
// centre), so it stays a solid ring at range and at grazing angles; up close it is the block's rim
// width. The band is the full lit payload colour, so it reads as a border even while its glow is
// off.
const float k_rubber_rim_min_px = 2.0;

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
// ISSUE 26-07-16-00 Improve scene lighting and shading contrast
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

// Distance fog: blend toward the clear color (20,20,30)/255, exponential in
// world-space view distance (mm). Density picked so the far hills of the
// 800 m map wash out gently: ~40% fog at 400 m, ~62% at 800 m, ~83% at 1.5 km.
const vec3 k_fog_color = vec3(20.0 / 255.0, 20.0 / 255.0, 30.0 / 255.0);
const float k_fog_density_per_mm = 1.2e-6;

// Speed-perception aids (no textures yet): a bright x/y ground grid plus
// subtle topographic contour lines, both faded by fog like any other detail.
const float k_grid_spacing_mm = 5000.0;      // grid line every 5 m in world x/y
const float k_grid_line_width_px = 1.25;     // AA line half-width, in screen px

const float k_contour_spacing_mm = 2000.0;   // contour every 2 m of world z
const float k_contour_line_width_px = 1.0;   // AA line half-width, in screen px

const float k_min_line_width_mm = 1e-3;  // clamps fwidth() to avoid /0 on flat runs

// Overview (map-select) mode: shadeless grayscale-by-height so elevation reads
// from directly above where slope light gives no cue. g in [gray_min, gray_max]
// over the map's height span, blended into the lit color by gray_strength.
const float k_overview_gray_min = 0.1;      // darkest overview gray (lowest z)
const float k_overview_gray_max = 1.0;       // brightest overview gray (highest z)
const float k_overview_gray_strength = 0.9;  // 0=palette only, 1=pure grayscale
// ---------------------------------------------------------------------------

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over
// `width_px` screen pixels via fwidth()-based AA so the line neither
// shimmers at a distance nor grows fatter than intended up close.
float lineMask(float coord, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float width = max(fwidth(coord) * width_px, k_min_line_width_mm);
    return 1.0 - smoothstep(0.0, width, dist_to_line);
}

void main() {
    bool overview = u.camera_pos_mm.w > 0.5;

    float range = max(1.0, u.height_range_mm.y - u.height_range_mm.x);
    float t = clamp((v_world_pos.z - u.height_range_mm.x) / range, 0.0, 1.0);
    float shade = k_shade_base + k_shade_span * t;
    vec3 palette = vec3(shade, shade, shade * k_blue_attenuation);
    vec3 base = mix(palette, u.fill_color.rgb, u.fill_color.a);

    // Overview is shadeless (full ambient) so nothing reads dark from a steep
    // top-down angle; gameplay keeps the directional key light for 3D relief.
    float ambient = overview ? 1.0 : k_ambient;
    float diffuse = overview ? 0.0 : k_diffuse;
    vec3 n = normalize(v_normal);
    float lambert = max(dot(n, normalize(k_light_dir)), 0.0);
    float light = ambient + diffuse * lambert;
    vec3 lit = base * light;

    if (overview) {
        float g = k_overview_gray_min + (k_overview_gray_max - k_overview_gray_min) * t;
        lit = mix(lit, vec3(g), k_overview_gray_strength);
    }

    float grid_x = lineMask(v_world_pos.x, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_y = lineMask(v_world_pos.y, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_mask = max(grid_x, grid_y);
    lit = mix(lit, u.grid_color.rgb, grid_mask * u.grid_color.a);

    // ISSUE 26-11-09-05 Height lines flood a flat surface that lies exactly on a contour level
    float contour_mask =
        lineMask(v_world_pos.z, k_contour_spacing_mm, k_contour_line_width_px);
    lit = mix(lit, u.height_line_color.rgb, contour_mask * u.height_line_color.a);

    vec3 emissive = vec3(0.0);
    vec3 rubber_n = normalize(v_normal);
    int rubber_count = int(rubber.params.x);
    for (int i = 0; i < rubber_count; ++i) {
        vec3 to_c = rubber.center_radius[i].xyz - v_world_pos;
        float d = length(to_c);
        float r = rubber.center_radius[i].w;
        float rim_width = max(rubber.params.y, fwidth(d) * k_rubber_rim_min_px);
        if (d <= r && dot(rubber_n, to_c) >= 0.0) {
            if (d >= r - rim_width) {
                lit = rubber.color.rgb * light;
                emissive += rubber.color.rgb * rubber.rim[i].x;
            } else {
                lit = mix(lit, rubber.color.rgb * light, rubber.params.z);
            }
        }
    }

    // Fog is skipped in overview so the whole map stays visible, not faded to
    // the clear color.
    vec3 color = lit + emissive;
    if (!overview) {
        float dist = length(v_world_pos - u.camera_pos_mm.xyz);
        float fog = clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0);
        color = mix(k_fog_color, lit, fog) + emissive * fog;
    }

    out_color = vec4(color, 1.0);
}
