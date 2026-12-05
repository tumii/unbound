#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Entity fragment shader: an RGBA colour per tone, lit from the frame's scene light direction
// (render/scene_light.hpp, the direction terrain and structures take) so entities sit in the same
// light as the ground under them. Alpha passes through from
// the draw's colour -- the translucent pipeline blends it, the opaque
// pipeline ignores it. Deliberately no distance fog: entities are gameplay
// signals and must stay readable at range (the terrain behind them still
// fogs, which reads as depth all the same).
//
// A per-draw emissive term. glow.x is the emissive peak before alpha; the emissive colour is the
// draw's hue normalised to its brightest channel, so a dark effect colour glows as strongly as a
// bright one. With glow.x == 0 the output is exactly the lit colour. glow.yzw, when
// non-zero, is the camera-to-object direction scaled by a rim exponent: the emissive term is then
// weighted by pow(1 - |dot(n, view_dir)|, exponent), so a shell glows at its silhouette rather than
// over the face that covers the body.
//
// The colour is a four-entry palette indexed by the vertex tone's palette index (bits 0-1), and the emissive
// term is weighted per tone by tone_glow. A one-colour draw carries four equal entries and
// tone_glow (1, 1, 1, 1), so its output is exactly the one-colour shader's.
//
// The lighting is per draw. light = (ambient_ground, ambient_sky, diffuse, shininess); the ambient
// blends from ground to sky with n.z, and tone_specular adds a highlight around the half vector of
// the light and view (the unit centre-to-camera direction of the draw, zero when unknown: no
// highlight). A draw whose exposure.z is 1 takes the scene light's colours: its key colour
// multiplies the Lambert term and the highlight, its ambient colour the ambient term; a draw whose
// exposure.z is 0 takes only the scene light's direction. The lit colour before the highlight is
// multiplied by exposure.x; with exposure.y > 0 it is then scaled by one factor on all three
// channels, (1 + p / white^2) / (1 + p) with p its peak channel, an extended Reinhard soft cap
// that maps p == white to 1 and keeps the hue. The highlight is added after the cap. The lit
// colour is capped at 1 before the emissive term, so only emissive faces bloom.
// render/entity_lighting.hpp entityLitColor is the written definition of this formula. With the
// flat set (0.65, 0.65, 0.35, 1) and no highlight the output equals the unlit-plus-key-light
// shader's for every colour within [0, 1], under the neutral scene light or with exposure.z 0.
//
// Skin patterns. A vertex with tone bit 2 set is mail, its rows running along the axis in bits 3-5
// (render/entity_vertex.hpp mailTone). view.w selects the draw's pattern (render/mail_pattern.hpp
// SkinPattern). With plate mail (1), a mail fragment takes the primary colour times
// k_mail_primary_shade times the pattern's shade, its normal leaned by k_mail_tilt * tilt along the
// world mail axis, the primary highlight times the end-cap fade and no emissive term; shade and
// tilt first fade to plain (1 and 0) by the end-cap fade where the normal turns to the mail axis,
// so an end cap draws plain and matte: no highlight wider than a plate.
// render/mail_pattern.hpp mailPatternAt is the written definition of the pattern, on the skin
// plane of plate-wide cells; the footprint is the larger of the ring's and the row's, in plates
// and rows per pixel, so a far suit draws flat.
// With the hex lattice (2) a mail fragment takes the undersuit colour times the shade, mixed to the
// secondary colour on the seam, its normal leaned by tilt along the mail axis and by tilt_around
// around the part, the primary highlight times 1 - seam and an emissive term on the seam in the
// secondary hue. With the rough skin (3) it takes the undersuit colour times the shade, the same
// lean, the primary highlight times k_skin_specular_gain times the end-cap fade (on every rough
// skin fragment, 1 away from an end, falling where the normal turns to the mail axis) and no
// emissive term.
// render/mail_pattern.hpp hexLatticeAt and roughSkinAt are their written definitions. Every
// pattern's arc is the skin ring's angle times a whole number of cells, so it closes around a part
// with no wrap line, and its footprint comes from the ring's derivative, which has no jump either.
// v_around points toward increasing arc on every axis and through a mirroring draw.
// With view.w 0 a mail fragment draws as its palette tone.
// Milk shell (4) and glass orb (5) are not mail patterns: they shade every fragment of the draw,
// whatever its tone bits, as render/entity_shader_uniforms.hpp states.
//
// Tube stripe (7) is not a mail pattern either: the draw is a striped tube skin, and a fragment
// whose palette index is 3 (the stripe) shades as the blend, by the weight w =
// tubeStripeEdgeWeight(tubeStripeFaceOnPx(...)) * tubeStripeFacingWeight(tubeStripeFacing(...)),
// of a tone-0 (body) fragment and a tone-3 (stripe) fragment at the same point: colour
// mix(palette[0], palette[3], w), highlight strength mix(tone_specular[0], tone_specular[3], w),
// emissive term mix(body's, stripe's, w), each in its own palette hue. So at w 0 it shades exactly
// as the tube's body. w comes from the interpolated tube normal, the model position, v_camera and
// the model position's screen derivatives. A stripe draws only where the tube faces
// the camera by more than k_tube_stripe_facing_start, so none reaches the outline, and it fades
// where it would be under k_tube_stripe_fade_end_px wide face-on. view.xyz plays no part in it.
// render/tube_skin.hpp tubeStripeFaceOnPx, tubeStripeEdgeWeight, tubeStripeFacing and
// tubeStripeFacingWeight are the written definition.
//
// A vertex with tone bit 6 set glows faintly in its own colour: k_tone_self_glow_weight of the
// draw's emissive peak, whatever tone_glow says for its tone.
//
// A vertex with tone bit 7 set is an ember: its colour and its emissive term are multiplied by
// k_tone_ember_weight.
//
// A per-draw half-space clip. With clip.w > 0.5 a fragment whose model-space position has
// dot(v_model_position, clip.xyz) < 0 is discarded; the plane itself is kept. With clip.w 0 (every
// draw but EntityRenderer::addTranslucentHalfCapsule) nothing is discarded.
// render/entity_shader_uniforms.hpp halfSpaceKeeps is the written definition of this branch.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader):
// fragment storage buffers live in set = 2. The draw's data is the fragment
// part of record v_instance of the storage buffer `inst` (the vertex stage
// picks the record; render/entity_instances.hpp EntityInstance) -- a vec4[4]
// and seven vec4s at byte 144 of the 320-byte record
// (render/entity_shader_uniforms.hpp EntityFragUniforms), copied into `u` at
// the start of main().

layout(location = 0) in vec3 v_normal;  // world space, not yet unit length
layout(location = 1) flat in uint v_tone;
layout(location = 2) in vec3 v_model_position;  // model-space millimetres
layout(location = 3) flat in vec3 v_mail_axis;  // world space, unit; zero off mail vertices
layout(location = 4) in vec2 v_skin_ring;  // (cos, sin) of the angle around the part
layout(location = 5) flat in float v_skin_girth_mm;
layout(location = 6) in vec3 v_around;  // world space, toward increasing arc; zero off mail vertices
layout(location = 7) in float v_skin_t_mm;
layout(location = 8) flat in uint v_instance;  // the draw's record
layout(location = 9) flat in vec3 v_camera;  // the camera, in v_model_position's frame
layout(location = 0) out vec4 out_color;

struct EntityFragBlock {
    vec4 palette[4];     // rgba per tone, straight (unpremultiplied) alpha
    vec4 glow;           // x: emissive peak before alpha; yzw: view dir * rim exponent, or 0
    vec4 tone_glow;      // emissive weight per tone
    vec4 light;          // ambient_ground, ambient_sky, diffuse, shininess
    vec4 tone_specular;  // highlight strength per tone
    vec4 view;           // xyz: unit draw-centre-to-camera direction, or 0; w: SkinPattern
    vec4 clip;           // xyz: model-space half-space normal; w > 0.5: discard where dot < 0
    vec4 exposure;       // x: gain on the lit colour; y: white (0 or less: no soft cap);
                         // z: 1 when the draw takes the scene light's colours; w: 0
};

struct EntityInstance {
    mat4 mvp;
    mat4 normal_matrix;
    vec4 radius_range;
    EntityFragBlock frag;
};

layout(std430, set = 2, binding = 0) readonly buffer EntityInstances {
    EntityInstance inst[];
};

// The frame's scene light, pushed at fragment slot 0 (render/scene_light.hpp
// SceneLightFragUniforms). The direction lights every draw; key and ambient only draws whose
// exposure.z is 1.
layout(set = 3, binding = 0) uniform SceneLight {
    vec4 light_dir;      // xyz: unit direction from a surface to the key light, world axes
    vec4 light_key;      // rgb: key light colour
    vec4 light_ambient;  // rgb: ambient colour
} scene;

EntityFragBlock u;

// The self-glow share; source: render/entity_vertex.hpp. Keep the two in sync.
const float k_tone_self_glow_weight = 0.1;
// The ember share; source: render/entity_vertex.hpp. Keep the two in sync.
const float k_tone_ember_weight = 0.2;

// The skin pattern values and the pattern constants; source: render/mail_pattern.hpp. Keep the two in sync.
const int k_skin_none = 0;
const int k_skin_plate_mail = 1;
const int k_skin_hex_lattice = 2;
const int k_skin_rough_skin = 3;
const int k_skin_milk_shell = 4;
const int k_skin_glass_orb = 5;
const int k_skin_view_ramp = 6;
const int k_skin_tube_stripe = 7;
// source: render/tube_skin.hpp. Keep the two in sync.
const float k_tube_stripe_face_chord = 0.5176381;
// source: render/tube_skin.hpp. Keep the two in sync.
const float k_tube_stripe_fade_start_px = 0.75;
// source: render/tube_skin.hpp. Keep the two in sync.
const float k_tube_stripe_fade_end_px = 1.5;
// source: render/tube_skin.hpp. Keep the two in sync.
const float k_tube_stripe_facing_start = 0.7660444;
// source: render/tube_skin.hpp. Keep the two in sync.
const float k_tube_stripe_facing_end = 0.9063078;
// The k_milk_* and k_orb_* looks exist only in this shader; they have no CPU source.
const float k_orb_base = 0.03;
const float k_orb_shade = 0.1;
const float k_orb_glow = 0.6;
const float k_orb_glow_white = 0.38;
const float k_orb_glow_power = 2.5;
const float k_orb_edge = 0.14;
const float k_orb_gloss = 0.95;
const float k_orb_gloss_power = 160.0;
const float k_milk_pale_share = 0.06;
const float k_milk_body = 0.55;
const float k_milk_body_glow = 0.55;
const float k_milk_side_shade = 0.6;
const float k_milk_edge_floor = 0.12;
const float k_milk_body_max = 1.0;
const float k_milk_edge_start = 0.45;
const float k_milk_silhouette_alpha = 0.35;
const float k_milk_gloss = 0.2;
const float k_milk_gloss_power = 10.0;
const float k_mail_scale_width_mm = 50.0;
const float k_mail_row_pitch_mm = 48.0;
const float k_mail_round_depth = 0.5;
const float k_mail_seam_mm = 3.0;
const float k_mail_seam_shade = 0.35;
const float k_mail_side_seam_shade = 0.7;
const float k_mail_tilt = 0.35;
const float k_mail_primary_shade = 0.85;
const float k_mail_fade_start = 0.125;
const float k_mail_fade_end = 0.25;
const float k_hex_cell_mm = 48.0;
const float k_hex_half_line_mm = 1.5;
const float k_hex_bevel_mm = 6.0;
const float k_hex_bevel_shade = 0.8;
const float k_hex_tilt = 0.3;
const float k_hex_seam_glow_share = 0.6;
const float k_hex_far_seam_share = 0.05;
const float k_hex_thin_seam_keep = k_hex_far_seam_share / (2.0 * k_hex_half_line_mm / (k_hex_cell_mm / 2.0));
const float k_hex_fade_start = 0.03125;
const float k_hex_fade_end = 0.25;
const float k_skin_cell_mm = 10.0;
const float k_skin_bump_min = 0.4;
const float k_skin_tilt = 0.45;
const float k_skin_crevice_mm = 1.5;
const float k_skin_crevice_shade = 0.35;
const float k_skin_specular_gain = 1.6;
const float k_skin_fade_start = 0.25;
const float k_skin_fade_end = 0.5;
const float k_skin_cap_fade_start = 0.5;
const float k_skin_cap_fade_end = 0.85;
const float k_sqrt3 = 1.7320508;
const float k_tau = 6.2831853;

// The column coordinate in [-1/2, 1/2) at arc cell arc_cells of row `row` (odd rows offset by
// half a scale).
float mailColumn(float arc_cells, float row) {
    float offset = mod(abs(row), 2.0) == 1.0 ? 0.5 : 0.0;
    return fract(arc_cells + offset) - 0.5;
}

// The fade weight of a footprint between two footprints.
float fadeWeight(float footprint, float fade_start, float fade_end) {
    return clamp((fade_end - footprint) / (fade_end - fade_start), 0.0, 1.0);
}

// render/mail_pattern.hpp skinRingCells.
float skinRingCells(float girth_mm, float cell) {
    return max(1.0, round(girth_mm / cell));
}

// The skin plane at this fragment for cells of across-flats `cell`: xy = (arc, t) (mm), zw = the
// footprint along each, in cells per pixel. Rows scale with the ring so cells stay regular. The
// ring's derivative has no jump at the angle's wrap.
vec4 skinPlane(float cell) {
    float cells = skinRingCells(v_skin_girth_mm, cell);
    float arc = cells * cell * atan(v_skin_ring.y, v_skin_ring.x) / k_tau;
    float t = v_skin_t_mm * cells * cell / max(v_skin_girth_mm, 1.0);
    float ring_square = dot(v_skin_ring, v_skin_ring);
    vec2 ring_dx = dFdx(v_skin_ring);
    vec2 ring_dy = dFdy(v_skin_ring);
    float turn = abs(v_skin_ring.x * ring_dx.y - v_skin_ring.y * ring_dx.x) +
                 abs(v_skin_ring.x * ring_dy.y - v_skin_ring.y * ring_dy.x);
    float arc_width = ring_square > 0.0 ? cells / k_tau * turn / ring_square : 0.0;
    return vec4(arc, t, arc_width, fwidth(t) / cell);
}

// The offset from the nearest centre of the hex lattice of across-flats `cell` at q.
vec2 hexOffset(vec2 q, float cell) {
    vec2 r = vec2(cell, cell * k_sqrt3);
    vec2 h = r / 2.0;
    vec2 g1 = mod(q, r) - h;
    vec2 g2 = mod(q - h, r) - h;
    return dot(g2, g2) < dot(g1, g1) ? g2 : g1;
}

// The distance to the border of the cell of across-flats `cell` at offset g from its centre.
float hexBorder(vec2 g, float cell) {
    vec2 a = abs(g);
    return cell / 2.0 - max(a.x, a.x / 2.0 + a.y * k_sqrt3 / 2.0);
}

// render/mail_pattern.hpp skinCellHash, on wrapping uint.
uint skinCellHash(int col, int row) {
    uint h = uint(col) * 0x8da6b343u + uint(row) * 0xd8163841u;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return h;
}

// render/mail_pattern.hpp skinHashUnit.
float skinHashUnit(uint hash) {
    return float(hash >> 8) / 16777215.0;
}

// render/mail_pattern.hpp hexLatticeAt: x = shade, y = tilt, z = tilt_around, w = seam.
vec4 hexLattice() {
    vec4 plane = skinPlane(k_hex_cell_mm);
    float w = fadeWeight(max(plane.z, plane.w), k_hex_fade_start, k_hex_fade_end);
    vec2 g = hexOffset(plane.xy, k_hex_cell_mm);
    float d = hexBorder(g, k_hex_cell_mm);
    vec2 a = abs(g);
    vec2 line_normal = a.x >= a.x / 2.0 + a.y * k_sqrt3 / 2.0 ? vec2(1.0, 0.0) : vec2(0.5, k_sqrt3 / 2.0);
    float half_width = max(k_hex_half_line_mm, length(line_normal * plane.zw) * k_hex_cell_mm);
    float coverage = k_hex_half_line_mm / half_width;
    float strength = coverage * mix(k_hex_thin_seam_keep, 1.0, coverage);
    float seam = strength * (1.0 - smoothstep(0.0, half_width, d));
    float bevel = smoothstep(0.0, k_hex_bevel_mm, d);
    float shade = mix(k_hex_bevel_shade, 1.0, bevel);
    float g_length = length(g);
    vec2 u = g_length > 0.0 ? g / g_length : vec2(0.0);
    vec2 lean = k_hex_tilt * (1.0 - bevel) * u;
    return vec4(mix(1.0, shade, w), w * lean.y, w * lean.x, mix(k_hex_far_seam_share, seam, w));
}

// render/mail_pattern.hpp roughSkinAt: x = shade, y = tilt, z = tilt_around, w = seam (0).
vec4 roughSkin() {
    vec4 plane = skinPlane(k_skin_cell_mm);
    vec2 q = plane.xy;
    float w = fadeWeight(max(plane.z, plane.w), k_skin_fade_start, k_skin_fade_end);
    vec2 g = hexOffset(q, k_skin_cell_mm);
    float d = hexBorder(g, k_skin_cell_mm);
    vec2 c = q - g;
    int col_period = 2 * int(skinRingCells(v_skin_girth_mm, k_skin_cell_mm));
    int col = int(round(2.0 * c.x / k_skin_cell_mm)) % col_period;
    col = col < 0 ? col + col_period : col;
    int row = int(round(c.y / (k_skin_cell_mm * k_sqrt3 / 2.0)));
    float b = k_skin_bump_min + (1.0 - k_skin_bump_min) * skinHashUnit(skinCellHash(col, row));
    float g_length = length(g);
    vec2 u = g_length > 0.0 ? g / g_length : vec2(0.0);
    vec2 lean = k_skin_tilt * b * min(1.0, g_length / (k_skin_cell_mm / 2.0)) * u;
    float shade = 1.0 - k_skin_crevice_shade * (1.0 - smoothstep(0.0, k_skin_crevice_mm, d));
    return vec4(mix(1.0, shade, w), w * lean.y, w * lean.x, 0.0);
}

// render/mail_pattern.hpp mailPatternAt: x = shade, y = tilt. Called in uniform control flow,
// so the derivatives of the footprint are defined for every fragment.
vec2 mailPattern() {
    vec4 plane = skinPlane(k_mail_scale_width_mm);
    float row_pos = plane.y / k_mail_row_pitch_mm;
    float arc_cells = plane.x / k_mail_scale_width_mm;
    float footprint = max(plane.z, plane.w * k_mail_scale_width_mm / k_mail_row_pitch_mm);
    float row = floor(row_pos);
    float v = row_pos - row;
    float c = mailColumn(arc_cells, row);
    float edge = 1.0 - k_mail_round_depth * (1.0 - sqrt(max(0.0, 1.0 - 4.0 * c * c)));
    float s = fract(v - edge);
    if (v > edge) {
        c = mailColumn(arc_cells, row + 1.0);
    }
    float lip = mix(k_mail_seam_shade, 1.0, smoothstep(0.0, k_mail_seam_mm, s * k_mail_row_pitch_mm));
    float side = mix(k_mail_side_seam_shade, 1.0,
                     smoothstep(0.0, k_mail_seam_mm, (0.5 - abs(c)) * k_mail_scale_width_mm));
    float w = fadeWeight(footprint, k_mail_fade_start, k_mail_fade_end);
    return vec2(mix(1.0, lip * side, w), w * (2.0 * s - 1.0));
}

// render/tube_skin.hpp tubeStripeEdgeWeight.
float tubeStripeEdgeWeight(float stripe_px) {
    float share = clamp((stripe_px - k_tube_stripe_fade_start_px) /
                            (k_tube_stripe_fade_end_px - k_tube_stripe_fade_start_px),
                        0.0, 1.0);
    return share * share * (3.0 - 2.0 * share);
}

// render/tube_skin.hpp tubeStripeFacing.
float tubeStripeFacing(vec3 normal, vec3 position, vec3 camera) {
    vec3 to_camera = camera - position;
    float lengths = length(normal) * length(to_camera);
    return lengths > 0.0 ? clamp(abs(dot(normal, to_camera)) / lengths, 0.0, 1.0) : 1.0;
}

// render/tube_skin.hpp tubeStripeFaceOnPx.
float tubeStripeFaceOnPx(vec3 normal, vec3 position, vec3 camera, vec3 dx, vec3 dy) {
    vec3 to_camera = camera - position;
    float to_length = length(to_camera);
    vec3 v = to_length > 0.0 ? to_camera / to_length : vec3(0.0);
    float mm_per_px = sqrt(length(dx - v * dot(dx, v)) * length(dy - v * dot(dy, v)));
    float scale = length(normal) * mm_per_px;
    return scale > 0.0 ? k_tube_stripe_face_chord / scale : uintBitsToFloat(0x7F800000u);
}

// render/tube_skin.hpp tubeStripeFacingWeight.
float tubeStripeFacingWeight(float facing) {
    float share = clamp((facing - k_tube_stripe_facing_start) /
                            (k_tube_stripe_facing_end - k_tube_stripe_facing_start),
                        0.0, 1.0);
    return share * share * (3.0 - 2.0 * share);
}

// `c` divided by its peak channel, zero when that is not positive.
vec3 paletteHue(vec3 c) {
    float peak = max(max(c.r, c.g), c.b);
    return peak > 0.0 ? c / peak : vec3(0.0);
}

// The unit half vector of unit `a` and `b`, zero when they cancel.
vec3 halfVector(vec3 a, vec3 b) {
    vec3 sum = a + b;
    float sum_length = length(sum);
    return sum_length > 0.0 ? sum / sum_length : vec3(0.0);
}

void main() {
    u = inst[v_instance].frag;
    vec3 stripe_dx = dFdx(v_model_position);
    vec3 stripe_dy = dFdy(v_model_position);
    if (u.clip.w > 0.5 && dot(v_model_position, u.clip.xyz) < 0.0) {
        discard;
    }
    uint tone = v_tone & 3u;
    vec4 color = u.palette[tone];
    float ember = (v_tone & 0x80u) != 0u ? k_tone_ember_weight : 1.0;
    color.rgb *= ember;
    vec3 n = normalize(v_normal);
    int skin_pattern = int(u.view.w + 0.5);
    if (skin_pattern == k_skin_view_ramp) {
        float theta = degrees(acos(clamp(v_model_position.z / max(length(v_model_position), 1e-6), -1.0, 1.0)));
        float a = u.palette[3].a;
        if (theta < 15.0) {
            a = u.palette[0].a * (theta / 15.0);
        } else if (theta < 30.0) {
            a = mix(u.palette[0].a, u.palette[1].a, (theta - 15.0) / 15.0);
        } else if (theta < 45.0) {
            a = mix(u.palette[1].a, u.palette[2].a, (theta - 30.0) / 15.0);
        } else if (theta < 60.0) {
            a = mix(u.palette[2].a, u.palette[3].a, (theta - 45.0) / 15.0);
        }
        out_color = vec4(u.palette[0].rgb, a);
        return;
    }
    if (skin_pattern == k_skin_milk_shell) {
        vec3 pale = mix(color.rgb, vec3(1.0), k_milk_pale_share);
        vec3 milk_half = halfVector(scene.light_dir.xyz, u.view.xyz);
        float gloss = k_milk_gloss * pow(max(dot(n, milk_half), 0.0), k_milk_gloss_power);
        float facing = smoothstep(0.1, 0.8, abs(dot(n, u.view.xyz)));
        float edge = 1.0 - smoothstep(k_milk_edge_start, 1.0, v_skin_t_mm);
        float body = min(k_milk_body + k_milk_body_glow * u.glow.x, k_milk_body_max) *
                     mix(k_milk_side_shade, 1.0, facing);
        out_color = vec4(pale * body + gloss,
                         color.a * mix(k_milk_edge_floor, 1.0, edge) *
                             mix(k_milk_silhouette_alpha, 1.0, facing));
        return;
    }
    if (skin_pattern == k_skin_glass_orb) {
        float orb_peak = max(max(color.r, color.g), color.b);
        vec3 hue = orb_peak > 0.0 ? color.rgb / orb_peak : vec3(0.0);
        vec3 orb_light = scene.light_dir.xyz;
        float orb_facing = abs(dot(n, u.view.xyz));
        float orb_shade = max(dot(n, orb_light), 0.0);
        float orb_sat = sqrt(1.0 - min(min(hue.r, hue.g), hue.b));
        float inner = pow(orb_facing, k_orb_glow_power) * (0.5 + 0.5 * min(u.glow.x, 1.0));
        float orb_gloss =
            k_orb_gloss * pow(max(dot(n, halfVector(orb_light, u.view.xyz)), 0.0), k_orb_gloss_power);
        vec3 orb = vec3(k_orb_base + k_orb_shade * orb_shade) +
                   hue * (mix(k_orb_glow_white, k_orb_glow, orb_sat) * inner + k_orb_shade * orb_shade) +
                   vec3(k_orb_edge * pow(max(1.0 - orb_facing, 0.0), 3.0));
        out_color = vec4(orb + orb_gloss, color.a);
        return;
    }
    float stripe_edge = 1.0;
    vec3 glow_color = color.rgb;
    if (skin_pattern == k_skin_tube_stripe && tone == 3u) {
        stripe_edge = tubeStripeEdgeWeight(tubeStripeFaceOnPx(v_normal, v_model_position, v_camera,
                                                              stripe_dx, stripe_dy)) *
                      tubeStripeFacingWeight(tubeStripeFacing(v_normal, v_model_position, v_camera));
        color = mix(u.palette[0], color, stripe_edge);
    }
    vec4 skin_sample = vec4(1.0, 0.0, 0.0, 0.0);
    float skin_cap = 1.0;
    if (skin_pattern == k_skin_plate_mail) {
        skin_sample.xy = mailPattern();
        float cap = 1.0 - smoothstep(k_skin_cap_fade_start, k_skin_cap_fade_end,
                                       abs(dot(n, normalize(v_mail_axis + vec3(1e-6)))));
        skin_sample.xy = vec2(mix(1.0, skin_sample.x, cap), cap * skin_sample.y);
        skin_cap = cap;
    } else if (skin_pattern == k_skin_hex_lattice) {
        skin_sample = hexLattice();
    } else if (skin_pattern == k_skin_rough_skin) {
        skin_sample = roughSkin();
        float cap = 1.0 - smoothstep(k_skin_cap_fade_start, k_skin_cap_fade_end,
                                       abs(dot(n, normalize(v_mail_axis + vec3(1e-6)))));
        skin_sample = vec4(mix(1.0, skin_sample.x, cap), cap * skin_sample.yz, skin_sample.w);
        skin_cap = cap;
    }
    float emissive_scale = ember;
    float specular_scale = 1.0;
    vec3 seam_glow = vec3(0.0);
    if ((v_tone & 4u) != 0u && skin_pattern != k_skin_none) {
        tone = 0u;
        emissive_scale = 0.0;
        if (skin_pattern == k_skin_plate_mail) {
            color = vec4(u.palette[0].rgb * (k_mail_primary_shade * skin_sample.x), u.palette[0].a);
            specular_scale = skin_cap;
            n = normalize(n + k_mail_tilt * skin_sample.y * v_mail_axis);
        } else {
            float seam = skin_sample.w;
            color = vec4(u.palette[2].rgb * skin_sample.x, u.palette[2].a);
            float around_length = length(v_around);
            vec3 around_unit = around_length >= 1e-3 ? v_around / around_length : vec3(0.0);
            n = normalize(n + skin_sample.y * v_mail_axis + skin_sample.z * around_unit);
            if (skin_pattern == k_skin_hex_lattice) {
                color.rgb = mix(color.rgb, u.palette[1].rgb, seam);
                specular_scale = 1.0 - seam;
                float seam_peak = max(max(u.palette[1].r, u.palette[1].g), u.palette[1].b);
                if (seam_peak > 0.0) {
                    seam_glow = u.palette[1].rgb / seam_peak *
                                (u.glow.x * k_hex_seam_glow_share * seam);
                }
            } else {
                specular_scale = k_skin_specular_gain * skin_cap;
            }
        }
    }
    vec3 light_dir = scene.light_dir.xyz;
    float lambert = max(dot(n, light_dir), 0.0);
    float ambient = u.light.x + (u.light.y - u.light.x) * (n.z * 0.5 + 0.5);
    float highlight = 0.0;
    float specular = mix(u.tone_specular[0], u.tone_specular[tone], stripe_edge) * specular_scale;
    if (specular > 0.0 && dot(u.view.xyz, u.view.xyz) > 0.0) {
        vec3 half_sum = light_dir + u.view.xyz;
        float half_length = length(half_sum);
        if (half_length > 0.0) {
            highlight = specular * pow(max(dot(n, half_sum / half_length), 0.0), u.light.w);
        }
    }
    vec3 scene_key = mix(vec3(1.0), scene.light_key.rgb, u.exposure.z);
    vec3 scene_fill = mix(vec3(1.0), scene.light_ambient.rgb, u.exposure.z);
    vec3 exposed = color.rgb * (ambient * scene_fill + u.light.z * lambert * scene_key) * u.exposure.x;
    float exposed_peak = max(max(exposed.r, exposed.g), exposed.b);
    if (u.exposure.y > 0.0 && exposed_peak > 0.0) {
        exposed *= (1.0 + exposed_peak / (u.exposure.y * u.exposure.y)) / (1.0 + exposed_peak);
    }
    vec3 lit = min(exposed + highlight * scene_key, vec3(1.0));
    float rim_exponent = length(u.glow.yzw);
    float rim_weight = 1.0;
    if (rim_exponent > 0.0) {
        rim_weight =
            pow(max(1.0 - abs(dot(n, u.glow.yzw / rim_exponent)), 0.0), rim_exponent);
    }
    float self_glow = (v_tone & 0x40u) != 0u ? k_tone_self_glow_weight : 0.0;
    float emissive_unit = u.glow.x * rim_weight * emissive_scale;
    vec3 emissive = mix(paletteHue(u.palette[0].rgb) * ((u.tone_glow[0] + self_glow) * emissive_unit),
                        paletteHue(glow_color) * ((u.tone_glow[tone] + self_glow) * emissive_unit),
                        stripe_edge);
    out_color = vec4(lit + emissive + seam_glow, color.a);
}
