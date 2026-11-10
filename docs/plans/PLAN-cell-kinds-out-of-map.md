# PLAN-cell-kinds-out-of-map: no per-cell kind in GameMap and the map file

Status: ready
Requires: `PLAN-kind-mask-out-of-authoring` merged (after it no bake produces a hole and every baked layer's `kinds` is empty).
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("Replace kind masks (holes) with extents"; developer's decision: removed from the format); third closing plan, part 2 of 2
Concept sources: none (no guidance CSV row covers the map data model; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

`GameMap` has no per-cell kind: `CellKind` and `MapLayer::kinds` are gone, the `.fpsmap` file carries no kind bytes, and the bake and the terrain mesh stop reading them. A layer is a height and a normal per sample, nothing else.

## Scope

- In:
  - `src/unbound/world/map_data.hpp/.cpp`: `CellKind` and `MapLayer::kinds` deleted; `saveMap`/`loadMap` without the kind bytes; the layout comment.
  - `src/unbound/world/map_compile_lib.cpp/.hpp`: the remaining reads and copies of `kinds`; one word in `orientMap`'s Doxygen.
  - `src/unbound/render/terrain_mesh.hpp/.cpp`: `cellKind` and its three uses; the "Holes" comment block and two Doxygen phrases.
  - Comments that name the hole kind: `world/terrain_square.hpp`, `world/volume_sample.hpp`.
  - Existing tests that name the removed symbols, so the tree builds (list under Sequencing).
- Out (non-goals and follow-ups):
  - The tolerance of a non-finite height stays everywhere it is today (`layerSurfaceAt`, `solidIntervals`, `terrainSquareSplit45`/`terrainSquareWeights`, `jet_clearance.cpp`, `volume_contact.cpp`, `region_wall_faces.cpp`, the terrain mesh's `isfinite` guards, `quantizeLayer`). No bake produces one; hand-built test maps do. Follow-up for the developer to decide: make heights finite by precondition and delete those branches (a sim-side change in `volume_sample.cpp` that needs both kernel hashes re-checked).
  - No in-file version or magic change: the format stays the single unversioned development format (`map_data.cpp`'s header comment).

## Current state

Read at `c6e5fb0`; line numbers in `map_compile_lib.cpp` move with the plan this one requires.

- `world/map_data.hpp`: `enum class CellKind { k_surface, k_hole }` (31-40) and `std::vector<CellKind> kinds;  // one per cell; empty == all k_surface` in `MapLayer` (52).
- `world/map_data.cpp`: the layout comment lists `grid_width*grid_height bytes: uint8 cell_kind (0 surface, 1 hole)` per layer between the samples and the style (37); `saveMap` writes one byte per sample (200-206, all-surface when `kinds` is empty); `loadMap` reads them into `layer.kinds` (457-462). The comment at 95-99 says the format is unversioned and that a cell's kind is explicit.
- `world/map_compile_lib.cpp`: the flip and rotation helpers copy `kinds` when not empty (2479, 2498, 2511); the second normal pass skips a sample or neighbour whose kind is not surface (2704, 2717). `map_compile_lib.hpp` 363 lists "kinds" among what `orientMap` transforms.
- `render/terrain_mesh.cpp`: `cellKind(layer, cell)` (46-48), used in the met-corners test (576-577), in `shared_with_below` (663) and in vertex emission (713-715); each of the three sites also tests `std::isfinite` on the height. `terrain_mesh.hpp`: the comment block "Holes (world/map_data.hpp), which only layers above 0 carry" (55-61), "A cell with a hole or non-finite corner draws nothing" (100), "Non-finite heights (`k_hole` cells) are skipped" (169).
- `world/terrain_square.hpp` 31 and `world/volume_sample.hpp` 59-63 call a NaN height a "legacy hole" and name `CellKind::k_hole`.
- No other production file names `CellKind` or `MapLayer::kinds` (`grep -rn "CellKind\|\.kinds" src tools`, tests aside; `replay/summary.cpp`'s `summary.kinds` is another type).
- Tests naming them: `world/map_data_test.cc` (`RoundTripPreservesKinds`), `world/map_compile_test.cc`, `world/classic_maps_test.cc` (37-54, a helper that is true when the first layer's cell is no hole), `render/terrain_mesh_test.cc`, `render/terrain_hidden_faces_test.cc`, `render/terrain_shipped_faces_test.cc` (79), `render/tutorial_tunnel_roof_test.cc` (`NoLayerHasAKindMask`, 114-118).
- No `.fpsmap` is tracked in git; the files under `maps/` that `./play` reads are local copies of `bazel-bin/maps/*.fpsmap`.

## Design

### Data and file

`MapLayer` keeps `grid_width`, `grid_height`, `heights_m`, `normals_xyz_m`, `style`, `pair_bounded`. Per layer the file holds: `uint32 grid_width`, `uint32 grid_height`, the samples (height and normal, four floats each), the twelve style floats, `uint8 pair_bounded`. Everything before and after the layer block is unchanged.
`loadMap` does not recognise a file written with the kind bytes; reading one fails or yields a wrong map, as for any other file of a different build. The comment at the top of `map_data.cpp` says so in its existing unversioned-format sentence (drop "A cell's kind is explicit").

### Bake

The flip and rotation helpers lose their `kinds` lines. In the second normal pass the neighbour lookup and the sample loop lose their kind tests; the `pairSampleInUse` tests beside them stay. Results on a baked map are unchanged, because `kinds` was empty.

### Terrain mesh

`cellKind` is deleted. At each of the three sites the `isfinite` test that already stands beside it is the whole guard: a non-finite corner is not met, is not shared with the layer below, and emits no vertex.
`terrain_mesh.hpp`: the "Holes" block becomes a two-line note that a non-finite height emits no vertex and drops every quad it is a corner of, so no NaN reaches a vertex, an index or a chunk's bounds; line 100 reads "A cell with a non-finite corner draws nothing"; line 169 reads "Non-finite heights are skipped".

### Comments

`terrain_square.hpp` and `volume_sample.hpp`: "legacy hole" / "the hole sentinel" become "a non-finite height"; no reference to `CellKind`. The behaviour sentences stay.

Numbers: none.

### Public API sketch

```cpp
/// \brief One heightmap layer: a regular grid of baked height + normal samples covering the
///   map's full horizontal extent, row-major (y outer, x inner).
/// \detail A single heightmap can't represent multiple floors/overhangs (only one height per
///   (x, y)), so a map is a *list* of layers instead. Every sample is a surface; a baked layer's
///   heights are finite. Where a slab ends is said by `pair_bounded` and by regions, never per
///   sample.
struct MapLayer {
    std::uint32_t grid_width = 0;
    std::uint32_t grid_height = 0;
    std::vector<float> heights_m;      // grid_width * grid_height
    std::vector<float> normals_xyz_m;  // 3 floats per cell, same ordering
    LayerStyle style;
    bool pair_bounded = false;  // Doxygen unchanged
};
```

`saveMap`/`loadMap`, added to their Doxygen: a layer round-trips as its grid size, heights, normals, style and `pair_bounded`, each bit for bit (a non-finite height included).

`buildTerrainChunks` and `heightRangeMm`: signatures unchanged; wording as under Design.

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) of 1316 | Edit |
|---|---|---|---|
| `world/map_data.hpp/.cpp` | `//src/unbound/world:map_data` | 614 | member and enum removed, file layout |
| `world/map_compile_lib.cpp/.hpp` | `//src/unbound/world:map_compile_lib` | 126 | five lines, one Doxygen word |
| `render/terrain_mesh.hpp/.cpp` | `//src/unbound/render:terrain_mesh` | 51 | helper and three uses |
| `world/terrain_square.hpp`, `world/volume_sample.hpp` | in `:map_data` / `:volume_sample` | comment only | wording |

8 production files in 2 modules, 7 test files touched to follow the API; about 70 coder turns. `map_data.hpp` rebuilds nearly half the tree, so it is step 1, alone with what must change with it, and the API it leaves is final.

### Derived data

- Every `.fpsmap` rebakes with the new layout; local copies under `maps/` are stale after the merge and are refreshed with `bazel build //maps:all && cp -f bazel-bin/maps/*.fpsmap maps/` (STATUS or the merge note should say so once).
- A host and a client from builds on different sides of this change cannot share a map file.
- Replays reference maps by name; their own format is unchanged. Kernel hashes, snapshot version, STATUS's version block: unchanged (no sim code changes).
- Map hash or generation values derived from file bytes change for every map.

## Acceptance criteria

- `grep -rn "CellKind\|k_hole\|cellKind" src tools maps/tools` is empty, and `grep -rn "\.kinds" src/unbound/world src/unbound/render` is empty.
- `bazel build //maps:all` succeeds; each baked file is smaller than before by exactly its sample count summed over its layers (state the tutorial's two sizes in the commit message: 271 x 241 samples x 3 layers = 195 933 bytes less).
- For every shipped map, `loadMap` of the new bake gives heights, normals, styles and `pair_bounded` equal to the old bake's: the commit message states that a comparison over all maps was run and how (for example a throwaway test loading both bakes).
- Both kernel identity hashes are unchanged (`//src/unbound/physics:kernel_identity_test` passes without edits).
- The terrain mesh of every shipped map is unchanged: `//src/unbound/render:terrain_shipped_faces_test` and `//src/unbound/render:terrain_clip_test` pass with only the edits listed under Sequencing.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`saveMap` / `loadMap`
- Round trip of a layer: grid size, heights, normals, style, `pair_bounded`; one layer and three; `pair_bounded` true and false; a layer holding one non-finite height keeps it non-finite at the same sample and its other samples exact.
- Round trip of a whole shipped map (tutorial) still equals itself in every layer field.

`buildTerrainChunks` / `heightRangeMm`
- A non-finite corner: no vertex for it, no quad using it, neighbours' quads that do not use it are drawn; on layer 0 and on a layer above. Chunk bounds are finite.
- Met-corners rule: a non-finite corner on either layer means the two have not met in that cell (the existing hidden-face cases, built with a NaN height).
- `heightRangeMm` ignores non-finite heights; all non-finite gives `{0, 0}`.

`bakeMap`
- Flip and each quarter turn of a 3-layer map with a bounded pair: heights, normals and `pair_bounded` as today's orientation tests expect.

Smoke: every shipped map loads and builds a terrain mesh (the existing shipped-map smokes).

Must not be tested: file sizes, byte offsets, the absence of a symbol.

## Playtest steps

None of its own: nothing drawn or simulated changes. After the merge refresh the local map copies (command under Derived data) before the next `./play`; a stale copy fails to load or loads wrong.

## Sequencing

Each step leaves the tree building and its tests compiling.

1. `map_data.hpp/.cpp` (enum, member, save, load, layout comment), and in the same step every reader, since none compiles without the member:
   - `map_compile_lib.cpp` (flip and rotation copies, second normal pass), `map_compile_lib.hpp` (the word "kinds");
   - `terrain_mesh.cpp` (`cellKind` and its three uses);
   - existing tests: `map_data_test.cc` `RoundTripPreservesKinds` deleted; `tutorial_tunnel_roof_test.cc` `NoLayerHasAKindMask` deleted; `classic_maps_test.cc`'s hole helper and its uses removed (every cell counts); `terrain_shipped_faces_test.cc` line 79's kind test removed (its `isfinite` test stays); in `terrain_mesh_test.cc`, `terrain_hidden_faces_test.cc` and `map_compile_test.cc` a test that marks a hole through `kinds` marks it with a NaN height instead where it also sets the height, and loses the `kinds` line otherwise; a test whose only subject is the kind value is deleted.
   List deleted tests in the hand-off.
2. Wording: `terrain_mesh.hpp`, `terrain_square.hpp`, `volume_sample.hpp`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan (data removal; equality of the bakes is an acceptance check).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
