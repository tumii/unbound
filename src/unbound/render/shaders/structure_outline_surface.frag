#version 450
/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

// Structure outline surfaces: the fragment stage of the structure-only prepass that
// StructureRenderer::renderOutlineSurfaces records before the scene pass. It writes, per pixel,
// the nearest structure surface as one render/structure_outline.hpp OutlineSample: target 0 holds
// the surface point minus the camera position (world mm) in xyz and 1 in w (a cleared texel
// keeps w 0: not covered); target 1 holds the unit smooth normal, turned to face the camera, in
// xyz. structure.frag reads both targets for its outline. Pairs with structure.vert.
//
// SDL_GPU SPIR-V binding convention: fragment uniform buffers live in set = 3.

layout(location = 0) in vec3 v_world_pos;
layout(location = 1) in vec3 v_normal;
layout(location = 4) in vec3 v_smooth_normal;

layout(set = 3, binding = 0) uniform FragParams {
    // xyz camera world position (mm); w unused
    vec4 camera_pos_mm;
} u;

layout(location = 0) out vec4 out_position;
layout(location = 1) out vec4 out_normal;

void main() {
    // Structures draw from both sides: the flat face normal decides which side the camera sees,
    // and the smooth normal is turned to that side.
    float side = dot(v_normal, u.camera_pos_mm.xyz - v_world_pos) < 0.0 ? -1.0 : 1.0;
    out_position = vec4(v_world_pos - u.camera_pos_mm.xyz, 1.0);
    out_normal = vec4(side * normalize(v_smooth_normal), 0.0);
}
