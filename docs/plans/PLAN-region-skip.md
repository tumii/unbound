# PLAN-region-skip: Region columns stop defeating the clearance skip: an exact-shape region index and a z-aware clear square

Status: ready
Pair: normal
Backlog source: none (planner + developer, from the twice-parked PLAN-laser-mark; run log docs/reports/2026-10-28-match-scoring-series.md O4, D13, D22). The idle-machine profile of the laser-mark branch on `skatepark_laser` (53k samples) puts 24.7 % self time in `pointInPlanShape` -> `pointInPolygon`, called from `solidWorkIntervals` <- `pointInSolidColumn` <- `clearanceAlong`: 15.2 % through `castLaserRay` (overlay beams, ballistic mark), 8.2 % through `laserRayAgent`. Structure tests and capsule tests are negligible.
Concept sources: guidance/unbound - core features.csv rows ",performance optimization,toasters welcome" and ",private server hosting,competition needs maximal performance". No guidance/deviation-*.md touches these rows.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

PLAN-clearance-skip lets `clearanceAlong` skip the column test in a "clear square", but a square counts as clear only when no corner vertex has a region-index entry. On skatepark, that never holds: the region index lists a region in every cell its bounding box touches, and each stadium wall region (one `solid` C-shaped polygon per map half, ~900 vertices) has a bounding box covering its whole half. So every sample of every laser runs a full point-in-polygon test. This plan makes the index list a region only where its shape actually reaches, and lets a clear square tolerate regions that cannot make the sample solid. Results stay as they are, and the per-sample column cost on skatepark's playing field drops to a few compares. That is what PLAN-laser-mark needs to fit its sim bound, and it also cuts the overlay beam and ballistic-mark cost (ISSUE 26-10-28-04 (b)).

## Scope

- In:
  - `buildRegionIndex` (`src/unbound/world/map_data.cpp`): an interior lattice vertex lists a region only when the region's plan shape comes within 1 mm of the vertex's square; border vertices keep today's bounding-box rule.
  - `clearanceAlong`'s clear-square test (`src/unbound/world/jet_clearance.cpp`, `buildSquareEnvelope`): corner vertices with region entries no longer disqualify the square; `k_void` regions add nothing to the envelope and each `k_solid` region adds a bound on its z span over the square.
  - Doxygen of `buildRegionIndex` and `clearanceAlong` updated to the new rules.
  - A profile and bench report in the step-3 commit message.
- Out (non-goals and follow-ups):
  - Faster point-in-polygon (edge grids, per-polygon acceleration): the samples that still test a column are near region walls only.
  - Analytic segment tests (ISSUE 26-09-28-20 stays open); cell-stepping (DDA) of the march.
  - Changes to `solidWorkIntervals`, `pointInSolidColumn`, `solidIntervals` or the map file format (the index arrays keep their shape; maps are rebuilt by their genrules).
  - `predictTrajectory`'s `hypot` cost in the overlays (the other top symbol of the same profile): a separate issue (26-10-28-04 (a)).

## Current state

- `src/unbound/world/map_data.hpp/.cpp` `buildRegionIndex(GameMap*)`: for every region, `regionAabbMm` vs every lattice vertex's square `[cx - half_cell, cx + half_cell] x [cy - half_cell, cy + half_cell]` with `cx = ix * cell_mm - width_m * 1000 / 2` (y with `depth_m`), `half_cell = cell_mm / 2`; ids ascending per cell (CSR in `region_index_offsets`/`region_index_ids`, serialized in the `.fpsmap`). Called by `map_compile_lib.cpp` (the bake; every map is a genrule output of `//src/unbound/world:map_compile`, no `.fpsmap` is committed), `world/flat_map.cpp`, `world/viewer_stage.cpp`, `tools/course_dims/maneuvers.cpp`, `testing/map_fixtures.hpp`.
- Readers of the index, all in `src/unbound/world/volume_sample.cpp`: `columnCellIndex` (nearest vertex, `nearestColumnIndex` = round then clamp), `pointInSolidColumn` (no entry at the nearest vertex -> `pointInLayerParity`, else the full `solidWorkIntervals` build), `solidWorkIntervals` (for each listed region: `pointInRegionShape`, then `resolveRegionSpan`, then `subtractSpan` for `k_void` or `addSpan` for `k_solid`, then `mergeTouching` with `k_touch_eps_mm` = 1e-6 mm), `footprintCandidateRegions` (union over every vertex whose square the footprint's AABB reaches), plus `jet_clearance.cpp` `vertexHasRegions`.
- `resolveRegionSpan` per extent at (x, y): `k_layer_gap` = between `base_layer` and `base_layer + 1` surfaces (ordered, none when `base_layer + 1 >= layer count`, a height non-finite, or zero thickness); `k_layer_offset` = `base_layer` surface + `[z_min_mm, z_max_mm]` (swapped if reversed); `k_z_span` = `[z_min_mm, z_max_mm]` (swapped). `buildBaseParity` keeps each layer's role by index (a NaN layer contributes no bound; a pair needs both finite and `lo < hi`), the same set `pointInLayerParity` tests.
- `src/unbound/world/jet_clearance.cpp` (landed with PLAN-clearance-skip): `squareSkipApplies`, `vertexHasRegions`, `buildSquareEnvelope(map, i, j, envelope)` returning false when a corner vertex has regions, `EnvelopeTerm`, `k_envelope_slack_mm` = 1, `k_span_slack_mm` = 1.
- `src/unbound/testing/map_fixtures.hpp`: independent oracles `circleOverlapsSquareExact`, `wallOverlapsSquareExact`, `polygonOverlapsSquareExact`, `shapeOverlapsSquareExact`, and `regionIndexIsSupersetOfExactOverlap(map)` (every exact overlap is listed); used by `world/region_test.cc` and `world/map_compile_test.cc`.
- `pointInPlanShape(map, shape, x, y)` (`volume_sample.hpp`, edge-inclusive) is public in the same `:world` target as `buildRegionIndex`.
- Skatepark (`maps/skatepark_source/gen_skatepark.py`): 800 x 1000 m, 4 m cells, five layers; regions: two `solid` `layer_gap` base 2 stadium C-polygons (lower floor to cave ceiling), `void` pits under course pieces and the spine trench, a `void` canyon and four `void` entrances through the upper slab. Bench agents stand on the lower floor (20 m) at x in [-35, 35] m, y = ±75 m, well inside the stadium's field.
- Existing related issues: ISSUE 26-10-28-04 (b) (overlay laser casts), ISSUE 26-07-31-02 (b) (volume-query cost).

## Design

### Exact-shape region index (`map_data.cpp`)

For lattice vertex `(ix, iy)` and region `r`, list `r` when today's `regionAabbMm` test passes, and in addition, for an interior vertex (`0 < ix < grid_width - 1` and `0 < iy < grid_height - 1`), the region's shape reaches the vertex's square grown by `k_region_index_slack_mm = 1.0` on every side (engineering choice: absorbs rounding in the point tests, as the clearance slacks do):
- `k_circle`: distance from the centre to the closed grown square <= `radius_mm`.
- `k_wall`: distance from segment `a`-`b` to the closed grown square <= `half_width_mm`.
- `k_polygon`: a polygon vertex lies in the closed grown square, or a grown-square corner lies in or on the polygon (`pointInPlanShape`), or a polygon edge meets a grown-square edge (closed segment intersection).

Border vertices keep the bounding-box rule alone: points outside the lattice clamp to them, and the exact square would miss a region that reaches such a point.

Why results do not change: a point whose nearest vertex is `c` lies in `c`'s square (rounding absorbed by the slack). A region dropped from `c`'s list cannot contain that point, so `solidWorkIntervals` and `solidIntervals` produce the same set. `footprintCandidateRegions` covers the footprint's AABB with the squares it unions, so it still finds every region inside the footprint. The one possible difference is `pointInSolidColumn` taking its parity path where a list became empty. That path differs from the full build only for a z strictly inside a gap of at most `k_touch_eps_mm` between two layer-parity intervals (its documented exception). The kernel hash must not move; if it does, stop and report to the developer.

Cost: a per-cell exact test inside each region's bounding box is fine (bake only; loaded maps read the index from the file). Report skatepark's `map_compile` wall time before and after in the step-1 commit message. Over 10 s goes back to the developer.

### z-aware clear square (`jet_clearance.cpp`)

`buildSquareEnvelope` no longer returns false for corner vertices with regions. It collects the union of the region ids listed at the four corner vertices (the nearest vertex of any point in the square is one of them):
- `k_void`: no term. A void region only subtracts from the solid set.
- `k_solid`: one term, a bound on its span over the square, with `[lo_l, hi_l]` = min/max of layer `l`'s finite corner heights (an empty-grid layer reads 0, as `layerSurfaceAt` does):
  - `k_layer_gap` with `b = base_layer`: `[min(lo_b, lo_{b+1}) - 1, max(hi_b, hi_{b+1}) + 1]`; no term when `b + 1 >= layer count` or either layer has no finite corner.
  - `k_layer_offset`: `[lo_b + min(z_min_mm, z_max_mm) - 1, hi_b + max(z_min_mm, z_max_mm) + 1]`; no term when `b >= layer count` or the layer has no finite corner.
  - `k_z_span`: `[min(z_min_mm, z_max_mm) - 1, max(z_min_mm, z_max_mm) + 1]`.
  - The slack is `k_envelope_slack_mm`.
- The layer terms stay as landed. Sound because `solidWorkIntervals`' result is a subset of the layer-parity set plus every applying solid region's span. Void spans only remove; `mergeTouching` only closes gaps of at most 1e-6 mm, inside the 1 mm slack.
- `vertexHasRegions` goes away if unused. Collecting the ids per square must not allocate per call (reuse a `thread_local` vector, as the candidates do).

Effect on skatepark (estimate): squares in the stadium field list only void regions, so a lower-floor ray between floor (20 m) and ceiling (44-56 m) skips its column tests. Squares at the stadium walls still list the solid region and test columns at wall heights.

### Public API sketch

`src/unbound/world/map_data.hpp` (signature unchanged, Doxygen replaced):

```cpp
/// \brief Rebuilds `map->region_index_offsets`/`region_index_ids` from
/// `map->regions` (and `region_points`) against layer 0's grid.
/// \detail Lattice vertex (ix, iy) stands for its square: centre (ix * cell_mm - width_m * 500,
/// iy * cell_mm - depth_m * 500), half side cell_mm / 2. A region is listed at a vertex when its
/// regionAabbMm overlaps that square and, for an interior vertex (0 < ix < grid_width - 1 and
/// 0 < iy < grid_height - 1), its plan shape reaches the square grown by 1 mm on every side
/// (circle: centre within radius of it; wall: segment within half width of it; polygon: a vertex
/// inside it, a corner of it inside or on the polygon, or an edge crossing one of its edges).
/// Border vertices list every region whose AABB overlaps their square. Superset of the exact
/// overlap: every region whose shape meets a vertex's square is listed there. Ids ascending
/// per vertex. A map without layers gets a single 0 offset.
/// \pre Call after mutating regions/region_points; `map` is non-null.
/// map_compile and testing/map_fixtures.hpp both do.
void buildRegionIndex(GameMap* map);
```

`src/unbound/world/jet_clearance.hpp` `clearanceAlong` `\detail`: replace "with no region-index entry at the square's four corner vertices, and with the sample's z outside the solid envelope its layers' corner heights bound" with "and with the sample's z outside the square's solid envelope: the bounds its layers' corner heights give the layer-parity solids, plus, for every `k_solid` region listed at one of the square's four corner vertices, the bound those heights give its span (`k_void` regions add nothing)". Everything else stays.

## Acceptance criteria

1. `regionIndexIsSupersetOfExactOverlap` holds for every fixture map that has regions and for the compiled skatepark and cave maps.
2. At every interior vertex, every listed region's shape reaches the vertex's square grown by 1 mm. A vertex inside the hole of a ring-shaped polygon region, farther than one cell from its edges, lists nothing. At every border vertex, the list equals the bounding-box rule's.
3. `clearanceAlong` equals the reference march (every sample, `pointInSolidColumn` plus every `structureContainsPoint`) on every class of the test contract, the landed classes included.
4. `pointInSolidColumn` agrees with membership in `solidIntervals` at seeded points of skatepark and cave, under the exception its header documents.
5. The kernel identity test passes with its hash unedited, and every existing test passes unedited.
6. The step-3 commit message carries: (a) `tools/profile.sh perf` on `skatepark_laser` at main and at this plan; `pointInPlanShape`'s self share must fall from ~24.7 % to under 5 %; (b) `python3 tools/bench/compare.py` for `skatepark_laser`, `skatepark_knowledge` and `skatepark_firefight` (`-c opt`, base = main, new = this plan) with no row REGRESSED; (c) the skatepark bake time before and after. Run benches and profiles with no other agent building or testing, every run starting at loadavg <= 1. If (a) or (b) fails, it goes back to the developer before merge.
7. `tools/run_tests.sh` and the three merge-gate scripts pass.

## Test contract

- `buildRegionIndex` (from its Doxygen):
  - superset: `regionIndexIsSupersetOfExactOverlap` on every fixture with regions, on a map with all three shapes (`makeAllShapesMap` in `region_test.cc`), and on the compiled skatepark and cave maps (test data `//maps:skatepark_fpsmap`, `//maps:cave_fpsmap`; rebuild their index with `buildRegionIndex` and also check the file's own).
  - tightness at interior vertices: every listed (vertex, region) pair passes `shapeOverlapsSquareExact(region, points, cx, cy, half_cell + 1)`.
  - a ring polygon (outer square, inner square hole, joined by a slit, as the stadium C is) on a flat 4 m-cell map: interior vertices more than one cell inside the hole list nothing; vertices on the ring list it.
  - a circle, a wall and a polygon whose bounding box touches a square that the shape misses by more than 1 mm: not listed at an interior vertex, listed at a border vertex.
  - ids ascending per vertex (`regionIndexStructureIsWellFormed`).
- `clearanceAlong` against the reference march (extend the landed tests): squares with only void regions (rays through the void span and outside it); squares with a solid region of each extent (`k_layer_gap`, `k_layer_offset`, `k_z_span`), rays at the span's bounds ±{0.5, 1, 2} mm and through it; a void region inside a solid one (later void re-carving) and a solid one inside a void one; a region whose `k_layer_gap` base layer is the top layer (no span); the real-map class on skatepark and cave with starts on each floor (skatepark lower floor at 20 m + 0.5 to 3 m, upper floor, and in the canyon) as well as the landed random starts.
- `pointInSolidColumn` vs `solidIntervals` membership at 2000 seeded points per map (skatepark, cave), z from 1 m below the lowest layer to 10 m above the highest, skipping points within 1e-6 mm of an interval bound.
- Smoke: `tools/run_tests.sh` and the kernel identity test with its hash unchanged.
- Do not test: timings, which code path ran, the slack values beyond the documented 1 mm contract of the index, bake time.

## Playtest steps

None: query results are unchanged (pinned by the reference tests and the kernel hash), and no map looks or plays differently.

## Sequencing

1. Exact-shape `buildRegionIndex` with its Doxygen and index tests. Builds alone; every map regenerates through its genrule. Record skatepark's bake time before and after.
2. z-aware `buildSquareEnvelope` and the `clearanceAlong` Doxygen with the reference-march tests. Builds alone.
3. Profile and bench (quiet machine), output in the commit message (an empty commit if nothing else changes).

Each step builds and passes on its own. Lands before PLAN-laser-mark. Its files are disjoint from every other open plan except that laser-mark depends on it.

## Open questions

(none)

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (slacks: engineering choice, stated; 24.7 % and the call split: the idle-machine profile; 10 s bake bound: engineering choice; skatepark facts: its generator).
- [x] No new dependency edge violates MAP.md; no include cycle (`pointInPlanShape` is in `:world` with `buildRegionIndex`; `jet_clearance` already reads `map.regions`).
- [x] Simulation invariants in GUIDELINES.md hold: both changes keep query results; no state, time, wire or version change.
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
