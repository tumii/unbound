#version 450

// Terrain fragment shader. Shades by height (reproducing the 2D birds-eye
// palette in render/renderer.cpp's drawBirdsEyeView) plus a slope/relief key
// light for 3D form the flat top-down view lacks, then blends toward the
// clear color with distance fog.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame (once per layer
// change) via SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Eight vec4s, a mat4
// and a vec4 keep the std140 layout trivially aligned (no vec3-straddling scalars).
// Terrain paints are pushed at slot 2 (PaintParams); its array sizes are
// k_max_terrain_paints_per_layer (8) and k_max_terrain_paint_edges_per_layer (96)
// from world/terrain_paint.hpp, and the host block is
// render/terrain_paint_uniforms.hpp TerrainPaintFragUniforms.

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;       // xyz: camera world position (mm); w: overview flag (>0.5 on)
    vec4 height_range_mm;     // x: min terrain height, y: max (mm); zw unused
    vec4 fill_color;          // straight rgba, blended over the height palette by its alpha
    vec4 grid_color;          // straight rgba, x/y grid line colour; alpha is line strength
    vec4 height_line_color;   // straight rgba, topographic height-line colour; alpha is strength
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour, times k_diffuse
    vec4 light_ambient;  // rgb: ambient colour, times k_ambient
    mat4 shadow_matrix;  // world mm -> shadow clip (x, y in -1..1, z = height in 0..1)
    vec4 shadow_params;  // x: 1 / size, y: texel (mm), z: height range (mm), w: 1 on, 0 off
    vec4 fade_color;     // straight rgba, the colour the unlit terrain fades toward with height
    vec4 fade_range_mm;  // x: fade start height, y: full-fade height (mm); zw unused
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
// Local point lights, pushed at slot 3 (render/local_light.hpp LocalLightFragUniforms). No
// count: 128 lights of two vec4 fill the 4096-byte section, and the first radius <= 0 ends the list.
layout(set = 3, binding = 3) uniform LocalLights {
    vec4 position_radius[128];  // xyz: position (mm); w: radius (mm), <= 0 ends the list
    vec4 color[128];            // rgb: colour times intensity
} lights;
// Terrain paints of this layer, pushed at slot 2. Paint k replaces the layer's fill and grid colour
// inside its outline (even-odd: chord crossing parity, flipped by every arc's circular segment that
// holds the point, as world/paint_outline.hpp pointInPaintOutline), with a 1-pixel anti-aliased
// edge from the distance to the outline (paintOutlineDistanceMm). Later paints lie over earlier
// ones. A block with count 0 paints nothing (region walls).
layout(set = 3, binding = 2) uniform PaintParams {
    vec4 bounds[8];       // min x, min y, max x, max y (mm)
    vec4 fill[8];         // straight rgba
    vec4 grid[8];         // straight rgba; a = 0 in overview
    vec4 range[8];        // x: first edge index, y: edge count
    vec4 edge_ends[96];   // xy: edge start, zw: edge end (mm)
    vec4 edge_arc[96];    // xyz: arc centre x, y and radius (mm); w: sweep in radians, 0 = straight
    vec4 params;          // x: paint count
} paint;
// The rim band is never narrower than this many screen pixels (fwidth of the distance to the
// centre), so it stays a solid ring at range and at grazing angles; up close it is the block's rim
// width. The band is the full lit payload colour, so it reads as a border even while its glow is
// off.
const float k_rubber_rim_min_px = 2.0;

// The map's sun shadow map (render/shadow_fit.hpp is the written definition of its layout, the
// lookup and the bias): depth is height, compared GREATER_OR_EQUAL, so a lookup returns 1 where
// the fragment is at least as high as what the light sees first.
layout(set = 2, binding = 0) uniform sampler2DShadow shadow_map;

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

// Slope/relief key light: the direction, key colour and ambient colour come from
// FragParams, the frame's scene light (render/scene_light.hpp worldLightAt is the
// written definition). Ambient keeps shadowed slopes legible; diffuse is
// deliberately gentle so the height palette still leads.
// ISSUE 26-11-18-16 Distant ridges read near-black against a bright sky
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

// ISSUE 26-11-14-18 Terrain refinement leftovers: contours pack into shimmering stripes on distant steep mountains.
const float k_contour_spacing_mm = 2000.0;   // contour every 2 m of world z
const float k_contour_line_width_px = 1.0;   // AA line half-width, in screen px

const float k_min_line_width_mm = 1e-3;  // clamps fwidth() to avoid /0 on flat runs

const float k_line_fade_start_px = 16.0;  // source: render/line_fade.hpp. Keep in sync.
const float k_line_fade_end_px = 6.0;     // source: render/line_fade.hpp. Keep in sync.

// Coverage kept by a repeating line whose neighbours lie `spacing_px` screen
// pixels apart: 0 at or below end, 1 at or above start, smoothstep between.
float lineFade(float spacing_px) {
    float t = clamp((spacing_px - k_line_fade_end_px) / (k_line_fade_start_px - k_line_fade_end_px),
                    0.0, 1.0);
    return t * t * (3.0 - 2.0 * t);
}

const float k_paint_edge_px = 1.0;  // terrain paint edge anti-aliasing width, in screen px

// Overview (map-select) mode: shadeless grayscale-by-height so elevation reads
// from directly above where slope light gives no cue. g in [gray_min, gray_max]
// over the map's height span, blended into the lit color by gray_strength.
const float k_overview_gray_min = 0.1;      // darkest overview gray (lowest z)
const float k_overview_gray_max = 1.0;       // brightest overview gray (highest z)
const float k_overview_gray_strength = 0.9;  // 0=palette only, 1=pure grayscale
// ---------------------------------------------------------------------------

// 1.0 exactly on a `coord` multiple of `spacing`, falling off over
// `width_px` screen pixels via fwidth()-based AA so the line neither
// shimmers at a distance nor grows fatter than intended up close, then faded
// by lineFade as the on-screen spacing shrinks so far terrain shows its fill.
float lineMask(float coord, float spacing, float width_px) {
    float half_spacing = spacing * 0.5;
    float dist_to_line = abs(mod(coord + half_spacing, spacing) - half_spacing);
    float width = max(fwidth(coord) * width_px, k_min_line_width_mm);
    float spacing_px = spacing / max(fwidth(coord), k_min_line_width_mm);
    return (1.0 - smoothstep(0.0, width, dist_to_line)) * lineFade(spacing_px);
}

const float k_two_pi = 6.28318530718;

// The point of segment a-b nearest to p (mm).
vec2 segmentNearest(vec2 p, vec2 a, vec2 b) {
    vec2 ab = b - a;
    float len2 = dot(ab, ab);
    float t = len2 > 0.0 ? clamp(dot(p - a, ab) / len2, 0.0, 1.0) : 0.0;
    return a + ab * t;
}

// Coverage of paint k at p in [0, 1]: 1 well inside its outline, 0 well outside, a linear ramp
// `k_paint_edge_px` screen pixels wide across the boundary. `dpx` and `dpy` are p's screen
// derivatives, taken by the caller in uniform flow; no derivative is taken here, so the result is
// defined in divergent flow. The ramp width is the screen-space change of the outline distance,
// |n . dpx| + |n . dpy| with n the unit direction from the nearest boundary point to p.
float paintCoverage(int k, vec2 p, vec2 dpx, vec2 dpy) {
    int first = int(paint.range[k].x);
    int count = int(paint.range[k].y);
    bool inside = false;
    float dist = 1e30;
    vec2 nearest = p;
    for (int e = first; e < first + count; ++e) {
        vec2 a = paint.edge_ends[e].xy;
        vec2 b = paint.edge_ends[e].zw;
        if ((a.y > p.y) != (b.y > p.y) && p.x < (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x) {
            inside = !inside;
        }
        float s = paint.edge_arc[e].w;
        vec2 q;
        if (s == 0.0) {
            q = segmentNearest(p, a, b);
        } else {
            vec2 c = paint.edge_arc[e].xy;
            float r = paint.edge_arc[e].z;
            vec2 cp = p - c;
            float pc = length(cp);
            if (pc <= r) {
                float side = (b.x - a.x) * (p.y - a.y) - (b.y - a.y) * (p.x - a.x);
                if (side == 0.0) side = b.y != a.y ? -(b.y - a.y) : b.x - a.x;
                if (s > 0.0 ? side < 0.0 : side > 0.0) inside = !inside;
            }
            vec2 ca = a - c;
            float turn = mod((atan(cp.y, cp.x) - atan(ca.y, ca.x)) * sign(s), k_two_pi);
            if (turn <= abs(s) && pc > 0.0) {
                q = c + cp * (r / pc);
            } else {
                q = length(p - a) <= length(p - b) ? a : b;
            }
        }
        float d = length(p - q);
        if (d < dist) {
            dist = d;
            nearest = q;
        }
    }
    vec2 n = dist > 0.0 ? (p - nearest) / dist : vec2(0.0);
    float w = max(abs(dot(n, dpx)) + abs(dot(n, dpy)), k_min_line_width_mm) * k_paint_edge_px;
    return clamp(0.5 + 0.5 * (inside ? dist : -dist) / w, 0.0, 1.0);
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
    // Fill and grid are blended premultiplied (rgb * a, a), so a rim pixel at coverage c is exactly
    // the mix by c of the colours shown outside and inside the paint, with no dark fringe against a
    // transparent layer colour.
    vec4 fill_pm = vec4(u.fill_color.rgb * u.fill_color.a, u.fill_color.a);
    vec4 grid_pm = vec4(u.grid_color.rgb * u.grid_color.a, u.grid_color.a);
    vec2 p = v_world_pos.xy;
    vec2 dpx = dFdx(p);
    vec2 dpy = dFdy(p);
    // The box skip only drops paints with coverage 0: the ramp width paintCoverage uses is at most
    // |dpx| + |dpy| <= margin, and every point outside the grown box is farther than margin from
    // the outline, so its coverage is 0 either way.
    float margin = max(length(dpx) + length(dpy), k_min_line_width_mm) * k_paint_edge_px;
    int paint_count = int(paint.params.x);
    for (int k = 0; k < paint_count; ++k) {
        vec4 box = paint.bounds[k];
        if (p.x < box.x - margin || p.y < box.y - margin || p.x > box.z + margin ||
            p.y > box.w + margin) {
            continue;
        }
        float cov = paintCoverage(k, p, dpx, dpy);
        vec4 f = paint.fill[k];
        vec4 g = paint.grid[k];
        fill_pm = mix(fill_pm, vec4(f.rgb * f.a, f.a), cov);
        grid_pm = mix(grid_pm, vec4(g.rgb * g.a, g.a), cov);
    }
    vec3 base = palette * (1.0 - fill_pm.a) + fill_pm.rgb;
    // ISSUE 26-11-19-01 Height fade reads grey from the playing field
    if (u.fade_color.a > 0.0) {
        base = mix(base, u.fade_color.rgb,
                   u.fade_color.a *
                       smoothstep(u.fade_range_mm.x, u.fade_range_mm.y, v_world_pos.z));
    }

    // Overview is shadeless (full ambient) so nothing reads dark from a steep
    // top-down angle; gameplay keeps the directional key light for 3D relief.
    vec3 n = normalize(v_normal);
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

    float grid_x = lineMask(v_world_pos.x, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_y = lineMask(v_world_pos.y, k_grid_spacing_mm, k_grid_line_width_px);
    float grid_mask = max(grid_x, grid_y);
    lit = lit * (1.0 - grid_mask * grid_pm.a) + grid_pm.rgb * grid_mask;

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
