#pragma once

// The one std140 uniform layout every draw pass built on the ENTITY shaders (shaders/entity.vert /
// entity.frag) pushes -- today entity_renderer.cpp (EntityRenderer::render) and
// spawn_zone_renderer.cpp (SpawnZoneRenderer::render); PLAN-prenet-visual-fixes pulled both files'
// own private copies of this struct into this one leaf after a divergence (spawn_zone_renderer.cpp
// still pushed the PRE-PLAN-chaingun-tracer 128-byte layout into entity.vert's now-144-byte
// `VertParams` block, so `radius_range` read as zero there and every zone vertex collapsed onto
// x=y=0). Header-only, no deps: a leaf both render3d draw passes can depend on without pulling in
// either one's own translation unit.

namespace unbound::render3d {

/// \brief Mirrors `shaders/entity.vert`'s `VertParams` uniform block byte-for-byte: two std140
///   mat4s (`mvp`, `normal_matrix`) plus one vec4 (`radius_range`), no vec3-straddling scalars so
///   no implicit padding.
struct EntityVertUniforms {
    float mvp[16];
    float normal_matrix[16];
    float radius_range[4];
};
static_assert(sizeof(EntityVertUniforms) == 144);

/// \brief Mirrors `shaders/entity.frag`'s fragment uniform block: `color` (rgba, straight alpha)
///   and `glow` (x: emissive peak before alpha, the value `glowForAlpha` returns; yzw: the rim
///   falloff, the unit camera-to-object direction times the rim exponent, or zero for a uniform
///   emissive). With `glow[0] == 0` the shader's output equals the unlit-plus-key-light colour of
///   before PLAN-add-glow.
struct EntityFragUniforms {
    float color[4];
    float glow[4];
};
static_assert(sizeof(EntityFragUniforms) == 32);

/// \brief The no-op `radius_range` every entity-shader draw pushes except the chaingun tracer's
///   truncated-cone segments (`EntityRenderer::addTranslucentOrientedCone`'s 6-argument overload,
///   see `entity_renderer.hpp`): start and end ring both scale `in_position.xy` by 1, `z`/`w`
///   unused.
inline constexpr float k_entity_unit_radius_range[4] = {1.0f, 1.0f, 0.0f, 0.0f};

}  // namespace unbound::render3d
