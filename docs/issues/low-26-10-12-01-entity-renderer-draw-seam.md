# No test seam for which suit meshes the entity renderer draws

Area: render/test
Where: entity_effects.hpp (`addSuitBody`, `addDebris`, `addBucklerViewDome`), entity_renderer.hpp (`EntityRenderer`, `addTranslucentHemisphereRamp`)

`EntityRenderer` is a concrete GPU class with no way to read back its draws, so "`body` mode draws every part but `k_backpack`" and "a `k_backpack` debris piece draws nothing outside `k_mesh`" are checked by reading the code only. The same holds for the buckler's first-person view dome: no test pins that `addBucklerViewDome` submits one `k_view_ramp` draw with its palette, or that it draws nothing at radius <= 0 or with every alpha <= 0.
Done when a draw sink or a pure draw-list function (like `suitMeshDraws`) lets a test count the meshes `addSuitBody` and `addDebris` draw per suit model and read the view dome's skin pattern and palette.
