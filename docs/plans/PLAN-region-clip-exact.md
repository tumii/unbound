# PLAN-region-clip-exact: the terrain clip cuts each terrain triangle along the region loop

Status: ready
Pair: high
Backlog source: docs/backlog/MAJOR1-layer-extents.md (second of its parts; the first, the zero-span boundary loop, is merged)
Concept sources: none (no guidance CSV row covers map geometry; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A layer cut by a void `k_layer_gap` region is drawn as exactly "the layer minus the region's boundary-loop polygon": no triangle left inside the footprint, no flipped or degenerate triangle, no dropped cell beside a lattice-aligned edge, and a small hole that contains no lattice corner is still cut.
The present clip fails all four on shipped maps and breaks outright when the loop carries vertices on cell edges, which the next plan (loop resampling) and the layer-extent border clip both need.

## Scope

- In:
  - Replace the region clip in `src/unbound/render/terrain_mesh.cpp` (`clipCellAgainstLoop`, `emitClippedCell`, `perimeterParam`, `edgeLerpVertex`, the corner-based `any_touch` pre-check) with a per-triangle split along loop segments, classified by piece centre against the loop polygon.
  - Rewrite the clip section of the header comment in `src/unbound/render/terrain_mesh.hpp` and the Doxygen of `buildTerrainChunks` to state what clipping emits.
  - Close issue 26-11-04-01 (one sliver threshold, stated in the header) and items (b) and (c) of issue 26-08-03-00.
- Out (non-goals and follow-ups):
  - `regionBoundaryLoop` and everything else in `world/` stay untouched. Loop resampling at terrain triangle edges (issue 26-08-03-04 b) is the next plan; probe 3 phase 2 shows this clip already takes those loops.
  - Region walls (`region_wall_faces`, `region_wall_mesh`, `styled_region_wall_mesh`) and `spawn_zone_mesh` stay untouched; issue 26-08-03-00 item (a) (concave cap and zone fans) stays open.
  - The `shared_with_below` skip rule and the hole (`k_hole`) rule stay as they are; the "draw a face only where it bounds the merged solid" rule belongs to the layer-extent render plan.
  - Which regions clip (void, `k_layer_gap`, both layers) is unchanged; issue 26-10-26-16 (z-span voids) stays open.
  - No adaptive meshing, no merging of pieces across cells.
  - Later plans of the same draft, decisions already taken by the developer: loop resampling plus corner-only rabbit_hole polygons; layer extents per layer pair with the full `PlanShape` set in data, bake and sim; extents in render; tutorial and rabbit_hole ports with kind masks removed from the format; a top-exposed-surface query for layer-0 readers.

## Current state

All in `src/unbound/render/terrain_mesh.cpp` (target `//src/unbound/render:terrain_mesh`), read for this plan:

- `buildLayerClips(map)`: per layer, one `LayerClip{region, loop}` for each void `k_layer_gap` region with `base_layer + 1` in range and `regionBoundaryLoop(map, r, k_region_arc_length_mm = 300)` of at least 4 vertices; the clip is listed for `base_layer` and `base_layer + 1`.
- `buildTerrainChunks`: per chunk a lattice of vertices (none for a hole or non-finite height), then per cell: skip when a corner has no vertex; skip when all four corners are `shared_with_below`; `any_touch` = some corner inside some clip region by `pointInRegionFootprint`; without it the fast path `pushCellDiagonalTriangles` on shared lattice vertices, with it `emitClippedCell`.
- `emitClippedCell`: corner counts per clip (4 inside = drop, 0 = whole), `clipCellAgainstLoop` for one straddling clip, else recursive halving to depth 4, then draw unclipped. `clipCellAgainstLoop` walks the cell perimeter and splices the loop's in-box run; `earClipTriangulate` triangulates the result.
- Known defects, all from deciding by lattice corners (a corner on a polygon edge is "inside" on left and bottom edges only, `pointInPlanShape`'s half-open rule): issue 26-08-03-00 (b) a hole containing no corner is not cut, (c) rabbit_hole corner cells draw into the trench; the sawtooth along lattice-aligned rims named in that issue and in P-MAP-35 "Known"; issue 26-11-04-01 (two sliver thresholds in the tests, none in the header).
- Code links: `// ISSUE 26-08-03-00` above `emitClippedCell` (`terrain_mesh.cpp`), in `region_wall_rabbit_hole_test.cc` (`nearPolygonCorner` skip) and `terrain_mesh_test.cc` line 873; `// ISSUE 26-11-04-01` in `terrain_mesh_test.cc` line 910. Other 26-08-03-00 links (`region_wall_faces.cpp`, `region_wall_mesh.hpp`, `spawn_zone_mesh.hpp`, `maps/tools/README.md`) belong to item (a) and stay.
- Measured at BASE on the baked maps (probe 3 phase 0): triangles of clipped layers with their centroid inside a clip footprint: rabbit_hole 44 per layer, cave 2, testbed 1, skatepark layer 2: 4; triangles with non-positive plan area: rabbit_hole 534 and 764, skatepark layer 2: 2170, cave 40, testbed 9.

## Design

One module (render), two files, no new file, no new dependency edge, no thread, config, wire or format change. `terrain_mesh.cpp` keeps `LayerClip`, `buildLayerClips`, `XY`, `BoxClipRange`, `clipSegmentToBox`, `vertexAt`, `earClipTriangulate`, `pushCellDiagonalTriangles`, `growBounds`; it loses `perimeterParam`, `edgeLerpVertex`, `clipCellAgainstLoop`, `k_max_clip_subdivision_depth` and the old `emitClippedCell`.

The implementation is the `terrain_mesh.cpp` hunk of probe 3. Take it with

```sh
git apply --include='src/unbound/render/terrain_mesh.cpp' /ai/unbound/generated/probe/layer-gap-zero-span-3/probe.patch
```

(the file is unchanged since the probe's BASE), then give every new function its Doxygen block and remove nothing else. The rules it implements, which the header must state:

1. Clip polygon. A clip's footprint is the polygon of its loop vertices, not the analytic shape (a circle is its chord polygon), so the terrain edge and the wall share one curve. `LayerClip` also holds the loop's axis-aligned bounds. `pointInLoop` is an even-odd test over the loop's segments; it is only ever asked about a point strictly inside a piece or a cell.
2. Marked cells. `buildCellSegments` lists, per lattice cell of the layer, every loop segment (`SegRef{clip, seg}`) that comes within `k_clip_mark_margin_mm` = 0.1 mm of the cell's square (`clipSegmentToBox` on the grown box; zero-length segments skipped). The margin covers the float lattice positions; a wrongly marked cell costs time only.
3. Unmarked cell. Its interior meets no loop segment, so it is whole: dropped when its centre is inside any clip polygon, else the fast path on shared lattice vertices as before.
4. Marked cell. Each of its two terrain triangles (the diagonal from `terrainSquareSplit45` on the raw `heights_m`, as `pushCellDiagonalTriangles` picks it) starts as one convex piece. For every listed segment, every piece the segment runs through (`segmentCrossesInterior`: the segment clipped to the piece is longer than `k_clip_eps_mm` = 1e-6 mm and its midpoint is more than that inside every edge) is split by the segment's line (`splitPiece`; points within `k_clip_eps_mm` of the line go to both sides). After all segments no piece straddles a loop.
5. Keep or drop. A piece with plan twice-area at most `k_min_clip_area2_mm2` = 1 mm² is dropped; a piece whose vertex average lies inside any clip polygon is dropped; the rest is drawn.
6. Vertices of a kept piece. Within `k_clip_snap_mm` = 1e-4 mm of a cell corner: that lattice vertex. Else within that distance of an endpoint of a listed segment: `vertexAt(map, layer, loop x, loop y)`, the same arithmetic the wall's rim uses. Else the barycentric blend of the terrain triangle's three corners (height and normal, the normal renormalised), which on a lattice edge is the straight edge the neighbouring cell draws.
7. Triangles. `earClipTriangulate` on the piece; a triangle with plan twice-area at most `k_min_clip_area2_mm2` is not emitted. That is the one sliver rule: every emitted triangle of a clipped cell has plan twice-area above 1 mm².

Numbers, all engineering choices living as constants in `terrain_mesh.cpp`: `k_clip_eps_mm` 1e-6 (double geometry noise at map scale), `k_clip_snap_mm` 1e-4 (below the float step of a world coordinate, about 0.016 mm at 200 m), `k_clip_mark_margin_mm` 0.1 (above that float step), `k_min_clip_area2_mm2` 1.0 (the threshold `ClippedLayersEmitNoDegenerateTriangles` already uses), `k_region_arc_length_mm` 300 unchanged.

Probe `generated/probe/layer-gap-zero-span-3/` (BASE `e9fa298fd02356995ef725319afc7f14a0bf2d17`, sanity lines reproduced probe 2's baseline exactly, no fix to the supplied code):
- Phase 1, this plan's clip on today's loops: on rabbit_hole, cave, cave_stress, skatepark and testbed every layer has 0 triangles inside a footprint and 0 non-positive triangles. Terrain triangles: rabbit_hole 326432 -> 324994, cave 58236 -> 57140, skatepark 386467 -> 386398, testbed 9270 -> 9176. Wall meshes unchanged.
- Drawn plan area per clipped layer, BASE -> phase 1 (m²): cave 91646.0156 -> 91645.9712 and 142910.0156 -> 142909.9712; testbed 5006.9691 -> 5006.9495 and 6286.9691 -> 6286.9495; skatepark layers 3 and 4 within 0.001; rabbit_hole layer 1 1034.7632 -> 1055.7725, layer 2 1231.7632 -> 1335.7725; skatepark layer 2 751384.2158 -> 751515.4165. The three gains are area outside the footprints (the inside count is 0): the old clip's non-positive triangles sat in cells beside lattice-aligned edges. This reading was not checked cell by cell; the scene shots below are the check.
- Phase 2, the same clip on resampled loops (probe 2's `volume_sample.cpp` change): terrain rows identical to phase 1 on every map and layer.
- Suites on phase 1, all passing unchanged: `//src/unbound/render:terrain_mesh_test`, `:region_wall_mesh_test`, `:region_wall_faces_test`, `:region_wall_rabbit_hole_test`, `:spawn_zone_mesh_test`, `//src/unbound/world:volume_sample_test`, `//src/unbound/world:rabbit_hole_map_test`, `//src/unbound/physics:rabbit_hole_map_test`, `//src/unbound/physics:kernel_identity_test`.
- The probe test over all five maps ran 0.5 s before and after, so map load time does not move.

### Public API sketch

`src/unbound/render/terrain_mesh.hpp`: signatures unchanged. Replace the header comment's section "Region surface clipping" (from the `ISSUE 26-10-26-16` line to the closing rule; keep that ISSUE line) with the Doxygen below folded into `buildTerrainChunks`, and keep the vertex-layout, chunking and hole sections.

```cpp
/// \brief Builds the terrain mesh for every layer of `map`, each layer split into chunks of at
///   most `cells_per_chunk` x `cells_per_chunk` grid cells.
/// \detail Ordered by layer, then row, then column; a chunk without triangles is not returned.
///   Empty when the map has no layers, `cells_per_chunk <= 0`, or no layer has a grid of at
///   least 2x2 samples. A cell with a hole or non-finite corner draws nothing; a cell whose four
///   corners all lie within 0.1 mm of the layer directly below draws nothing on the upper layer.
///
///   Region clipping. A region clips a layer when it is k_void and k_layer_gap, `base_layer + 1`
///   is a layer, the layer is `base_layer` or `base_layer + 1`, and
///   `regionBoundaryLoop(map, region, 300.0)` is not empty. Its clip polygon is the polygon of
///   that loop's vertices (a circle's chord polygon, not the circle). On a clipped layer:
///   - No emitted triangle overlaps the interior of a clip polygon, and the emitted triangles of
///     the cells that draw cover those cells minus the union of the clip polygons, except for
///     dropped slivers: a part or triangle with plan twice-area of at most 1 mm^2 is not drawn.
///   - Every emitted triangle is wound counter-clockwise seen from +z and, in a cell a loop
///     segment touches, has plan twice-area above 1 mm^2.
///   - A cell that no loop segment comes within 0.1 mm of is drawn exactly as on an unclipped
///     layer (its two triangles on the chunk's shared lattice vertices) when its centre lies
///     outside every clip polygon, and not at all when its centre lies inside one. So a clip
///     polygon lying wholly inside one cell still cuts it, and a cell beside a loop edge that
///     runs along a lattice line is drawn whole.
///   - In a cell a loop segment touches, every vertex is one of: a lattice vertex of the cell,
///     unchanged; a loop vertex, at the loop vertex's x and y with the layer's `layerSurfaceAt`
///     height and normal there (the height the region wall's rim has at that vertex); or a point
///     on one of the cell's two terrain triangles (the diagonal `terrainSquareSplit45` picks from
///     the stored heights), carrying that triangle's linearly interpolated height and
///     renormalised normal. A vertex on a lattice edge therefore lies on the straight edge
///     between the two lattice vertices.
///   Chunk bounds cover every emitted vertex. Pure.
[[nodiscard]] std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map,
                                                           int cells_per_chunk = 64);
```

### Blast radius

| Header | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `render/terrain_mesh.hpp` | `//src/unbound/render:terrain_mesh` | 42 of 1275 | comment and Doxygen only |

Size: 2 changed source files, 1 deleted issue file, 1 module; about 60 coder turns (the code exists, the work is Doxygen, the header text and review rounds on a rewrite).

### Derived data

- Baked maps, kernel hash, snapshot and replay versions, hold tables, layouts: none touched (render-only, no map source changes).
- Terrain triangle counts of every map with a clipping region change (figures above); nothing pins them except tests the tester owns.
- Issues: the coder deletes `docs/issues/nit-26-11-04-01-terrain-clip-sliver-threshold.md` and the `// ISSUE 26-08-03-00` line above the old `emitClippedCell`. The orchestrator trims items (b) and (c) and the two "Also visible" paragraphs from issue 26-08-03-00, the "Known: a sawtooth ..." line from P-MAP-35, and rewrites STATUS "Maps, world, editor, tools" (clipping) when the plan lands.

## Acceptance criteria

- `terrain_mesh.cpp` contains no `clipCellAgainstLoop`, `perimeterParam`, `edgeLerpVertex`, `k_max_clip_subdivision_depth` and no call of `pointInRegionFootprint`; every function in it has a Doxygen `\brief`.
- `terrain_mesh.hpp` states the clip contract of the API sketch; the old "walked corner to corner", "halves it into 4" and "FAILS CLOSED" text is gone.
- On each of `rabbit_hole`, `cave`, `cave_stress`, `skatepark`, `testbed`: no triangle of a clipped layer has its centroid inside a clip region's footprint by more than 50 mm, and no triangle of any layer has non-positive plan area (a test the reviewer can read asserts it for at least `rabbit_hole` and `skatepark`).
- `region_wall_rabbit_hole_test.cc` no longer has `nearPolygonCorner` or its ISSUE comment, and `NoUpperLayerTriangleInsideATrench` passes without the skip.
- `grep -rn '26-11-04-01' src docs/issues` prints nothing; `grep -n '26-08-03-00' src/unbound/render/terrain_mesh.cpp src/unbound/render/terrain_mesh_test.cc src/unbound/render/region_wall_rabbit_hole_test.cc` prints nothing.
- No file under `src/unbound/world/` changes; `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
- Scene shots at 1280x720: `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` (`east_mouth`, `east_mouth_oblique`, `east_mouth_corner`, `ne_cross_trench`, `ne_cross_oblique`, `cavern_up`) and `map_b_skatepark_canyon_rim.sh` (`rim_straight`, `rim_diagonal`) show every rim as one clean line where ground meets wall: no saw teeth, no dark triangles, no ground sheet reaching into a trench at its corners, no hole in the ground beside a rim.

## Test contract

`buildTerrainChunks` is the only entry point; tests build maps by hand or from `testing/map_fixtures.hpp` and may call `regionBoundaryLoop` to get the clip polygon.

- Classes of clip polygon against the grid, each for both clipped layers: a circle spanning many cells; a polygon with every edge on lattice lines and every vertex on a lattice point; the same polygon with corner vertices only; a rotated polygon; a concave polygon; a polygon lying wholly inside one cell and containing no lattice point; two clip regions touching the same cell; a loop with a zero-span stretch (layers coincident there).
- Per class assert the relations of the Doxygen, never counts:
  - no emitted triangle's centroid lies inside the clip polygon (tolerance 1 mm);
  - the summed plan area of the layer's triangles equals the unclipped layer's area minus the clip polygon's shoelace area (the polygon from `regionBoundaryLoop`, not `pi r^2`), within 1 mm² per cell the loop touches;
  - every triangle is counter-clockwise from +z; every triangle of a touched cell has twice-area above 1 mm²;
  - every loop vertex strictly inside a drawing cell occurs as a mesh vertex of that layer with the layer's `layerSurfaceAt` height;
  - every vertex on a lattice edge has the height of the linear blend of that edge's two lattice vertices (within float rounding), and every other clip vertex the height `layerSurfaceAt` gives at its x, y;
  - a cell that no loop segment touches and whose centre is outside draws exactly the two triangles an unclipped map draws there; one whose centre is inside draws none.
- Boundaries: a loop edge exactly on a lattice line (the cells on its outer side are whole, those on its inner side absent, on left, right, bottom and top edges alike); a loop vertex exactly on a lattice point; a loop edge passing 0.5 mm from a lattice corner (no triangle at or under the sliver threshold appears; the area relation still holds within the tolerance).
- Unchanged behaviour to keep one case each: a map without clipping regions is bit-identical to the plain grid mesh; `shared_with_below` cells; hole cells; chunk bounds.
- Smoke: `rabbit_hole` and `skatepark` baked maps: no triangle of a clipped layer inside any clip footprint, no non-positive triangle on any layer.
- The tester removes the `nearPolygonCorner` skip in `region_wall_rabbit_hole_test.cc`, rewrites the `terrain_mesh_test.cc` remark at the 26-08-03-00 link (the grazing-hole case now cuts) and puts `ClippedLayersEmitNoDegenerateTriangles` and the sparse-polygon degenerate tests on the one documented threshold.
- Must not be tested: triangle or vertex counts of any map, the probe's figures, the number or shape of pieces inside a cell, which triangulation a piece gets, the internal constants other than the documented 1 mm² and 0.1 mm, anything in the anonymous namespace.

## Playtest steps

- P-MAP-37 Region rims (`./play --host`, 3D, any suit; `/force map rabbit_hole`, then `/force map skatepark`, then `/dev_test_map cave`): fly along every trench rim, the shaft rim, the skatepark canyon rims and stadium walls, and the cave shafts, from above and from inside.
  - Correct: the ground ends in one clean line on top of each wall; trench corners are square; nothing flickers at a rim while moving.
  - Wrong: saw teeth or dark triangles along a rim, a ground sheet hanging into a trench at a corner, a hole in the ground next to a rim, sky visible through a seam.
  - Over-corrected: a strip of ground missing all along a rim (the cut made wider than the wall).

## Sequencing

One step that builds and leaves the tree green; it cannot run in parallel with another plan that edits `render/terrain_mesh.*`.

1. `terrain_mesh.cpp`: apply the probe hunk as given in Design, add Doxygen to the new functions and constants' comments per GUIDELINES, delete the `// ISSUE 26-08-03-00` line that stood above the old `emitClippedCell` if the hunk left it. `terrain_mesh.hpp`: the header comment and `buildTerrainChunks` Doxygen. Delete `docs/issues/nit-26-11-04-01-terrain-clip-sliver-threshold.md`. One commit.

The test-file edits named in the test contract are the tester's and land after step 1; until then `terrain_mesh_test.cc` keeps its `// ISSUE 26-11-04-01` comment, so `check_docs_refs.py --check` is expected to pass only once the tester's commit is in.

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
