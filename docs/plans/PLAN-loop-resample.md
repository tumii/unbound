# PLAN-loop-resample: region boundary loops get a vertex at every terrain triangle edge

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (third of its parts; the zero-span loop and the exact terrain clip are merged)
Concept sources: none (no guidance CSV row covers map geometry; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A region wall follows the terrain it stands on: its rim has a vertex wherever the boundary crosses an edge of a terrain triangle, so wall and cut terrain meet without the slit that today opens along long straight edges (up to 1.66 m on skatepark's canyon), and the two meshes put their vertices in the same places.
Map authors then stop placing a polygon vertex on every grid sample, and the layer-extent border wall, which runs across whole hillsides, gets the same seam for free.

## Scope

- In:
  - `regionBoundaryLoop` inserts, on every loop segment of a `k_layer_gap` or `k_layer_offset` region, a vertex at each crossing with a lattice line or with a cell diagonal of the layers the span follows.
  - The terrain clip adds loop vertices that lie on an edge of a kept piece to that piece, so the terrain edge has a vertex where the wall rim has one.
  - Spawn-zone outlines stay as authored: `spawn_zone_mesh.cpp`'s carrier region becomes `k_z_span`, which is never resampled.
  - `gen_rabbit_hole.py` emits each trench polygon as its four corners; the manifest is regenerated.
  - Issue 26-08-03-04 item (b) is closed.
- Out (non-goals and follow-ups):
  - The simulation: `solidIntervals`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace` do not read the loop and do not change.
  - `emitRegionFaces`, the wall mesh builders, wall normals (issue 26-10-11-13), concave cap and zone fans (issue 26-08-03-00 a).
  - Resampling spawn-zone fills onto the ground (issue 26-10-11-14 covers the layer-0 readers).
  - Other generators (`gen_cave.py`, `gen_tutorial.py`) keep their vertices; nothing forces a change.
  - Known residual, for the orchestrator to file as a `low` render issue when this lands: on the shipped maps 29 loop vertices on drawn terrain (of about 11 600) still have no terrain vertex at their place; each lies within 0.01 mm of a terrain triangle's edge, the cause is not established (`generated/probe/loop-resample-3/output.txt`, rows `PROBE tj`). Do not chase it in this plan.
  - Later plans of the same draft, decisions already taken by the developer: layer extents per layer pair with the full `PlanShape` set in data, bake and sim (the `//src/unbound/world:world` header change as a step of its own); extents in render; tutorial and rabbit_hole ports with kind masks removed from the format; a top-exposed-surface query for layer-0 readers.

## Current state

- `src/unbound/world/volume_sample.cpp` `regionBoundaryLoop`: builds the loop per shape (`circleLoop`, `wallLoop`, `polygonLoop`, each vertex through `pushLoopVertex`, which resolves the span at the point) and returns it, or `{}` when a span is unresolvable or the loop has fewer than 4 vertices. Straight segments are never resampled; the Doxygen in `volume_sample.hpp` says so and carries `\todo ISSUE 26-08-03-04`.
- Callers of `regionBoundaryLoop` (grep over `src tools tests`): `render/terrain_mesh.cpp` `buildLayerClips`, `render/region_wall_mesh.cpp`, `render/styled_region_wall_mesh.cpp`, `render/spawn_zone_mesh.cpp`, and tests. No simulation code calls it.
- `src/unbound/render/spawn_zone_mesh.cpp` `footprintCarrier`: a `k_solid`, `k_layer_offset` region on layer 0 with span [0, 1] mm; only x and y of its loop are read.
- `src/unbound/render/terrain_mesh.cpp` `emitClippedCell`: splits each terrain triangle of a marked cell along the loop segments running through it, drops pieces whose vertex average is inside a clip loop, and builds each kept piece's vertices: a cell corner, a loop vertex (`vertexAt`), or a barycentric point. A loop vertex that lies in the middle of a piece edge is not a piece vertex.
- `maps/rabbit_hole_source/gen_rabbit_hole.py` `trench_points_mm`: a vertex on every 1 m sample of the side and portal edges (`# ISSUE 26-08-03-04 ...`), two corners on the mouth edge; the docstring's "Map contract" says "with a vertex on every 1 m sample of their side and portal edges".
- Issue `docs/issues/low-26-08-03-04-region-authoring-and-resample.md`: item (a) freeform path (stays), item (b) this plan, with the skatepark slit and the T-junction note. Code links: `volume_sample.hpp` (above `regionBoundaryLoop`), `region.hpp` (stays, item a), `gen_rabbit_hole.py`.
- Measured on main (probe `loop-resample-1` phase 0): largest height gap between a wall chord and the true span along its segment: skatepark 1662.6 mm (region 11), cave 502.5 mm, testbed 484.5 mm, rabbit_hole 28.9 mm (the shaft circle).

## Design

Three files of code, one generator; no new file, no new dependency edge, no thread, config, wire or format change. The implementation is probe 2's patch; take the three code hunks with

```sh
git apply --include='src/unbound/world/volume_sample.cpp' --include='src/unbound/render/spawn_zone_mesh.cpp' --include='src/unbound/render/terrain_mesh.cpp' /ai/unbound/generated/probe/loop-resample-2/probe.patch
```

(it applied cleanly on `0fd4f3d`), in the order of "Sequencing", then add Doxygen to the new functions. Do not apply its generator, JSON or probe-test hunks. What the hunks do:

1. World, `volume_sample.cpp` (anonymous namespace, before `regionBoundaryLoop`):
   - `spanLayers(region)`: `k_layer_gap` -> `{base_layer, base_layer + 1}`, `k_layer_offset` -> `{base_layer}`, `k_z_span` -> none.
   - `triangleEdgeCrossings(map, layers, a, b)`: the sorted parameters t in (0, 1) at which segment a->b crosses a lattice line x = const or y = const of the shared grid, or, inside each cell it passes, the diagonal that `terrainSquareSplit45` picks for any of `layers` there. Works in grid units; crossings closer than 1e-9 to each other or to an endpoint collapse. A segment that runs along a lattice line gets the lattice points on it.
   - `resampleLoop(map, region, loop, any_invalid)`: copies the loop and inserts a vertex at each crossing through `pushLoopVertex` (so its span is resolved at that point). Its normal is the segment's start vertex's normal for a polygon (one normal per edge) and the renormalised blend of the two endpoint normals otherwise. A region without span layers is returned unchanged.
   - `regionBoundaryLoop` calls `resampleLoop` after the existing size check and returns `{}` when an inserted vertex is unresolvable.
2. Render, `spawn_zone_mesh.cpp` `footprintCarrier`: `extent = k_z_span` with `z_min_mm = 0`, `z_max_mm = 1`, no `base_layer`. Rewrite the comment above it: the carrier names no layer, so the outline is the footprint's own curve and vertices.
3. Render, `terrain_mesh.cpp` `emitClippedCell`: before a kept piece's vertices are built, every endpoint of a listed loop segment that lies on one of the piece's edges (perpendicular distance at most `k_clip_snap_mm`, more than `k_clip_snap_mm` from both edge ends) is inserted into the piece, ordered along the edge, duplicates dropped. The existing vertex rule then gives it the loop vertex's position and `vertexAt` height.
4. Map, `gen_rabbit_hole.py`: in `trench_points_mm` every edge contributes one vertex (`n = 1`), so the function returns the four corners counter-clockwise from (x0, y0); delete the `mouth` variable and the ISSUE comment, drop `mouth_value` if nothing else uses it, and shorten the docstrings: the function's own, and in the module's "Map contract" the phrase about a vertex on every 1 m sample becomes "six axis-aligned rectangles (the trenches)". Run `python3 maps/rabbit_hole_source/gen_rabbit_hole.py` and commit what it rewrites (the probe saw only `rabbit_hole.json` change, about 780 lines shorter).

Numbers: the 1e-9 grid-unit tolerance in `triangleEdgeCrossings` (double noise; a cell is at least 1000 mm) is an engineering choice living in that function; `k_clip_snap_mm` exists.

Probes, all on the merged clip (BASE `a4f425f5f8b45742f03e6e94dbde3b339d54d7f9` for rounds 1 and 2; every sanity line reproduced, no fix to supplied code):
- `generated/probe/loop-resample-1/`: with items 1 and 2, on rabbit_hole, cave, cave_stress, skatepark and testbed the terrain mesh is unchanged (same triangles and area per layer, none inside a footprint, none non-positive) and the largest wall-to-span gap is 0.0000 mm on every region. Loop sizes grow (skatepark region 11: 137 -> 1115; cave region 0: 1007 -> 1133); wall triangles: skatepark 12732 -> 22740, cave 6824 -> 8122, testbed 340 -> 668, rabbit_hole 550 -> 632. With item 4 added, every rabbit_hole loop, wall and terrain row is identical to the dense-polygon map.
- `generated/probe/loop-resample-2/`: loop vertices that lie on drawn terrain without a terrain vertex within 0.05 mm: 552 with items 1 and 2 alone (skatepark layers 2 to 4: 20, 262, 228), 29 with item 3 (skatepark 0, 13, 10; rabbit_hole 2; cave 1 per layer). Drawn area moves by at most 0.0003 m² per layer; terrain triangles rise (skatepark 386398 -> 391978, cave 57140 -> 63202).
- Suites on the final tree: `//src/unbound/render:terrain_mesh_test`, `:terrain_clip_test`, `:region_wall_mesh_test`, `:region_wall_faces_test`, `:region_wall_rabbit_hole_test`, `:spawn_zone_mesh_test`, `//src/unbound/world:rabbit_hole_map_test`, `//src/unbound/physics:rabbit_hole_map_test`, `//src/unbound/physics:kernel_identity_test`, `//maps:rabbit_hole_gen_check_test` pass unchanged. `//src/unbound/world:volume_sample_test` fails in one test, `RegionBoundaryLoopTest.CircleVertexCountScalesWithArcLength`, which pins a circle's vertex count on a `k_layer_gap` fixture.
- The mesh build over all five maps took 0.4 to 0.6 s in every round.

### Public API sketch

`src/unbound/world/volume_sample.hpp`, `regionBoundaryLoop` (signature unchanged; replace the first paragraph of `\detail` and drop the `\todo ISSUE 26-08-03-04` line, keep the paragraph on spans and the empty result):

```cpp
/// \brief Tessellates `region`'s plan-view boundary into a closed loop (last vertex == first),
///   counter-clockwise in plan view, with a vertex wherever the boundary crosses an edge of a
///   terrain triangle its span follows.
/// \detail Base vertices: a circle emits max(3, ceil(2*pi*radius/arc_length_mm)) points; a wall
///   shape its two straight sides plus its two round caps tessellated the same way; a polygon its
///   own vertices, one normal per outgoing edge.
///
///   Resampling: the span of a k_layer_gap region follows layers base_layer and base_layer + 1,
///   that of a k_layer_offset region layer base_layer, that of a k_z_span region no layer. On
///   every segment between two base vertices a vertex is inserted where the segment crosses a
///   lattice line of the map grid (x or y of a grid sample) or, within a grid cell, the diagonal
///   on which a followed layer splits that cell (terrainSquareSplit45 of its four heights). So
///   between two consecutive loop vertices each followed layer's surface is one plane, and the
///   straight line between their z_bottom_mm (and z_top_mm) values is the region's exact span
///   along the segment. Inserted vertices lie on the straight segment (a circle's chord, not its
///   arc); on a polygon they carry the edge's normal, elsewhere the renormalised blend of the
///   segment's two base normals. A segment along a lattice line gets a vertex at every grid
///   sample on it. A crossing that coincides with a base vertex adds nothing. A k_z_span loop
///   is never resampled: it holds exactly the base vertices.
///
///   (spans, zero-height vertices and the EMPTY result as today; an inserted vertex with an
///   unresolvable span empties the loop like a base vertex does.)
[[nodiscard]] std::vector<BoundaryLoopVertex> regionBoundaryLoop(GameMap const& map,
                                                                 Region const& region,
                                                                 double arc_length_mm);
```

`src/unbound/render/terrain_mesh.hpp`, `buildTerrainChunks`: in the list of what a vertex of a touched cell can be, the loop-vertex bullet becomes:

```cpp
///     a loop vertex, at the loop vertex's x and y with the layer's `layerSurfaceAt` height and
///     normal there (the height the region wall's rim has at that vertex): every loop vertex
///     where the cut turns, and every loop vertex lying on an edge of a drawn part (within
///     1e-4 mm of it), so the terrain's cut edge has a vertex where the wall's rim has one;
```

`src/unbound/render/spawn_zone_mesh.hpp`: where the fill's boundary is described, state that it is the footprint's own curve from `regionBoundaryLoop` on a `k_z_span` carrier: a polygon zone keeps exactly its authored vertices, a circle or wall zone its arc tessellation, whatever the terrain under it.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/volume_sample.hpp`, `.cpp` | `//src/unbound/world:world` | 584 of 1275 | Doxygen and loop builder, sequencing step 2, one commit |
| `render/terrain_mesh.hpp`, `.cpp` | `//src/unbound/render:terrain_mesh` | 42 | one Doxygen bullet, one block in `emitClippedCell` |
| `render/spawn_zone_mesh.hpp`, `.cpp` | `//src/unbound/render:spawn_zone_mesh` | below 42 (a renderer leaf) | carrier and wording |

Size: 6 source files, the generator and its manifest; modules world and render plus map data; about 50 coder turns.

### Derived data

- Baked maps: `rabbit_hole.fpsmap` changes with `rabbit_hole.json` (region polygons only; heights unchanged). No other source changes.
- Kernel hash, snapshot and replay versions: unchanged (`kernel_identity_test` passed on the probe tree; the sim does not read the loop).
- Wall and terrain triangle counts of every map with a region change; nothing but tests pins them.
- Issues and docs for the orchestrator when this lands: trim item (b) from issue 26-08-03-04, file the residual named under "Out of scope", STATUS "Maps, world, editor, tools" (walls follow the terrain; polygon regions need corner vertices only), `maps/tools/README.md` if it tells authors to place per-sample vertices.

## Acceptance criteria

- For a `k_layer_gap` and a `k_layer_offset` region on undulating layers, the straight line between consecutive loop vertices' `z_bottom_mm` and `z_top_mm` matches the region's span at points along the segment; for circle, wall and polygon shapes.
- A `k_z_span` region's loop is the same as before this plan.
- `buildSpawnZoneFills` gives a polygon zone exactly its authored boundary vertices on any terrain.
- `gen_rabbit_hole.py` emits four points per trench polygon, contains no `26-08-03-04`, and `//maps:rabbit_hole_gen_check_test` passes on the checked-in outputs.
- `grep -rn '26-08-03-04' src/unbound/world/volume_sample.hpp maps` prints nothing; the link in `world/region.hpp` remains.
- `git diff` shows no change to `solidWorkIntervals`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`; `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
- Scene shots at 1280x720: `tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh` (`rim_straight`, `rim_diagonal`), the inside view `--map skatepark --camera free --camera-frame world --camera-at 129000,30000,42000 --look-at 129000,10000,48000 --size 1280x720 --at 100`, and `map_c_rabbit_hole.sh` (`east_mouth_oblique`, `ne_cross_oblique`, `cavern_up`): the ceiling meets the canyon wall's orange lip with no slit and no dashed dark band; rabbit_hole's trench and shaft rims look as before.

## Test contract

`regionBoundaryLoop`
- Classes: extent `k_layer_gap` (two followed layers whose cells split on different diagonals somewhere under the loop), `k_layer_offset`, `k_z_span`; shape circle, wall, polygon; segment oblique to the grid, along a lattice line, wholly inside one terrain triangle; base vertex on a lattice point.
- Assert relations:
  - seam: at several points between every two consecutive loop vertices, the interpolated `z_bottom_mm` and `z_top_mm` equal the span computed from `layerSurfaceAt` at that point (1e-3 mm);
  - every inserted vertex lies on the segment between its two base vertices, and on a lattice line or on a followed layer's cell diagonal;
  - the base vertices are all present, in order; the loop is closed and counter-clockwise;
  - a polygon's inserted vertices carry the normal of their edge;
  - `k_z_span`: the loop has exactly the base vertices (the circle count formula and its scaling with `arc_length_mm` and radius are asserted on a `k_z_span` region; the existing `CircleVertexCountScalesWithArcLength` moves to such a fixture);
  - no two consecutive loop vertices coincide.
- Boundaries: a segment ending exactly on a lattice line (no duplicate vertex); a segment along a lattice line from sample to sample (one vertex per sample); a flat map (vertices are still inserted at lattice and diagonal crossings, spans constant).
- Empty result: unchanged cases, plus a NaN sample under an inserted vertex.

`buildSpawnZoneFills`
- A polygon zone on undulating terrain keeps its authored vertex count and positions; a circle zone's boundary points lie on the circle.

`buildTerrainChunks`
- On a fixture with a void `k_layer_gap` polygon oblique to the grid: every loop vertex that lies on an edge of a drawn triangle of a clipped layer, and is not within 1 mm of another loop vertex, has a mesh vertex of that layer at its x, y (0.05 mm) with the layer's `layerSurfaceAt` height. The area, containment, winding and sliver relations of the existing clip tests hold unchanged.
- Smoke on baked `skatepark` and `rabbit_hole`: the seam relation above holds for every region; fewer than 1 in 100 loop vertices of a clipped layer lie on a drawn triangle without a mesh vertex within 0.05 mm (the residual named in the plan; the bound is the smoke's, not a tuning value).

Must not be tested: loop sizes or triangle counts of a real map, the probe's figures, how many vertices a given segment gains, the 1e-9 tolerance, anything in an anonymous namespace.

## Playtest steps

- P-MAP-38 Walls on the terrain (`./play --host`, 3D, any suit; `/force map skatepark`, then `/dev_test_map cave`, then `/force map rabbit_hole`): fly along the skatepark canyon from inside and from below its rims, along the cave's long dividers and shafts, and around rabbit_hole's shaft.
  - Correct: every wall's top and foot sit on the ground or ceiling along their whole length; no sky or wall back shows between ceiling and lip; nothing sparkles along a rim while moving.
  - Wrong: a slit or dashed dark band between wall and terrain, a wall edge floating above or sunk below the surface between two corners.
  - Over-corrected: walls visibly faceted or kinked in plan where they were straight or round before.

## Sequencing

Steps in order; each builds. No step can run in parallel with another plan that edits `world/volume_sample.*`, `render/terrain_mesh.*`, `render/spawn_zone_mesh.*` or `maps/rabbit_hole_source/`.

1. Render: `spawn_zone_mesh.cpp` carrier and its comment, `spawn_zone_mesh.hpp` wording. Green on its own.
2. World: `volume_sample.cpp` (the three functions and the call) and the `volume_sample.hpp` Doxygen, without the ISSUE `\todo`. One commit; this is the shared-module step. From here until the tester's commit, `RegionBoundaryLoopTest.CircleVertexCountScalesWithArcLength` fails; leave it.
3. Render: the `emitClippedCell` block in `terrain_mesh.cpp` and the Doxygen bullet in `terrain_mesh.hpp`.
4. Map: `gen_rabbit_hole.py` as in Design item 4, run it, commit generator and manifest.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result (numbers, `generated/probe/<slug>-<n>/` path and `BASE`, not the probe source) with a passed sanity line; derived data is listed.
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
