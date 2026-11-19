# A blocked round's tracer runs through the buckler dome to the body

Area: render
Where: `src/unbound/physics` `resolveProjectileCollisions` (the impact point a blocked round stops at); `src/unbound/render/renderer.cpp` 2D `drawBuckler`; `src/unbound/render/entity_effects.hpp` `addBucklerDome`

From the art review of the buckler block flash (shots `generated/sv/buckler-block-flash/medium/break/2d/*`, `light/block/2d/740.png`, scene `tools/scene_viewer/scenes/buckler_c_block_flash.sh`). The buckler decides a block at the capsule (`bucklerCovers` at the capsule centre), so a blocked round flies on to its impact point on the capsule: in 2D the yellow tracer crosses the half disc and ends at the capsule's edge, not at the dome's face. That undercuts "the shot was stopped" exactly when the dome flashes. The 3D front views may show the same; that angle could not settle it.

The sim half is done: a blocked round now stops on the dome surface (`sweptSphereDomeEntry` in `resolveProjectileCollisions`). What remains is the picture.

Done when a round the buckler absorbs whole is drawn ending at the dome's surface (render-side clip of the tracer, or a sim-side impact point on the dome), with a 2D and a 3D third-person shot of a blocked chaingun burst.
