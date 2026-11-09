# Structures that carve the terrain

Draft from a review of how buildings meet the terrain; the developer takes it over and plans it with the planner.

## Absorbs

- [26-10-26-16](../issues/low-26-10-26-16-z-span-void-render-cut.md) (a z-span void region near the terrain draws closed, its walls are not clipped at the terrain)
- Item (a) of [26-07-31-04](../issues/low-26-07-31-04-map-compiler-cleanups.md) (`ground_relative` placement resolves z against layer 0 only), at least decided

## Problem

Buildings are fitted into the terrain by shaping the terrain around them. The tutorial flattens its building sites to the lowland height in `pre_river_m` (`SW_SITE_*`, `EAST_SITE_*`, `maps/tutorial_source/gen_tutorial.py`). A building cannot be placed anywhere with the terrain removed inside it.

## What already works

The sim already composes "carve, then add inside":
- Regions edit the terrain column in their stored order (`world/volume_sample.hpp` `solidIntervals`). A `k_void` `k_z_span` region over a building's footprint removes the terrain there.
- Structures are separate solids that regions never touch (`physics/volume_contact.cpp` classifies structure support from `map.structures` on its own). A building placed inside the carve stands as authored.

## What is missing

1. Render does not cut `k_z_span` voids out of the terrain. `buildLayerClips` (`render/terrain_mesh.cpp`) clips only `k_void` `k_layer_gap` regions, so the terrain is drawn through a carved building while the sim treats it as empty (the crater on the tutorial map shows it: a jagged heightmap opening inside the drawn circle). Fix:
   - clip every layer's surface where it lies inside the void's span at that point, with the existing boundary-loop clip;
   - extrude the region's walls only over the part of the span that is solid outside the boundary (the span intersected with `solidIntervals` at each loop vertex), so a wall ends at the terrain surface whatever the region's top height.
2. Coplanar faces. The terrain and structure pipelines both render with `SDL_GPU_CULLMODE_NONE` (`terrain_renderer.cpp`, `structure_renderer.cpp`). A carve exactly on a building's outer wall z-fights with it. Either inset the carve slightly inside the footprint at bake, or do not draw carve walls a structure covers.
3. Authoring shortcut: a structure key such as `"carve_terrain": true` (optional `carve_bottom_mm`, `carve_inset_mm`). The bake emits a `k_void` `k_z_span` region from the structure's footprint:
   - box, tapered box, wedge, box with cuts: the host's base rectangle as a polygon;
   - frustum: a circle of the bottom radius; sphere: a circle of its radius;
   - arc and bend: not supported (rejected with a message), or a bounding polygon;
   - z from the structure's bottom (or `carve_bottom_mm`) up to open sky (above the highest layer sample in the footprint, or an unbounded top if `k_z_span` gains one);
   - appended after the authored regions so no later region refills it; mirrored with the structure.
4. Minimap and overview terrain (`world/overview_terrain.cpp`) ignore regions, so a carve is not visible there (related: [26-09-05-02](../issues/low-26-09-05-02-minimap-terrain-and-style.md)).

## Decide first

- Carve inset vs. hiding covered carve walls (item 2).
- Unbounded top: add an "up to open sky" extent, or have the bake compute `z_max` from the terrain under the footprint.
- `ground_relative` on a multi-layer map: relative to which layer (the bearing surface at the footprint's centre, or layer 0)?
- Whether the tutorial's building sites keep their flattening or move to carves (a door still needs terrain that meets it).

## Limits

- A carve is a vertical prism with a flat bottom: right for buildings, not for a sloped entrance or a tunnel (see `layer-extents.md`).

## Done when

A building placed on a slope with `carve_terrain` shows no terrain inside it in the 3D view, matches the sim (walk in, no invisible floor or ceiling), its carve walls end at the terrain surface, no z-fighting at its outer walls, with a mesh test and a scene viewer shot.
