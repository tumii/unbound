# PLAN-void-span-render: a void z-span region draws as an open cut with floor, ceiling and walls where rock is

Status: ready
Requires: `PLAN-void-span-walls.md` merged (plan 1 of 4; it edits the same `volume_sample.cpp`).
Pair: high
Backlog source: docs/backlog/MAJOR2-structure-terrain-carve.md, "What is missing" item 1; plan 2 of 4 (1: `PLAN-void-span-walls.md`, 3: `PLAN-structure-carve-key.md`, 4: `PLAN-tutorial-sw-carve.md`)
Concept sources: none (no guidance CSV row covers map geometry or the terrain renderer; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A `k_void` `k_z_span` region removes terrain in the simulation (`solidIntervals`), but the 3D view draws the terrain through it and extrudes its walls over the whole span.
After this plan the 3D mesh of such a region is what the simulation has: the terrain is cut where its surface lies inside the span, the walls stand only where rock stands outside, and the flat floor and ceiling the cut leaves are drawn.
This is what lets a building carve its own site (plan 3) and closes issue 26-10-26-16.

## Scope

- In:
  - `regionBoundaryLoop` resamples a `k_void` `k_z_span` loop against every layer and at the span's two heights.
  - `buildLayerClips` gives every layer a span clip per such region; `drawnAt` ignores them; a new `drawnAtHeight` applies them.
  - `buildTerrainChunks` cuts each layer along the loop and along the lines where its surface crosses the span's bottom and top.
  - `emitRegionFaces` clips such a region's walls to the rock outside and emits its floor and ceiling caps.
  - Issue 26-10-26-16 closed: its file and every code link deleted.
- Out (non-goals and follow-ups):
  - `k_void` `k_layer_offset` regions: unchanged (walls over the full span, no cut). No shipped map has one. Follow-up if one is ever authored.
  - `k_solid` regions of any extent: unchanged.
  - The 2D slice view (`render:slice_ground`), the minimap and the overview: they read `solidIntervals` / `topSurfaceHeight` and already show a carve.
  - A second region's boundary crossing a carve's interior: caps and walls are decided per piece at one probe point (stated in the API sketch); no extra splitting.
  - Any bake or manifest change (plan 3).

## Current state

Read at `43dc807`.

- `world/volume_sample.cpp` `regionBoundaryLoop` (1361): builds the base loop, then `resampleLoop` inserts a vertex at every `triangleEdgeCrossings` parameter of `spanLayers(r)`; `spanLayers` returns no layer for `k_z_span` (1222-1232), so such a loop holds only the base vertices (a polygon's corners, a circle's 300 mm chords). `pushLoopVertex` (1111) resolves each vertex's span.
- `render/layer_clip.cpp` `buildLayerClips` (11): a region clips layers `base_layer` and `base_layer + 1` only when it is a shaft (`k_void` and `k_layer_gap`) or a bounded pair's footprint; every other region is skipped (line 16). `drawnAt` (56) has no height.
- `render/terrain_mesh.cpp`:
  - `buildCellSegments` (324) lists per cell the loop segments within 0.1 mm; `emitClippedCell` (375) splits the cell's two triangles by those segments (`splitPiece`, 285, splits a convex piece by an infinite line) and keeps a piece when `drawnAt` holds at its vertex average.
  - `carve_near` (581) is true in a cell whose corners list a `k_void` region other than `k_layer_gap` in the region index; there the hidden-face rule is the fallback (all four corners within 0.1 mm of the layer directly below).
  - A cell without marked segments is drawn whole or not at all by `drawnAt` at its centre (752-776).
- `render/region_wall_faces.cpp` `emitRegionFaces` (203): one quad per loop segment over `[z_bottom_mm, z_top_mm]` of its two vertices; caps only for `k_solid` (`needsCap`, 126), fanned from the loop's centroid (`emitCap`, 163).
- `render/region_wall_mesh.cpp` and `styled_region_wall_mesh.cpp` call `emitRegionFaces` per region and turn quads and triangles into vertices; the terrain renderer draws region walls and caps with back faces culled (`pipe_walls`, `terrain_renderer.cpp:250`; `structure_renderer.cpp:240` for styled ones).
- `render/spawn_zone_mesh.cpp:23` builds a `k_solid` `k_z_span` carrier and relies on its loop not being resampled. Solid loops stay unresampled in this plan.
- No shipped map has a `k_void` `k_z_span` region (`grep -c '"void"'` against `z_span` over `maps/*_source/*.json`: the tutorial's 37 z-span regions are all solid). Issue 26-10-26-16 still describes the crater as a void circle; that is no longer so.
- `solidIntervals` tags the bounds a void leaves with the region's `FaceId` (`makeRegionBound`, `subtractSpan`, volume_sample.cpp 442-470, 542): the floor under a void is an interval's `upper` with `face == {k_region, index}` and `normal_z == 1`, the ceiling over it a `lower` with `normal_z == -1`.

## Design

Modules: `world` (`:volume_sample`, one function's behaviour and Doxygen) and `render` (`:layer_clip`, `:terrain_mesh`, `:region_wall_faces`). No new target, no new dependency edge, no thread, config, wire or map-format change.

Terms used below, for a `k_void` `k_z_span` region R: `zlo = min(z_min_mm, z_max_mm)`, `zhi = max(...)`, P the polygon of R's loop vertices.

### 1. Loop (`world/volume_sample.cpp`)

For a `k_void` `k_z_span` region `spanLayers` returns every layer index whose grid has layer 0's size. `resampleLoop` then inserts the lattice and diagonal crossings of all of them, as it does for a `k_layer_gap` loop today.
A second pass inserts, on each segment of the resampled loop and for each of those layers, a vertex where the layer's height along the segment (linear between the two ends, `layerSurfaceAt` there) crosses `zlo` or `zhi` strictly inside the segment (both ends more than 1e-6 mm off the height, on opposite sides).
Every vertex keeps `z_bottom_mm = zlo`, `z_top_mm = zhi`. A `k_solid` `k_z_span` loop and every `k_layer_offset` loop are unchanged.

### 2. Clips (`render/layer_clip`)

`LayerClip` gains `bool span`. For every `k_void` `k_z_span` region with a loop of at least 4 vertices, `buildLayerClips` appends one clip with `span = true` to every layer's list, after that layer's shaft and footprint clips, in region order.
`drawnAt` and every existing reader skip span clips. `drawnAtHeight` is `drawnAt` and, in addition, false inside a span clip's polygon when the height lies strictly between that region's `zlo` and `zhi`.

### 3. Terrain (`render/terrain_mesh.cpp`)

- `buildCellSegments` runs over all clips of a layer, span clips included, so a span loop's segments mark cells and split pieces as shaft loops do.
- A cell is span-touched when a span clip's segment marks it or its centre lies inside a span clip's polygon. In a span-touched cell the hidden-face rule is the fallback rule (as under `carve_near` today).
- A span-touched cell with no marked segment: when all four corner heights lie strictly between `zlo` and `zhi` of a span clip containing the centre, it draws nothing; when for every span clip containing the centre all four are `<= zlo` or all four are `>= zhi`, it draws whole on the lattice vertices; otherwise it goes through `emitClippedCell` with an empty segment list.
- `emitClippedCell`, after the loop-segment splits: each piece whose vertex average lies inside a span clip's polygon is split again by the two lines on which its terrain triangle's plane has height `zlo` and `zhi` (`splitPiece` with two points of that line; a triangle whose plane is level is not split). A piece is then kept when `drawnAtHeight` holds at its vertex average with the triangle's interpolated height there.
- Vertices of kept pieces follow today's three classes (lattice vertex, loop vertex, point on the terrain triangle); a vertex on a `zlo` or `zhi` line is of the third class.

### 4. Walls and caps (`render/region_wall_faces.cpp`)

For a `k_void` `k_z_span` region, `emitRegionFaces` replaces the full-span quad of each loop segment by the quads of the rock outside it, and appends caps:

- Rock outside a segment a to b: `solidIntervals` at the plan point 1 mm outside the segment's midpoint (along the segment's outward perpendicular; `k_wall_side_probe_mm`). Each interval gives a lower and an upper height at a and at b: a bound whose face is a layer takes `layerSurfaceAt` of that layer at the vertex, any other bound its probed height at both ends, an unbounded side minus or plus infinity. Clamped to `[zlo, zhi]` at each end, an interval with height at one end or both emits one `WallQuad` (corners coincide at an end without height), facing inward.
  Because plan section 1 put a vertex at every crossing of `zlo` and `zhi`, a clamped bound is linear along the segment.
- Caps: for every grid cell of layer 0 that P's bounds overlap, the cell's square is cut to P (split by the loop segments within the cell, pieces kept whose vertex average lies inside P), then split by every same-grid layer's diagonal in that cell and by each such layer's `zlo` line (floor) or `zhi` line (ceiling) in each of its two triangles. A piece with plan twice-area above 1 mm^2 emits floor triangles at `zlo` when `solidIntervals` at its vertex average has an `upper` bound with `face == {k_region, index of R}`, and ceiling triangles at `zhi` when it has such a `lower` bound.
  Floor and ceiling are built in two separate passes (their split lines differ). Pieces are convex; each is fanned from its first vertex.

Both wall builders receive the caps through `RegionFaces::triangles` and need no change.

Numbers: `k_wall_side_probe_mm` 1.0 (exists), `k_min_clip_area2_mm2` 1.0 (exists, terrain_mesh.cpp; the cap pass uses the same value, so move the constant to `layer_clip.hpp` as `k_min_clip_area2_mm2` and include it from both), arc length 300 mm (exists).

### Public API sketch

`world/volume_sample.hpp`, `regionBoundaryLoop`: replace the sentence "A k_z_span loop is never resampled: it holds exactly the base vertices." and extend the resampling paragraph:

```cpp
///   Resampling: the span of a k_layer_gap region follows layers base_layer and base_layer + 1,
///   that of a k_layer_offset region layer base_layer. A k_void k_z_span region follows every
///   layer whose grid has layer 0's size (its walls end at layer surfaces); a k_solid k_z_span
///   region follows no layer and its loop holds exactly the base vertices.
///   [existing text on lattice lines and diagonals, unchanged]
///   A k_void k_z_span loop gets one more kind of vertex: on a segment between two vertices of
///   the loop resampled as above, at each point where a followed layer's height along the segment
///   (linear between layerSurfaceAt at its two ends) equals min(z_min_mm, z_max_mm) or
///   max(z_min_mm, z_max_mm), provided the two ends lie on opposite sides of that height, each
///   more than 1e-6 mm from it. So between two consecutive vertices of such a loop every followed
///   layer is one plane that stays on one side of each of the span's two heights. Every vertex of
///   such a loop has z_bottom_mm == min(z_min_mm, z_max_mm) and z_top_mm == max(...).
```

`render/layer_clip.hpp`:

```cpp
struct LayerClip {
    // existing members
    /// \brief A k_void k_z_span region: cuts the layer only where its surface lies strictly
    ///   inside the region's z span. Never set together with `keep`.
    bool span = false;
};

/// \brief Plan twice-area in mm^2 at or below which a clipped terrain piece, terrain triangle or
///   cap piece is not drawn.
inline constexpr double k_min_clip_area2_mm2 = 1.0;

/// \brief The clips of every layer of `map`, indexed by layer.
/// \detail [existing text for shafts and footprints, which never have `span`.] In addition every
///   k_void k_z_span region whose `regionBoundaryLoop(map, region, arc_length_mm)` has at least 4
///   vertices gives EVERY layer one clip with `span == true` and `keep == false`, appended after
///   that layer's shaft and footprint clips, in `map.regions` order. Pure.
[[nodiscard]] std::vector<std::vector<LayerClip>> buildLayerClips(GameMap const& map,
                                                                  double arc_length_mm);

/// \brief [existing brief.] Clips with `span == true` are ignored: the result is what it would be
///   without them.
[[nodiscard]] bool drawnAt(std::vector<LayerClip> const& clips, bool bounded, double x, double y);

/// \brief Whether a layer with `clips` draws at plan point (`x`, `y`) where its surface has
///   height `z_mm`.
/// \detail `drawnAt(clips, bounded, x, y)`, and not inside (pointInLoop) any clip with
///   `span == true` whose region has min(z_min_mm, z_max_mm) < z_mm < max(z_min_mm, z_max_mm).
///   A height equal to either end of the span draws. A point on a polygon's edge may go either
///   way.
/// \pre Every clip's `region` points to a live Region.
[[nodiscard]] bool drawnAtHeight(std::vector<LayerClip> const& clips, bool bounded, double x,
                                 double y, double z_mm);
```

`render/terrain_mesh.hpp`, `buildTerrainChunks`, a new paragraph after "Region clipping" (and delete the header comment's ISSUE 26-10-26-16 block, lines 59-65, keeping one sentence that region clipping is stated on `buildTerrainChunks`):

```cpp
///   Span cut. Every k_void k_z_span region with a loop (`buildLayerClips`' span clips) cuts
///   every layer: inside the polygon of its loop vertices a layer draws only where its surface
///   height h (the height of the cell's terrain triangle there) satisfies h <= zlo or h >= zhi,
///   with zlo and zhi the smaller and larger of z_min_mm and z_max_mm. The drawn area of a layer
///   is the Region clipping area minus, per such region, the part of its polygon where
///   zlo < h < zhi. All statements of "On a clipped layer" hold for this drawn area, with "loop
///   segment" covering span loops and with one more vertex kind: a point on a terrain triangle
///   where its height is zlo or zhi (third class, height within 0.01 mm of that value).
///   So the cut edge follows the region's loop where the surface outside is inside the span, and
///   inside the loop it follows the lines of height zlo and zhi; the mesh does not depend on zhi
///   as long as zhi lies above every layer height inside the polygon and on its loop.
///   A cell that a span loop segment comes within 0.1 mm of, or whose centre lies inside a span
///   polygon, uses the second hidden-face rule (corners within 0.1 mm of the layer directly
///   below).
```

`render/region_wall_faces.hpp`:

```cpp
/// \brief One cap triangle, wound CCW seen from the cap's normal (0, 0, nz).
/// \detail For a k_solid region's fan, corner 0 is the loop's centroid and 1-2 the boundary
///   edge. For a k_void k_z_span region's floor or ceiling the corners are any three points of
///   the cap.
struct CapTriangle { /* unchanged */ };

/// \brief [existing brief and detail for every other region.]
/// \pre [existing.] For a k_void k_z_span region: `region` is an element of `map.regions`,
///   `buildRegionIndex` has run, and `loop` is `regionBoundaryLoop(map, region, arc)`.
/// \detail [existing text.]
///   A k_void k_z_span region (zlo, zhi as its smaller and larger z) emits instead:
///   - Walls. For each loop segment a -> b longer than 1e-6 mm, the rock outside it is
///     `solidIntervals` at the plan point 1 mm from the segment's midpoint on the side away
///     from the polygon. Each interval is taken with these heights at a and at b: a bound whose
///     face is a layer has `layerSurfaceAt` of that layer at the vertex; a bound whose face is a
///     region has the probed height at both; a missing bound is unbounded. Each height is clamped
///     to [zlo, zhi]. An interval whose clamped top exceeds its clamped bottom at a or at b emits
///     one WallQuad with those four heights (two coinciding corners at an end where it does
///     not), wound and facing as a k_void wall. Intervals are emitted bottom to top, segments in
///     loop order. So a wall stands exactly where rock stands outside the loop within the span:
///     none in open air, its top at the terrain's height at each rim vertex, and the faces do not
///     depend on zhi while zhi lies above every layer on the loop.
///   - Caps, after all walls: floor triangles at z == zlo with nz == +1, then ceiling triangles
///     at z == zhi with nz == -1. Per grid cell of layer 0 the polygon overlaps, the part of the
///     cell inside the polygon is split by the terrain diagonal of every layer with layer 0's
///     grid size and by the line on each of that layer's two triangles where its height is zlo
///     (floor pass) or zhi (ceiling pass). A piece with plan twice-area above
///     `k_min_clip_area2_mm2` is emitted when `solidIntervals` at its vertex average has an
///     `upper` bound (floor) or a `lower` bound (ceiling) whose face is this region. So the floor
///     covers the polygon where the column below zlo is solid and this region opened it, and
///     nothing where the terrain already lay at or below zlo; total floor area equals that part
///     of the polygon's area within 1 mm^2 per piece.
///     A boundary of another region crossing the polygon is not a split line: a piece it crosses
///     is decided whole at its vertex average.
///   `pair_clips` is ignored for such a region.
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop,
                                          std::vector<LayerClip> const* pair_clips = nullptr);
```

`render/region_wall_mesh.hpp`: in the file comment and in `buildRegionWallMesh`'s `\detail`, state that a `k_void` `k_z_span` region contributes the walls, floor and ceiling of `emitRegionFaces`, floor facing up and ceiling facing down.

### Blast radius

| Header | Target | Dependents (`bazel query 'rdeps(//..., T)' \| wc -l`, of 1316) |
|---|---|---|
| `world/volume_sample.hpp` (Doxygen only) | `//src/unbound/world:volume_sample` | 357 |
| `render/layer_clip.hpp` | `//src/unbound/render:layer_clip` | 57 |
| `render/terrain_mesh.hpp` (Doxygen only) | `//src/unbound/render:terrain_mesh` | 51 |
| `render/region_wall_faces.hpp` (Doxygen only) | `//src/unbound/render:region_wall_faces` | 25 |

`volume_sample.hpp` is the hub: its edit and the `.cpp` change of section 1 are sequencing step 1, one commit, nothing else in it.
Expected size: 9 files (`volume_sample.hpp/.cpp`, `layer_clip.hpp/.cpp`, `terrain_mesh.hpp/.cpp`, `region_wall_faces.hpp/.cpp`, `region_wall_mesh.hpp`), the issue file, 2 modules, about 130 coder turns. The geometry is the cost, hence `Pair: high`.

### Derived data

- Baked maps: none changes (no shipped map has a `k_void` `k_z_span` region; solid and layer-offset loops are untouched).
- Kernel hash, snapshot version, replays: untouched (`regionBoundaryLoop` is not read by the simulation: `grep -rn regionBoundaryLoop src/unbound/physics src/unbound/server` is empty; the only non-render user is `world/volume_sample.cpp` itself).
- Existing tests that pin the old loop: `world/volume_sample_test.cc` and `world/polygon_loop_winding_test.cc` may assert that a void z-span loop holds only base vertices; the tester adapts those cases to the new contract.
- STATUS "Maps, world, editor, tools": the sentence "`k_z_span` loops are not" (resampled) becomes false for void ones; the orchestrator rewrites it.

## Acceptance criteria

- `regionBoundaryLoop` of a `k_solid` `k_z_span` region and of any `k_layer_gap` or `k_layer_offset` region returns what it returned before (existing tests for those pass unchanged).
- On a map with one sloped layer and a void z-span polygon whose `zhi` lies above the terrain: `buildTerrainChunks` emits no triangle inside the polygon where the terrain is above `zlo`; `buildRegionWallMesh` has wall vertices only at heights between `zlo` and the terrain's height at their plan point; floor triangles cover the part of the polygon where the terrain is above `zlo`.
- The terrain chunks and the region wall mesh of that map are identical for `zhi` 0.5 m and 40 m above the highest terrain sample.
- A void z-span region over terrain that lies entirely below `zlo` changes nothing: terrain chunks equal those of the map without the region, and the region contributes no wall and no cap.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
- `docs/issues/low-26-10-26-16-z-span-void-render-cut.md` is deleted and `grep -rn '26-10-26-16' src docs/issues` is empty.

## Test contract

Fixtures are hand-built `GameMap`s (`testing/map_fixtures.hpp` style: `buildLayer`, a polygon in `region_points`, `buildRegionIndex`). Heights and sizes are the tester's choice; assert relations.

- `regionBoundaryLoop`, void z-span:
  - classes: flat layer (only lattice vertices added), sloped layer crossing neither height, sloped layer crossing `zlo` on an edge, crossing `zhi`, two layers with different diagonals, a layer with another grid size (not followed), circle and polygon shapes, `z_min_mm > z_max_mm` swapped.
  - assert: loop closed and counter-clockwise; every vertex's span is `[zlo, zhi]`; between consecutive vertices each followed layer's height at the midpoint equals the mean of its end heights (one plane) and does not cross `zlo` or `zhi`; a solid z-span loop of the same shape holds exactly its base vertices.
  - boundary: a layer exactly at `zlo` along a whole edge adds no crossing vertex.
- `buildLayerClips`: a void z-span region gives every layer a `span` clip after the others; a solid z-span or void layer-offset region gives none; an unresolvable loop (`z_min_mm == z_max_mm`) gives none.
- `drawnAt` equals its value with span clips removed. `drawnAtHeight`: inside the polygon with height strictly inside the span is false; at `zlo`, at `zhi`, below, above, and outside the polygon it equals `drawnAt`; one unit inside and outside each end (`zlo + 1`, `zlo - 1` mm).
- `buildTerrainChunks`: the acceptance scenarios, plus a terrain that dips below `zlo` inside the polygon (triangles remain there, none where it is above), a terrain rising above `zhi` inside the polygon (triangles remain there), a polygon inside one cell, a multi-layer map whose layers coincide (no layer draws inside the cut). Assert area sums and "no triangle centroid in the cut area", winding, and that every rim loop vertex with terrain above `zlo` outside has a terrain vertex at its plan position.
- `emitRegionFaces` / `buildRegionWallMesh`: wall top equals `layerSurfaceAt` at each loop vertex where the terrain lies inside the span; no quad on a segment whose outside terrain is at or below `zlo`; every quad faces inward; floor area; no ceiling when `zhi` is above the terrain; a ceiling of the right area when the terrain rises above `zhi`; each cap triangle's winding matches its `nz`.
- Smoke: the sloped-pit map through `buildTerrainChunks` and `buildRegionWallMesh` together: every boundary edge of the floor cap lies on a wall quad's bottom edge or on a terrain vertex line within 0.1 mm (no gap between floor, wall and terrain).
- Must not be tested: vertex counts, triangle counts, emission order beyond what the Doxygen states, the 300 mm arc length, the probe distance, exact float positions of split points.

## Playtest steps

None in this plan: no shipped map shows the change. Plan 3's steps cover it on `carve_slope`.

## Sequencing

1. `world/volume_sample.cpp` and `.hpp`: `spanLayers` for a void z-span region, the crossing pass, the Doxygen. Builds and passes alone except for tests that pin an unresampled void z-span loop (name them in the commit message for the tester).
2. `render/layer_clip.hpp/.cpp`: `LayerClip::span`, `k_min_clip_area2_mm2`, `buildLayerClips`, `drawnAt` skipping span clips, `drawnAtHeight`. Every existing reader of a clip list that iterates loops (`buildCellSegments`, `crossingParams` in `region_wall_faces.cpp`) skips `span` clips in this step, so behaviour is unchanged and the tree is green.
3. `render/terrain_mesh.cpp/.hpp`: span-touched cells, the contour split, `drawnAtHeight`; delete the ISSUE block in the header comment.
4. `render/region_wall_faces.cpp/.hpp`, `region_wall_mesh.hpp`: walls against rock, caps.
5. Delete the issue file and its remaining links.

Steps 2 to 4 touch only `render`; no other plan may edit `terrain_mesh.cpp`, `layer_clip.*` or `region_wall_faces.*` in parallel. Plan 3 can be coded in parallel after step 1 (disjoint files), but its scene shot needs this plan merged.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [ ] Geometric premises carry a probe result. Not established: the contour split and the cap pass were not run on a scratch tree; the plan rests on `splitPiece`'s contract and on `solidIntervals` tagging a void's bounds with the region (read, not measured). The acceptance scenarios are the measurement.
- [x] Playtest and issue IDs are free or exist; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; the hub-header edit is a step of its own; the plan fits the size limit (at its upper end).
- [x] Simulation invariants hold (no sim code changes).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
