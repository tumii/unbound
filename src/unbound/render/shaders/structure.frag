#version 450

// Structure fragment shader. Height-palette + slope key light + distance fog,
// matching terrain.frag so structures sit in the same light and palette as the
// ground; the map/structure-authored fill blends over that palette by its
// alpha. The grid is drawn in each structure's OWN frame (a world x/y grid would draw diagonal
// crosses on a yawed face, not aligned to the structure's own edges) using
// StructureVertex::local_position (structure_mesh.cpp's grid-local coordinate
// -- Cartesian local x/y/z for a box/wedge, developed (arc length, axis
// position, radial distance) for an arc): a box/wedge gets lines every 1 m
// along local x, y and z, so a yawed deck's lines follow its own edges and a
// wall's follow both pairs of its edges; an arc gets lines along its axis
// (local y, i.e. the encoded y) and rings around it (the encoded x, arc
// length in mm, so a ring is every 1 m of arc length rather than a fixed
// angular step). The axis-parallel guard (k_axis_parallel) that skips
// whichever axis a face is (near-)parallel to is evaluated on a LOCAL normal
// derived from v_local_pos's own screen-space derivatives
// (cross(dFdx, dFdy), flat-shaded so this is exact) rather than the
// (world-space, yaw-rotated) vertex normal -- the two disagree on a yawed
// structure's x/y components. The grid is mixed into the UNLIT base colour,
// before the key light is applied, so a grid line on a shadowed face darkens
// along with the fill it sits on (mixing it in after lighting let the grid's
// fixed colour read BRIGHTER than a dim lit fill on some faces -- the
// "faintly darker" look flipping polarity face to face). A crease-edge
// outline (StructureVertex::edge_mm, built by the pure mesh builder) reads on
// top of the lit result instead, deliberately unlit -- it is a vivid
// annotation colour (e.g. neon purple), not part of the surface, and must
// stay legible on a shadowed face too. Outline band width:
// each of the four edge_mm components gets its OWN screen-space-safe half-
// width (`max(k_min_line_width_mm, fwidth(component) * k_outline_min_px)`),
// never derived from a min()-reduced distance -- fwidth() of a min() is
// discontinuous wherever the arg-min switches between adjacent fragments,
// which is exactly what aliased the line into dashes at distance/grazing
// angles and dissolved thin arcs into dots in the map-select camera. An
// overview mode (map-select camera) goes shadeless + grayscale-by-height +
// fog-free so the whole map is legible from directly overhead -- the grid and
// outline still show in overview.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Eight vec4s, then a mat4 and a vec4 for the sun shadow, keep the
// std140 layout trivially aligned (no vec3-straddling scalars) -- the uniform
// layout matches terrain.frag's own block.

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_local_pos;  // structure-local grid coordinate (mm), see header comment
layout(location = 3) in vec4 v_edge_mm;    // distance (mm) to each of the face's up-to-4 edges
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;    // xyz: camera world position (mm); w: overview flag (>0.5 on)
    vec4 height_range_mm;  // x: min terrain height, y: max (mm); zw unused
    vec4 fill_color;       // straight rgba, blended over the height palette by its alpha
    vec4 grid_color;       // straight rgba, world x/y grid line colour; alpha is line strength
    vec4 outline_color;    // straight rgba, crease-edge outline colour; alpha is line strength
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour, times k_diffuse
    vec4 light_ambient;  // rgb: ambient colour, times k_ambient
    mat4 shadow_matrix;  // world mm -> shadow clip (x, y in -1..1, z = height in 0..1)
    vec4 shadow_params;  // x: 1 / size, y: texel (mm), z: height range (mm), w: 1 on, 0 off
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
// Local point lights, pushed at slot 2 (render/local_light.hpp LocalLightFragUniforms). No
// count: 128 lights of two vec4 fill the 4096-byte section, and the first radius <= 0 ends the list.
layout(set = 3, binding = 2) uniform LocalLights {
    vec4 position_radius[128];  // xyz: position (mm); w: radius (mm), <= 0 ends the list
    vec4 color[128];            // rgb: colour times intensity
} lights;
// The rim band is never narrower than this many screen pixels (fwidth of the distance to the
// centre), so it stays a solid ring at range and at grazing angles; up close it is the block's rim
// width. The band is the full lit payload colour, so it reads as a border even while its glow is
// off.
const float k_rubber_rim_min_px = 2.0;

// The map's sun shadow map (render/shadow_fit.hpp is the written definition of its layout, the
// lookup and the bias): depth is height, compared GREATER_OR_EQUAL, so a lookup returns 1 where
// the fragment is at least as high as what the light sees first.
layout(set = 2, binding = 0) uniform sampler2DShadow shadow_map;

// Height palette (shared with terrain.frag / the 2D birds-eye view), in 0..1.
const float k_shade_base = 40.0 / 255.0;
const float k_shade_span = 180.0 / 255.0;
const float k_blue_attenuation = 0.9;

// Same key light as terrain.frag: the direction, key colour and ambient colour
// come from FragParams, the frame's scene light (render/scene_light.hpp
// worldLightAt is the written definition).
// ISSUE 26-11-21-03 Structure faces turned away from the sun render one flat tone
const float k_ambient = 0.65;
const float k_diffuse = 0.35;

// Distance fog toward the clear color, matching terrain.frag.
const vec3 k_fog_color = vec3(20.0 / 255.0, 20.0 / 255.0, 30.0 / 255.0);
const float k_fog_density_per_mm = 1.2e-6;

// ---------------------------------------------------------------------------
// Tuning constants (k_...): hand-edited between sessions -- do not silently
// revert.
//
// Structure-local grid, matched to terrain.frag's 1 m structure-scale look/
// intensity (colour/alpha come from FragParams.grid_color, tunable per
// map/structure).
const float k_grid_spacing_mm = 1000.0;   // grid line every 1 m
const float k_grid_line_width_px = 1.25;  // AA line half-width, in screen px
const float k_min_line_width_mm = 1e-3;   // clamps fwidth() to avoid /0 on flat runs
const float k_line_fade_start_px = 16.0;  // source: render/line_fade.hpp. Keep in sync.
const float k_line_fade_end_px = 6.0;     // source: render/line_fade.hpp. Keep in sync.
// Density fade: at the terrain's 5 m spacing distant lines fog out before they
// merge, but this grid's 1 m spacing merges ~5x nearer (well inside the fog),
// so far faces would wash to a flat gray -- read by the player as the overview
// grayscale bleeding into normal play. Fade the whole line out as its AA width
// approaches the spacing: distinct scrolling lines up close, nothing (not gray)
// in the distance. Only structures need this; terrain's wider grid does not.
const float k_grid_fade_start = 0.25;  // fade begins when AA width hits this * spacing
// A face whose LOCAL normal is (near-)parallel to a local grid axis samples
// that axis at an almost-constant local coordinate, so fwidth() collapses
// toward zero and the clamped AA width paints the face solid instead of
// drawing a line -- skip that axis entirely once the face is this close to
// parallel to it.
const float k_axis_parallel = 0.999;
// A degenerate (near-zero-area, in screen space) fragment has no well-defined
// local normal from dFdx/dFdy(v_local_pos) -- treat it as "not parallel to
// any axis" (draw every axis) rather than divide by ~0.
const float k_min_local_normal_len2 = 1.0e-12;

// Crease-edge outline: no density fade (a crease cannot merge with a
// neighbour the way a repeating grid can). k_outline_min_px is the minimum
// screen-space half-width in pixels -- slightly heavier than the grid line so
// it wins where the two cross, and enough to survive AA at any distance or
// grazing angle (see the per-component band in outlineComponentMask below).
const float k_outline_min_px = 1.25;

// Overview (map-select) mode: shadeless grayscale-by-height so elevation reads
// from directly above where slope light gives no cue. g in [gray_min, gray_max]
// over the map's height span, blended into the lit color by gray_strength.
const float k_overview_gray_min = 0.14;      // darkest overview gray (lowest z)
const float k_overview_gray_max = 1.0;       // brightest overview gray (highest z)
const float k_overview_gray_strength = 0.2;  // 0=palette only, 1=pure grayscale
// ---------------------------------------------------------------------------

// Coverage kept by a repeating line whose neighbours lie `spacing_px` screen
// pixels apart: 0 at or below end, 1 at or above start, smoothstep between.
float lineFade(float spacing_px) {
    float t = clamp((spacing_px - k_line_fade_end_px) / (k_line_fade_start_px - k_line_fade_end_px),
                    0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over `width_px`
// screen pixels via fwidth()-based AA, times the density fade below and
// lineFade of the on-screen spacing.
float lineMask(float coord, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float aa = fwidth(coord) * width_px;
    float width = max(aa, k_min_line_width_mm);
    float line = 1.0 - smoothstep(0.0, width, dist_to_line);
    // Lines fully merge once their AA half-width reaches half the spacing; fade
    // to zero over [start, 0.5] * spacing so density never washes to a gray.
    float fade = 1.0 - smoothstep(spacing * k_grid_fade_start, half_spacing, aa);
    float spacing_px = spacing / max(fwidth(coord), k_min_line_width_mm);
    return line * fade * lineFade(spacing_px);
}

// One outline edge_mm component's own line mask: a screen-space-safe band
// (see the header comment) computed from THIS component's own fwidth, never
// a min()-reduced one -- min() is discontinuous exactly where the deciding
// component switches between neighbouring fragments, which is what aliased
// the outline into dashes/dots. A component carrying k_no_edge_mm (an
// unmarked seam) has zero derivative and a huge value, so it always masks to
// 0 here regardless of the band -- safe to combine by max() with the other
// three.
float outlineComponentMask(float d) {
    float band = max(k_min_line_width_mm, fwidth(d) * k_outline_min_px);
    return 1.0 - smoothstep(0.0, band, d);
}

// The frame's local lights (render/local_lights.hpp localLightAt is the written definition): a
// point light without shadow adds colour * (1 - (d/r)^2)^2 * facing within its radius r, facing a
// half Lambert towards the side the camera sees, so a light lying in the surface still gives half.
vec3 localLight(vec3 p, vec3 n, vec3 camera) {
    vec3 m = dot(n, camera - p) < 0.0 ? -n : n;
    vec3 sum = vec3(0.0);
    for (int i = 0; i < 128; ++i) {
        float r = lights.position_radius[i].w;
        if (r <= 0.0) break;
        vec3 to = lights.position_radius[i].xyz - p;
        float d = length(to);
        if (d >= r) continue;
        float q = d / r;
        float falloff = (1.0 - q * q) * (1.0 - q * q);
        float facing = d > 0.0 ? 0.5 + 0.5 * dot(m, to / d) : 1.0;
        sum += lights.color[i].rgb * (falloff * facing);
    }
    return sum;
}

const float k_shadow_bias_base_mm = 30.0;  // source: render/shadow_fit.hpp. Keep in sync.
const float k_shadow_bias_texels = 1.5;
const float k_shadow_min_facing = 0.1;

// 1 where the key light reaches p, 0 where the map's geometry hides it, between at a shadow's
// edge (four comparison lookups half a texel apart, each filtered over 2 x 2 texels).
float sunShadow(vec3 p, vec3 n, vec3 l) {
    if (u.shadow_params.w < 0.5) return 1.0;
    float facing = dot(n, l);
    if (facing <= 0.0) return 1.0;
    vec4 c = u.shadow_matrix * vec4(p, 1.0);
    vec2 uv = vec2(0.5 + 0.5 * c.x, 0.5 - 0.5 * c.y);
    if (uv.x <= 0.0 || uv.x >= 1.0 || uv.y <= 0.0 || uv.y >= 1.0) return 1.0;
    float bias_mm = k_shadow_bias_base_mm + k_shadow_bias_texels * u.shadow_params.y *
                    length(n.xy) * l.z / max(facing, k_shadow_min_facing);
    float ref = c.z + bias_mm / u.shadow_params.z;
    float t = 0.5 * u.shadow_params.x;
    return 0.25 * (texture(shadow_map, vec3(uv + vec2(-t, -t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(t, -t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(-t, t), ref)) +
                   texture(shadow_map, vec3(uv + vec2(t, t), ref)));
}

void main() {
    bool overview = u.camera_pos_mm.w > 0.5;

    float range = max(1.0, u.height_range_mm.y - u.height_range_mm.x);
    float t = clamp((v_world_pos.z - u.height_range_mm.x) / range, 0.0, 1.0);
    float shade = k_shade_base + k_shade_span * t;
    vec3 palette = vec3(shade, shade, shade * k_blue_attenuation);
    vec3 base = mix(palette, u.fill_color.rgb, u.fill_color.a);

    vec3 n = normalize(v_normal);

    // Structure-local grid (see header comment): gridded on v_local_pos's own
    // three axes, each skipped once the face's LOCAL normal is
    // (near-)parallel to it (see k_axis_parallel). The local normal is
    // derived from v_local_pos's own screen-space derivatives rather than
    // stored per-vertex -- flat shading makes this exact, and it is the
    // local-frame equivalent of `n` above (which is world-space, yaw-rotated,
    // and so cannot tell which LOCAL axis a yawed face is aligned to). Mixed
    // into the UNLIT base so the key light darkens the grid line exactly like
    // the fill it sits on (see the header comment).
    vec3 local_normal_raw = cross(dFdx(v_local_pos), dFdy(v_local_pos));
    vec3 aln = dot(local_normal_raw, local_normal_raw) > k_min_local_normal_len2
                   ? abs(normalize(local_normal_raw))
                   : vec3(0.0);
    float grid_x = aln.x > k_axis_parallel
                       ? 0.0
                       : lineMask(v_local_pos.x, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_y = aln.y > k_axis_parallel
                       ? 0.0
                       : lineMask(v_local_pos.y, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_z = aln.z > k_axis_parallel
                       ? 0.0
                       : lineMask(v_local_pos.z, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_mask = max(grid_x, max(grid_y, grid_z));
    base = mix(base, u.grid_color.rgb, grid_mask * u.grid_color.a);

    // Overview is shadeless (full ambient) so no face reads dark from a steep
    // top-down angle; gameplay keeps the directional key light for 3D form.
    float lambert = max(dot(n, u.light_dir.xyz), 0.0);
    vec3 light = overview ? vec3(1.0)
                          : k_ambient * u.light_ambient.rgb +
                                k_diffuse * lambert * sunShadow(v_world_pos, n, u.light_dir.xyz) *
                                    u.light_key.rgb;
    vec3 lit = base * (light + localLight(v_world_pos, n, u.camera_pos_mm.xyz));

    if (overview) {
        float g = k_overview_gray_min + (k_overview_gray_max - k_overview_gray_min) * t;
        lit = mix(lit, vec3(g), k_overview_gray_strength);
    }

    // Crease-edge outline: deliberately unlit (see header comment), read on
    // top of the lit result. Each edge_mm component contributes its own mask
    // (outlineComponentMask); combining by max() after masking is safe since
    // every component's mask is individually smooth.
    float outline_mask =
        max(max(outlineComponentMask(v_edge_mm.x), outlineComponentMask(v_edge_mm.y)),
            max(outlineComponentMask(v_edge_mm.z), outlineComponentMask(v_edge_mm.w)));
    lit = mix(lit, u.outline_color.rgb, outline_mask * u.outline_color.a);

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
    // the clear color; the grid and outline above are unaffected by overview
    // either way (they help the map-select camera read structures too).
    vec3 color = lit + emissive;
    if (!overview) {
        float dist = length(v_world_pos - u.camera_pos_mm.xyz);
        float fog = clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0);
        color = mix(k_fog_color, lit, fog) + emissive * fog;
    }

    out_color = vec4(color, 1.0);
}
