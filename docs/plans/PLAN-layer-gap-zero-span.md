# PLAN-layer-gap-zero-span: a layer-gap region draws where its span falls to zero

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR1-layer-extents.md (first of six parts, see "Out of scope / follow-ups")
Concept sources: none (no guidance CSV row covers map geometry; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A `k_layer_gap` region whose two layers coincide on part of its boundary (a trench that runs out onto a hillside) draws its hole and its walls, the walls tapering to zero height there, instead of drawing nothing.
This closes issue 26-11-09-06, lets `rabbit_hole` drop its 2 mm mouth-corner raise, and gives the later layer-extent work the boundary loop it needs (an extent's border wall is zero-height wherever the pair meets the ground).

## Scope

- In:
  - `regionBoundaryLoop` returns a loop when a `k_layer_gap` span is zero at some or all vertices; those vertices carry `z_bottom_mm == z_top_mm`.
  - `emitRegionFaces` draws a wall segment unless both of its endpoints have a zero span; a segment with one zero endpoint is a quad collapsed to a triangle.
  - `maps/rabbit_hole_source/gen_rabbit_hole.py` loses `MOUTH_RAISE_M`; the map is regenerated.
  - One more shot in `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` on a trench mouth corner.
  - Issue file 26-11-09-06 and its two code links are deleted.
- Out (non-goals and follow-ups):
  - No change to the sim: `solidIntervals`, `pointInSolidColumn`, `nearestBoundaries`, `sweepBoundaries` and `bearingFace` keep treating a zero span as "no span here". Do not touch their use of `ResolvedSpan::valid`.
  - No resampling of straight loop edges (issue 26-08-03-04 b stays open; rabbit_hole keeps a polygon vertex on every 1 m sample of its side and portal edges).
  - No change to the terrain clip (`buildLayerClips`, `emitClippedCell`, `clipCellAgainstLoop`) beyond one comment.
  - No change to `k_layer_offset` / `k_z_span` spans: `z_min == z_max` stays unresolvable.
  - Follow-up plans of the same draft, each planned on its own, with the developer's decisions already taken:
    - B: resample straight loop edges at grid-line crossings (26-08-03-04 b), then drop rabbit_hole's per-sample vertices.
    - C: layer extents in data, `.fpsmap`, bake and sim. Decided: an extent belongs to a layer pair (odd ceiling layer i and the ground layer i + 1; a trailing unpaired ceiling may carry one alone; layer 0 never), and it may be any `PlanShape` (polygon, circle, wall). `map_data.hpp`, `region.hpp` and `volume_sample.hpp` all live in `//src/unbound/world:world` (584 of 1275 targets depend on it), so C's header change is a first step of its own.
    - D: extents in render (clip, border wall, "draw a face only where it bounds the merged solid").
    - E: port tutorial and rabbit_hole to extents. Decided: kind masks leave the format (`CellKind`, `MapLayer::kinds`, the `kind_mask` manifest key, NaN-height paths, editor and `map_pack` handling); only `maps/tutorial_source` uses one and `ter_to_source.py` emits none.
    - F: a top-exposed-surface query for the layer-0 readers (issue 26-10-11-14).
  - Architecture note for the developer, not for this plan: `//src/unbound/world:world` mixes the map datums with `volume_sample`'s algorithms in one target, which is why any header edit there rebuilds half the tree.

## Current state

- `src/unbound/world/volume_sample.cpp`:
  - `resolveRegionSpan` (anonymous namespace) returns `ResolvedSpan{z0_mm, z1_mm, valid, z0_layer, z1_layer}`. For `k_layer_gap` it returns `{}` when `base_layer + 1` is out of range or either height is non-finite, orders the two heights (an inverted pair is swapped), and sets `valid = z0_mm < z1_mm`. For the other extents `z_min == z_max` returns `{}`.
  - `pushLoopVertex` sets `*any_invalid` when `!span.valid`; `regionBoundaryLoop` returns `{}` when `any_invalid || loop.size() < 4`. So one zero-span vertex empties the whole loop.
  - `solidWorkIntervals`, `nearestBoundaries`, `sweepBoundaries` skip a region where `!span.valid`.
- `src/unbound/world/volume_sample.hpp`: `BoundaryLoopVertex`, `regionBoundaryLoop` (Doxygen says "degenerate/unresolvable span anywhere on the loop ... returns an EMPTY vector").
- `src/unbound/render/region_wall_faces.cpp` `emitRegionFaces`: `if (!(a_top > a_bottom) || !(b_top > b_bottom)) continue;` skips a segment when either endpoint is zero. `WallQuad` corners: 0 and 3 share one loop vertex (bottom, top), 1 and 2 the other.
- Callers of `regionBoundaryLoop`: `render/terrain_mesh.cpp` `buildLayerClips` (void `k_layer_gap` only; clips `base_layer` and `base_layer + 1`), `render/region_wall_mesh.cpp`, `render/styled_region_wall_mesh.cpp`, `render/spawn_zone_mesh.cpp` (a `k_layer_offset` carrier with span [0, 1] mm, never zero). All test `loop.size() < 4`.
- `maps/rabbit_hole_source/gen_rabbit_hole.py`: `MOUTH_RAISE_M = 0.002` raises layer 2 at each trench's two mouth corners (`on_mouth_corner`, `grid()`), documented in the module docstring's layer table row "trench mouth corner" and the sentence after the table. `//maps:rabbit_hole_gen_check_test` pins the checked-in outputs byte for byte.
- `tools/scene_viewer/scenes/map_c_rabbit_hole.sh` already shoots `east_mouth`, `east_mouth_oblique`, `ne_cross_trench`, `ne_cross_oblique`.
- Issue `docs/issues/low-26-11-09-06-layer-gap-region-zero-span-draws-nothing.md`; code links at `volume_sample.cpp` (two comment lines above `out.valid = ...` in the `k_layer_gap` case) and `gen_rabbit_hole.py` (the line above `MOUTH_RAISE_M`). The backlog draft also links the issue file; the backlog is human-owned and stays as it is.
- STATUS "Maps, world, editor, tools" describes region clipping; P-MAP-35 is the rabbit_hole playtest step.

## Design

Two modules, no new files, no new dependency edge, no thread, config, wire or format change.

- `world/volume_sample.cpp`: `ResolvedSpan` gains `bool resolved`: both bounds exist, are finite and `z0_mm <= z1_mm`. `valid` keeps its meaning (`resolved` and `z0_mm < z1_mm`). `resolveRegionSpan` sets `resolved = true` on both of its successful returns; the early `return {}` paths leave it false. `pushLoopVertex` rejects on `!span.resolved` instead of `!span.valid`. Nothing else in the file changes. The function, as probed:

```cpp
// struct ResolvedSpan: after `bool valid = false;`
bool resolved = false;

// resolveRegionSpan, k_layer_gap case
out.resolved = true;
out.valid = out.z0_mm < out.z1_mm;
return out;

// resolveRegionSpan, end of function
out.z1_mm = z1;
out.resolved = true;
out.valid = true;
return out;

// pushLoopVertex
if (!span.resolved) {
```

- `render/region_wall_faces.cpp` `emitRegionFaces`: the skip becomes `if (!(a_top > a_bottom) && !(b_top > b_bottom)) continue;`. A half-zero segment keeps the normal quad code path; its two corners at the zero endpoint coincide, so its second or first triangle has zero area. The styled builder needs no change (its rim lines run between the two loop vertices, which stay distinct in plan).
- Comments and Doxygen that state the old rule are rewritten in place: `volume_sample.hpp` (below), `region_wall_faces.hpp` (below), `region_wall_mesh.hpp` `buildRegionWallMesh` ("a degenerate span somewhere on its boundary" becomes "an unresolvable span somewhere on its boundary"), `terrain_mesh.cpp` `buildLayerClips` (the `// degenerate span somewhere on the loop` remark becomes `unresolvable`). `styled_region_wall_mesh.hpp` and `spawn_zone_mesh.cpp` already read correctly.
- `gen_rabbit_hole.py`: delete `MOUTH_RAISE_M`, its ISSUE comment, `on_mouth_corner` and the two lines in `grid()` that use it; in the docstring delete the table row "trench mouth corner" and the sentence "The mouth corners' 2 mm keep each trench polygon's corners inside a valid layer gap."; `mouth_value` stays (`trench_points_mm` uses it). Run `python3 maps/rabbit_hole_source/gen_rabbit_hole.py` and commit what it rewrites (the probe saw only `rabbit_hole_layer2.png` change).
- `map_c_rabbit_hole.sh`: add after the `east_mouth_oblique` line

```sh
shoot east_mouth_corner "54000,9000,4000" "50000,5000,1000"
```

  and extend the header comment's list with "the east mouth's north corner close up" and its Wrong list with "a hole or missing wall wedge at a mouth corner". The shot time stays the script's `--at 500`.

Numbers: none new. The probe figures below are measurements, not constants.

Probe `generated/probe/layer-gap-zero-span-1/` (BASE `c70577e574b23462a3a647ab27e457a4ee4bc3a1`, both sanity lines passed, one harmless fix: an `<algorithm>` include in the probe test):
- With the two code changes and the map unchanged, every loop, wall count and terrain triangle count on rabbit_hole, cave, cave_stress, skatepark and testbed is byte-identical to BASE. No region on these maps has an empty loop at BASE, so nothing else changes its look.
- With `MOUTH_RAISE_M = 0` and the map regenerated: each of the six trench polygons has 2 zero-span loop vertices, one skipped segment (the mouth edge) and 2 collapsed quads; the shaft circle is unchanged. rabbit_hole terrain triangles 326495 -> 326432, styled wall triangles 562 -> 550.
- On that tree these pass unchanged: `//src/unbound/world:volume_sample_test`, `//src/unbound/world:rabbit_hole_map_test`, `//src/unbound/physics:rabbit_hole_map_test`, `//src/unbound/physics:cave_sim_test`, `//src/unbound/physics:kernel_identity_test`, `//src/unbound/render:region_wall_mesh_test`, `//src/unbound/render:terrain_mesh_test`, `//src/unbound/render:spawn_zone_mesh_test`, `//maps:rabbit_hole_gen_check_test`.

### Public API sketch

`src/unbound/world/volume_sample.hpp` (signatures unchanged, Doxygen replaced):

```cpp
/// \brief One vertex of a region's plan-view boundary loop: the point, the shape's own outward
///   unit normal there (interior -> exterior, before any void/solid sign flip; see
///   BoundaryContact), and the region's vertical span at that exact point.
/// \detail `z_bottom_mm <= z_top_mm` always. For a k_layer_gap region the two are the heights of
///   base_layer and base_layer + 1 at the point (layerSurfaceAt), lower first; where the two
///   layers coincide there, `z_bottom_mm == z_top_mm` (a zero-height span: the wall has no height
///   at this vertex). For k_layer_offset and k_z_span the span is always positive.
struct BoundaryLoopVertex { /* fields unchanged */ };

/// \brief Tessellates `region`'s plan-view boundary into a closed loop (last vertex == first) at
///   approximately `arc_length_mm` spacing along curved geometry.
/// \detail Straight geometry (a wall shape's flat sides, a polygon's authored edges) is emitted
///   as single segments, never resampled. A circle emits
///   max(3, ceil(2*pi*radius/arc_length_mm)) points; a wall shape its two straight sides plus its
///   two round caps tessellated the same way; a polygon its own vertices verbatim, one normal per
///   outgoing edge. All loops run counter-clockwise in plan view.
///
///   Every vertex carries the region's span at that point (see BoundaryLoopVertex). A k_layer_gap
///   span of zero height, at some or at all vertices, is a legal vertex and does not empty the
///   loop. The result is EMPTY when the span is unresolvable at any vertex: a k_layer_gap or
///   k_layer_offset region whose layer (base_layer, and base_layer + 1 for k_layer_gap) does not
///   exist or has a non-finite height there, or a k_layer_offset / k_z_span region with
///   z_min_mm == z_max_mm; and when the shape yields fewer than three distinct vertices (a
///   polygon with point_count < 3). Callers treat empty as "nothing to draw for this region".
///   The simulation queries (solidIntervals, nearestBoundaries, sweepBoundaries) are independent
///   of this loop: a region has no effect on them at a point where its span is zero.
/// \todo ISSUE 26-08-03-04 Region freeform path and straight-segment height resampling
[[nodiscard]] std::vector<BoundaryLoopVertex> regionBoundaryLoop(GameMap const& map,
                                                                 Region const& region,
                                                                 double arc_length_mm);
```

`src/unbound/render/region_wall_faces.hpp` (signature unchanged, `\detail` first sentences replaced):

```cpp
/// \brief Every face of one region's walls and caps: one WallQuad per loop segment that has
///   height at one endpoint or both, then the top cap's triangles, then the bottom cap's (each
///   only where the region needs that cap).
/// \pre `loop` is a closed boundary loop from regionBoundaryLoop with at least 4 vertices (last
///   vertex == first).
/// \detail A segment whose both endpoints have a zero span (top <= bottom) emits nothing. A
///   segment with exactly one zero-span endpoint emits a quad whose two corners at that endpoint
///   coincide (corners 0 and 3, or corners 1 and 2), i.e. a triangle. Each corner's z is its own
///   loop vertex's z_bottom_mm or z_top_mm. A k_void region's walls face inward, a k_solid
///   region's outward. Caps exist only for k_solid regions: k_layer_gap none; k_layer_offset a
///   top always and a bottom when z_min_mm is not 0; k_z_span both. A cap whose centre height is
///   unresolvable is omitted. Pure.
/// \todo ISSUE 26-10-11-13 Polygon region walls shaded with the next edge's normal
[[nodiscard]] RegionFaces emitRegionFaces(GameMap const& map, Region const& region,
                                          std::vector<BoundaryLoopVertex> const& loop);
```

### Blast radius

| Header | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/volume_sample.hpp` | `//src/unbound/world:world` | 584 of 1275 | Doxygen only, sequencing step 1, one commit |
| `render/region_wall_faces.hpp` | `//src/unbound/render:region_wall_faces` | 18 | Doxygen only |
| `render/region_wall_mesh.hpp` | `//src/unbound/render:region_wall_mesh` | not counted, a subset of `terrain_mesh`'s 42 | one Doxygen word |

Size: 9 changed files plus one regenerated PNG and one deleted issue file, two modules (world, render) plus map data; about 40 coder turns.

### Derived data

- Baked maps: `rabbit_hole.fpsmap` (build product) changes with `rabbit_hole_layer2.png`; in scope. No other map source changes.
- Kernel hash, snapshot version, replay version: unchanged; `kernel_identity_test` passed on the probe tree and loads no map file.
- Hold tables, layouts, relation tests: none touched.
- STATUS and PLAYTEST: the orchestrator's, when the plan lands (STATUS "Maps, world, editor, tools": a layer-gap region draws with zero-height walls where its layers meet).

## Acceptance criteria

- `regionBoundaryLoop` on a `k_layer_gap` region with a zero span at one, several or all boundary vertices returns a closed loop with those vertices at `z_bottom_mm == z_top_mm`, for circle, wall and polygon shapes and for both signs.
- `regionBoundaryLoop` still returns empty for a missing layer, a non-finite height at a vertex, and a `k_layer_offset` / `k_z_span` region with `z_min_mm == z_max_mm`.
- `emitRegionFaces` emits nothing for a segment with two zero-span endpoints and one collapsed quad for a segment with one.
- `git diff` shows no change to `solidWorkIntervals`, `nearestBoundaries`, `sweepBoundaries` or any other reader of `ResolvedSpan::valid`, and `k_kernel_identity_hash` is unchanged.
- `gen_rabbit_hole.py` contains no `MOUTH_RAISE_M` and no `on_mouth_corner`; `//maps:rabbit_hole_gen_check_test` passes on the checked-in outputs.
- `grep -rn '26-11-09-06' src maps tools` prints nothing and the issue file is gone.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.
- Scene shots `east_mouth`, `east_mouth_oblique`, `east_mouth_corner`, `ne_cross_trench`, `ne_cross_oblique` of `map_c_rabbit_hole.sh` (1280x720) show every trench as a slot with walls on both sides that taper to the ground at the mouth, no hole in the ground and no missing wall wedge at a mouth corner.

## Test contract

The tester builds maps by hand or from `testing/map_fixtures.hpp`; a zero span needs two layers with equal samples around the vertex.

`regionBoundaryLoop`
- Classes: span positive everywhere (unchanged behaviour: one existing case per shape is enough); zero at some vertices; zero at all vertices; each of the three shapes; `k_void` and `k_solid`.
- Assert per vertex: `z_bottom_mm <= z_top_mm`; both equal the two layers' `layerSurfaceAt` heights at the point (lower first); a vertex is zero-span exactly when those heights are equal; the loop is closed.
- Boundary: layers equal at a vertex (zero span) against layers one height quantum apart there (positive span), same loop size in both.
- Empty result: `base_layer + 1` beyond the last layer; a NaN sample under a vertex; `k_z_span` and `k_layer_offset` with `z_min_mm == z_max_mm`; a polygon with fewer than 3 points.
- Sim independence: on a map where a void `k_layer_gap` region's span is zero at a point inside its footprint, `solidIntervals` there equals the same map's without the region.

`emitRegionFaces`
- Classes of a segment: both endpoints positive (a full quad, corners at their own vertex's z); one endpoint zero (corners 0 and 3 or 1 and 2 coincide, the other two differ in z); both zero (no quad). Quad count of a loop equals its segments minus the both-zero ones.
- Both signs: the coinciding pair follows the documented corner sharing for `k_void` and `k_solid`.
- A loop that is zero everywhere yields no quad; `buildStyledRegionWallMesh` keeps that region's batch with `index_count` 0 and `buildRegionWallMesh` adds nothing for it.

Smoke: on the baked `maps/rabbit_hole.fpsmap`, every region's loop is non-empty, every polygon region has at least one zero-span vertex, `buildStyledRegionWallMesh` gives every region a batch with indices, and `buildTerrainChunks` leaves no drawn triangle of layers 1 or 2 with its centroid inside a trench polygon.

Must not be tested: loop sizes or triangle counts of a real map, the probe's figures, the 2 mm that is gone, `ResolvedSpan` or any other internal of `volume_sample.cpp`, the order of triangles inside a quad.

## Playtest steps

- P-MAP-36 Trench mouth corners (`./play --host`, `/force map rabbit_hole`, roam, 3D, any suit): stand outside each of the six trench mouths and look along both side walls.
  - Correct: each side wall runs down to nothing exactly at the mouth corner, flush with the hillside; walking in over a corner does not snag.
  - Wrong: a trench with no walls or no slot at all, a triangular hole between wall and ground at a corner, a wall wedge standing proud of the hillside.
  - Over-corrected: a thin wall strip across the mouth itself.

## Sequencing

Each step builds and leaves the tree green on its own. No step can run in parallel with another plan that edits `world/volume_sample.*`, `render/region_wall_faces.*` or `maps/rabbit_hole_source/`.

1. World: `volume_sample.cpp` (`ResolvedSpan::resolved`, the two assignments, `pushLoopVertex`) and the two Doxygen blocks in `volume_sample.hpp`. Leave the two ISSUE comment lines in the `.cpp` for step 4. One commit; this is the shared-header step.
2. Render: `region_wall_faces.cpp` skip rule, `region_wall_faces.hpp` Doxygen, the one word in `region_wall_mesh.hpp`, the comment in `terrain_mesh.cpp` `buildLayerClips`.
3. Map: edit `gen_rabbit_hole.py` (constant, its ISSUE comment, `on_mouth_corner`, the `grid()` lines, the docstring row and sentence), run it, commit the generator and every output it rewrote; add the `east_mouth_corner` shot and comment lines to `map_c_rabbit_hole.sh`.
4. Close the issue: delete `docs/issues/low-26-11-09-06-layer-gap-region-zero-span-draws-nothing.md` and the two ISSUE comment lines in `volume_sample.cpp`.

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
