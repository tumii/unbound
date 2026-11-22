# Structures in flat ambient shade lose all form

Area: render
Where: `src/unbound/render/shaders/structure.frag` (ambient term)

Faces turned away from the sun get one uniform ambient tone, so a building's recessed bands and sloped skirts vanish on the shaded side (the `t1_scarabrae` team 1 keep reads as a flat silhouette where the sunlit copy shows its window band). Shadowed rollercoaster decks also show soft, blotchy shadow edges.

Done when shaded faces keep some tonal separation by orientation and the deck shadow edges read clean.
