# PLAN-bake-normals-bounded: baked normals do not lean across a bounded pair's footprint border

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (engine fix found while porting the tutorial tunnel; the developer chose to fix it in the bake). Lands before PLAN-tutorial-bounded-tunnel continues.
Concept sources: none (no guidance CSV row covers baked terrain normals; no deviation or under-playtest file touches them)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

On a map with a bounded layer pair, the bake computes each sample's normal from neighbours on the sample's own side of the footprint border, and a layer of the pair never reads a sample its pair does not use.
Today every normal is a central difference of the layer's own heights. Where the ground layer is the visible ground up to a footprint border and drops to a tunnel floor one cell inside, its border samples lean up to 104 degrees away from the surface they belong to. That shows as a shading band along the border and is also the normal the simulation stands and skis on there.

## Scope

- In:
  - `bakeMap` (`world/map_compile_lib.cpp`): a second normal pass on maps with a bounded pair, with the two rules below.
  - Doxygen of `bakeMap` (`map_compile_lib.hpp`) stating the normal rule in full.
- Out (non-goals and follow-ups):
  - Maps without a bounded pair: not one byte changes (probe: all 21 other shipped maps bake to the same sha256).
  - A footprint border that runs through cells (off the lattice) gets the same rule, but the rule cannot repair geometry: a ground layer that drops inside such a border still slopes across the cell the border cuts. Authors put such a drop on a lattice line, as the tutorial does.
  - The four corner samples of a rectangular footprint take the one-sided slope on both axes; on the ground layer that is the outside slope even where the hill beside it is steep. One vertex each; accepted.
  - No shipped map on `main` has a bounded pair, so nothing visible changes until the tutorial port merges.

## Current state

- `src/unbound/world/map_compile_lib.cpp` `bakeMap`: in the per-layer loop, each surface sample gets `normal = normalize(-dhdx, -dhdy, 1)` with `dhdx = slopeAxis(surface_at(x-1, y), surface_at(x+1, y), h, cell_mm)` and the same along y; `surface_at` is absent off the grid or at a hole sample; `slopeAxis` (line 794) is a central difference that degrades to a one-sided one when a side is absent. Regions are placed after the layer loop (`placeRegions`, `validateRegions`), then the bounded-layer checks, `buildRegionIndex(&map)` and `validateLayerOrder(map)`; `transformMapOrientation` at the end turns the normals with the grid.
- `src/unbound/world/layer_pair.hpp`: `pairSampleInUse(map, ceiling_layer, ix, iy)` (needs the region index); `map_compile_lib` already depends on `:layer_pair`.
- `src/unbound/world/volume_sample.hpp`: `pointInOrOnPlanShape(map, shape, x, y)` is the closed footprint test (edges included for every shape); `region.hpp` has `planShapeOf(region)`.
- Normals are read by the terrain mesh (lattice vertices pass them through) and by the simulation (`layerSurfaceAt`, `sampleGround`: the ground and ceiling normals of `classifyVolumeContact` and the ski surface).
- `src/unbound/world/map_compile_lib.hpp`, `bakeMap`'s `\brief`: "bakes normals by central differences".

## Design

One function in the bake library, called once. No format, wire or sim-code change.

After `validateLayerOrder(map)` in `bakeMap`, on a map with at least one bounded pair, every layer's normals are recomputed from the layer's final-grid heights in double millimetres (the loop keeps them: one `std::vector<double>` per layer). Per layer L, sample v and axis, with `lo` and `hi` the neighbours as today (absent off the grid or at a hole):

1. **Unused samples.** If L is a layer of a bounded pair: a neighbour the pair does not use (`pairSampleInUse` false) is absent, and a sample v the pair does not use is skipped (it keeps the normal of the first pass).
2. **Border.** Take the two plan points half a cell from v along the axis, towards `lo` and towards `hi`. Each is inside or not inside the footprints (`pointInOrOnPlanShape` of a footprint region's shape): for a pair layer, the footprints of its own pair; for any other layer, the footprints of every bounded pair of the map. When exactly one of the two points is inside, one neighbour becomes absent: for a pair layer the one on the outside half, for any other layer the one on the inside half.
3. The slope is `slopeAxis(lo, hi, h(v), cell_mm)` and the normal `normalize(-slope_x, -slope_y, 1)` as today.

Why these sides: a pair's layers exist only inside the footprint, so their border normals come from inside. Every other layer is the exposed surface outside the footprint and is covered inside it, so a sample on or just outside the border takes the outside slope; a sample inside keeps its inside neighbours. Where a floor runs smoothly through a mouth, the one-sided slope is close to the central one, so nothing breaks there.

Take the function from probe 2's patch (it compiled and ran as given), give it the Doxygen below, and keep the three call-site lines:

```sh
git apply --include='src/unbound/world/map_compile_lib.cpp' /ai/unbound/generated/probe/bake-normals-2/probe.patch
```

Name it `rebakeNormalsAroundBoundedPairs`; it stays in the anonymous namespace.

Numbers: none new (half a cell is where two samples' cells meet).

Probes `generated/probe/bake-normals-1/` and `-2/` (BASE `91207511be947f1c7101bc7c295453ee75fea26a`, on the tutorial source of `generated/probe/tutorial-port-2/`; two fixes in the probe test only, both to an unsigned wrap in its own grid origin; sanity passed in round 2: round 1's border values reproduced, samples two cells outside untouched, every non-tutorial map's sha256 equal to the unchanged bake's):
- Before, layer 0 against layer 2 at the same vertex on the two long borders (x = -262 m and -246 m, 111 rows each): up to 104.1 degrees apart, 81 on average; the sim's ground normal on the border 87 degrees off, and 44 degrees off one metre outside it.
- After: at most 9.1 degrees apart (0.9 and 1.2 on average); the ground normal within 2.1 degrees on and beside the border.
- Every sample whose normal differs from the plain central difference by more than half a degree lies within one cell of the footprint's border: layer 0 only on the border lines themselves (233 samples), layers 1 and 2 within x -264..-244, y -20..208 (345 and 215 samples).
- The roof's lip (layer 2 on the south border) is flat; layer 2 on the north border is flat (the crater rim).
- 287 of 289 test targets under world, physics, render, tutorial, app and maps pass; the two failures are the tutorial port's known ones (they pin the old tutorial layers), and no movement test fails.

### Public API sketch

`src/unbound/world/map_compile_lib.hpp`, `bakeMap`: the `\brief` says "bakes normals" (no "by central differences"), and the `\detail` gains:

```cpp
/// Normals. A surface sample's normal is `normalize(-sx, -sy, 1)`, where the slope `sx` along x
/// is `(h(x+1) - h(x-1)) / (2 * cell)` over the layer's own heights, `(h(x+1) - h(x)) / cell` or
/// `(h(x) - h(x-1)) / cell` when one neighbour is absent, and 0 when both are; `sy` likewise
/// along y. A neighbour is absent off the grid and at a hole sample; a hole sample's own normal
/// is (0, 0, 1).
/// On a map with at least one bounded pair two more rules apply, in the map's final frame before
/// flip and rotation:
/// - A layer of a bounded pair: a neighbour the pair does not use (`pairSampleInUse`) is absent.
///   A sample the pair does not use keeps the normal the rules above give it without this
///   paragraph.
/// - Along each axis, take the two plan points half a cell from the sample towards its two
///   neighbours. A point counts as inside when it lies in or on the plan shape of a footprint
///   region (`pointInOrOnPlanShape`): for a layer of a bounded pair the footprints of that pair,
///   for every other layer the footprints of all bounded pairs. When exactly one of the two
///   points is inside, the neighbour on one side is absent: for a layer of the pair the outside
///   one, for any other layer the inside one.
/// So no slope is taken across a footprint's border: a pair's layers take their border normals
/// from inside the footprint, every other layer takes them from outside, and a map without a
/// bounded pair bakes exactly the first paragraph.
```

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 118 (rebakes every map) | Doxygen only |

Size: 2 files, one module; about 25 coder turns.

### Derived data

- Baked maps: all rebake (the tool changed); every shipped map on `main` keeps its bytes (probe).
- Kernel hash, snapshot and replay versions, `.fpsmap` layout: unchanged.
- The tutorial branch (PLAN-tutorial-bounded-tunnel): after this plan is on `main` and merged into the branch, its `tutorial.fpsmap` rebakes with the new normals; its source files do not change.
- STATUS for the orchestrator: the maps line (normals beside a bounded pair's border).

## Acceptance criteria

- A map without a bounded pair bakes to the same bytes as before: `sha256sum bazel-bin/maps/*.fpsmap` after `bazel build //maps:all` equals `generated/probe/bake-normals-1/sums_a.txt` for every map except `tutorial.fpsmap` (that file's row there belongs to the probe's tutorial source).
- For a bounded pair over a ground layer that drops inside a lattice-aligned footprint: the ground layer's border samples have the outside one-sided slope across the border and the central slope along it; the pair's layers have the inside one-sided slope across the border.
- Changing samples a bounded pair does not use changes no normal of a sample it uses, on either of its layers.
- `map_compile_lib.hpp` states the rule; `map_compile_lib.cpp` holds no probe wording.
- `k_kernel_identity_hash` is unchanged.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Through `bakeMap` with specs and images built in memory, as `world/map_compile_bounded_test.cc` does; expected normals are computed in the test from the heights by the rule in `bakeMap`'s Doxygen.

- No bounded pair (the same spec without the flag, and a single-layer spec): every normal equals the first paragraph's rule; holes and grid edges as today.
- Bounded pair, rectangular footprint on lattice lines, ground layer flat outside and lower inside (a drop of several metres one cell inside the border):
  - ground layer: samples on each of the four borders, one cell outside, one cell inside, and far away; across the border the outside one-sided slope, along it the central slope; one cell outside and far away the plain rule.
  - both pair layers: samples on the borders take the inside one-sided slope across the border; samples one cell outside (in use, not drawn) and unused samples as the rule states.
  - the four corner samples: one-sided on both axes, as the rule gives.
- Footprint shapes: circle and wall footprints, and a polygon border running through cells: every sample's normal equals the rule (computed, not literal), for the ground layer and both pair layers.
- Two bounded pairs stacked (five layers): a pair's layers use only their own pair's footprints; the ground layer and the layer between use all footprints.
- Unused samples: replace every sample the pair does not use by other finite values and by a hole; normals of samples in use are bit-identical.
- Mirror modes and each flip and quarter turn: the rule holds in the baked frame (the normal at a transformed sample is the transformed normal).
- Relation for the sim: on the ground layer, `sampleGround`'s normal at a border sample and half a cell outside it lies within a few degrees of the plain normal of the outside terrain (a tilted plane outside, a drop inside); before the change it does not.

Smoke: a manifest shaped like the tutorial tunnel (ground layer with a floor strip 2.5 m down, ceiling and hill layers, rectangle footprint on the lattice) through `parseManifest` and `bakeMap`: along both long borders the ground layer's normal is within 10 degrees of the hill layer's at the same vertex.

Must not be tested: normals as literals, the number of samples changed, the second pass as such, the function's name.

## Playtest steps

None. No shipped map on `main` has a bounded pair; P-MAP-45 of the tutorial port ("no seam, line or colour change along the rectangle's borders") is the visual check once that plan continues.

## Sequencing

One step: `map_compile_lib.cpp` (the function, the three call-site lines) and `map_compile_lib.hpp` (Doxygen).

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
