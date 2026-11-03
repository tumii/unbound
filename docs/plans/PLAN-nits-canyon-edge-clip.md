# PLAN-nits-canyon-edge-clip: terrain cells crossed by one region edge are clipped, not drawn whole

Status: ready
Pair: normal (one render algorithm in one file pair, with a probe; no sim, wire or threading change)
Backlog source: docs/backlog/some-additional-nits.md:
> * skatepark: ragged edges at crack (screenshot_20261012_080421.png)

Concept sources: none (render defect).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

The skatepark canyon's rim shows saw teeth where the terrain should end cleanly at the canyon wall. The same defect hits every polygon region whose vertices lie further apart than a terrain cell. Clipping such cells along the edge makes every region rim as clean as the stretches that already are.

## Scope

- In: `clipCellAgainstLoop` (`src/unbound/render/terrain_mesh.cpp`) handles a cell that exactly one loop edge crosses with no loop vertex inside the cell. The `terrain_mesh.hpp` header comment states it.
- Out:
  - Issue 26-08-03-00 (b): a boundary that grazes a cell with no cell corner inside the region. Its corner-based straddle detection is a different case.
  - Issue 26-10-26-16 (z-span voids).
  - The pit polygons' 4 m densification in `gen_skatepark.py`: it stays; it is harmless.

## Current state

- Probe (scene viewer, this planning session, `--map skatepark`, free world camera under the canyon's south rim):
  - camera `125000,-10000,25000` looking at `125000,15000,48000`;
  - and `30000,-58000,30000` looking at `30000,-40000,49000`.

  The ceiling's edge alternates smooth stretches, showing the wall's orange lip line, with saw-tooth stretches where the brown ceiling overhangs the lip. The teeth are about a quarter metre. The defect is still present on `main`.
- Cause, from the code:
  - The canyon (`gen_skatepark.py` `canyon()`) is a `void`, `layer_gap`, `base_layer 3` polygon with vertices about 12 m apart. `regionBoundaryLoop` emits a polygon's vertices verbatim (`world/volume_sample.hpp:380`). Terrain cells are 4 m.
  - `emitClippedCell` (`terrain_mesh.cpp:460`) finds a straddling cell by its corners and calls `clipCellAgainstLoop` (line 212).
  - That function collects runs of loop vertices inside the cell's box. With no loop vertex inside, `runs` is empty, so `runs.size() != 1` returns `nullopt`.
  - The caller then halves the cell, and the halves have no vertex either. At `k_max_clip_subdivision_depth` (4) every sub-cell is drawn whole: 4 m / 16 = 0.25 m overhang teeth.
  - Cells that contain a loop vertex clip correctly; those are the smooth stretches.
- `clipSegmentToBox` (line 130, Liang-Barsky) gives a segment's `[t0, t1]` inside the box. `perimeterParam` (line 156) and the marker/splice logic after it already handle an entry and exit point with a block of loop vertices between them.
- Tests in `terrain_mesh_test.cc`: `ShaftClipDropsNoAreaFromEitherClippedLayer` (line 659), `NoHeightCrackAlongClippedLayerGridEdges` (796), `ClippedTrianglesWindConsistentlyWithStoredNormals` (886), `ClippedLayersEmitNoDegenerateTriangles` (910).

## Design

In `clipCellAgainstLoop`, when no loop vertex lies in the box (today the `start_scan` scan finds every vertex outside and `runs` comes out empty):
- Collect the loop segments `i -> i + 1` whose `clipSegmentToBox` range is valid with `t0 < t1` (they pass through the box's interior, not only touch a corner).
- Exactly one such segment: it is the boundary inside this cell, a straight chord, which is the true boundary (the loop is the polygon itself, and the region's wall is extruded from the same vertices). Entry point at `t0`, exit point at `t1`. Splice an empty block between them through the same marker and orientation logic the one-run case uses, with `entry_pt`/`exit_pt` from that one segment.
- Zero or more than one such segment: return `nullopt` as today. The caller subdivides; a pinched cell with two edges subdivides until each sub-cell holds one edge or one vertex.

The `terrain_mesh.hpp` header block ("Region surface clipping") gains one sentence after "...clipped against that boundary rather than dropped or drawn whole:": "A cell that one loop edge crosses, with no loop vertex inside the cell, is clipped along that edge."

### Public API sketch

No signature changes. The contract the tester reads is the `terrain_mesh.hpp` header block on region surface clipping, plus `buildTerrainChunks`, as amended above.

### Blast radius

`src/unbound/render/terrain_mesh.hpp/.cpp`, target `:terrain_mesh`, 42 dependents. Expected size: 2 files, about 30 coder turns.

### Derived data

None (render mesh only).

## Acceptance criteria

1. A layer clipped by a polygon void whose edge crosses cells with no vertex in them emits no triangle whose centroid lies inside the region's footprint by more than 1 mm.
2. The four existing clip tests pass unchanged.
3. On the skatepark map, no triangle of layer 3 or 4 has its centroid inside the canyon's footprint by more than 1 mm.
4. `tools/run_tests.sh` and the merge gates pass.

## Test contract

- `buildTerrainChunks` on a flat test map with one `k_void`, `k_layer_gap` polygon region: a large square rotated 30 degrees with vertices 40 m apart over 4 m cells, so most boundary cells contain no vertex.
  - (a) No triangle centroid of either clipped layer lies strictly inside the footprint by more than 1 mm (`pointInRegionFootprint` with a 1 mm inward offset, or a distance test).
  - (b) The emitted area of each clipped layer equals the layer's full area minus the region's area, within 0.1 %.
  - (c) No degenerate triangles.
- The same map with the square's edges axis-aligned through cell centres: the same three relations hold.
- Skatepark smoke: load `//maps:skatepark.fpsmap`; layers 3 and 4 have no triangle centroid inside the canyon by more than 1 mm. The canyon is the map's only polygon `k_void` region with `base_layer == 3`; the four entrances there are circles.
- Must not be tested: triangle counts, the subdivision depth.

## Playtest steps

P-REN-65:
- Setup: `./play --host`, `/force map skatepark`. On the lower floor, walk under the canyon and look up at its rims at 10 m and 40 m.
- Correct: the brown ceiling ends cleanly at the canyon wall's orange lip all along both rims.
- Wrong: saw teeth anywhere along a rim; a gap between the ceiling and the wall.
- Art critic: the two probe cameras in "Current state", added as `tools/scene_viewer/scenes/map_b_skatepark_canyon_rim.sh` in step 2. Two `--out` directories, `rim_straight` and `rim_diagonal`, `--size 1280x720 --at 100`, the default HUD.

## Sequencing

1. `terrain_mesh.cpp`: the single-edge case; the `terrain_mesh.hpp` sentence. Builds alone. Commit.
2. The scene script `map_b_skatepark_canyon_rim.sh`, shaped like `map_a_skatepark_towers.sh`, with a header saying correct and wrong as in P-REN-65. Shoot it and keep the PNGs for the art critic. Commit.

Shares no file with any other ready plan.

## Out of scope / follow-ups

- Issue 26-08-03-00 (b), corner-less grazes.

## Open questions

None.
