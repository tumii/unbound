# Tubes read as rails, not CORE tubes

Area: render
Where: `src/unbound/render/entity_effects.hpp` (`addTubeArms`, `tubeDrawSegments`), `src/unbound/animation/tube_switch.hpp` (`tubeCurves`, attached tangent along the gun)

Art critic, on the shipped tubes:
- [ ] (a) The attached left tube runs straight along the barrel top (the plan's Design: tangent along the gun's axis), so at rest it reads as a rail or a second barrel, not the Goal's U curl around the gun; on the heavy it is nearly half the gun's thickness. The plan text conflicts with itself; the planner picks which wins.
- [ ] (b) Free tubes hang as short straight diagonal stubs at the pack's lower corners (blades or claws at chase distance); the flat 2:1 base shows only from above as a separate riveted rectangle, a bracket rather than a flattened tube.
- [ ] (f) [CORE, tube root] The flattened root's stripes run about 25 mm onto the ridge's flank, with a pale tab, on rough skin (`generated/sv/pack-ridge-armour/close/core/heavy/root_left/100.png`). About 3 px at 5 m. The skin's blend is too small to cover it; fixing it needs tube or root data.
- [ ] (c) The tube body is armour colour on an armour-coloured suit: almost invisible in the `body` model, readable in `mesh` only through the stripes; a body colour near the armour colour hides them.
- [ ] (d) Mesh tubes are primitives (per piece a sphere plus a cylinder or box, plus stripe chains), about 80 per tube, 320 per medium or heavy agent; the plan's swept 16x12 mesh and its draw-budget claim are unmeasured.
- [ ] (e) The stripes cannot be observed by a test (no draw sink); only `tubeDrawSegments` is tested.
Done when the tubes read as flexible tubes curling onto the guns at rest and the draw cost is measured.

The CORE tentacle has the same cost: 26 spheres of 720 triangles each, about 22k per utility arm and 15k for the large arm against about 3.7k and 2.7k for jointed arms. Interior spheres show only a lune as wide as the local turn, so a low sphere of 12x8 would save about 12k per arm.
