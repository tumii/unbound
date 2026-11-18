# PLAN-finite-heights-render: the terrain renderer takes finite heights as a precondition

Status: ready
Requires: `PLAN-finite-heights` merged (`loadMap` rejects a non-finite height; `MapLayer` documents every height as finite).
Pair: low (one module, render only, no sim, wire or threading change; every edit is a listed deletion)
Backlog source: none; the render half of the finite-heights clean-up, split off by the developer. Low priority: nothing a player notices.
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Once `PLAN-finite-heights` lands, every map the game holds has finite layer heights. The terrain mesh and the region-wall mesher still carry branches and Doxygen for a non-finite height, which is now outside the contract. This plan deletes them and states the precondition, so the renderer and the world queries share one contract.

## Scope

- In:
  - `render/terrain_mesh.hpp`/`.cpp`: the `isfinite` guards and the non-finite sentences go; `buildTerrainChunks` (and so `heightRangeMm`) gains the precondition.
  - `render/region_wall_faces.hpp`/`.cpp`: the same, and `emitRegionFaces` gains the precondition.
  - Existing test cases that build non-finite heights in `terrain_mesh_test.cc`, `terrain_hidden_faces_test.cc` and `terrain_bounded_test.cc` are deleted or rewritten as listed under Sequencing.
- Out (non-goals and follow-ups):
  - `k_no_vertex` and the four-corner `k_no_vertex` test in the chunk loop stay. A sample a bounded pair does not use (`pairSampleInUse`) still emits no vertex.
  - `world/terrain_square.*` unchanged (same reason as in `PLAN-finite-heights`).
  - These test helpers keep their `isfinite` lines: `terrain_shipped_faces_test.cc` `surfaceAt` (79) and the skip at 214, and `terrain_bounded_test.cc` `referenceRange` (522). They run on finite maps, where the lines are always true, and are harmless.
  - The other `isfinite`/NaN handling in `render/` (`surface_nets.cpp`, `structure_mesh.cpp`, `mesh_quality.hpp`, `glow`, `detail_level`, `view_cull`, `agent_cull`, `spectator_hud_geometry`) concerns other inputs, not layer heights. Not touched.

## Current state

Read at `049f52c`.

- `render/terrain_mesh.hpp`:
  - 55-56 is the block comment "A non-finite height emits no vertex and drops every quad it is a corner of, so no NaN reaches a vertex, an index, or a chunk's bounds."
  - `buildTerrainChunks` (196): 92 "A cell with a non-finite corner draws nothing."; 94-95 "two layers have met when at all four corners both have a finite surface sample and the heights differ by at most 0.1 mm"; its `\pre` at 195 says "Every layer of a bounded pair has layer 0's grid size, and `buildRegionIndex` has run."
  - `heightRangeMm` (211): 207-209 "Non-finite heights are skipped, and so is every sample ... so neither a non-finite height nor an unauthored sample can move the range"; `\pre As buildTerrainChunks.`
- `render/terrain_mesh.cpp`; everything up to 639 is in the anonymous namespace:
  - 27-29: `k_no_vertex`'s doc says "(a non-finite height)". It is also what an unused bounded-pair sample leaves (vertex emission at 909-910).
  - `dropSparingSpanSegments` 296-360: doc 300-305 ("A cell with a non-finite corner height keeps its list ...", "has finite corner heights and"); the `finite` lambda at 323-325, used at 333 and 343.
  - `cell_coincident` 712-727 (`isfinite` at 721).
  - `shared_with_below` 798-806 (804).
  - The span-cut loop's `all_of(isfinite)` skip at 857-859; `z` from `corner_mm_of` (825-831, plain heights times 1000) stays in use below it.
  - Vertex emission 909; the comment at 931 "A cell with a non-finite corner emits nothing."
  - `heightRangeMm` 1048-1067 (1055; an inline comment at 1066 "no finite sample: degenerate but safe").
- `render/region_wall_faces.cpp`; everything up to 408 is in the anonymous namespace:
  - `capHeightMm` 108-124 (`isfinite` at 117; comment 100-101 "or a non-finite height, same as resolveRegionSpan's own invalidity").
  - `boundHeights` 210-226 (223 `out[k] = std::isfinite(h) ? h : probed;`; doc 211-212 "(the probed height where that is not finite)").
  - `capPieces` 267-... (321; doc 272-273 "A layer with a non-finite corner height in the cell adds no split.").
- `render/region_wall_faces.hpp` 81: "(the bound's probed height at the midpoint where that is not finite)" in `emitRegionFaces` (104). `emitRegionFaces` has no `\pre`.
- Tests that build non-finite heights:
  - `terrain_mesh_test.cc`:
    - the fixture `makeLayeredMap` (437-458) puts a NaN at (`k_shaft_ix`, `k_shaft_iy`) on layers 1 and 2;
    - its users are `EveryLayerIsMeshed` (530), `HoleCellEmitsNoVertexAndDropsEveryQuadTouchingIt` (544), `NoNanReachesAVertexOrAChunksBounds` (565), `ANonFiniteCornerOnLayerZeroDropsOnlyTheCellsAroundIt` (596), `HeightRangeSpansEveryLayerAndIgnoresHoles` (628), `HeightRangeIgnoresANonFiniteHeightOnEveryLayer` (639) and `CeilingLayerOfAPlainStackIsCounterClockwiseFromAbove` (1233);
    - `HeightRangeOfAMapWithoutFiniteSamplesIsZero` (652) builds an all-NaN layer.
  - `terrain_hidden_faces_test.cc`: `ANonFiniteCornerOnTheUpperLayerIsNotMet` (168), `ANonFiniteCornerOnTheLowerLayerIsNotMet` (176).
  - `terrain_bounded_test.cc`: `TerrainBoundedPair.ChangingUnusedSamplesLeavesTheMeshIdentical` (446, spoil value `{nan, nan}`) and `HeightRangeMmBounded.UnchangedWhenUnusedSamplesChange` (548, spoil value `{NaN, 0.0}`).
- No STATUS, MAP or issue text mentions non-finite heights in the renderer.

## Design

### Bit-exactness

The argument is the one in `PLAN-finite-heights`. Each removed test checks a float height, or a height times 1000 in double, or a `layerSurfaceAt` height; all of these are finite when the map's heights are. So every removed test was true and every removed skip was never taken, and on valid maps the mesh and the height range are bit-identical.

Probe `finite-heights-1` (`generated/probe/finite-heights-1/`, BASE `049f52c`) found 0 non-finite heights over all 22 shipped maps. After `PLAN-finite-heights`, `loadMap` rejects any other file.

### Deletions per site (no other logic changes)

`terrain_mesh.cpp`:
- `k_no_vertex` doc: "Marks a lattice point that emitted no vertex (a sample a bounded pair does not use, `pairSampleInUse`); every cell touching it is dropped."
- `dropSparingSpanSegments`:
  - delete the `finite` lambda; delete `if (!finite(z)) continue;`; the neighbour test becomes `if (spanSpares(clip, nz)) return;`;
  - in the doc, delete the two sentences "A cell with a non-finite corner height keeps its list. So such a span loop neither marks the cell nor splits its terrain.", and "when the cell across that edge has finite corner heights and is not spared" becomes "when the cell across that edge is not spared".
- `cell_coincident`: `if (std::abs(hb - ha) > k_coincident_height_m) return false;`.
- `shared_with_below`: `return std::abs(mine - theirs) <= k_coincident_height_m;`.
- Span-cut loop: delete the three-line `all_of(isfinite)` skip.
- Vertex emission: delete `if (!std::isfinite(height_m)) continue;`.
- The comment at 931 becomes "A cell with a corner that emitted no vertex emits nothing."
- `heightRangeMm`: delete the `isfinite` skip and the inline comment at 1066. The `min_m > max_m` test stays: a map with no counted sample (no layers, or only unused bounded-pair samples).

`region_wall_faces.cpp`:
- `capHeightMm`: delete `if (!std::isfinite(h)) return std::nullopt;`; the comment ends at "nullopt there means an out-of-range layer."
- `boundHeights`: `out[k] = layerSurfaceAt(...).height_mm.numerical_value_in(mm);`; the doc drops "(the probed height where that is not finite)". `probed` is still used for a region face.
- `capPieces`: delete the `all_of(isfinite)` skip and the doc sentence "A layer with a non-finite corner height in the cell adds no split."

Modules: `render` only. No new file, edge, BUILD change, thread, config, key or format change. Numbers: none.

### Public API sketch

Signatures are unchanged; only Doxygen changes.

```cpp
// render/terrain_mesh.hpp
// (block comment at 55-56 deleted with its separator line)

/// \brief (unchanged)
/// \detail Ordered by layer, then row, then column; a chunk without triangles is not returned.
///   Empty when the map has no layers, `cells_per_chunk <= 0`, or no layer has a grid of at
///   least 2x2 samples.
///
///   Hidden faces. In a cell, two layers have met when at all four corners their heights differ
///   by at most 0.1 mm. (rest unchanged)
/// \pre Every layer height of `map` is finite (MapLayer); every layer of a bounded pair has
///   layer 0's grid size, and `buildRegionIndex` has run.
[[nodiscard]] std::vector<TerrainChunk> buildTerrainChunks(GameMap const& map,
                                                           int cells_per_chunk = 64);

/// \brief (unchanged)
/// \detail Every sample of a bounded pair's two layers that is not in use (`pairSampleInUse`) is
///   skipped, so an unauthored sample cannot move the range; a map with no counted sample yields
///   `{0, 0}`.
/// \pre As buildTerrainChunks.
[[nodiscard]] HeightRangeMm heightRangeMm(GameMap const& map);

// render/region_wall_faces.hpp, emitRegionFaces
///   ... a bound whose face is a layer has `layerSurfaceAt` of that layer at the vertex; a bound
///   whose face is a region has the probed height at both; ...
/// \pre Every layer height of `map` is finite (MapLayer).
```

### Blast radius

| Header | Target | `rdeps(//..., t)` of 1449 |
|---|---|---|
| `render/terrain_mesh.hpp` | `//src/unbound/render:terrain_mesh` | 60 |
| `render/region_wall_faces.hpp` | `//src/unbound/render:region_wall_faces` | 29 |

Union: 64. Neither header is shared beyond the render subtree.

Size: 4 production files and 3 test files, one module, about 30-40 coder turns.

### Derived data

None.
- Mesh output of every shipped map is unchanged (bit-exact); `terrain_shipped_faces_test` and `terrain_clip_test` stay unedited and green.
- No baked map, kernel hash, snapshot version or relation test is involved.

## Acceptance criteria

- `grep -c "isfinite"` is 0 in `render/terrain_mesh.cpp` and in `render/region_wall_faces.cpp`.
- `grep -n -i -w "finite\|non-finite\|nan"` prints nothing for `render/terrain_mesh.hpp`, `render/terrain_mesh.cpp`, `render/region_wall_faces.hpp` and `render/region_wall_faces.cpp`.
- `buildTerrainChunks`' `\pre` and `emitRegionFaces`' `\pre` contain "Every layer height of `map` is finite (MapLayer)".
- `quiet_NaN` appears in none of `terrain_mesh_test.cc`, `terrain_hidden_faces_test.cc` and `terrain_bounded_test.cc`.
- `terrain_shipped_faces_test.cc` and `terrain_clip_test.cc` are not in the diff.
- `tools/run_tests.sh` is green.

## Test contract

`buildTerrainChunks`, `heightRangeMm`, `emitRegionFaces`: no behaviour change on valid input. The existing suites are the check; the tester audits the rewritten cases listed under Sequencing against the new headers.
- `heightRangeMm` boundary to keep covered: a map without layers yields `{0, 0}` (kept in the renamed test).
- Input outside the precondition (a non-finite height) is undefined and must not be tested.
- Smoke: `terrain_shipped_faces_test` (the shipped maps through `buildTerrainChunks`) stays as it is.
- Must not be tested: chunk or vertex counts beyond what the existing relational tests assert.

## Playtest steps

None. The mesh is bit-identical on every shipped map.

## Sequencing

The coder rewrites the listed existing tests because the contract they pin goes away; each step builds and passes `tools/run_tests.sh`.

1. **Terrain mesh**: the `terrain_mesh.hpp`/`.cpp` edits from Design, then:
   - `terrain_mesh_test.cc`:
     - `makeLayeredMap` becomes three flat finite layers: delete the NaN loop and its comment ("a hole on both"), and delete `k_shaft_ix`/`k_shaft_iy` (no other users).
     - Delete `HoleCellEmitsNoVertexAndDropsEveryQuadTouchingIt`, `ANonFiniteCornerOnLayerZeroDropsOnlyTheCellsAroundIt` and `HeightRangeIgnoresANonFiniteHeightOnEveryLayer`.
     - Rename `NoNanReachesAVertexOrAChunksBounds` to `VerticesAndChunkBoundsAreFiniteAndContained` (body unchanged).
     - Rename `HeightRangeSpansEveryLayerAndIgnoresHoles` to `HeightRangeSpansEveryLayer` (body unchanged).
     - In `HeightRangeOfAMapWithoutFiniteSamplesIsZero`, keep the empty-map half, delete the all-NaN layer half, and rename it `HeightRangeOfAMapWithoutLayersIsZero`.
     - In `EveryLayerIsMeshed`, the comment "Layer 0 has no non-finite height:" becomes "Layer 0:".
   - `terrain_hidden_faces_test.cc`: delete `ANonFiniteCornerOnTheUpperLayerIsNotMet` and `ANonFiniteCornerOnTheLowerLayerIsNotMet`.
   - `terrain_bounded_test.cc`: drop the `{nan, nan}` spoil pair (and the `nan` local) from `ChangingUnusedSamplesLeavesTheMeshIdentical`, and the `{NaN, 0.0}` pair from `HeightRangeMmBounded.UnchangedWhenUnusedSamplesChange`; the finite pairs stay.
2. **Region walls**: the `region_wall_faces.hpp`/`.cpp` edits from Design. No test edits; no region-wall test builds a non-finite height.

Parallel work: disjoint from plans that do not touch `render/terrain_mesh*`, `render/region_wall_faces*` or the three test files. It must wait for `PLAN-finite-heights` to merge.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] No numbers; criteria follow from the listed deletions.
- [x] Every "Current state" claim is cited from code read at `049f52c`.
- [x] Premise (shipped heights finite) carries probe `finite-heights-1`; derived data: none.
- [x] No playtest step, no issue ID; no "with tests" in coder steps.
- [x] No new dependency edge.
- [x] Blast radius filled in (64 targets); fits the size limit.
- [x] Simulation invariants untouched (render only).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
