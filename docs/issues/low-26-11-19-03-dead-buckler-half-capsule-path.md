# Buckler half-capsule draw path has no caller

Area: render-3d, tech debt
Where: `render/shaders/entity.frag` (the half-space clip branch and the `clip` member of its fragment block), `render/entity_shader_uniforms.hpp` `EntityFragUniforms::clip` and `halfSpaceKeeps` (and their tests), `render/entity_instances.hpp` `EntityInstance` layout

No draw writes a half-space clip any more: EntityRenderer leaves `clip` zero on every record, so the shader's discard branch never fires. Removing the member shrinks the fragment block (176 to 160 bytes) and the instance record (320 to 304), which entity.vert, tube.vert, entity.frag and the `.spv` (tools/shaders/recompile.sh) must follow together. Done when the branch, the member and `halfSpaceKeeps` are gone and the record layout is restated.
