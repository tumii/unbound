# A crystal's light shines through the cliff

Area: render-3d (local lights)
Where: `src/unbound/render/feature_mesh.cpp` `featureLights`; local lights are unshadowed

The inside of `rock_garden`'s cliff bend east of the crystal picks up a faint grey-green cast through about 5 m of rock (`generated/sv/unstructured-meshes/r2/cliff_bend`), because local lights cast no shadow. Faint; grows with the light's 14 m radius.
Done when a crystal's light does not reach faces that the rock hides from it, or the developer accepts it.
