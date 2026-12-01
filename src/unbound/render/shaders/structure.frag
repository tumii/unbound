#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// ISSUE 26-11-25-23 Openings in a wall in shadow do not read as holes
// Structure fragment shader. Height-palette + slope key light + distance fog
// (weighted by the camera's height above the map, render/distance_fog.hpp),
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
// "faintly darker" look flipping polarity face to face). The outline reads on
// top of the lit result instead, deliberately unlit -- it is a vivid
// annotation colour (e.g. neon purple), not part of the surface, and must
// stay legible on a shadowed face too. It is a screen-space edge test on the
// outline surfaces (a structure-only position and smooth-normal target that
// StructureRenderer::renderOutlineSurfaces draws before the scene pass, see
// structure_outline_surface.frag): a pixel takes the outline colour where a
// neighbour a few pixels away is no structure, lies off this pixel's surface
// plane or has a normal turned by more than the crease angle, on the nearer
// side of the two (in an inner corner the farther), and not where the surface
// continues just past that neighbour, a crack (outlineMask below;
// render/structure_outline.hpp outlineEdgeAt is the written definition). So
// every corner and silhouette carries one line and a join of two pieces that
// continue one surface none. An
// overview mode (map-select camera) keeps the map's scene light without sun
// shadow or local lights and goes fog-free (fog weight 0) so the whole map is legible from
// directly overhead -- the outline still shows in overview, the grid does not
// (its alpha arrives zeroed).
//
// A feature draw (FragParams.feature.x = 1: a rock, cliff or crystal mesh of
// render/feature_mesh.hpp) has no grid and no outline. Its unlit colour is the fill times
// (1 + k_feature_tone_depth * tone), tone a zero-mean stone noise of the world position in
// ISSUE 26-11-25-02 Rocks and cliffs dim every local light, not only a crystal's
// [-1, 1] (featureTone): patches, mottling and grain, each octave faded out before its lattice
// shrinks to a few pixels, and on a cliff's steep faces horizontal beds with a dark seam between
// them. Where local lights would raise a rock's or cliff's brightest channel past
// k_feature_shoulder_knee (any local light, beside a crystal or not), that channel is eased towards
// k_feature_shoulder_ceiling with the channel ratios kept, so the stone there takes the light's
// colour and keeps its beds instead of clipping, and stays dimmer than the crystal; a fragment
// the scene light alone already lights that brightly keeps that brightness. A draw with an
// emission peak (a crystal) takes no tone and lights itself: neither the
// scene light nor the local lights (its own sits inside it) shade it. Each facet shows the fill
// times a level that rises with how squarely it faces the camera (k_crystal_body_edge_on to
// k_crystal_body_facing), so every facet is its own step of the fill's colour, and the facets
// facing the camera add the emission peak times a saturated hue (the fill's hue to the power
// k_crystal_emission_saturation), which passes the bloom threshold in its brightest channel
// without turning the facet white.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader): fragment
// uniform buffers live in set = 3. Params are pushed per-frame via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...). Eight vec4s, then a mat4 and a vec4 for the sun shadow, then the feature vec4 and the outline vec4, keep the
// std140 layout trivially aligned (no vec3-straddling scalars) -- the uniform
// layout matches terrain.frag's own block.

layout(location = 0) in vec3 v_world_pos;  // world millimetres
layout(location = 1) in vec3 v_normal;
layout(location = 2) in vec3 v_local_pos;  // structure-local grid coordinate (mm), see header comment
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 camera_pos_mm;    // xyz: camera world position (mm); w: distance fog weight in [0, 1], render/distance_fog.hpp
    vec4 height_range_mm;  // x: min terrain height, y: max (mm); zw unused
    vec4 fill_color;       // straight rgba, blended over the height palette by its alpha
    vec4 grid_color;       // straight rgba, world x/y grid line colour; alpha is line strength
    vec4 outline_color;    // straight rgba, outline colour; alpha is line strength
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour, times k_diffuse
    vec4 light_ambient;  // rgb: ambient colour, times k_ambient
    mat4 shadow_matrix;  // world mm -> shadow clip (x, y in -1..1, z = height in 0..1)
    vec4 shadow_params;  // x: 1 / size, y: texel (mm), z: height range (mm), w: 1 on, 0 off
    vec4 feature;        // x: 1 on a feature draw, else 0; y: emission peak; z: look (0 rock, 1 cliff, 2 crystal); w: 0
    // The outline pass (render/structure_renderer.hpp StructureOutlineParams). x: neighbour
    // distance and line width (px), 0 when there are no outline surfaces this frame; it is 1 per
    // k_outline_reference_height_px = 720 px of target height, rounded, at least 1. y: pixel size
    // (mm) per mm of distance, perspective, else 0. z: pixel size (mm), orthographic, else 0.
    // w: cos(k_outline_crease_deg), k_outline_crease_deg = 15 degrees.
    // source of both constants: render/structure_outline.hpp. Keep in sync.
    vec4 outline_params;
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

// The outline surfaces of this frame, one texel per pixel (render/structure_outline.hpp
// OutlineSample): position holds the nearest structure surface minus the camera position (mm) in
// xyz and 1 in w where a structure covers the pixel, 0 elsewhere; normal holds that surface's
// unit smooth normal, facing the camera, in xyz.
layout(set = 2, binding = 1) uniform sampler2D outline_position;
layout(set = 2, binding = 2) uniform sampler2D outline_normal;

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

// Distance fog toward the clear color, matching terrain.frag; camera_pos_mm.w
// scales it: 1 is this full fog, 0 none (overview and high cameras).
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
// so far faces would wash to a flat gray. Fade the whole line out as its AA width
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

// Outline: a step off the surface plane draws once it exceeds k_outline_step_px neighbour
// distances on screen, and never at or below k_outline_min_step_mm.
const float k_outline_step_px = 1.0;      // source: render/structure_outline.hpp. Keep in sync.
const float k_outline_min_step_mm = 2.0;  // source: render/structure_outline.hpp. Keep in sync.
const float k_outline_concave_reach = 2.0;  // source: render/structure_outline.hpp. Keep in sync.
const float k_outline_min_facing = 0.05;    // source: render/structure_outline.hpp. Keep in sync.
// ---------------------------------------------------------------------------

// Feature draws (see the header comment). The fill varies by at most k_feature_tone_depth.
const float k_feature_tone_depth = 0.2;
const float k_feature_patch_scale_mm = 2800.0;  // lattice of the widest tone octave
const float k_feature_tone_scale_mm = 700.0;    // of the middle one
const float k_feature_grain_scale_mm = 175.0;   // of the finest one
const float k_feature_tone_gain = 1.7;          // value noise gathers near 0: widened, then clamped
// An octave is full while its lattice spans k_feature_octave_full_px pixels and gone at
// k_feature_octave_gone_px, so distant stone does not shimmer.
const float k_feature_octave_full_px = 4.0;
const float k_feature_octave_gone_px = 2.0;
// A cliff's beds: their mean thickness, how far a slow noise bends them up and down over
// k_cliff_bed_warp_scale_mm, how much a second slow noise along z varies their thickness (in
// beds, over k_cliff_bed_vary_scale_mm), the part of a bed over which its tone turns into the
// next one's, and the dark seam there (half width in beds, strength in tone units).
const float k_cliff_bed_mm = 650.0;
const float k_cliff_bed_warp_mm = 300.0;
const float k_cliff_bed_warp_scale_mm = 5000.0;
const float k_cliff_bed_vary = 0.6;
const float k_cliff_bed_vary_scale_mm = 2300.0;
const float k_cliff_bed_turn = 0.2;
const float k_cliff_seam_half_width = 0.07;
const float k_cliff_seam_depth = 0.6;
const float k_cliff_bed_weight = 0.7;    // of the beds in a cliff's tone
const float k_cliff_stone_weight = 0.6;  // of the stone noise beside them
// Beds show on faces steeper than this |normal z| and are gone on faces flatter than the second.
const float k_cliff_bed_steep = 0.5;
const float k_cliff_bed_flat = 0.9;
// Local lights raise a rock's or cliff's brightest channel freely up to the knee and ease it
// towards the ceiling above it.
const float k_feature_shoulder_knee = 0.6;
const float k_feature_shoulder_ceiling = 0.82;
// A crystal facet shows the fill times a level between these two, linear in the cosine between
// its normal and the direction to the camera.
const float k_crystal_body_edge_on = 0.85;
const float k_crystal_body_facing = 1.25;
// The emission peak is weighted by that cosine to this power, so only facets turned towards the
// camera glow, and coloured by the fill's hue with each channel raised to the saturation power.
const float k_crystal_emission_power = 3.0;
const float k_crystal_emission_saturation = 2.5;

// A hash of a lattice point in [0, 1).
float hash13(vec3 p) {
    p = fract(p * 0.1031);
    p += dot(p, p.zyx + 31.32);
    return fract((p.x + p.y) * p.z);
}

// 3D value noise in [-1, 1]: lattice hashes blended with smoothstep weights.
float valueNoise3(vec3 p) {
    vec3 i = floor(p);
    vec3 f = p - i;
    vec3 w = f * f * (3.0 - 2.0 * f);
    float x00 = mix(hash13(i), hash13(i + vec3(1.0, 0.0, 0.0)), w.x);
    float x10 = mix(hash13(i + vec3(0.0, 1.0, 0.0)), hash13(i + vec3(1.0, 1.0, 0.0)), w.x);
    float x01 = mix(hash13(i + vec3(0.0, 0.0, 1.0)), hash13(i + vec3(1.0, 0.0, 1.0)), w.x);
    float x11 = mix(hash13(i + vec3(0.0, 1.0, 1.0)), hash13(i + vec3(1.0, 1.0, 1.0)), w.x);
    return mix(mix(x00, x10, w.y), mix(x01, x11, w.y), w.z) * 2.0 - 1.0;
}

// 1 while a pattern of `period` (in the units `per_px` advances per screen pixel) is wide enough
// to draw, 0 once it nears the pixel size.
float octaveFade(float period, float per_px) {
    return smoothstep(k_feature_octave_gone_px, k_feature_octave_full_px,
                      period / max(per_px, 1.0e-6));
}

// The tone of a feature's surface at world position p (mm) with unit normal n, in [-1, 1] and
// zero in the mean: stone noise for a rock (look 0), stone noise and beds for a cliff (look 1),
// 0 for a crystal (look 2).
float featureTone(vec3 p, vec3 n, float look) {
    if (look > 1.5) return 0.0;
    float mm_per_px = length(fwidth(p));
    float stone =
        0.45 * valueNoise3(p / k_feature_patch_scale_mm) *
            octaveFade(k_feature_patch_scale_mm, mm_per_px) +
        0.35 * valueNoise3(p / k_feature_tone_scale_mm + 17.0) *
            octaveFade(k_feature_tone_scale_mm, mm_per_px) +
        0.20 * valueNoise3(p / k_feature_grain_scale_mm + 41.0) *
            octaveFade(k_feature_grain_scale_mm, mm_per_px);
    stone = clamp(stone * k_feature_tone_gain, -1.0, 1.0);
    if (look < 0.5) return stone;

    float warp = k_cliff_bed_warp_mm * valueNoise3(vec3(p.xy / k_cliff_bed_warp_scale_mm, 0.5));
    float h = (p.z + warp) / k_cliff_bed_mm +
              k_cliff_bed_vary * valueNoise3(vec3(7.5, 3.5, p.z / k_cliff_bed_vary_scale_mm));
    float bed_index = floor(h);
    float in_bed = h - bed_index;
    float turn = smoothstep(1.0 - k_cliff_bed_turn, 1.0, in_bed);
    float bed = mix(hash13(vec3(bed_index, 11.0, 5.0)), hash13(vec3(bed_index + 1.0, 11.0, 5.0)),
                    turn) * 2.0 - 1.0;
    float seam = 1.0 - smoothstep(0.0, k_cliff_seam_half_width,
                                  abs(in_bed - (1.0 - 0.5 * k_cliff_bed_turn)));
    float steep = 1.0 - smoothstep(k_cliff_bed_steep, k_cliff_bed_flat, abs(n.z));
    float beds = (bed - k_cliff_seam_depth * seam) * steep * octaveFade(1.0, fwidth(h));
    return clamp(k_cliff_stone_weight * stone + k_cliff_bed_weight * beds, -1.0, 1.0);
}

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

// Whether two covered outline samples (offset from the camera in mm, unit normal) continue one
// surface: their normals are within the crease angle and neither lies further than `tolerance_mm`
// off the other's plane. render/structure_outline.hpp outlineSurfacesJoin is the written
// definition.
bool outlineSurfacesJoin(vec3 p_offset, vec3 p_normal, vec3 q_offset, vec3 q_normal,
                         float tolerance_mm) {
    if (dot(p_normal, q_normal) < u.outline_params.w) return false;
    float step_mm = max(abs(dot(p_normal, q_offset - p_offset)),
                        abs(dot(q_normal, p_offset - q_offset)));
    return step_mm <= tolerance_mm;
}

// Whether two covered outline samples that do not join meet in a concave (inner) corner: each
// lies on the camera's side of the other's plane, and their distances from the camera differ by
// no more than two samples `radius_px` pixels from the shared edge can.
// render/structure_outline.hpp outlineSurfacesMeetConcave is the written definition.
float outlineGrazing(vec3 offset, vec3 normal, float dist) {
    float facing = clamp(-dot(normal, offset) / max(dist, 1.0), k_outline_min_facing, 1.0);
    return sqrt(1.0 - facing * facing) / facing;
}
bool outlineSurfacesMeetConcave(vec3 p_offset, vec3 p_normal, vec3 q_offset, vec3 q_normal,
                                float footprint_mm, float radius_px) {
    if (dot(q_normal, p_offset - q_offset) <= 0.0) return false;
    if (dot(p_normal, q_offset - p_offset) <= 0.0) return false;
    float p_dist = length(p_offset);
    float q_dist = length(q_offset);
    float reach = k_outline_concave_reach * radius_px * footprint_mm *
                  (outlineGrazing(p_offset, p_normal, p_dist) +
                   outlineGrazing(q_offset, q_normal, q_dist));
    return abs(p_dist - q_dist) <= reach;
}

// The outline mask of this fragment, 0 or 1. render/structure_outline.hpp outlineEdgeAt is the
// written definition: with p this pixel's outline sample, q each of its four neighbours `radius`
// pixels away along x and y and b the sample `2 * radius` pixels away in the same direction, the
// outline draws where p is covered and some q gives a line. q gives none when b is covered and
// joins p (outlineSurfacesJoin): p's surface continues past q, a crack and not an edge. Otherwise
// q gives a line when it is not covered, or when it does not join p and p is on the drawing side:
// the farther or equally far of the two in a concave corner (outlineSurfacesMeetConcave), else
// the nearer or equally near. A neighbour outside the target counts as p itself, a beyond sample
// outside it as not covered. The tolerance is
// max(k_outline_min_step_mm, k_outline_step_px * radius * pixel size at p). Also 0 without
// outline surfaces this frame (outline_params.x 0), outside the target, and where this fragment
// is not the surface the sample holds (further from it than the tolerance).
float outlineMask() {
    float radius_px = u.outline_params.x;
    if (radius_px < 0.5) return 0.0;
    ivec2 size = textureSize(outline_position, 0);
    ivec2 at = ivec2(gl_FragCoord.xy);
    if (any(greaterThanEqual(at, size))) return 0.0;
    vec4 p = texelFetch(outline_position, at, 0);
    if (p.w < 0.5) return 0.0;
    vec3 p_normal = texelFetch(outline_normal, at, 0).xyz;
    float footprint_mm = u.outline_params.z > 0.0
                             ? u.outline_params.z
                             : max(length(p.xyz), 1.0) * u.outline_params.y;
    float tolerance_mm =
        max(k_outline_min_step_mm, k_outline_step_px * radius_px * footprint_mm);
    if (distance(v_world_pos - u.camera_pos_mm.xyz, p.xyz) > tolerance_mm) return 0.0;
    float p_distance2 = dot(p.xyz, p.xyz);
    int radius = int(radius_px + 0.5);
    const ivec2 k_neighbours[4] = ivec2[4](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));
    for (int i = 0; i < 4; ++i) {
        ivec2 q_at = at + k_neighbours[i] * radius;
        if (any(lessThan(q_at, ivec2(0))) || any(greaterThanEqual(q_at, size))) continue;
        vec4 q = texelFetch(outline_position, q_at, 0);
        vec3 q_normal = texelFetch(outline_normal, q_at, 0).xyz;
        bool line;
        if (q.w < 0.5) {
            line = true;
        } else if (outlineSurfacesJoin(p.xyz, p_normal, q.xyz, q_normal, tolerance_mm)) {
            line = false;
        } else {
            float q_distance2 = dot(q.xyz, q.xyz);
            line = outlineSurfacesMeetConcave(p.xyz, p_normal, q.xyz, q_normal, footprint_mm,
                                              radius_px)
                       ? p_distance2 >= q_distance2
                       : p_distance2 <= q_distance2;
        }
        if (!line) continue;
        ivec2 b_at = q_at + k_neighbours[i] * radius;
        if (all(greaterThanEqual(b_at, ivec2(0))) && all(lessThan(b_at, size))) {
            vec4 b = texelFetch(outline_position, b_at, 0);
            vec3 b_normal = texelFetch(outline_normal, b_at, 0).xyz;
            if (b.w >= 0.5 &&
                outlineSurfacesJoin(p.xyz, p_normal, b.xyz, b_normal, tolerance_mm)) {
                continue;
            }
        }
        return 1.0;
    }
    return 0.0;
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
    float range = max(1.0, u.height_range_mm.y - u.height_range_mm.x);
    float t = clamp((v_world_pos.z - u.height_range_mm.x) / range, 0.0, 1.0);
    float shade = k_shade_base + k_shade_span * t;
    vec3 palette = vec3(shade, shade, shade * k_blue_attenuation);
    vec3 base = mix(palette, u.fill_color.rgb, u.fill_color.a);

    vec3 n = normalize(v_normal);
    bool is_feature = u.feature.x > 0.5;
    if (is_feature) base *= 1.0 + k_feature_tone_depth * featureTone(v_world_pos, n, u.feature.z);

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
    float grid_mask = is_feature ? 0.0 : max(grid_x, max(grid_y, grid_z));
    base = mix(base, u.grid_color.rgb, grid_mask * u.grid_color.a);

    // The map's scene light in every mode; overview only binds no sun shadow
    // and packs no local lights.
    float lambert = max(dot(n, u.light_dir.xyz), 0.0);
    vec3 light = k_ambient * u.light_ambient.rgb +
                 k_diffuse * lambert * sunShadow(v_world_pos, n, u.light_dir.xyz) * u.light_key.rgb;
    vec3 lit = base * (light + localLight(v_world_pos, n, u.camera_pos_mm.xyz));
    bool self_lit = is_feature && u.feature.y > 0.0;
    float facing = abs(dot(n, normalize(u.camera_pos_mm.xyz - v_world_pos)));
    if (self_lit) {
        lit = base * mix(k_crystal_body_edge_on, k_crystal_body_facing, facing);
    } else if (is_feature) {
        vec3 key_lit = base * light;
        float key_peak = max(key_lit.r, max(key_lit.g, key_lit.b));
        float knee = max(k_feature_shoulder_knee, key_peak);
        float peak = max(lit.r, max(lit.g, lit.b));
        if (peak > knee) {
            float room = max(max(k_feature_shoulder_ceiling, key_peak) - knee, 1.0e-3);
            lit *= (knee + room * (1.0 - exp(-(peak - knee) / room))) / peak;
        }
    }

    // Outline: deliberately unlit (see header comment), read on top of the lit result; never
    // on a feature.
    float outline_mask = is_feature ? 0.0 : outlineMask();
    lit = mix(lit, u.outline_color.rgb, outline_mask * u.outline_color.a);

    vec3 emissive = vec3(0.0);
    if (self_lit) {
        // The fill's hue (the colour over its largest channel, as render/local_lights.hpp
        // lightHue), saturated, times the emission peak: the brightest channel of a facet that
        // faces the camera reaches the peak and passes the bloom threshold.
        vec3 hue = u.fill_color.rgb /
                   max(max(u.fill_color.r, max(u.fill_color.g, u.fill_color.b)), 1.0e-4);
        emissive += pow(hue, vec3(k_crystal_emission_saturation)) *
                    (u.feature.y * pow(facing, k_crystal_emission_power));
    }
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

    // The fog survival is scaled by the weight in camera_pos_mm.w: 1 is the
    // full gameplay fog, 0 keeps the whole map unfaded (overview, high cameras);
    // the grid and outline above do not depend on it.
    float dist = length(v_world_pos - u.camera_pos_mm.xyz);
    float fog = mix(1.0, clamp(exp(-k_fog_density_per_mm * dist), 0.0, 1.0), u.camera_pos_mm.w);
    vec3 color = mix(k_fog_color, lit, fog) + emissive * fog;

    out_color = vec4(color, 1.0);
}
