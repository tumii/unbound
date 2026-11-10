# PLAN-polygon-loop-ccw: a clockwise polygon region gets a counter-clockwise boundary loop

Status: ready
Pair: low
Backlog source: docs/backlog/MAJOR1-layer-extents.md (found while fixing the ceiling depth ties the tutorial port ran into; the developer chose "fix the winding first, then cull"). First of two: PLAN-ceiling-depth-ties builds on it.
Concept sources: none (no guidance CSV row covers region meshing; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`regionBoundaryLoop` returns a counter-clockwise loop for every region, as its contract says, including a polygon whose points are authored clockwise.
Today such a polygon's loop runs clockwise. The wall and cap builders wind their triangles by the loop's direction, so every wall and cap of a clockwise polygon is wound back to front, against its own stored normal. Nothing shows it today, because walls are drawn from both sides; the next plan culls their back side, and these faces would vanish.

## Scope

- In:
  - `src/unbound/world/volume_sample.cpp`, `polygonLoop`: a clockwise polygon is walked in reverse.
  - `src/unbound/world/volume_sample.hpp`: one sentence in `regionBoundaryLoop`'s `\detail`.
- Out (non-goals and follow-ups):
  - No change to the bake, the map format, the manifests or the sim queries (`polygonBoundary`, `pointInPolygon`, `nearestBoundaries`): they already handle both orientations.
  - No change to the wall, cap, clip or spawn-zone builders; they keep assuming a counter-clockwise loop.
  - Concave cap fans (issue 26-08-03-00) stay as they are.

## Current state

- `src/unbound/world/volume_sample.cpp`, `polygonLoop`: computes the polygon's signed area, then walks the points in authored order for both orientations; for a clockwise polygon it only mirrors the edge normal (`nx = ccw ? ey / elen : -ey / elen`, `ny` likewise), so the normal stays shape-outward while the loop runs clockwise. The circle and wall-shape loops are counter-clockwise (the wall shape reverses its walk for that, same file).
- `src/unbound/world/volume_sample.hpp`, `regionBoundaryLoop`: "a closed loop (last vertex == first), counter-clockwise in plan view"; "a polygon its own vertices, one normal per outgoing edge"; "A resampled loop starts at the first base vertex."
- Callers of `regionBoundaryLoop`, all in render: `region_wall_mesh.cpp`, `styled_region_wall_mesh.cpp`, `layer_clip.cpp`, `spawn_zone_mesh.cpp`. None in the sim, so `stepWorld` and the kernel hash are not involved.
- `src/unbound/render/region_wall_faces.cpp`, `emitRegionFaces`: winds each quad "CCW seen from +normal" by choosing the traversal a->b or b->a from `Region::sign`, which is right only for a counter-clockwise loop.
- `src/unbound/world/volume_sample_test.cc` has a clockwise square for the sim's boundary normal (`CwPolygonEdgeNormalsAlsoPointOutward`) and a loop contract test that asserts a positive signed area on counter-clockwise fixtures.

Probes `generated/probe/ceiling-ties-3/` (BASE `e8b0b42cf565960d95aa11f50e6133568980768f`) and `-4/` (BASE `0d54ffcc6b21683d514bdd8f4421650ffebfbec1`). Every region wall and cap triangle of 21 maps and of the tutorial as ported to a bounded pair, classified by its winding normal: agrees with the stored normal or not; open air or rock 50 mm in front and behind.
- Round 3 (today's code; one path fix for a map name; two sanity lines failed on expected values that were wrong, see round 4): cave, cave_stress, testbed, rabbit_hole, skatepark have no triangle wound against its normal. The tutorial has 416 wall and 416 cap triangles wound against their normal, all in styled polygon regions; 381 of them have rock in front and air behind (379 on the ported map). The other 15 maps have no regions.
- Round 4 (the rule of this plan applied; no fix; every sanity line passed, with round 3's measured rows as the expected values): 0 triangles wound against their normal, 0 with rock in front and air behind, 0 with air on both sides, on every map. Triangle counts per map unchanged. The rows of maps without clockwise polygons are identical to round 3. `volume_sample_test`, `region_wall_faces_test`, `region_wall_mesh_test`, `region_wall_pair_test`, `region_wall_rabbit_hole_test`, `terrain_clip_test` and `terrain_bounded_test` pass with the rule.

## Design

One module (world), one function.

`polygonLoop` walks a counter-clockwise polygon as today and a clockwise one from its first point backwards, so both produce a counter-clockwise loop with the same outward normals. The implementation is this function of the probe (replace the loop that pushes the vertices; the signed-area code above it stays):

```cpp
    for (std::size_t i = 0; i <= n; ++i) {
        std::size_t const ia = ccw ? i % n : (n - i % n) % n;
        std::size_t const ib = ccw ? (i + 1) % n : (n - (i + 1) % n) % n;
        RegionPoint const& a = map.region_points[r.first_point + ia];
        RegionPoint const& b = map.region_points[r.first_point + ib];
        double const ex = b.x_mm - a.x_mm;
        double const ey = b.y_mm - a.y_mm;
        double const elen = std::hypot(ex, ey);
        double nx = 1.0, ny = 0.0;
        if (elen > 1e-9) {
            nx = ey / elen;
            ny = -ex / elen;
        }
        pushLoopVertex(map, r, a.x_mm, a.y_mm, nx, ny, &out, any_invalid);
    }
```

A polygon with zero signed area counts as clockwise, as today (`ccw = area2 > 0.0`), and is walked in reverse; its loop is degenerate either way.

Numbers: none.

### Public API sketch

`src/unbound/world/volume_sample.hpp`, `regionBoundaryLoop`: signature unchanged. In the `\detail`, the base-vertex sentence becomes:

```cpp
/// \detail Base vertices: a circle emits max(3, ceil(2*pi*radius/arc_length_mm)) points; a wall
///   shape its two straight sides plus its two round caps tessellated the same way; a polygon its
///   own vertices, one normal per outgoing edge. A polygon authored counter-clockwise is walked
///   in authored order; one authored clockwise is walked from its first point backwards (point
///   0, then the last, down to point 1, then point 0 again), so the loop is counter-clockwise
///   for either and each vertex's normal is that of the edge leaving it in loop order, pointing
///   out of the shape.
```

The rest of the comment stays.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/volume_sample.hpp` | `//src/unbound/world:volume_sample` | 608 | one comment sentence |
| `world/volume_sample.cpp` | same | 608 | one loop |

The header is included by most of the tree. The edit is a comment, API-stable, and this plan holds nothing else, so the one full rebuild it costs is the whole price.
Size: 2 files, 1 module; about 10 coder turns.

### Derived data

- Baked maps, map format, kernel hash, snapshot and replay versions: unchanged (no caller in the bake or the sim).
- Render meshes of clockwise polygon regions change: triangle winding of walls and caps flips to agree with the stored normal; `along_mm` (the styled walls' grid along the loop) now runs the other way round the shape from the same first point, so the 1 m vertical grid lines on those walls shift by less than 1 m; the segment normal at an authored corner is taken from the other neighbouring edge. On shipped maps this is the tutorial's styled polygon regions (crater wall pieces, spiral platforms).
- Screenshots of the tutorial's crater change only in those grid-line positions.
- STATUS for the orchestrator: none needed (the contract already says counter-clockwise).

## Acceptance criteria

- `regionBoundaryLoop` of a polygon region authored clockwise returns a loop with positive signed area in plan view; its first vertex is the polygon's first point; each vertex's normal points out of the shape.
- `regionBoundaryLoop` of a polygon region authored counter-clockwise returns what it returns today (the existing loop tests pass unchanged).
- For a clockwise polygon region, every triangle with area from `buildRegionWallMesh` and from `buildStyledRegionWallMesh` is wound counter-clockwise seen from its stored normal.
- The art critic compares `--map tutorial --suit medium --camera free --camera-frame world --camera-at -254000,235000,30000 --look-at -254000,207000,8000 --size 1280x720 --at 100` with the same shot on `main`: the crater wall and the platforms are complete, lit as before, with the grid lines possibly shifted along the wall.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`regionBoundaryLoop`, polygon regions (the other shapes are unchanged):
- Classes: authored counter-clockwise; authored clockwise; the same shape authored both ways.
- Assert for each: closed (last vertex equals first); positive signed area; first vertex at the polygon's first point; every base vertex's normal is unit length, perpendicular to the edge leaving it in loop order, and points out of the shape (a point a small step along it is outside the polygon).
- Relation between the two authorings of one shape: the same set of base vertex positions, in opposite authored order after the first; the same set of (edge, normal) pairs.
- Extents: at least one `k_z_span` polygon (no resampling) and one `k_layer_gap` or `k_layer_offset` polygon on a grid (resampled; inserted vertices carry their edge's normal).
- Through the builders, for a clockwise `k_solid` and a clockwise `k_void` polygon region: every triangle with area from `buildRegionWallMesh` (and `buildStyledRegionWallMesh` when the region has a style) has a winding normal with a positive dot product with its stored normal, walls and caps alike.

No precondition changes. A polygon with fewer than 3 points still gives an empty loop.

Smoke: the clockwise-polygon wall mesh above is the end-to-end check; pixels need a GPU.

Must not be tested: the grid-line phase on a wall, the exact corner normal choice beyond "the leaving edge's", a zero-area polygon's loop.

## Playtest steps

- P-MAP-45 Tutorial crater after the polygon winding fix (`./play`, tutorial, 3D, 1280x720; ride the tunnel to the crater floor): the crater wall, its mouth pieces and the spiral platforms look as before from every side, dark with the orange grid. Wrong: a platform or wall piece missing a face, a face lit as if from inside (uniformly dark where its neighbours are lit), or a platform top one can stand on but not see.

## Sequencing

1. `volume_sample.hpp` (the comment sentence) and `volume_sample.cpp` (`polygonLoop`) together; one commit. The header change alone would describe behaviour the code does not have.

Cannot run in parallel with a plan that edits `src/unbound/world/volume_sample.hpp` or `.cpp`. PLAN-ceiling-depth-ties' fix round starts after this is on `main`.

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
