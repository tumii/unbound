# No test seam for which suit meshes the entity renderer draws

Area: render/test
Where: entity_effects.hpp (`addSuitBody`, `addDebris`), entity_renderer.hpp (`EntityRenderer`)

`EntityRenderer` is a concrete GPU class with no way to read back its draws, so "`body` mode draws every part but `k_backpack`" and "a `k_backpack` debris piece draws nothing outside `k_mesh`" are checked by reading the code only.
Done when a draw sink or a pure draw-list function (like `suitMeshDraws`) lets a test count the meshes `addSuitBody` and `addDebris` draw per suit model.
