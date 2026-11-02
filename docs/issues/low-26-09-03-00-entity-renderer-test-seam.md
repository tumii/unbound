# Add a headless test seam for EntityRenderer primitives

Area: render-3d
Where: EntityRenderer, addOrientedBox, addOrientedCylinder; addTranslucentOrientedCone; EntityRenderer::addTranslucentOrientedTube, primitives.hpp buildCylinder

EntityRenderer primitive builders (addOrientedBox/Cylinder, addTranslucentOrientedCone/Tube) need a pure geometry seam. Done when the geometry is testable headless and each item below is covered.

- [ ] (a) [EntityRenderer, addOrientedBox, addOrientedCylinder] `EntityRenderer` has no unit-testable seam; `addOrientedBox`/`addOrientedCylinder` are checked only by the checked-in scenes `tools/scene_viewer/scenes/weapons_*.sh`, `arm_a_throw.sh`, `stack_a_back_clearance_jet.sh`. Extract a pure geometry builder that can be tested headless.
- [ ] (b) [addTranslucentOrientedCone] No headless test reaches the new `addTranslucentOrientedCone` overload or the shader (no GPU harness); the only evidence is a byte-identical disc shot branch vs. main. Add a pure-geometry test seam.
- [ ] (c) [EntityRenderer::addTranslucentOrientedTube, primitives.hpp buildCylinder] `EntityRenderer::addTranslucentOrientedTube` relies on `buildCylinder` emitting the side quads first, which `primitives.hpp` does not promise. State it in the contract or test it.
- [ ] (d) [addThrusters] No test reaches `addThrusters`: per-style draw counts, the stilt in `k_mesh` only, the socket sphere of the root radius, the flame base on the nozzle, DEEP's tube stopping short of the disc, the disc thickness. `thruster_root_test` and `entity_effects_test` rebuild its sampling from the Doxygen, so a drift would go unnoticed.
