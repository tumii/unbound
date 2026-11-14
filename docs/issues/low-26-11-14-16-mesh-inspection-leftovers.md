# Mesh inspection view leftovers

Area: render-3d, tools
Where: `render/entity_renderer.hpp` `setMeshView`, `tools/scene_viewer/scenes/fidelity_sheet.sh`, `render/helmet_style_mesh.hpp` (MERC slit visor), `tools/mesh_stats/main.cpp`

Seen by the art critic and the reviewer on the fidelity sheet (`generated/sv/mesh-inspection/`, `.../r1/`). Done when each item is fixed or decided.

- [ ] (a) The CORE heavy shell can be inspected in no view: clay skips the translucent list, so the shell is gone; in wireframe it merges into the solid body (`core_heavy/*_clay`, `*_wireframe`).
- [ ] (b) Wireframe has no hidden-line removal: inner meshes (base head and neck inside MERC and DEEP helmets, under-armour under plates) show through and double the line density where it already saturates (`merc_medium/head_wireframe`).
- [ ] (c) MERC helmet optics are coplanar with the shell: in clay the visor band shows a stipple of dark dashes, z-fighting the glow hides in shaded (`merc_heavy/head_clay`, also light and medium).
- [ ] (d) The clay highlight burns a whole flat helmet facet to near white (239), reading like an emissive panel (`merc_heavy/head_clay`).
- [ ] (e) `setMeshView`'s Doxygen says the backend does not record the contact shadow in wireframe; that rule is `Renderer3d::addContactShadow`'s, not `EntityRenderer`'s.
- [ ] (f) `fidelity_sheet.sh`'s Correct text still says every wireframe shows triangle edges; P-REN-79 says the 3 m ones are silhouettes.
- [ ] (g) `mesh_stats` `suitFromToken` spells the suit names itself instead of using `suit::describe(suit).name`.
