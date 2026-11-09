# PLAN-layer-pair-bounded: a layer pair that exists only inside its footprints (data and sim)

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (fourth of its parts: "layer extents" in data, file format and simulation)
Concept sources: none (no guidance CSV row covers map geometry; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A map can end a slab at a border the author draws: a ceiling layer and the ground layer above it may be marked bounded, and the slab between them then exists only inside the plan footprints of the solid layer-gap regions placed on that pair. Outside, the simulation sees neither layer, whatever their samples say; at the border it meets a vertical face.
This is the simulation half of the backlog's "layer extents". It replaces the cell-wide seam ramp and the buried-layer workarounds once the manifest, render and map-port plans follow; no shipped map changes here.

## Scope

- In:
  - `MapLayer::pair_bounded`, stored in `.fpsmap`, kept by `transformMapOrientation`.
  - Layer parity (`solidIntervals`, `pointInSolidColumn` and everything built on them) includes a bounded pair only where the column lies inside a footprint region of that pair.
  - A footprint region contributes no span of its own (parity holds it), so region order cannot re-fill a shaft carved through the slab.
  - Doxygen for the rule in `map_data.hpp`, `volume_sample.hpp`, `physics/volume_contact.hpp`.
- Out (non-goals and follow-ups):
  - No new record type, index or `FaceOrigin`: the "extent" of the backlog is the flag plus ordinary `k_solid`, `k_layer_gap` regions. The developer chose a list of footprints per pair; the region list is that list.
  - No lateral-contact code: the border is the footprint region's boundary, which `nearestBoundaries`, `sweepBoundaries`, `boundaryPushOuts`, the projectile sweep and ski locks already handle. Do not touch them.
  - A trailing unpaired ceiling layer cannot be bounded (a `k_layer_gap` region needs the layer above); the flag is ignored there.
  - Manifest, bake validation, mirror expansion, export, `map_pack`, editor: next plan. Until it lands only code-built maps can set the flag.
  - Render: `terrain_mesh` still draws both layers of a bounded pair everywhere, and `heightRangeMm`, `shell/follow_camera_pose.cpp` `maxTerrainHeightMm`, `tutorial/director.cpp` and `overview_terrain` read raw samples; the render plan and the layer-0-reader plan (issue 26-10-11-14) take those. The footprint region's wall is already drawn by the region wall builders.
  - `world/jet_clearance.cpp` stays as it is: its square envelope counts a bounded pair everywhere, which is a superset of the solid and therefore only skips less.
  - Later plans of the same draft: manifest and bake (below); extents in render (clip both layers to the footprints, "draw a face only where it bounds the merged solid"); tutorial and rabbit_hole ports with kind masks removed; top-exposed-surface query.
  - For the manifest plan, found here: layer heights are interpolated per cell, so the heights at the border come from the samples of every cell the border crosses. Samples "outside the extent" are free only beyond that ring of cells; `validateLayerOrder` must keep checking the ring.

## Current state

- `src/unbound/world/map_data.hpp` `MapLayer`: grid size, `heights_m`, `normals_xyz_m`, `kinds`, `style`. `map_data.cpp` `saveMap` / `loadMap` write and read per layer: sizes, cells, kind bytes, 12 style floats (format comment at the top of the file).
- `src/unbound/world/volume_sample.cpp`:
  - `buildBaseParity`: bedrock up to layer 0, then for each odd layer i with a partner the slab [h(i), h(i+1)] when both are finite and ordered, with layer faces as bounds; a trailing odd layer is rock to +infinity.
  - `solidWorkIntervals`: parity, then every region listed at the column's cell (`columnCellIndex`, `region_index_*`) whose shape holds the point (`pointInRegionShape`) subtracts or adds its span in stored order, then `mergeTouching`.
  - `pointInLayerParity`: the allocation-free form of parity that `pointInSolidColumn` uses in a column without listed regions.
- `src/unbound/world/map_compile_lib.cpp`: `flipLayerX` copies the whole `MapLayer`; the quarter-turn rotation builds a fresh `MapLayer` and copies `style` and the arrays field by field.
- `src/unbound/physics/volume_contact.cpp` `pinchDepth`: reads layers `floor_layer` and `floor_layer + 1` directly, then returns 0 when `pairOpenOver` finds that the upper layer bounds no void from below in `solidIntervals` and the rock holding the floor tops out within reach.
- A `k_solid`, `k_layer_gap` region on an odd base layer fills the slab between a ceiling and its ground, which parity already holds; no shipped map has one (`grep` of `maps/*_source/*.json`: the solid layer-gap regions are on base 0).
- `//src/unbound/world:world` holds `map_data.hpp`, `region.hpp` and `volume_sample.hpp`; 588 of the tree's targets depend on it.

## Design

Two modules (world, one Doxygen edit in physics). No new file, no new dependency edge, no thread, config or wire change. `.fpsmap` gains one byte per layer (unversioned dev format; every map is rebaked by the build).

Rule. For an odd layer index i with a layer i + 1: when `layers[i].pair_bounded` is false the pair is total, as today. When it is true, the pair's footprint regions are the regions with `sign == k_solid`, `extent == k_layer_gap` and `base_layer == i`, and at a column (x, y):
- the slab [h(i), h(i+1)] is part of layer parity exactly when (x, y) lies inside at least one footprint region (`pointInRegionShape`, the test every region uses; candidates from the per-cell region index, as for regions);
- a footprint region is skipped in the region pass of `solidWorkIntervals`.
A bounded pair without a footprint region exists nowhere. A region that is not a footprint region (a void shaft, a z-span block) acts on the result as before, wherever it stands in `GameMap::regions`.

Code, as probed (`volume_sample.cpp`, anonymous namespace, before `buildBaseParity`; give each function its Doxygen):

```cpp
bool isPairFootprint(GameMap const& map, Region const& r) {
    return r.sign == RegionSign::k_solid && r.extent == RegionExtent::k_layer_gap &&
           r.base_layer < map.layers.size() && map.layers[r.base_layer].pair_bounded;
}

bool pairPresentAt(GameMap const& map, std::size_t ceiling_layer, double x_mm, double y_mm) {
    if (!map.layers[ceiling_layer].pair_bounded) return true;
    std::optional<std::size_t> const cell = columnCellIndex(map, x_mm, y_mm);
    if (!cell.has_value() || map.region_index_offsets.size() <= *cell + 1) return false;
    for (std::uint32_t index = map.region_index_offsets[*cell];
         index < map.region_index_offsets[*cell + 1]; ++index) {
        Region const& r = map.regions[map.region_index_ids[index]];
        if (r.base_layer == ceiling_layer && isPairFootprint(map, r) &&
            pointInRegionShape(map, r, x_mm, y_mm)) {
            return true;
        }
    }
    return false;
}
```

- `buildBaseParity`: the paired branch's condition gains `&& pairPresentAt(map, i, x_mm, y_mm)`.
- `pointInLayerParity`: the paired branch's condition gains `&& pairPresentAt(map, i, x, y)`.
- `solidWorkIntervals`: after `if (!pointInRegionShape(map, r, x, y)) continue;` add `if (isPairFootprint(map, r)) continue;`.

Data and format:
- `MapLayer` gains `bool pair_bounded = false;` after `style`.
- `saveMap` writes it as one `uint8` (0 or 1) after the layer's 12 style floats; `loadMap` reads it there (non-zero is true); the format comment gets the line `uint8 pair_bounded` under the style line.
- `map_compile_lib.cpp`, the quarter-turn layer rotation: `out.pair_bounded = layer.pair_bounded;` beside `out.style = layer.style;`.

Why no lateral code: the footprint region is an ordinary solid layer-gap region, so its boundary is a vertical face spanning the pair's two heights at the boundary point. The probe below shows bodies stopped at it by the existing sweep and push-out, and `pinchDepth` returning 0 outside a footprint through its existing `pairOpenOver` rule.

Probe `generated/probe/layer-extents-1/` (BASE `33c53a8e12a1e1e5c307e41eb54a3f109d5220b3`; sanity lines passed: with the flag off the fixture's outside column shows today's two intervals, and `kernel_identity_test` passes with the change; one fix, a struct rename in the probe test). Fixture: flat ground, a 20.6 m square footprint, inside it a 10 m top with a 3 m ceiling on one half and the ceiling lying on the ground on the other, and outside it a false ceiling at 1 m and top at 1.5 m.
- Columns: outside the footprint one interval topping at the ground; inside the hollow half the ground and the slab from 3 m to 10 m with layer faces; inside the solid half rock to 10 m. `pointInSolidColumn` agrees with `solidIntervals` at all 688127 sampled points.
- Per suit (light, medium, heavy), through `step`, never buried in any run:
  - walking and skiing into the solid half's cliff stops with the feet at border + capsule radius (10600, 10800, 11000 mm for a border at 10300 mm), at ground height;
  - walking at the hollow half passes under the slab and out the far side;
  - walking off the top lands on the ground outside; a drop outside lands at 0, not on the false layers; a drop on the top rests at 10 m; a heavy dropped 100 mm into the border is pushed out to border + radius;
  - walking under the slab toward the solid half stops about 0.6 to 0.7 m before the ceiling meets the ground (the existing pinch rule).
- `pointInSolidColumn`: 73 ns per call outside a footprint, 242 ns inside (the region path every column with a listed region already takes).
- Passing unchanged with the change: `//src/unbound/physics:kernel_identity_test`, `:rabbit_hole_map_test`, `:cave_sim_test`, `:volume_contact_test`, `//src/unbound/world:volume_sample_test`, `:rabbit_hole_map_test`, `:jet_clearance_test`.

### Public API sketch

`src/unbound/world/map_data.hpp`:

```cpp
struct MapLayer {
    // ... existing members ...

    /// \brief On a ceiling layer (odd index i) that has a layer i + 1 above it: the slab between
    ///   the two exists only inside the footprints of this pair's footprint regions.
    /// \detail The pair's footprint regions are the regions with sign k_solid, extent k_layer_gap
    ///   and base_layer == i; a column is inside when it lies in the plan shape of at least one of
    ///   them (pointInPlanShape's rule per shape). Outside, neither layer bounds anything, whatever
    ///   its samples hold; a bounded pair without a footprint region exists nowhere. The border is
    ///   a vertical face: the footprint region's boundary, from layer i's height to layer i + 1's
    ///   at each boundary point. Heights are interpolated per grid cell, so the two layers'
    ///   samples must be authored on every cell a footprint touches. Ignored on layer 0, on even
    ///   layers and on a ceiling layer without a layer above. Saved in the map file.
    bool pair_bounded = false;
};
```

`src/unbound/world/volume_sample.hpp`, `solidIntervals`: add after the paragraph on layer parity:

```cpp
/// A pair whose ceiling layer is `pair_bounded` (MapLayer) contributes its slab only at a column
/// inside one of the pair's footprint regions; elsewhere the pair is left out and every other
/// layer keeps its own role. A footprint region adds no span of its own in the region pass, so
/// it never re-fills what a k_void region listed before it carved; every other region acts on
/// the result in stored order as described below. Bounds of a bounded pair's slab are layer
/// faces, as for any pair.
```

`pointInSolidColumn`: its agreement statement stands; add "A bounded pair follows the same rule in both paths."

`regionBoundaryLoop`, `nearestBoundaries`, `sweepBoundaries`: no text change; a footprint region is a k_solid k_layer_gap region to them.

`src/unbound/physics/volume_contact.hpp`, `pinchDepth`: add to `\detail`: "Outside the footprints of a bounded pair (MapLayer::pair_bounded) whose ceiling is `floor_layer + 1`, that layer bounds no void, so the result is 0 by the same rule as for a carved or merged pair."

`src/unbound/world/map_compile_lib.hpp`, `transformMapOrientation`: the list of what turns with the map gains "each layer's pair_bounded".

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/map_data.hpp`, `world/volume_sample.hpp` | `//src/unbound/world:world` | 588 | one member plus Doxygen; sequencing step 1 carries the member, alone |
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 114 | one Doxygen phrase |
| `physics/volume_contact.hpp` | `//src/unbound/physics:types` or `:sim` (the target that lists it) | not counted, physics-wide | one Doxygen sentence |

Size: 7 changed files (`map_data.hpp/.cpp`, `volume_sample.hpp/.cpp`, `map_compile_lib.hpp/.cpp`, `volume_contact.hpp`), two modules, about 50 coder turns.

### Derived data

- `.fpsmap`: layout changes by one byte per layer; all maps are build products and rebake. A stale `.fpsmap` outside the build fails to load (issue 26-09-06-00, unchanged).
- Kernel hash: unchanged (probe); snapshot and replay versions untouched (a map is not in a snapshot).
- Hold tables, layouts, relation tests: none.
- STATUS for the orchestrator: "Simulation core" (the world is a solid volume: add the bounded pair), "Current versions" (`.fpsmap` line stays "rebake all").

## Acceptance criteria

- On a map with a bounded pair, `solidIntervals` at a column outside every footprint region equals the same map's result with both layers of the pair removed; inside a footprint it equals the same map's result with the flag off and the footprint regions removed.
- A `k_void` region through a bounded slab carves it whether it is stored before or after the pair's footprint region.
- `pointInSolidColumn` agrees with `solidIntervals` on such a map inside, outside and on both sides of the border.
- For each suit, a body walking into the border where the slab's span covers its height is stopped with its axis one capsule radius outside the border and is never inside solid; where the slab's underside is above its head it walks through.
- `saveMap` then `loadMap` returns every layer's `pair_bounded`; `transformMapOrientation` keeps it for every flip and quarter turn.
- With no layer flagged, every existing test passes unchanged and `k_kernel_identity_hash` is unchanged.
- `git diff` shows no change in `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `physics/volume_contact.cpp`, `physics/body_contacts.cpp`, `world/jet_clearance.cpp` or any file under `src/unbound/render`.
- `tools/run_tests.sh` (which rebakes and loads every map), `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Maps are built in code (the probe's fixture is a good shape: flat ground, a footprint off the lattice lines, a hollow half and a solid half, and wrong heights beyond the ring of cells the border crosses); `buildRegionIndex` after placing regions.

`solidIntervals` / `pointInSolidColumn`
- Classes of column: outside every footprint; inside one; inside two overlapping footprints; inside the second of two disjoint footprints of one pair; in a cell the border crosses, on either side.
- Classes of map: flag off (a solid layer-gap region on the pair changes nothing); flag on with a polygon, a circle and a wall footprint; flag on without any footprint region (pair absent everywhere); two bounded pairs stacked; a bounded pair under a total pair (the upper pair is unaffected outside); a void shaft through the slab stored before and after the footprint region; a solid `k_z_span` region standing outside the footprint.
- Assert: the relations of the first two acceptance criteria; bounds of the slab are layer faces with the layers' indices; the two functions agree over a sweep of points.
- Ignored flag: on layer 0, on an even layer, on the top layer of an even-count stack: results equal the unflagged map.

`nearestBoundaries` / `sweepBoundaries` (unchanged functions, new use)
- A cylinder within its radius of the border, with a z span overlapping the slab at the border point, gets a contact whose normal points out of the footprint; one whose z span lies under the slab's underside gets none. A sweep from outside into the footprint at slab height hits; under the slab it does not.

`pinchDepth`
- Outside the footprints, with the bounded ceiling's samples lower than a body above the floor: 0. Inside, where the ceiling is lower than the body: positive as today.

`saveMap` / `loadMap`, `transformMapOrientation`
- Round trip of mixed flags over several layers; each flip and quarter turn.

Smoke, through `stepWorld`, for each suit: walk into the border cliff (stopped one radius out, never `insideSolid`), walk under the hollow part and out, walk off the top and land on the ground outside, drop outside onto the ground.

Must not be tested: the probe's millimetre figures or timings, the per-cell index contents, the anonymous-namespace helpers by name, tuning constants, how far before the ceiling a pinch stops a body.

## Playtest steps

None. No baked map can set the flag until the manifest plan lands, and nothing draws a bounded pair correctly until the render plan; the first playable check belongs to the map-port plan.

## Sequencing

Start after PLAN-loop-resample has merged (both edit `world/volume_sample.*`). Steps in order; each builds and leaves the tree green.

1. Data and format: `MapLayer::pair_bounded` with its Doxygen in `map_data.hpp`; `saveMap`, `loadMap` and the format comment in `map_data.cpp`; the rotation copy in `map_compile_lib.cpp` and the phrase in `map_compile_lib.hpp`. One commit; this is the shared-header step (rebuilds 588 targets and rebakes every map).
2. Sim: the two helpers and three edits in `volume_sample.cpp`; the Doxygen in `volume_sample.hpp` and `physics/volume_contact.hpp`.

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
