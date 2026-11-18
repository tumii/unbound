# PLAN-finite-heights: layer heights are finite by precondition

Status: ready
Pair: normal (touches `world/volume_sample.cpp`, which the sim runs every tick; the change is bit-exact by construction, see Design)
Backlog source: none; follow-up of the merged cell-kinds-out-of-map work. Low priority: a clean-up, nothing a player notices.
Concept sources: none
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

Every layer height in a `GameMap` is finite. `loadMap` rejects a file that breaks this, the world and physics queries and the bake take it as a documented precondition, and their code that tolerates a non-finite height is deleted.
Since cell kinds left the map format, no bake writes a non-finite height; only hand-built test maps did. The guards are dead code on every real map and hold up a contract nobody needs.

## Scope

- In:
  - `loadMap` throws `std::runtime_error` when a layer height it reads is NaN or ±infinity.
  - Doxygen of `MapLayer`, `loadMap`, `saveMap`, the public queries of `world/volume_sample.hpp`, `clearanceAlong`, `pinchDepth` and `quantizeLayer` states the precondition, and the NaN-tolerance sentences go.
  - The tolerance branches go in `world/volume_sample.cpp`, `world/jet_clearance.cpp`, `physics/volume_contact.cpp` and `world/map_compile_lib.cpp`, and so do the comments explaining them.
  - Existing test cases and the one fixture that exercise non-finite heights in those modules are deleted (list under Sequencing).
- Out (non-goals and follow-ups):
  - **Renderer stays as is**: `render/terrain_mesh.cpp`/`.hpp`, `render/region_wall_faces.cpp`/`.hpp`, and their NaN test cases (`terrain_mesh_test.cc`, `terrain_hidden_faces_test.cc`, `terrain_bounded_test.cc`). The developer decided to remove them in the separate follow-up plan `PLAN-finite-heights-render`, which requires this one. Until then the renderer tolerates more than the contract asks, which is harmless.
  - `world/terrain_square.hpp`/`.cpp` unchanged. `terrainSquareSplit45`/`terrainSquareWeights`/`terrainSquareBlend` are pure functions of doubles with no tolerance branch. Their NaN sentences describe their arithmetic, which stays true; changing the blend's zero-weight skip could move bits. `terrain_square_test.cc` stays.
  - `jet_clearance.cpp` `clipSlab`'s NaN sentence (lines 40-41) is about ray parameters, not heights; it stays.
  - The bake does not gain a check of its own. Its heights are `z_zero_mm + sample * z_step_mm` from a 16-bit PNG (`map_compile_lib.cpp` 3193), which is finite. A manifest so extreme that a height overflows `float` would write a file that `loadMap` rejects; that is enough.
  - No map-format change and no version word (GUIDELINES "On-disk formats are unversioned in dev"). Issue 26-09-06-00 (stale-file messages) is not touched.
  - No debug assertion in the queries (developer's decision: `loadMap` is the enforcement point).

## Current state

Read at `7b06078`; no file below changed up to `049f52c`.

- `world/map_data.hpp` 33-39: `MapLayer`'s Doxygen already says "a baked layer's heights are finite". 195-212: `loadMap`/`saveMap` promise a layer round trip "bit for bit (a non-finite height included)".
- `world/map_data.cpp` 462-476: `loadMap` reads `layer_count`, then for each layer (range-for over `map.layers`) `grid_width`, `grid_height` and per sample `readRaw(in, layer.heights_m[i])` plus three normal floats. A read failure is only detected at the end (779, `if (!in) throw ... "read error"`). The file has no `isfinite` today.
- Maps reach the game only as local files: `client_session.cpp` 227 and `host_commands.cpp` 61 call `loadMap(path)`. No map bytes travel over the network.
- `world/volume_sample.cpp`, the tolerance sites:
  - Comments 26-32 (`gridAxis`), 147-150 (`ResolvedSpan`), 203-208 (`layerSquareAt`), 326-331 (`LayerSample`), 393-394, 422-424.
  - `resolveRegionSpan`: `if (!std::isfinite(h0) || !std::isfinite(h1)) return {};` at 266 (k_layer_gap) and `if (!std::isfinite(h)) return {};` at 287 (k_layer_offset).
  - `LayerSample::finite` (335) is set in `buildBaseParity` (382-432) at 390 and read at 395 (`!samples[0].finite`), 413 (`lo.finite && hi.finite`) and 425 (`else if (samples[i].finite)`).
  - `pointInLayerParity` 626-636: three `isfinite` tests.
  - `spanHeightCrossings` 1395 (doc) and 1405 (`if (!std::isfinite(ha) || !std::isfinite(hb)) continue;`).
- `world/volume_sample.hpp`: 54 "(there is no NO-SURFACE hole)"; 59-65, a paragraph on non-finite heights in `layerSurfaceAt`; 101-103 "for finite heights ... a non-finite height drops that layer"; 422 "or has a non-finite height there" in `regionBoundaryLoop`. No public function carries a `\pre` on heights.
- `world/jet_clearance.cpp` 125-141: the `range` lambda in `buildSquareEnvelope` skips a non-finite corner (136) and returns `lo <= hi`. Its callers at 145-158 test that return value. The doc at 107-114 speaks of "finite corner"s. `jet_clearance.hpp` 16-17: `clearanceAlong`'s `\pre` does not mention heights.
- `physics/volume_contact.cpp` 131: `pinchDepth` returns 0 when either layer height is non-finite. `physics/volume_contact.hpp` 61 documents this as case (1).
- `world/map_compile_lib.cpp`, all in the anonymous namespace except `quantizeLayer`:
  - `highestLayerSampleMm` 1511-1520 (`isfinite` at 1517).
  - `terrainSpanUnderMm` 1522-1563 (1558).
  - `validateLayerOrder` 1718-1760 (doc 1724 "Non-finite samples are skipped", code 1754).
  - `quantizeLayer` 3396-3428 (3400, 3406 degenerate range, 3423 sample 0). `map_compile_lib.hpp` 732-736 documents the non-finite case.
  - The only other `isfinite` in the file is 661 (sun azimuth); it stays.
- Hand-built non-finite maps: the fixture `twoStackedGapsWithLegacyHole()` in `testing/map_fixtures.hpp` 456-470 (used in `volume_sample_test.cc`, `jet_clearance_test.cc`, `region_test.cc`), plus inline NaN layers in the tests listed under Sequencing.
- Kernel identity: both scenarios in `physics/kernel_identity_test.cc` (`k_kernel_identity_hash` at 62 on `flatFloor()`, `k_ski_lock_identity_hash` at 486 on a constant-height stack) use finite hand-built heights.
- STATUS.md, MAP.md, TARGET.md and GUIDELINES.md do not mention non-finite heights. No `docs/issues/` file covers them.

## Design

### Why the removal is bit-exact

Each guard tests a double derived from `float` heights:
- a single height times 1000;
- or a blend `terrainSquareBlend` of at most three corners with weights in [0, 1] summing to 1, times 1000.

For finite floats (|h| ≤ 3.4e38 m) every such value is finite in double. So on a map whose heights are all finite, every removed `isfinite` test is true, every removed `continue`/`return {}` is never taken, and every `LayerSample::finite` is true. Deleting them leaves every result bit-identical.

Probe `finite-heights-1` (`generated/probe/finite-heights-1/`, BASE `049f52c`) loaded all 22 shipped maps and counted non-finite heights: `total_non_finite=0`. Sanity lines passed: an injected NaN is counted, and samples equal `grid_width*grid_height` on every map. The kernel-identity fixtures are finite by construction (Current state). So shipped maps, baked output and both kernel hashes are unchanged.

### Enforcement: `loadMap`

`loadMap` reads layers with an index loop (`for (std::size_t l = 0; l < map.layers.size(); ++l)`). Right after each height's `readRaw` it checks:

`if (in && !std::isfinite(layer.heights_m[i])) throw std::runtime_error("LoadMap: non-finite height at layer " + std::to_string(l) + " sample " + std::to_string(i) + " in " + path);`

The `in &&` keeps a truncated file reporting the existing "read error" at the end rather than a garbage height.

Cost: probe `finite-heights-1` timed one `isfinite` pass over all heights of the two largest maps at 0.36 % of `loadMap` (rolling_hills_1600x1600: 0.424 ms vs 116.5 ms; katabatic_t2: 0.405 ms vs 110.7 ms; -O2). Doing the check inside the read loop costs no more than that.

`saveMap` keeps writing whatever it is given, so a test can build a bad file with it.

### Deletions per file (no other logic changes)

- `volume_sample.cpp`:
  - `resolveRegionSpan`: delete both `isfinite` returns (266, 287). `ResolvedSpan::resolved`'s comment (155) becomes "Both bounds exist and z0_mm <= z1_mm"; the struct comment at 147-150 drops "a non-finite legacy height".
  - `LayerSample`: delete the member `finite` and its comment's NaN rationale. The comment becomes: one layer's height and normal at this column.
  - `buildBaseParity`: `samples[li] = {h, s.normal_x, s.normal_y, s.normal_z};`, `if (n == 0) return;`, pair condition `lo.height_mm < hi.height_mm && pairPresentAt(map, i, x_mm, y_mm)`, trailing branch `else {`. The comment at 422-424 keeps only the inverted-pair half: "A degenerate or inverted pair contributes no slab; i still advances by 2".
  - `pointInLayerParity`: delete `if (!std::isfinite(ground)) return false;` and the three `isfinite` terms.
  - `spanHeightCrossings`: delete line 1405 and the doc clause "a layer with a non-finite height at either end adds nothing".
  - Comments 26-32 and 203-208: remove the NaN rationale. The two-triangle rule needs no justification beyond its reference to `terrain_square.hpp`.
- `jet_clearance.cpp`: delete the `continue` at 136. `range` then always succeeds, so it becomes `void` (or keeps `bool` and returns `true`), and the calls at 145, 149 and 153 lose their conditions: layer 0's term, the odd-layer term and the pair term are always pushed for an existing layer. The doc at 107-114 drops "finite" and the sentence "a layer without a finite corner contributes no term".
- `volume_contact.cpp`: delete line 131.
- `map_compile_lib.cpp`:
  - `highestLayerSampleMm`: no `isfinite`; its comment drops "finite".
  - `terrainSpanUnderMm`: delete line 1558; the comment drops "finite". The `lo > hi` fallback stays.
  - `validateLayerOrder`: delete 1754 and "Non-finite samples are skipped."
  - `quantizeLayer`: the min/max loop takes every sample. The degenerate test becomes `if (layer.heights_m.empty())`, which gives the same `0`/`0` range. The per-sample `isfinite` block at 3423-3426 goes.

### Modules and dependencies

`world` and `physics` only. No new file, no new dependency edge, no BUILD change except that `<cmath>` and `<string>` may need including in `map_data.cpp`; the target's deps are unchanged. No threads, config keys, bindings or wire-format change.

Numbers: none.

### Public API sketch

Signatures are unchanged everywhere; only Doxygen changes.

```cpp
// world/map_data.hpp
/// \brief One heightmap layer: a regular grid of baked height + normal samples covering the map's
/// full horizontal extent, row-major (y outer, x inner).
/// \detail A single heightmap can't represent multiple floors/overhangs (only one height per
/// (x, y)), so a map is a *list* of layers instead. Every sample is a surface, and every height is
/// finite: loadMap rejects a file holding a non-finite one, and the column queries
/// (world/volume_sample.hpp), clearanceAlong, pinchDepth and quantizeLayer take finite heights as a
/// precondition. Where a slab ends is said by `pair_bounded` and by regions, never per sample;
/// every vertical face is a region's boundary (world/region.hpp).
struct MapLayer { /* unchanged */ };

/// \brief Loads a .fpsmap file written by saveMap().
/// \detail A layer round-trips as its grid size, heights, normals, style and `pair_bounded`, each
///   bit for bit. A file written by a build with a different layout fails to load or yields a
///   wrong map.
/// \throws std::runtime_error on any read/format error. Throws when a layer height is not finite
///   (NaN, +infinity or -infinity); that message contains "non-finite height", the layer index and
///   the sample index. Throws when a callout's name count exceeds k_max_callout_name_bytes or its
///   vertex count exceeds k_max_callout_vertices.
/// \todo ISSUE 26-09-06-00 Stale .fpsmap files fail with bad_alloc / read error
GameMap loadMap(std::string const& path);

/// \brief Writes a GameMap to disk in the .fpsmap binary format.
/// \detail (existing text up to "...callouts follow the terrain paints).") A layer round-trips as
///   its grid size, heights, normals, style and `pair_bounded`, each bit for bit. Heights are
///   written as they are, a non-finite one included; loadMap rejects such a file.
void saveMap(GameMap const& map, std::string const& path);

// world/volume_sample.hpp
/// \brief (unchanged)
/// \pre Every layer height of `map` is finite (MapLayer).
/// \detail (unchanged two-triangle paragraph.) Heights are total, so this is always defined for a
/// valid layer index, and the returned height is finite; an out-of-range index or an empty grid
/// returns the degenerate default (0 height, +z normal) rather than a nullopt, since there is no
/// such layer to have an opinion.
LayerSurface layerSurfaceAt(GameMap const& map, std::size_t layer_index, MilliMeterF64 x_mm,
                            MilliMeterF64 y_mm);

/// solidIntervals: add `\pre Every layer height of `map` is finite (MapLayer).`; in \detail,
/// "for finite heights h[0], h[1], ... (bottom to top; a non-finite height drops that layer from
/// the sequence, see layerSurfaceAt)" becomes "for the heights h[0], h[1], ... (bottom to top)".
/// solidIntervalsWithout, pointInSolidColumn, nearestBoundaries, sweepBoundaries, bearingFace:
/// add the same \pre line, no other change.
/// regionBoundaryLoop: add the same \pre line; "a k_layer_gap or k_layer_offset region whose layer
/// (base_layer, and base_layer + 1 for k_layer_gap) does not exist or has a non-finite height
/// there" becomes "... does not exist".

// world/jet_clearance.hpp, clearanceAlong
/// \pre `direction` is a unit vector; `range_mm > 0`; `step_mm > 0`; `probe_mm >= 0`; every layer
///   height of `map` is finite (MapLayer).

// physics/volume_contact.hpp, pinchDepth
/// \pre Every layer height of `map` is finite (MapLayer).
/// case (1) becomes: "(1) there is no layer `floor_layer + 1`; a single-layer map therefore
///   reports zero everywhere and never enters the pinch path;"

// world/map_compile_lib.hpp
/// \brief Quantize a baked layer's heights into 16-bit samples plus the affine parameters that
/// decode them, spanning the layer's height range (the full [0, 65535] pixel range -- no reserved
/// sentinel value).
/// \pre Every height of `layer` is finite.
/// \detail A layer without samples gives z_zero_mm 0, z_step_mm 1 and no samples. Pure.
QuantizedLayer quantizeLayer(MapLayer const& layer);
```

### Blast radius

| Header | Target | `rdeps(//..., t)` of 1449 | Edit |
|---|---|---|---|
| `world/map_data.hpp` | `//src/unbound/world:map_data` | 670 | Doxygen |
| `world/volume_sample.hpp` | `//src/unbound/world:volume_sample` | 488 | Doxygen |
| `world/jet_clearance.hpp` | `//src/unbound/world:jet_clearance` | 297 | Doxygen |
| `physics/volume_contact.hpp` | `//src/unbound/physics:types` | 285 | Doxygen |
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 148 | Doxygen |
| `testing/map_fixtures.hpp` | `//src/unbound/testing:map_fixtures` | 189 | delete one fixture |

The union of the five production targets' rdeps is 670, all inside `map_data`'s. 407 `cc_test`s depend on `map_data` or `physics:types`.

All five production header edits go into step 1 together, so the 670-target rebuild happens once. Steps 2 and 3 change `.cpp` files and one test helper only.

Size: 10 production files (5 headers with Doxygen only, 5 `.cpp`), 6 test files with case deletions only. Two modules plus the test helper. Expected 50-70 coder turns.

### Derived data

- Baked maps: unchanged. All shipped heights are finite (probe), so the bake guards removed in step 3 never fired; no rebake and no `maps/` copy are needed.
- Kernel hashes: both unchanged (fixtures finite; removal bit-exact). `kernel_identity_test.cc` must not appear in the diff.
- Snapshot or wire version: none (no state or wire change).
- Map format: no layout change, no version.
- Relation tests: none of the touched numbers are body or placement values.
- STATUS version block: none. The orchestrator may add "loadMap rejects a non-finite layer height" to STATUS's world bullet.

## Acceptance criteria

- `physics/kernel_identity_test.cc` is not in the diff, and `kernel_identity_test` passes (both hashes unchanged).
- `tools/run_tests.sh` is green. That includes `terrain_shipped_faces_test`, `terrain_clip_test` and `map_compile_test`'s shipped-source smoke, all unedited.
- `grep -c "isfinite"`:
  - 0 in `world/volume_sample.cpp`, `world/jet_clearance.cpp` and `physics/volume_contact.cpp`;
  - 1 in `world/map_compile_lib.cpp` (the sun azimuth check);
  - 1 in `world/map_data.cpp` (the new `loadMap` check).
- `grep -n -i -w "nan\|non-finite\|legacy\|hole"` prints nothing for `world/volume_sample.hpp`, `world/volume_sample.cpp`, `physics/volume_contact.hpp` and `world/map_compile_lib.hpp`, and nothing in `world/map_compile_lib.cpp`.
- `LayerSample` has no member `finite`.
- `world/map_data.hpp` no longer contains "(a non-finite height included)". `loadMap`'s `\throws` names the non-finite-height case as in the sketch.
- The `\pre` line "Every layer height of `map` is finite (MapLayer)" is present on `layerSurfaceAt`, `solidIntervals`, `solidIntervalsWithout`, `pointInSolidColumn`, `nearestBoundaries`, `sweepBoundaries`, `bearingFace`, `regionBoundaryLoop` and `pinchDepth`, and in `clearanceAlong`'s `\pre`. `quantizeLayer` has `\pre Every height of `layer` is finite.`
- `twoStackedGapsWithLegacyHole` appears nowhere under `src/` or `tools/`.
- `render/` and `world/terrain_square.*` are not in the diff, unless a render test case had to be deleted under step 2's rule (then the commit message names it).

## Test contract

`loadMap` (the tester builds a file with `saveMap` into `TEST_TMPDIR`, then loads it):
- Valid classes: all heights finite, on one layer and on three. The round trip stays bit for bit (existing suites cover this; do not duplicate them).
- Finite boundaries load bit for bit: `FLT_MAX`, `-FLT_MAX`, the smallest denormal, `-0.0f`, each at one sample.
- Rejected: one sample set to `quiet_NaN`, to `+infinity` and to `-infinity`, each tried on layer 0 and on an upper layer, at the first and at the last sample. `loadMap` throws `std::runtime_error`, and `what()` contains "non-finite height".
- Do not pin the rest of the message text, the order of checks against other format errors, or timing.

`saveMap`: no new behaviour beyond "writes heights as they are". This is observable only through the rejection above; do not test it separately.

`quantizeLayer`:
- A layer without samples gives `z_zero_mm == 0`, `z_step_mm == 1` and an empty `image.samples`.
- Finite layers: existing relations (decode within half a step; step from the range). Non-finite input is outside the precondition and must not be tested.

Column queries (`volume_sample.hpp`), `clearanceAlong` and `pinchDepth`: no behaviour change on valid input. Existing suites and the kernel-identity test are the check. Do not add tests that feed non-finite heights to any query: it is undefined.

Smoke: load `maps/tutorial.fpsmap` (data `//maps:tutorial_fpsmap`) and `saveMap` it unchanged into `TEST_TMPDIR`; the copy loads and equals the original in every layer's heights. Then set one height of layer 1 to NaN, `saveMap` it, and `loadMap` of that file throws `std::runtime_error`.

Must not be tested: exact message wording beyond the substring, exact quantize step values, load time.

## Playtest steps

None. Nothing visible changes; shipped maps load as before (covered by the shipped-map tests).

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own. The coder deletes the listed existing test cases because the contract they pin goes away; the tester adds the new cases afterwards.

1. **Headers and the loader** (`world`, `physics`):
   - `map_data.hpp` (`MapLayer`, `loadMap`, `saveMap`), `volume_sample.hpp`, `jet_clearance.hpp`, `volume_contact.hpp`, `map_compile_lib.hpp`: Doxygen as in the API sketch.
   - `map_data.cpp`: the index loop and the check from Design.
   - Delete `MapDataLayerRoundTrip.ANonFiniteHeightStaysAtItsSampleAndTheOthersAreExact` from `world/map_data_test.cc`.
   - The tree is green: the queries still tolerate, which the new `\pre` permits.
2. **Sim and world query guards**:
   - Make the `volume_sample.cpp`, `jet_clearance.cpp` and `volume_contact.cpp` deletions from Design.
   - In `world/volume_sample_test.cc`:
     - drop `twoStackedGapsWithLegacyHole()` from the fixture lists in `VolumeSampleProperty.IntervalsAreWellFormedOnEveryFixture` (166) and `PointInSolidColumnTest.AgreesWithSolidIntervalsOnEveryFixtureBoundsInclusive` (1959);
     - delete `VolumeSampleParity.NaNLayerKeepsSlotInsteadOfShiftingPairing`, `VolumeSampleTerrain.ExactLatticePointAdjacentToNaNHoleIsNotContaminated`, `VolumeSampleTerrain.InteriorPointInTriangleAwayFromNaNHoleIsFiniteButTouchingItIsNaN`, `RegionBoundaryLoopEmpty.NonFiniteHeightUnderAVertex` and `RegionBoundaryLoopEmpty.NonFiniteHeightUnderOnlyAnInsertedVertex`, with their banner comments.
   - In `world/jet_clearance_test.cc`, delete `ClearanceAlongReferenceTest.LegacyNanHoleMatchesTheReferenceAcrossItsEdge`.
   - In `world/region_test.cc`, drop the fixture from `everyRegionFixture()` (around 407).
   - In `testing/map_fixtures.hpp`, delete `twoStackedGapsWithLegacyHole` (keep `<limits>`; line 552 still uses it).
   - The render tests with NaN heights should stay green:
     - `terrain_mesh_test.cc` and `terrain_hidden_faces_test.cc` build no regions and only reach `buildTerrainChunks`/`heightRangeMm`, whose guards stay.
     - `terrain_bounded_test.cc` (`ChangingUnusedSamplesLeavesTheMeshIdentical`, `HeightRangeMmBounded.UnchangedWhenUnusedSamplesChange`) writes NaN only into samples a bounded pair does not use, and a footprint's loop reads only samples in use.

     If one of them fails only because a world guard went away, delete that case (or drop the NaN spoil value from its loop) and name it in the commit message.
   - Run `kernel_identity_test` explicitly.
3. **Bake guards**:
   - Make the `map_compile_lib.cpp` deletions from Design.
   - In `world/map_compile_test.cc`, delete `MapCompileNoKindMask.QuantizeMapsANonFiniteHeightToZeroAndRangesOverTheFiniteOnes` and `MapCompileNoKindMask.QuantizeWithNoFiniteHeightIsZeroOriginUnitStep`.

Parallel work: disjoint from plans that do not touch `world/volume_sample*`, `world/map_data*`, `world/map_compile_lib*`, `world/jet_clearance*` or `physics/volume_contact*`. Step 1 rebuilds 670 targets, so prefer running it while no other coder is building.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source (probe `finite-heights-1`), and every criterion was recomputed from it.
- [x] Every "Current state" claim is cited from code read at `7b06078`; the files are unchanged at `049f52c`.
- [x] The premise "no shipped map holds a non-finite height" carries a probe result with passed sanity lines; derived data is listed.
- [x] No playtest step; no issue ID besides the existing 26-09-06-00 link, which is kept; no "with tests" in coder steps.
- [x] No new dependency edge; no include cycle.
- [x] Blast radius filled in; the shared-header edits are step 1 alone; the plan fits the size limit.
- [x] Simulation invariants hold (bit-exact deletions; `stepWorld` unchanged in behaviour).
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
