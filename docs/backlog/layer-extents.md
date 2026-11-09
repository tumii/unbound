# Layers that stop at a border (layer extents)

Draft from a review of how stacked-layer maps are stitched together; the developer takes it over and plans it with the planner.
Expands the pre-playtest-nits line "re-visit multi layer maps (transitions)".

## Absorbs

- [26-11-09-06](../issues/low-26-11-09-06-layer-gap-region-zero-span-draws-nothing.md) (blocker: a zero-height span on a boundary loop draws nothing)
- [26-10-11-14](../issues/low-26-10-11-14-layer-zero-readers-on-stacked-maps.md) (layer-0 readers; mostly dissolves, see below)
- Partly [26-08-03-04](../issues/low-26-08-03-04-region-authoring-and-resample.md) (straight edges not resampled, which forces a vertex on every grid sample)

## Problem

Every layer is a total heightfield over the whole map (`world/map_data.hpp` `MapLayer`). Solidity comes from layer parity, regions add the only vertical faces (`world/volume_sample.hpp`).
A layer cannot end. To get rid of it outside a tunnel or cave, a map makes it coincide with (or bury it under) another layer, and it peels away across one grid cell because heights are triangle-interpolated. The seam is a cell-wide ramp whose shape depends on the grid, not a border the author draws.
The renderer draws every layer everywhere and drops a quad only when all four corners coincide with the layer directly below (`render/terrain_mesh.cpp` `shared_with_below`).

Workarounds this forces today:
- tutorial: layers 0 and 1 buried `LAYER_BURY` (0.5 m) under the surface outside the tunnel, layer 0 a further 5 m down near the ends, a hole mask on the end rows plus end boxes over them (`maps/tutorial_source/gen_tutorial.py` `layer_m`, `is_hole`).
- rabbit_hole: a per-sample layer table, trench mouth corners raised 2 mm, a polygon vertex on every 1 m sample (`maps/rabbit_hole_source/gen_rabbit_hole.py` docstring, `MOUTH_RAISE_M`).
- Hole cells disagree between sim and render: the sim drops only the triangle touching a hole sample (`layerSurfaceAt`), the renderer drops the whole quad, so half a cell is solid but undrawn.
- Doubled triangles: buried layers are still meshed.

## Idea

A layer pair (a slab: its lower face and upper face) may carry a plan-view **extent**, an analytic footprint in the region vocabulary (`PlanShape`: polygon, circle, wall). Outside it the pair does not exist.

- Sim: outside the extent both layers of the pair are dropped from the column's parity sequence. That is the existing non-finite-height path in `solidIntervals` (dropping a pair keeps parity), driven by an exact footprint test instead of a NaN.
- Render: both layers are clipped at the extent's boundary with the clip that `k_layer_gap` regions already use (`buildLayerClips`, `emitClippedCell`), and a wall is extruded along the boundary from the pair's lower face to its upper face at each loop vertex. Clip and wall share the loop's vertices, so the seam is watertight by construction.
- Heights need not be equal at the border. Unequal heights draw a wall (a cliff), equal heights a zero-height wall that is skipped. Exact equality along an arbitrary curve would need equal samples over the whole band of cells it crosses, so allowing a zero-height wall is what matters.

How a tunnel through a hill is then modelled, with no doubled floor:

```
hill top    ____/‾‾‾‾‾‾‾‾‾‾‾\____   layer 2 } one pair, extent = the hill's footprint H
ceiling        |  ________  |        layer 1 }
ground  _______|__tunnel____|_____   layer 0: the outside ground AND the tunnel floor
               ^ portal: the extent's border wall is the cliff above the opening
```

- The tunnel floor is the same layer as the outside ground: no floor seam at the mouth.
- At the hill's foot layers 1 and 2 meet layer 0 (zero-height wall).
- At the portal the extent's boundary wall is the cliff from the ceiling up to the hill top.
- Inside H, away from the tunnel, layer 1 lies on layer 0 (merged rock), as today.
- Vertical tunnel side walls still need a `k_layer_gap` region, as today; without one the ceiling peels off the floor over a cell (sloped cave sides).

## What it takes

- Fix 26-11-09-06: `regionBoundaryLoop` must return a loop when the span is zero on part of the boundary (zero-height walls there). The extent wall uses the same loop.
- Store the extent on the layer pair, not as an inverted void region over the complement: an inverted region covers most of the map, puts a region candidate in every column outside H and loses `pointInSolidColumn`'s region-free fast path. The extent needs its own per-cell index (reuse the region index machinery) so the column test stays cheap.
- `validateLayerOrder` (map_compile_lib.cpp) ignores samples outside a pair's extent; their values carry no meaning there.
- Render skip rule: draw a layer face only where it bounds the merged solid, instead of "coincides with the layer directly below". Otherwise layer 0 under the hill is still meshed.
- Manifest: `extent` on a layer entry (or on a pair), mirrored and oriented with the map like regions; the map editor shows it.
- Replace kind masks (holes) with extents, or keep them only for legacy imports. Either way the triangle-vs-quad mismatch above goes.
- Port the tutorial tunnel and rabbit_hole to extents and delete their workarounds (`LAYER_BURY`, `near_hole`, hole mask, end boxes, `MOUTH_RAISE_M`, per-sample vertices where only the old seam needed them).
- 26-10-11-14: with layer 0 the continuous ground, readers of layer 0 are right outside the extents. Still needed: a "top exposed surface" query for the overview and the spawn-disc drape on top of a hill.

## Decide first

- Extent per pair or per layer? Per pair keeps parity safe by construction; per layer is more general but lets a map drop one face and flip parity.
- Footprint shapes: the full `PlanShape` set, or polygon only (circle and wall tessellated at bake)?
- Kind masks: remove from the format, or keep for `ter_to_source` imports?
- Order of work: 26-11-09-06 alone first (it also fixes rabbit_hole's trench mouths), then extents, then the map ports.

## Not in scope

- Non-vertical borders (an overhanging extent edge): every vertical face stays a plan-view curve extruded straight up.
- Adaptive terrain meshing (a separate backlog line).
