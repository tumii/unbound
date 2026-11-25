# The heavy's anvil top carries no faction skin

Area: render-3d, suits
Where: `src/unbound/render/pack_ridge.cpp` `buildSpineRidgeMesh`, the faction skin on the pack slot

CORE's hex and DEEP's scales cover the anvil's rear face and rear edge and stop there, so its top is a large smooth plateau (`generated/sv/backside-anvil/t{1,2}_{empty,full}_top`). The smooth yoke beside the neck suggests the skin never covers upward-facing surfaces.
Done when the faction skin continues over the anvil's top face, or the developer accepts the plain top.
