# PLAN-region-style: per-region wall colours with outlined rims

Status: ready (developer approved 2026-10-11; T4 of the skatepark chain, runs after PLAN-pipe-slope-bend is merged)
High pair: no
Backlog source: docs/backlog/add-attachment-playtest-map.md:
> * the canyon: neon orange outline and yellow-orange gridlines
> * the 4 circular entires: neon blue/yellow/blue/green outlines (each one has its own color) and according more-dimmed gridlines

The developer chose blue, yellow, red and green, one per entrance (T5 applies them).
Concept sources: none beyond TARGET.md item 5.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

The skatepark chain T1-T5 is described at the top of PLAN-tapered-box.md. This plan touches the region side of the same files (`map_data.cpp`, `map_compile_lib.cpp`, `model.js`), hence its place in the order.

## Goal

A region's vertical walls (shaft, canyon, divider) can carry their own fill, grid and outline colours. An outline lines the wall's top and bottom rims, so a hole in the ground reads as a neon ring from afar.
Unstyled regions look exactly as today.

## Scope

- In:
  - `Region::style` (optional) with fpsmap, manifest keys, export and editor.
  - A pure builder for styled region walls in the structure vertex layout.
  - Styled walls drawn by the structure pass with per-region batches.
  - Unstyled regions stay in the terrain pass.
- Out:
  - Styling the terrain surface inside or around a region.
  - 2D renderer region colours.
  - Spawn-zone or play-bounds styles (bounds already have `play_bounds.color`).

## Current state

- `world/region.hpp` `Region`: flat POD (shape, sign, extent, base layer, z span, footprint fields); no style. fpsmap read/write in `map_data.cpp` (l. ~241 / ~455).
- Manifest regions are parsed in `map_compile_lib.cpp` (around l. 1364, `RegionPlacement` only has `mirror`).
- `render/region_wall_mesh.hpp` `buildRegionWallMesh(map, arc_length_mm = 300)`: every region's walls in `TerrainVertex` layout, drawn by `terrain_renderer.cpp` (l. ~113) through the terrain pass, with the terrain palette and grid. No outline exists in the terrain shader.
  - Loops come from `regionBoundaryLoop(map, region, arc_length_mm)` (`world/volume_sample.hpp`).
  - Orientation follows `Region::sign`.
  - Solid k_layer_offset/k_z_span regions get fan caps.
- `render/structure_mesh.hpp`: `StructureVertex` (position, normal, local grid coordinate, four edge distances), `StructureBatch{first_index, index_count, style}`, `k_no_edge_mm`.
- `render/structure_renderer.cpp`: builds `buildStructureMesh(map)` once and draws `mergeStructureBatches` with each batch's `StructureStyle` (fill, grid, outline uniforms; `structure.frag`).
- `world/structure_style.hpp` `StructureStyle{fill_color, grid_color, outline_color}` (defaults: grey fill, grey grid, no outline).

## Design

### Data

`region.hpp`:

```cpp
#include "src/unbound/world/structure_style.hpp"
...
    // Render only: when set, this region's walls are drawn by the structure pass in this style
    // (fill, 1 m grid, rim outline) instead of the terrain pass; unset = today's look. The sim
    // never reads it.
    std::optional<StructureStyle> style;
```

`Region` stops being strictly flat POD. The footprint fields stay flat, and `planShapeOf`/`setPlanShape` are unaffected. Its class comment changes "Flat POD -- no pointers, no variant" to "No pointers; one optional render style".

- **fpsmap:** after each region's existing fields, one `uint8` has-style flag, then 12 floats (fill, grid, outline RGBA) when set.
- **Manifest region keys:** `fill_color`, `grid_color`, `outline_color` (the structure keys' names and RGBA format, `parseLayerRgba`). Any of them present -> style set; absent members take `StructureStyle{}` defaults, except `outline_color`, whose default stays alpha 0 (no outline).
- **Export:** writes the keys that differ from the defaults when styled.
- **Mirror:** copies carry the style.

### Render

New pure builder in `render/region_wall_mesh.hpp`:

```cpp
/// \brief The walls of every region with a `style`, in the structure vertex layout, one batch
///   per styled region (map order) carrying that style.
/// \detail Geometry is exactly buildRegionWallMesh's for that region (same loop, same
///   orientation by sign, same per-vertex z, same caps), as StructureVertex quads/triangles:
///   - position and flat normal as there;
///   - `local_position` = (distance along the loop from its first vertex in mm, 0, z - the
///     loop's lowest z), so structure.frag draws vertical lines every 1 m along the wall and
///     horizontal lines every 1 m up it;
///   - edge distances: a wall quad's bottom and top edges (the rims) are crease edges; its two
///     vertical edges are tessellation seams (`k_no_edge_mm`); a cap's boundary edges are
///     creases, its fan spokes are not.
///   A region whose loop is unresolvable contributes no geometry and no batch. No styled
///   region -> an empty mesh. Pure.
[[nodiscard]] StructureMesh buildStyledRegionWallMesh(GameMap const& map,
                                                      double arc_length_mm = 300.0);
```

- `buildRegionWallMesh` skips regions with a style. Its Doxygen gains "regions with a `style` are drawn by buildStyledRegionWallMesh instead".
- `StructureRenderer` appends `buildStyledRegionWallMesh(map)` to its mesh before upload, with index and vertex offsets so the batches follow the structures' batches, and merges batches as today.
- Draw state and depth: the walls reach layer surfaces at their real positions, the same as in the terrain pass (unbiased). The structure pipeline is unbiased, so no change.
- `structure.frag` is unchanged.

Dependencies: `render:region_wall_mesh` gains a dep on the target that defines `StructureVertex` (`render:structure_mesh`). Both are pure render leaves in the same package; no cycle (structure_mesh does not include region_wall_mesh).

### Editor

- `model.js` region records carry the three colour keys (null when absent) in both directions.
- `editor.js` region inspector shows three colour pickers with an "unstyled" toggle (the same widget the structure colours use).

### Public API sketch

`Region::style` (comment above); `buildStyledRegionWallMesh` (Doxygen above); the amended `buildRegionWallMesh` Doxygen.

## Acceptance criteria

1. Unstyled maps render and bake identically. `buildRegionWallMesh` output is unchanged for them, and existing region and mesh tests stay green unchanged.
2. A styled region's walls appear only in `buildStyledRegionWallMesh`, as one batch with its style. Positions and normals equal `buildRegionWallMesh`'s for that region.
3. Rims are outlined, vertical seams and fan spokes are not, and the grid coordinate runs along and up the wall as specified.
4. Manifest keys parse, export and mirror; the fpsmap round-trips the style; the editor round-trips it.
5. All gates green; kernel hash unchanged (render-only).

## Test contract

- **`buildStyledRegionWallMesh`:**
  - a map with one styled circle void, one styled solid wall with a z span (caps), and one unstyled region;
  - batches = 2 in map order with their styles;
  - the triangle set for each styled region equals `buildRegionWallMesh`'s triangles for a copy of the map where only that region exists unstyled (positions within 1e-3 mm);
  - every vertex on a rim edge has a 0 edge component; vertical seams carry `k_no_edge_mm`;
  - `local_position.x` increases monotonically along the loop and `.z` is 0 at the lowest rim;
  - empty for a map with no styled region.
- **`buildRegionWallMesh`:** skips styled regions; unstyled output equals today's.
- **Bake** (`map_compile_test.cc`): keys parse (partial keys take defaults), export round trip, mirror copies keep the style.
- **fpsmap round trip** (`map_data_test.cc`): style present and absent.
- **Smoke:** none.
- **Must not test:** the 300 mm tessellation count, shader output.

## Playtest steps

Area REN. No shipped map uses region styles until T5, so these steps run on the skatepark once T5 lands (the orchestrator files them with T5's):

- At the skatepark, from the upper floor, look at the canyon and the four entrances from 300 m away:
  - Correct: neon rim outlines on the canyon (orange) and each entrance (blue, yellow, red, green); dimmer same-hue grid on the walls.
  - Wrong: plain terrain-coloured walls, outline only on vertical seams.
  - Over-corrected: outlines so heavy they flicker at distance.
- Drop into an entrance: the wall's grid runs straight up and along; at the bottom rim (cave ceiling) the outline shows too.

## Sequencing

1. `Region::style`, fpsmap, manifest keys, export, mirror. Maps rebake identically (no styled maps yet).
2. `buildStyledRegionWallMesh` and the skip in `buildRegionWallMesh`.
3. `StructureRenderer` integration.
4. Editor.
5. Tester.

Runs alone in the T chain. Its files outside the chain (`region_wall_mesh.*`, `structure_renderer.cpp`) are not touched by T1-T3, so it could run in parallel with T3 if the orchestrator rebases `map_data.cpp`/`map_compile_lib.cpp`/`model.js`. Default: sequential.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (1 m grid and 300 mm tessellation: the existing structure and region conventions).
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Simulation invariants hold (render-only).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
