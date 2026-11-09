# View culling: comment leftovers

Area: render-3d
Where: `src/unbound/render/view_cull.hpp` file comment; `src/unbound/render/BUILD.bazel` comment above `view_cull`; `src/unbound/render/entity_renderer.hpp` `addRigidMesh`, `addRigidDraw`

- [ ] (a) Both comments call `view_cull` "Standard library only", but the header includes `render/camera3d.hpp` and `render/entity_vertex.hpp`. The intended claim is "no third-party code (no SDL, no mp-units)".
- [ ] (b) The edited Doxygen of `addRigidMesh` (around "`skin`: the pattern") and `addRigidDraw` (around "the reversed-winding range for a") wraps mid-sentence with ragged line lengths.

Done when both comments state what the includes back and the two Doxygen blocks are reflowed.
