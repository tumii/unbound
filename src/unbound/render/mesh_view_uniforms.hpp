/// \copyright (c) 2026 Benjamin `tumi` Heinrich. All rights reserved.

#pragma once

#include "src/unbound/render/entity_shader_uniforms.hpp"
#include "src/unbound/render/mesh_view.hpp"

// The per-draw fragment uniform override of the mesh inspection views (render/mesh_view.hpp): the
// constants of the wireframe and clay views and the pure function that applies them.
namespace unbound::render3d {

/// \brief The colour of every line of the wireframe view.
inline constexpr float k_wireframe_color[4]{0.9f, 0.9f, 0.9f, 1.0f};
/// \brief The colour of every surface of the clay view.
inline constexpr float k_clay_color[4]{0.7f, 0.7f, 0.7f, 1.0f};
/// \brief The clay view's lighting, not scene-lit: a sky ambient above the ground ambient, a key
///   light, and the same positive highlight on all four tones, no exposure gain, no soft cap.
inline constexpr EntityLighting k_clay_entity_lighting{
    0.30f, 0.55f, 0.45f, 24.0f, {0.35f, 0.35f, 0.35f, 0.35f}};

/// \brief Rewrites one draw's fragment uniforms for `view`.
/// \detail `k_shaded`: nothing changes. `k_wireframe`: `palette` four copies of
///   `k_wireframe_color`; `glow` and `tone_glow` all 0; the lighting fields as
///   `setFragLighting(uniforms, k_unlit_entity_lighting)` writes them; `view` all 0; `clip` kept.
///   `k_clay`: `palette` four copies of `k_clay_color`; `glow` and `tone_glow` all 0; the lighting
///   fields as `setFragLighting(uniforms, k_clay_entity_lighting)` writes them; `view[0..2]` kept
///   and `view[3]` 0 (no skin pattern, so milk shells and glass orbs draw as clay too); `clip`
///   kept. An out-of-range `view` changes nothing. Usable in constant expressions.
constexpr void applyMeshView(EntityFragUniforms& uniforms, render::MeshView view) {
    if (view != render::MeshView::k_wireframe && view != render::MeshView::k_clay) return;
    bool const wire = view == render::MeshView::k_wireframe;
    float const* const color = wire ? k_wireframe_color : k_clay_color;
    for (int tone = 0; tone < 4; ++tone) {
        for (int channel = 0; channel < 4; ++channel) {
            uniforms.palette[tone * 4 + channel] = color[channel];
        }
        uniforms.glow[tone] = 0.0f;
        uniforms.tone_glow[tone] = 0.0f;
    }
    setFragLighting(uniforms, wire ? k_unlit_entity_lighting : k_clay_entity_lighting);
    if (wire) {
        uniforms.view[0] = 0.0f;
        uniforms.view[1] = 0.0f;
        uniforms.view[2] = 0.0f;
    }
    uniforms.view[3] = 0.0f;
}

}  // namespace unbound::render3d
