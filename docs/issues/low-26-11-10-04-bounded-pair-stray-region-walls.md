# Bounded layer pair: region walls outside or inside its footprints still drawn

Area: render-3d
Where: `src/unbound/render/region_wall_faces.cpp` `emitRegionFaces` (every layer-gap region's loop becomes walls from layer i to i + 1, whether or not the bounded pair exists there)

On a bounded pair the terrain is drawn only inside the footprints, but region walls are not clipped to them:
- A void `k_layer_gap` shaft that crosses a footprint's border keeps its wall outside the footprint, now a free-standing curved wall in the air, visible from outside and across the hole (art critic, should-fix: `generated/sv/layer-pair-render/after/square_shaft/100.png`, `after/top/100.png`, `after/seam_1080/100.png`; map `generated/sv/layer-pair-render/map/bounded_testbed.json`).
- A footprint's border wall stretch inside the shaft is drawn across the hole.
- A border wall stretch inside another footprint of the same pair is drawn (hidden in rock).

Done when a layer-gap region's wall on a bounded pair is drawn only where it bounds the merged solid (the "draw a face only where it bounds the solid" rule).
