# PLAN-layer-pair-render: draw a bounded layer pair only inside its footprints

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (sixth of its parts: "Render: both layers are clipped at the extent's boundary with the clip that `k_layer_gap` regions already use")
Concept sources: none (no guidance CSV row covers map rendering; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The terrain mesh draws the two layers of a bounded pair (`MapLayer::pair_bounded`) only inside the pair's footprint regions, cut along the same boundary loops the footprint walls are extruded from, and never reads the pair's samples that no footprint uses.
Today both layers are drawn over the whole map, so a bounded pair is simulated correctly but shows stray terrain (and whatever its unauthored samples hold) outside its footprints.

## Scope

- In:
  - `buildTerrainChunks`: both layers of a bounded pair are clipped to the union of the pair's footprint loop polygons; a bounded pair without a usable footprint loop draws nothing; lattice vertices of those layers are emitted only for samples in use.
  - `heightRangeMm` (shading palette) and `maxTerrainHeightMm` (follow camera) skip the samples of a bounded pair that are not in use.
  - A new leaf header `world/layer_pair.hpp` with the three predicates the above needs; the bake's private `pairSampleMatters` is replaced by the shared one.
- Out (non-goals and follow-ups):
  - The skip rule "draw a layer face only where it bounds the merged solid" (`shared_with_below` in `terrain_mesh.cpp`) is the next plan of this draft. Until then: a layer above a bounded pair is compared with the pair's upper layer even where the pair is absent, and a ground layer under coincident rock is still meshed. No planned map has a layer above a bounded pair.
  - Footprint walls are not changed: `buildRegionWallMesh` and the styled wall mesh already extrude every solid layer-gap region's loop from layer i to layer i + 1. A wall stretch that lies inside another footprint of the same pair, or inside a shaft, is still drawn (hidden in rock in the first case, visible across the shaft in the second); a shaft's wall outside every footprint is still drawn. These are authoring mistakes today; handling them belongs to the skip-rule plan.
  - Residual T-junctions (issue 26-11-09-12): on oblique and round footprints about 1 in 100 exposed loop vertices gets no terrain vertex, the same class the shaft clip has. Not fixed here.
  - `world/jet_clearance.cpp` reads raw samples of every layer for a conservative envelope; unauthored samples can only make it more conservative. Unchanged.
  - Layer-0 readers (issue 26-10-11-14), the overview and the tutorial director: the top-exposed-surface plan.
  - No shipped map gets the flag here; the tutorial and rabbit_hole ports follow.
  - `world/volume_sample.cpp` keeps its private `isPairFootprint` and `pairPresentAt`: that file is part of `//src/unbound/world`, which the new leaf target depends on, so it cannot include the leaf header. Follow-up for the developer: `//src/unbound/world` mixes data (`map_data.hpp`, `region.hpp`) and algorithms (`volume_sample.*`) in one target; splitting it would let the sim and the leaf share one predicate.

## Current state

- `src/unbound/world/map_data.hpp` `MapLayer::pair_bounded`: honoured on an odd layer i with a layer i + 1; the pair's footprint regions are the regions with `sign k_solid`, `extent k_layer_gap`, `base_layer == i`. `buildRegionIndex` lists a region at lattice vertex (ix, iy) of layer 0's grid when its AABB overlaps the vertex's square (half side half a cell) and, for an interior vertex, its shape reaches that square; a superset of exact overlap.
- `src/unbound/world/volume_sample.cpp`: `isPairFootprint` and `pairPresentAt` (anonymous namespace) apply the flag in `buildBaseParity`, `solidWorkIntervals`, `pointInLayerParity`. `regionBoundaryLoop` returns the same loop for a footprint region whether or not the flag is set.
- `src/unbound/world/map_compile_lib.cpp`: `pairSampleMatters(map, ceiling_layer, ix, iy)` (anonymous namespace, above `validateLayerOrder`) is true when a lattice vertex in the sample's 3x3 neighbourhood lists a solid layer-gap region with that base layer; `validateLayerOrder` calls it once. `bakeMap` rejects a map whose layers differ in grid size from layer 0 and a bounded layer without a footprint region.
- `src/unbound/render/terrain_mesh.cpp`:
  - `buildLayerClips` makes a `LayerClip` (region, closed loop at `k_region_arc_length_mm` = 300, plan bounds) for every `k_void` `k_layer_gap` region with a layer above, on layers `base_layer` and `base_layer + 1`.
  - `buildTerrainChunks`, per layer: emits a lattice vertex for every finite non-hole sample; per cell, drops it when all four corners coincide with the layer below (`shared_with_below`); a cell no loop segment marks is dropped when its centre is `insideAnyClip`, else drawn whole; a marked cell goes through `emitClippedCell`, which splits the two terrain triangles along the marked segments and drops each piece whose vertex average is `insideAnyClip`.
  - `heightRangeMm` takes min and max over every finite sample of every layer.
- `src/unbound/render/region_wall_mesh.cpp`, `styled_region_wall_mesh.cpp`, `region_wall_faces.cpp` (`emitRegionFaces`): every region's loop becomes wall quads; a solid layer-gap region gets walls facing outward and no caps. So a footprint's border wall is already drawn.
- `src/unbound/shell/follow_camera_pose.cpp` `maxTerrainHeightMm`: max over every non-NaN sample of every layer, floor 0. Its target `//src/unbound/shell:follow_camera_pose` depends on `//src/unbound/world`.
- `scripts/dependency_rules.txt` allows `render:terrain_mesh -> world` and `shell -> world` (package level), so the new target in `world` needs no new rule.
- No shipped map carries the flag (the manifest key `bounded` exists; no source uses it).

## Design

New leaf target in `world`, then one render file, one shell function and a call-site swap in the bake. No sim, wire, config, thread or `.fpsmap` change.

Take the implementation from probe 1's patch; it holds the leaf target and every `terrain_mesh.cpp` edit, and compiled without a fix:

```sh
git apply --exclude='src/unbound/render/bounded_clip_probe_test.cc' /ai/unbound/generated/probe/layer-pair-render-1/probe.patch
```

Then remove the `bounded_clip_probe_test` target the patch added to `src/unbound/render/BUILD.bazel`, replace the leaf header's Doxygen by the sketch below, and add what the patch does not hold (items 3, 4 and the Doxygen). If a hunk no longer applies, the edits are:

1. `src/unbound/world/layer_pair.hpp` / `.cpp`, target `//src/unbound/world:layer_pair` (`deps = [":world"]`, public): `boundedPairCeiling`, `isBoundedPairFootprint`, `pairSampleInUse` as in the sketch.
2. `src/unbound/render/terrain_mesh.cpp` (target gains the dep `//src/unbound/world:layer_pair`):
   - `LayerClip` gains `bool keep = false;` as its last member: the loop of a bounded pair's footprint.
   - `buildLayerClips` takes a region when it is a shaft (`k_void`, `k_layer_gap`) or `isBoundedPairFootprint`; the latter sets `keep`.
   - `drawnAt(clips, bounded, x, y)` replaces `insideAnyClip` (delete it): false inside any shaft polygon; otherwise true for an unbounded layer, and for a bounded one true only inside at least one keep polygon. Both callers (the unmarked-cell centre test and the piece test in `emitClippedCell`, which gains a `bool bounded` parameter) draw when it is true.
   - `buildTerrainChunks`, per layer: `pair_ceiling = boundedPairCeiling(map, li)`; a bounded layer with no clips is skipped; a lattice sample of a bounded layer emits a vertex only when `pairSampleInUse(map, *pair_ceiling, ix, iy)`.
   - `heightRangeMm` skips a bounded layer's samples that are not in use.
   Segment marking, splitting, on-edge vertex insertion and the sliver thresholds are untouched: keep loops go through them like shaft loops.
3. `src/unbound/shell/follow_camera_pose.cpp` `maxTerrainHeightMm`: the same skip as `heightRangeMm` (index `i` of a layer is sample `(i % grid_width, i / grid_width)`); target gains the dep `//src/unbound/world:layer_pair`.
4. `src/unbound/world/map_compile_lib.cpp`: delete `pairSampleMatters`; `validateLayerOrder` calls `pairSampleInUse` (same arguments); its Doxygen names the new function; `map_compile_lib` gains the dep `:layer_pair`. Inside `validateLayerOrder` the call is reached only for a flagged odd layer with a layer above, where the two predicates agree, so no bake changes.

Why a sample-in-use rule and not "inside a footprint": a cell a footprint touches is drawn in part, and its triangles interpolate all four corner samples, so every corner of a touched cell must be emitted, and nothing beyond may be read (the bake lets those hold anything). The 3x3 rule over the region index is the bake's own rule for which samples must be authored, so render reads exactly what the bake checked.

Why the loop polygon and not the analytic shape: the wall is extruded from the loop, so cutting the terrain along the same polygon keeps wall rim and terrain edge on shared vertices. The sim uses the analytic shape; a circle's chord polygon lies up to 1.6 mm inside it at 300 mm arc length and 7 m radius (chord squared over eight radii), the same difference shafts have today.

Numbers: none new.

Probe `generated/probe/layer-pair-render-1/` (BASE `806916ca868fa66bcd0d224074ee468525051c9d`; no fix to the supplied code; sanity passed: with the flag off layers 1 and 2 draw 2048 triangles each and the height range reaches the unauthored 20 000 mm; `terrain_clip_test`, `terrain_mesh_test`, `region_wall_mesh_test` pass unchanged). Fixture: 33 x 33 samples at 2 m, hilly ground, pair 1-2 authored within three cells of the footprints' boxes and deliberately wrong beyond (underside 500 mm, top 20 000 mm). Cases: square off the lattice, square on lattice lines, circle, wall, oblique square, two overlapping footprints, two disjoint ones, a shaft inside a footprint, a shaft across a footprint's border, a bounded pair without footprint. Each layer checked at about 105 600 plan points against the loop polygons:
- Every flagged case, layers 1 and 2: 0 points expected but not covered, 0 covered but not expected, 0 covered twice, 0 emitted vertices from unauthored samples. Layer 0 always draws all 2048 triangles.
- Height range maximum 6500 mm in every flagged case (the authored top), 200 mm for the pair without footprint.
- Bounded pair without footprint: no triangle on layers 1 and 2.
- Exposed loop vertices with a terrain vertex within 0.01 mm in plan and 0.05 mm in height: all of them for the two axis-aligned squares and for layer 1 of the overlapping case and layer 2 of the shaft-inside case; 20 of 2482 missing over all cases, each on a cell diagonal (issue 26-11-09-12's class), worst case 6 of 214 for the shaft across the border.

### Public API sketch

`src/unbound/world/layer_pair.hpp` (new; includes `map_data.hpp`, `region.hpp`; namespace `unbound`):

```cpp
/// \brief The ceiling layer of the bounded pair that `layer` belongs to, or nothing.
/// \detail A bounded pair is an odd layer i with `pair_bounded` set and a layer i + 1 above it,
///   together with that layer i + 1. Returns i for both; nothing for layer 0, for a layer of an
///   unflagged pair, for a flagged even layer, for a flagged top layer and for an index that is
///   not a layer. Pure.
[[nodiscard]] std::optional<std::size_t> boundedPairCeiling(GameMap const& map, std::size_t layer);

/// \brief Whether `region` is a footprint region of a bounded pair: sign k_solid, extent
///   k_layer_gap, and `boundedPairCeiling(map, region.base_layer) == region.base_layer`.
/// \detail The regions MapLayer::pair_bounded names. Shape and style do not matter. Pure.
[[nodiscard]] bool isBoundedPairFootprint(GameMap const& map, Region const& region);

/// \brief Whether grid sample (`ix`, `iy`) is in use by the bounded pair whose ceiling layer is
///   `ceiling_layer`: the samples of the pair's two layers that carry meaning.
/// \detail True when a lattice vertex in the sample's 3x3 neighbourhood (itself and its up to
///   eight neighbours on layer 0's grid) lists a footprint region of that pair in the map's
///   region index. Consequences a caller may rely on:
///   - every corner sample of a grid cell that a footprint's plan shape touches is in use;
///   - a sample more than two cells away, in x or in y, from the bounding box of every footprint
///     of the pair is not in use;
///   - between those, either.
///   False for every sample when `ceiling_layer` is not the ceiling of a bounded pair, when the
///   pair has no footprint region, or when the map has no layers. Pure.
/// \pre `buildRegionIndex` has run since the regions last changed; `ix` and `iy` are below layer
///   0's `grid_width` and `grid_height`.
[[nodiscard]] bool pairSampleInUse(GameMap const& map, std::size_t ceiling_layer, std::uint32_t ix,
                                   std::uint32_t iy);
```

`src/unbound/render/terrain_mesh.hpp`, `buildTerrainChunks`: replace the first sentence of "Region clipping" and add the bounded rule; the four bullets stay, with "clip polygon" read as below.

```cpp
///   Region clipping. A region gives a layer a cut polygon when `base_layer + 1` is a layer, the
///   layer is `base_layer` or `base_layer + 1`, `regionBoundaryLoop(map, region, 300.0)` is not
///   empty, and the region is either a shaft (k_void and k_layer_gap) or a footprint of a bounded
///   pair (`isBoundedPairFootprint`). The polygon is that of the loop's vertices (a circle's
///   chord polygon, not the circle). The drawn area of a layer is: for a layer outside every
///   bounded pair, everything outside every shaft polygon; for a layer of a bounded pair
///   (`boundedPairCeiling`), the union of its footprint polygons minus every shaft polygon, and
///   nothing at all when it has no footprint polygon. Shafts and footprints are both "clip
///   polygons" below; "outside the drawn area" replaces "inside a clip polygon".
///
///   A layer of a bounded pair reads only its samples in use (`pairSampleInUse`): no vertex is
///   emitted for any other sample, whatever it holds.
/// \pre Every layer of a bounded pair has layer 0's grid size, and `buildRegionIndex` has run.
```

Bullets, reworded: "No emitted triangle overlaps the area outside the layer's drawn area, and the emitted triangles of the cells that draw cover those cells' part of the drawn area, except for dropped slivers ..."; "A cell that no loop segment comes within 0.1 mm of is drawn exactly as on an unclipped layer ... when its centre lies in the drawn area, and not at all otherwise." The vertex bullet is unchanged.

`heightRangeMm`:

```cpp
/// \detail Non-finite heights (`k_hole` cells) are skipped, and so is every sample of a bounded
///   pair's two layers that is not in use (`pairSampleInUse`), so neither a hole nor an unauthored
///   sample can move the range; a map with no counted sample yields `{0, 0}`.
/// \pre As buildTerrainChunks.
```

`src/unbound/shell/follow_camera_pose.hpp`, `maxTerrainHeightMm`:

```cpp
/// \brief The highest terrain height of any layer of `map` in mm; 0 for a map without counted
///   heights, and never below 0. NaN holes and the samples of a bounded pair that are not in use
///   (`pairSampleInUse`) are not counted. Pure.
/// \pre `buildRegionIndex` has run on `map`.
```

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/layer_pair.hpp` (new) | `//src/unbound/world:layer_pair` (new) | 0 before this plan | new leaf |
| `render/terrain_mesh.hpp` | `//src/unbound/render:terrain_mesh` | 44 | Doxygen only |
| `shell/follow_camera_pose.hpp` | `//src/unbound/shell:follow_camera_pose` | 8 | Doxygen only |
| `world/map_compile_lib.cpp` | `//src/unbound/world:map_compile_lib` | 118 (rebakes every map) | one call site, no header change |

`//src/unbound/world` (593 dependents) is not touched: no existing world header or source changes. Size: 3 new or changed files in `world`, 2 in `render`, 2 in `shell`, 3 BUILD files; about 50 coder turns. Three packages are touched, two of them by a few lines each around one leaf; a split would leave the leaf without a user.

### Derived data

- Baked maps: all rebake in step 4 (the tool changed); none changes content.
- Terrain meshes are built at map load; no shipped map has a bounded pair, so every shipped map's mesh, height range and camera height stay as they are.
- Kernel hash, snapshot and replay versions, `.fpsmap` layout: unchanged.
- `scripts/unused_deps_allow.txt`: no entry expected (each new dep is used by an include).
- STATUS for the orchestrator: "Maps, world, editor, tools" or the render section (a bounded pair is drawn only inside its footprints; palette and follow camera ignore its unused samples).

## Acceptance criteria

- On a map with a bounded pair, the terrain triangles of the pair's two layers cover the union of the footprint loop polygons minus shaft polygons and nothing else, for polygon, circle and wall footprints, overlapping and disjoint ones; every other layer's mesh is the same as without the flag.
- A bounded pair without a footprint region draws no triangle on its two layers.
- No emitted vertex of a bounded pair's layers comes from a sample that is not in use; `heightRangeMm` and `maxTerrainHeightMm` do not change when such samples are changed.
- With no layer flagged, `buildTerrainChunks`, `heightRangeMm` and `maxTerrainHeightMm` return what they return today for every map (the existing `terrain_clip_test`, `terrain_mesh_test`, `region_wall_mesh_test` and `follow_camera_pose_test` pass unchanged).
- `map_compile_lib.cpp` holds no `pairSampleMatters`; `validateLayerOrder` calls `pairSampleInUse`; `bazel build //maps:all_fpsmaps` succeeds and `//src/unbound/world:map_compile_bounded_test` passes unchanged.
- `render/BUILD.bazel` holds no `bounded_clip_probe_test`, and no file named `bounded_clip_probe_test.cc` exists.
- `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Maps built in memory as `world/layer_pair_bounded_test.cc` and `render/terrain_clip_test.cc` do (`map_fixtures_detail::buildLayer`, `initExtent`, `buildRegionIndex`); a bounded pair's samples beyond three cells from its footprints deliberately wrong (a recognisable low underside and high top).

`boundedPairCeiling`
- Classes: layer 0; the odd and the even layer of a flagged pair (both give the odd index); the layers of an unflagged pair; a flagged even layer; a flagged top layer (odd index, no layer above); two stacked pairs with one flagged; an index at and beyond the layer count; a map without layers.

`isBoundedPairFootprint`
- True only for solid + layer_gap + base layer that is a bounded pair's ceiling. False for: void, layer_offset, z_span on that base layer; a solid layer_gap region on an unflagged ceiling, on layer 0, on a flagged even layer, on the pair's upper layer, with `base_layer` beyond the layers. Each shape kind.
- Relation to the sim: for a map with one flagged pair, a column inside such a region's shape has the slab in `solidIntervals`, a column outside all of them does not.

`pairSampleInUse`
- For polygon, circle and wall footprints, with borders on and off lattice lines: every corner of every cell the shape touches is true; every sample more than two cells from the footprint's bounding box (in x or y) is false; do not pin the samples between.
- False everywhere for an unflagged ceiling, a pair without footprint, a void region alone, a footprint of another pair. Samples on the grid's border rows and columns included. The `\pre` violations are undefined; do not test them.

`buildTerrainChunks` (bounded pair)
- Coverage, by sampling plan points more than 1 mm from every loop polygon: a point is in exactly one triangle of the layer when it is in the drawn area, and in none otherwise. Classes: square footprint off the lattice and on lattice lines, circle, wall, oblique polygon, concave polygon, two overlapping footprints, two disjoint ones, a shaft inside a footprint, a shaft across a footprint's border, a footprint wholly inside one cell, a footprint reaching the map's border.
- Bounded pair without footprint: no chunk for either layer. Flag off with the same regions: mesh bit-identical to the map without the flag.
- The other layers (layer 0, and a second unflagged pair above) are bit-identical with the flag on and off.
- No emitted vertex has a height the unauthored samples hold; changing unauthored samples (to other finite values, to NaN) leaves the mesh bit-identical.
- Seam: on the axis-aligned square footprints, every footprint loop vertex has a terrain vertex of each layer within 0.01 mm in plan at that loop vertex's height for the layer (`z_bottom_mm` on the ceiling layer, `z_top_mm` on the upper one). On other shapes do not pin this (issue 26-11-09-12).
- Existing triangle properties (counter-clockwise, sliver threshold) hold on bounded layers too.

`heightRangeMm`, `maxTerrainHeightMm`
- With a bounded pair: equal to the range (maximum) over layer 0 and the pair's samples in use; unchanged when unauthored samples change; with the flag off the unauthored values count. A pair without footprint contributes nothing. An unbounded map as today.

Smoke: a manifest with a bounded pair through `parseManifest` and `bakeMap` (as `map_compile_bounded_test.cc` builds one), then `buildTerrainChunks` and `buildRegionWallMesh`: the pair's layers have triangles only inside the footprint, and the wall mesh has quads along its border.

Must not be tested: triangle or vertex counts, the 3x3 neighbourhood itself, `LayerClip`, `drawnAt`, which loop vertices get a terrain vertex on oblique or round footprints, exact tolerances beyond those the headers state.

## Playtest steps

None. No shipped map carries a bounded pair, so there is nothing to look at in the game; the tutorial and rabbit_hole port plan brings the first one and carries the visual step.

## Sequencing

Steps in order; each builds and leaves the tree green.

1. `world/layer_pair.hpp`, `.cpp` and the `layer_pair` target in `src/unbound/world/BUILD.bazel`, with the sketch's Doxygen.
2. `render/terrain_mesh.cpp` and `.hpp` (clip, lattice vertices, `heightRangeMm`, Doxygen) and the dep in `src/unbound/render/BUILD.bazel`; no probe test target left behind.
3. `shell/follow_camera_pose.cpp` and `.hpp` and the dep in `src/unbound/shell/BUILD.bazel`.
4. `world/map_compile_lib.cpp`: `pairSampleMatters` replaced by `pairSampleInUse`, dep `:layer_pair` on `map_compile_lib`.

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
