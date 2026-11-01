#version 450

// Entity fragment shader: an RGBA colour per tone, lit by the SAME fixed
// directional key light as terrain.frag (identical k_light_dir) so entities
// sit in the same light as the ground under them. Alpha passes through from
// the pushed colour -- the translucent pipeline blends it, the opaque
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
// term is weighted per tone by tone_glow. A one-colour draw pushes four equal entries and tone_glow
// (1, 1, 1, 1), so its output is exactly the one-colour shader's.
//
// The lighting is per draw. light = (ambient_ground, ambient_sky, diffuse, shininess); the ambient
// blends from ground to sky with n.z, and tone_specular adds a highlight around the half vector of
// the light and view (the unit centre-to-camera direction of the draw, zero when unknown: no
// highlight). The lit colour is capped at 1 before the emissive term, so only emissive faces bloom.
// render/entity_lighting.hpp entityLitColor is the written definition of this formula. With the
// flat set (0.65, 0.65, 0.35, 1) and no highlight the output equals the unlit-plus-key-light
// shader's for every colour within [0, 1].
//
// Skin patterns. A vertex with tone bit 2 set is mail, its rows running along the axis in bits 3-5
// (render/entity_vertex.hpp mailTone). view.w selects the draw's pattern (render/mail_pattern.hpp
// SkinPattern). With plate mail (1), a mail fragment takes the primary colour times k_mail_primary_shade times the pattern's shade, its normal leaned by
// k_mail_tilt * tilt along the world mail axis, the primary highlight and no emissive term.
// render/mail_pattern.hpp mailPatternAt is the written definition of the pattern; the footprint
// is the larger screen derivative of the row and column coordinates, so a far suit draws flat.
// With view.w 0 a mail fragment draws as its palette tone.
//
// SDL_GPU SPIR-V binding convention (SDL_gpu.h, SDL_CreateGPUShader):
// fragment uniform buffers live in set = 3. Pushed per-draw via
// SDL_PushGPUFragmentUniformData(cmd, /*slot=*/0, ...) -- a std140 vec4[4]
// and five vec4s (render/entity_shader_uniforms.hpp EntityFragUniforms).

layout(location = 0) in vec3 v_normal;  // world space, not yet unit length
layout(location = 1) flat in uint v_tone;
layout(location = 2) in vec3 v_model_position;  // model-space millimetres
layout(location = 3) flat in vec3 v_mail_axis;  // world space, unit; zero off mail vertices
layout(location = 0) out vec4 out_color;

layout(set = 3, binding = 0) uniform FragParams {
    vec4 palette[4];     // rgba per tone, straight (unpremultiplied) alpha
    vec4 glow;           // x: emissive peak before alpha; yzw: view dir * rim exponent, or 0
    vec4 tone_glow;      // emissive weight per tone
    vec4 light;          // ambient_ground, ambient_sky, diffuse, shininess
    vec4 tone_specular;  // highlight strength per tone
    vec4 view;           // xyz: unit draw-centre-to-camera direction, or 0; w: SkinPattern
} u;

// Same key light direction as terrain.frag -- keep the two in sync so
// entities and terrain share one light direction.
const vec3 k_light_dir = vec3(0.4, 0.5, 0.75);  // normalized in main()

// The skin pattern values and the plate-mail constants; source: render/mail_pattern.hpp. Keep the two in sync.
const int k_skin_none = 0;
const int k_skin_plate_mail = 1;
const float k_mail_scale_width_mm = 50.0;
const float k_mail_row_pitch_mm = 48.0;
const float k_mail_round_depth = 0.5;
const float k_mail_seam_mm = 3.0;
const float k_mail_seam_shade = 0.35;
const float k_mail_side_seam_shade = 0.7;
const float k_mail_tilt = 0.35;
const float k_mail_primary_shade = 0.6;
const float k_mail_fade_start = 0.125;
const float k_mail_fade_end = 0.25;

// render/entity_vertex.hpp meshAxisVector, indexed by MeshAxis.
const vec3 k_mesh_axes[6] = vec3[6](vec3(1.0, 0.0, 0.0), vec3(-1.0, 0.0, 0.0),
                                    vec3(0.0, 1.0, 0.0), vec3(0.0, -1.0, 0.0),
                                    vec3(0.0, 0.0, 1.0), vec3(0.0, 0.0, -1.0));

// The column coordinate in [-1/2, 1/2) at arc cell arc_cells of row `row` (odd rows offset by
// half a scale).
float mailColumn(float arc_cells, float row) {
    float offset = mod(abs(row), 2.0) == 1.0 ? 0.5 : 0.0;
    return fract(arc_cells + offset) - 0.5;
}

// render/mail_pattern.hpp mailPatternAt: x = shade, y = tilt. Called in uniform control flow,
// so the derivatives of the footprint are defined for every fragment.
vec2 mailPattern(vec3 p, uint axis_index) {
    vec3 a = k_mesh_axes[axis_index];
    vec2 cross_pair = axis_index >= 4u ? vec2(p.x, p.y)
                    : axis_index >= 2u ? vec2(p.x, p.z)
                                       : vec2(p.z, p.y);
    float t = dot(p, a);
    float arc = length(cross_pair) * atan(cross_pair.x, cross_pair.y);
    float row_pos = t / k_mail_row_pitch_mm;
    float arc_cells = arc / k_mail_scale_width_mm;
    float footprint = max(fwidth(row_pos), fwidth(arc_cells));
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
    float w = clamp((k_mail_fade_end - footprint) / (k_mail_fade_end - k_mail_fade_start), 0.0, 1.0);
    return vec2(mix(1.0, lip * side, w), w * (2.0 * s - 1.0));
}

void main() {
    uint tone = v_tone & 3u;
    vec4 color = u.palette[tone];
    vec3 n = normalize(v_normal);
    int skin_pattern = int(u.view.w + 0.5);
    vec2 mail_sample = vec2(1.0, 0.0);
    if (skin_pattern == k_skin_plate_mail) {
        mail_sample = mailPattern(v_model_position, min((v_tone >> 3) & 7u, 5u));
    }
    float emissive_scale = 1.0;
    if ((v_tone & 4u) != 0u && skin_pattern != k_skin_none) {
        tone = 0u;
        color = vec4(u.palette[0].rgb * (k_mail_primary_shade * mail_sample.x), u.palette[0].a);
        n = normalize(n + k_mail_tilt * mail_sample.y * v_mail_axis);
        emissive_scale = 0.0;
    }
    vec3 light_dir = normalize(k_light_dir);
    float lambert = max(dot(n, light_dir), 0.0);
    float ambient = u.light.x + (u.light.y - u.light.x) * (n.z * 0.5 + 0.5);
    float highlight = 0.0;
    float specular = u.tone_specular[tone];
    if (specular > 0.0 && dot(u.view.xyz, u.view.xyz) > 0.0) {
        vec3 half_sum = light_dir + u.view.xyz;
        float half_length = length(half_sum);
        if (half_length > 0.0) {
            highlight = specular * pow(max(dot(n, half_sum / half_length), 0.0), u.light.w);
        }
    }
    vec3 lit = min(color.rgb * (ambient + u.light.z * lambert) + highlight, vec3(1.0));
    float peak_channel = max(max(color.r, color.g), color.b);
    float rim_exponent = length(u.glow.yzw);
    float rim_weight = 1.0;
    if (rim_exponent > 0.0) {
        rim_weight =
            pow(max(1.0 - abs(dot(n, u.glow.yzw / rim_exponent)), 0.0), rim_exponent);
    }
    vec3 emissive = peak_channel > 0.0
                        ? color.rgb / peak_channel * (u.glow.x * u.tone_glow[tone] * rim_weight * emissive_scale)
                        : vec3(0.0);
    out_color = vec4(lit + emissive, color.a);
}
