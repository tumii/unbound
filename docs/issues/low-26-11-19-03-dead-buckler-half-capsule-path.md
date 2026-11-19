# Buckler half-capsule draw path has no caller

Area: render-3d, tech debt
Where: `render/entity_renderer.hpp` `EntityRenderer::addTranslucentHalfCapsule` (and its `entity.frag` clip branch and uniforms), `render/entity_visual_tuning.hpp` `k_buckler_shell_inflate_scale`, `animation/buckler_pose.hpp` `bucklerEmitter`, `render/glow_tuning.hpp` `k_glow_buckler_emitter`

The buckler draws a hemisphere dome and a projector bubble; nothing calls the half-capsule draw, the inflate scale, the emitter sphere or its glow constant any more. Done when they are deleted (or reused by a named caller) and the shader branch with them.
