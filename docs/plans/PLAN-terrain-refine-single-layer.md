# PLAN-terrain-refine-single-layer: single-layer maps are baked at 1 m cells

Status: ready
Pair: normal
Backlog source: docs/backlog/improve-visual-fidelity.md "terrain: can we get smoother curves? ... add a high level that follows the mathematically smooth surface much better" (runway pieces VF-22 and VF-23 of `PLAN-RUNWAY-visual-fidelity.md`, first of two plans; the second is multi-layer maps)
Concept sources: none in `guidance/` (map data and bake; no CSV row names a terrain cell size).
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

Terrain is drawn as exactly the sim's two triangles per cell, and most maps are authored at 4 m cells, so hills show as a few large facets.
The bake now refines a map's heightfield by a per-map factor through a curve that never overshoots, so collision and drawing stay one surface and both get smoother.
Authored sources and the editor keep their grid. This plan covers maps with one layer; multi-layer maps follow in a second plan.

## Scope

- In:
  - `world/terrain_refine.hpp`: the refinement of one height grid, pure.
  - Manifest key `refine` (integer, default 1), parsed, serialized and applied by `bakeMap` after mirror expansion.
  - `refine > 1` on a map with more than one layer fails the bake.
  - The shipped single-layer maps coarser than 1 m, except the TA imports, get the factor that gives 1 m: `refine` 4 on `dangerous_crossing_t1`, `dangerous_crossing_t2`, `katabatic_t2`, `raindance_t1`, `raindance_t2`, `riverdance_t2`, `rolling_hills`; `refine` 2 on `carve_slope` and `slice_valley`.
  - `maps/tools/README.md` documents the key; the map tools keep it.
- Out:
  - Multi-layer maps (`cave`, `cave_stress`, `rabbit_hole`, `skatepark`, `testbed`, `tutorial`): the second plan. Refining layers independently makes touching layers part or cross (probe below).
  - The TA imports (`*_ta`, 2 m): they stay as they are.
  - Maps already at 1 m (`drop`, `pipe_park`).
  - Finer cells in parts of a map only (cliffs, cave interiors): the grid is uniform by construction; a follow-up for the developer once both plans have landed.
  - A coarser draw of far terrain; dropping baked normals from the file to shrink it.
  - `ter_to_source.py --upsample` (the T2 imports were resampled 2x with Catmull-Rom at import; re-importing them unsampled with a larger `refine` is a follow-up).

## Current state

- `src/unbound/world/map_compile_lib.hpp` / `.cpp`:
  - `ManifestSpec { name, cell_size_mm, mirror, layers, ..., flip_x, rotate_quarter_turns, ... }`; `parseManifest` reads top-level keys (`flip_x` through `optBool(doc, "flip_x", false, "manifest.flip_x")`, integers through `readInteger`); `serializeManifest` writes them; `exportMap` builds a spec from a `GameMap`.
  - `bakeMap` (about line 3061 on): checks the images, computes `cell_mm = spec.cell_size_mm`, the mirror axes and the final grid `fw x fh` (`2 * width - 1` across a mirrored axis), sets `map.cell_size_m`, `width_m = (fw - 1) * cell_mm / 1000`, `depth_m` likewise; then per layer decodes `authored[i] = z_zero_mm + sample * z_step_mm`, reflects it into `heights_mm` (`fw * fh` doubles, row-major, y outer), and bakes heights and central-difference normals from `heights_mm` and `cell_mm`; then regions, region index, validation, `ground_relative`, carve regions, orientation.
  - Its Doxygen states the normals rule, the carve rule and `ground_relative`.
- `src/unbound/world/map_data.hpp`: `GameMap { width_m, depth_m, cell_size_m, layers }`; `MapLayer { grid_width, grid_height, heights_m, normals_xyz_m }`; every layer shares one grid.
- `src/unbound/world/terrain_square.hpp`: the two-triangle rule every heightfield reader shares.
- `maps/BUILD.bazel`: one `genrule` per map running `map_compile <manifest> <out>`; `maps/<name>_source/<name>.json` is the manifest.
- `maps/tools/map_pack.py` (`check`), `maps/tools/map_editor_server.py` (`save_bundle` writes the manifest the editor's client sends), `maps/tools/README.md` (manifest keys).
- Tests that name the refined maps or pin their grid: `src/unbound/world/classic_maps_test.cc` (`HasTheExpectedCellPitchAndAReasonableExtent` expects `cell_size_m` 4.0 for T1 and T2 maps), `map_compile_test.cc`, `overview_terrain_test.cc`, `top_surface_test.cc`, `src/unbound/render/terrain_shipped_faces_test.cc`, `terrain_mesh_test.cc`, `spawn_zone_mesh_test.cc`, `tools/course_dims/carve_slope_smoke_test.cc`, `tools/scene_viewer/scene_viewer_smoke_test.cc`.
- `src/unbound/physics/kernel_identity_test.cc` runs on a flat floor and names no shipped map.
- `render/terrain_chunk_cull` skips terrain chunks outside the view.

## Design

One module, `world` (a new leaf and `map_compile_lib`), plus map manifests and the map tools' docs. No runtime code changes: the game loads a finer `.fpsmap` like any other.

**Where.** In `bakeMap`, per layer, right after the heights are reflected into the mirror-expanded grid and before anything reads them. With `N = spec.refine`:
- the grid becomes `refineHeights(heights_mm, mw, mh, N)` with `mw x mh` the mirror-expanded size;
- `fw = refinedGridSize(mw, N)`, `fh = refinedGridSize(mh, N)`, `cell_mm = spec.cell_size_mm / N`;
- `width_m` and `depth_m` are unchanged (`(fw - 1) * cell_mm == (mw - 1) * spec.cell_size_mm`);
- every later step (normals, regions, region index, validation, `ground_relative`, carve regions, orientation) runs on the refined grid as if it had been authored.

**The curve** (the probe's `monotone` kernel). Along one axis, for four consecutive samples `p0..p3` and `t` in [0, 1] between `p1` and `p2`:

```
tangent(before, after) = 0                                         when before * after <= 0
                       = clamp((before + after) / 2, -c, c),  c = 3 * min(|before|, |after|)
m1 = tangent(p1 - p0, p2 - p1),  m2 = tangent(p2 - p1, p3 - p2)
value = (2t^3 - 3t^2 + 1) p1 + (t^3 - 2t^2 + t) m1 + (-2t^3 + 3t^2) p2 + (t^3 - t^2) m2
```

- Both tangents have the sign of `p2 - p1` and at most three times its size, the sufficient condition for a monotone cubic: the value stays between `p1` and `p2`.
- The grid is refined along x on the four rows around the cell, then along y through those four values. Each row value lies between its row's two cell corners, so the result lies between the smallest and largest of the cell's four corners. `refineHeights` also clamps to that range, so rounding cannot break it.
- A sample off the grid is the nearest sample on it (index clamped).
- Refined sample `(ix, iy)` lies in coarse cell `(min(ix / N, w - 2), min(iy / N, h - 2))` at fraction `(ix - cell * N) / N`. A sample with `ix % N == 0 && iy % N == 0` is the authored one, copied bit for bit.

**Numbers.** `refine` is at most 16 (engineering: a 4 m map to 0.25 m). The shipped factors follow the developer's rule "1 m, or finer where authored": `cell_size_mm / 1000`.

**Probe results** (`generated/probe/terrain-refine-1/`, BASE `f381436`; sanity: the probe's triangle surface equals `sampleGround` on all 22 maps, factor 1 is the identity; this kernel, factor to 1 m):

| Map | Facet angle p99, authored -> 1 m | Surface moves, p99 / max | Samples after | Sample bytes |
|---|---|---|---|---|
| rolling_hills | 5.05 -> 1.45 degrees | 72 / 353 mm | 2,563,201 | 41 MB |
| raindance_t2 | 12.80 -> 4.10 degrees | 167 / 635 mm | 1,619,505 | 26 MB |

- Overshoot: 0.0 mm on every map and factor (Catmull-Rom: up to 2.1 m at a cliff).
- Bake time of the refinement: under 0.2 s for these maps.
- Sim cost (`tools/bench/scenarios/skatepark_baseline.sh` with `MAP` set to raindance_t2 at 4 m and to the probe's 1 m file, 16 standing agents, 1001 ticks): sim frame mean 137.1 against 133.1 microseconds, p99 151.6 against 150.9. Not measured: moving or skiing agents.
- The other seven maps' rows are in `generated/probe/terrain-refine-1/output.txt`.

### Public API sketch

`src/unbound/world/terrain_refine.hpp` (target `//src/unbound/world:terrain_refine`, srcs `terrain_refine.cpp`, no deps):

```cpp
/// \brief The largest refine factor a manifest may ask for.
inline constexpr int k_max_refine = 16;

/// \brief How many samples an axis of `size` samples has after refining by `factor`: `(size - 1)
///   * factor + 1`.
/// \pre `size >= 1`; `1 <= factor <= k_max_refine`.
[[nodiscard]] constexpr std::uint32_t refinedGridSize(std::uint32_t size, int factor);

/// \brief The value at `t` between `p1` and `p2` of the slope-limited cubic through four
///   consecutive samples.
/// \pre all finite; `0 <= t <= 1`.
/// \detail With `tangent(a, b) = 0` when `a * b <= 0`, else `clamp((a + b) / 2, -c, c)` with `c
///   = 3 * min(|a|, |b|)`; `m1 = tangent(p1 - p0, p2 - p1)`, `m2 = tangent(p2 - p1, p3 - p2)`:
///   `(2t^3 - 3t^2 + 1) p1 + (t^3 - 2t^2 + t) m1 + (-2t^3 + 3t^2) p2 + (t^3 - t^2) m2`. `p1` at
///   `t == 0`, `p2` at `t == 1` (1e-9 relative); monotone in `t`, so always between `p1` and `p2`
///   (1e-9 relative); `p1` for every `t` when `p1 == p2`; the straight line for four samples in
///   arithmetic progression. Pure.
[[nodiscard]] double limitedCubic(double p0, double p1, double p2, double p3, double t);

/// \brief A `width` x `height` height grid (row-major, y outer) refined by `factor`.
/// \pre `width >= 2`, `height >= 2`; `heights.size() == width * height`; every height finite;
///   `1 <= factor <= k_max_refine`.
/// \detail The result is `refinedGridSize(width, factor)` x `refinedGridSize(height, factor)`,
///   row-major. Refined sample `(ix, iy)` lies in coarse cell `(cx, cy) = (min(ix / factor, width
///   - 2), min(iy / factor, height - 2))` at fraction `(tx, ty) = ((ix - cx * factor) / factor,
///   (iy - cy * factor) / factor)`. When `ix` and `iy` are both multiples of `factor` it is
///   `heights` at `(ix / factor, iy / factor)`, bit for bit. Otherwise, with `H(x, y)` the height
///   at the indices clamped onto the grid: `r_j = limitedCubic(H(cx - 1, y_j), H(cx, y_j), H(cx +
///   1, y_j), H(cx + 2, y_j), tx)` for `y_j = cy - 1 + j`, `j = 0..3`; the value is
///   `limitedCubic(r_0, r_1, r_2, r_3, ty)` clamped to the smallest and largest of the cell's four
///   corners `H(cx, cy)`, `H(cx + 1, cy)`, `H(cx, cy + 1)`, `H(cx + 1, cy + 1)`. So no refined
///   value lies outside its coarse cell's corner range (exactly), a constant grid stays constant,
///   and `factor == 1` returns `heights`. Deterministic.
[[nodiscard]] std::vector<double> refineHeights(std::vector<double> const& heights,
                                                std::uint32_t width, std::uint32_t height,
                                                int factor);
```

`src/unbound/world/map_compile_lib.hpp`:

```cpp
struct ManifestSpec {
    // ... existing fields ...
    /// "refine": how many times finer than `cell_size_mm` the baked grid is (1 = as authored).
    int refine = 1;
};
```

`parseManifest`'s Doxygen gains: "An optional top-level `refine` must be an integer in [1, `k_max_refine`], else `manifest.refine must be an integer in [1, 16]`; absent means 1." `serializeManifest`'s: "writes `refine` when it is not 1, so `parseManifest(serializeManifest(spec))` keeps it." `exportMap`'s: "the exported spec has `refine` 1 and the baked grid's cell: a refined map exports as its fine grid."

`bakeMap`'s Doxygen gains a paragraph: "Refine. With `N = spec.refine > 1`: `spec.layers.size()` must be 1, else `bake: refine needs a single-layer map`; `spec.cell_size_mm` must be a multiple of `N`, else `bake: cell_size_mm must be a multiple of refine`. After mirror expansion the layer's `W x H` heights are replaced by `refineHeights(heights, W, H, N)`; the baked map has `cell_size_m = spec.cell_size_mm / N / 1000`, grid `refinedGridSize(W, N) x refinedGridSize(H, N)` and the unrefined `width_m` and `depth_m`. Every later step of this function (normals, regions and their index, validation, `ground_relative`, carve regions, orientation) runs on the refined grid. So every authored sample keeps its height at its place, and no baked height lies outside the corner range of the authored cell it is in. With `N == 1` the bake is what it was."

### Blast radius

| Header | Target | Dependents |
|---|---|---|
| `map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 142 (the bake tool and, through `//maps`, everything with a map as data) |
| `terrain_refine.hpp` (new) | `//src/unbound/world:terrain_refine` | new leaf |

`map_data.hpp` (639 dependents) is not edited. A manifest change rebakes that map only. Expected size: 3 changed source files, 2 new, 9 manifests, `README.md`, possibly one editor file, one module, about 60 coder turns. Split the manifests from the code (step 3) so the code lands green on unchanged maps first.

### Derived data

- The nine `.fpsmap` files: build products, rebaked by the build. After the merge `./play`'s copies need `cp -f bazel-bin/maps/*.fpsmap maps/` (STATUS "Build, run, test").
- Package size (`//dist`): a map's sample bytes grow to about 16 times at factor 4 and 4 times at factor 2; the seven factor-4 maps come to about 190 MB of samples uncompressed. `dist:layout_test` and the package tests check names, not sizes.
- Replays recorded on these nine maps no longer match their map.
- Kernel hash, snapshot version: untouched (`kernel_identity_test` runs on a flat floor).
- Tests that pin these maps' cell or grid (listed in "Current state") change with step 3; adjusting them is the tester's.
- Bench baselines on these maps, scene pictures and info-page pictures showing them: stale, out of scope.

## Acceptance criteria

1. `world/terrain_refine.hpp` / `.cpp` exist as target `:terrain_refine` with the three declarations and their Doxygen; `map_compile_lib` depends on it.
2. `ManifestSpec::refine` exists; `parseManifest`, `serializeManifest`, `exportMap` and `bakeMap` behave as their new Doxygen says, with the two bake errors and the parse error worded exactly as above.
3. A manifest without `refine` bakes to the same `GameMap` as before this plan (every multi-layer map, every TA map, `drop`, `pipe_park`).
4. The nine manifests of "Scope" carry their `refine`; each bakes to `cell_size_m` 1.0 with unchanged `width_m` and `depth_m`; no other manifest has the key.
5. `maps/tools/README.md` lists `refine` under the manifest keys with its range, its single-layer limit and what it does. `python3 maps/tools/map_pack.py check` accepts a manifest with the key, and a pack and unpack round trip keeps it. The editor keeps it through a save (step 4).
6. `bazel build //...` bakes every map; `tools/run_tests.sh` passes.

## Test contract

`refinedGridSize`: 1 -> 1; `size` with factor 1 -> `size`; `(size - 1) * factor + 1` for a few pairs.

`limitedCubic`:
- Ends: `t == 0` gives `p1`, `t == 1` gives `p2`.
- Classes of the four samples: rising, falling, a peak at `p1` or `p2` (tangent 0 there), a flat pair `p1 == p2` (constant), an arithmetic progression (the straight line), a step (`p0 == p1`, `p2 == p3`: an S-curve between them, never outside), a very steep neighbour (`|p1 - p0|` hundreds of times `|p2 - p1|`: still between `p1` and `p2`).
- Property over many random quadruples and `t` on a fine grid: the value is between `p1` and `p2` and non-decreasing or non-increasing in `t` as `p2 - p1` is positive or negative.
- Violated precondition (non-finite, `t` outside [0, 1]): undefined; not tested.

`refineHeights`:
- Factor 1: equal to the input. Size: `refinedGridSize` on both axes, for a square and a non-square grid, factors 2, 3, 4 and `k_max_refine`.
- Authored samples: bit for bit at their places.
- No overshoot, the contract's core: for random grids, grids with cliffs (steps of hundreds of metres beside flats), spikes and checkerboards, every refined value lies within the corner range of its coarse cell, exactly (no tolerance).
- A constant grid stays constant; a plane tilted along x, along y and along both stays that plane within 1e-9 of its height range in the interior (cells whose stencil is on the grid).
- Border cells: values finite and within their cell's range.
- The smallest grid, 2 x 2.
- Deterministic: two calls give identical vectors.

`parseManifest` / `serializeManifest`: `refine` absent (1); 1, 4, 16 (kept through serialize and parse); 0, 17, -1, 2.5, a string, `true` (the documented error); serialize omits the key at 1.

`bakeMap` on small in-test specs:
- `refine` 1 equals a bake without the key, bit for bit.
- `refine` N on a one-layer spec: cell, grid, `width_m`, `depth_m` as documented; heights equal `refineHeights` of the mirror-expanded authored grid (in metres as floats); normals are the central differences of the refined heights over the refined cell.
- With a mirror: the refined grid is symmetric across the seam, and its seam row equals the authored seam row at authored samples.
- With a region, a `carve_terrain` structure and a `ground_relative` structure or objective: they resolve against the refined surface (`topSurfaceHeight` of the baked map at their place).
- Errors: `refine` 2 with three layers; `cell_size_mm` 1000 with `refine` 3.
- `exportMap` of a refined bake has `refine` 1 and the fine cell, and bakes back to the same map.

Shipped maps (through the `.fpsmap` data deps the existing map tests use): each of the nine has `cell_size_m` 1.0; for each, at every authored grid point the baked height equals the height the 16-bit source decodes to there; the T1 and T2 maps' other `ClassicMapsTest` relations still hold.

Smoke: `stepWorld` with an agent standing and then walking on a refined shipped map (rolling_hills): it stays on the surface (`sampleGround` at its place within the standing tolerance the existing movement tests use) for a few hundred ticks.

Must not be tested: the facet angles, gaps, byte counts and timings of the probe; the factor of a particular shipped map beyond "the baked cell is 1 m"; the tangent cap's constant 3 as a number.

## Playtest steps

- P-MAP-55 Refined terrain. After `bazel build //...` and `cp -f bazel-bin/maps/*.fpsmap maps/`: play `raindance_t2`, `katabatic_t2`, `dangerous_crossing_t2` and `rolling_hills` in 3D; ski the hills, jet along ridges, stand on crests, fly high; open the map-select view and the minimap.
  - Correct: ground lines and ridges are smooth curves instead of kinked segments; skiing feels at least as smooth as before; flags, spawn zones, structures and signs sit on the ground as before; frame rate holds while looking across the whole map from above.
  - Wrong: a structure or flag floating or buried; a bump, pit or lip at a cliff edge that was not there before; a visible seam through the middle of a mirrored map; stutter when the whole map is in view (report the map and the frame rate: that is the far-terrain follow-up).
- Also load one refined map in `./run_map_editor`, save it unchanged and rebuild: the map bakes at 1 m as before.

## Sequencing

Each step builds on its own.

1. `world/terrain_refine.hpp` / `.cpp` and its `cc_library` in `src/unbound/world/BUILD.bazel`.
2. `map_compile_lib.hpp` / `.cpp`: `ManifestSpec::refine`, parse, serialize, export; in `bakeMap` name the mirror-expanded size `mw`, `mh`, derive `fw`, `fh` and `cell_mm` from `spec.refine` before `map.cell_size_m` is set, refine `heights_mm` right after the reflection loop, and add the two checks; `:map_compile_lib` gains the dep `:terrain_refine`. No manifest has the key yet: every map bakes as before.
3. The nine manifests gain `"refine": 4` (or `2` for `carve_slope` and `slice_valley`) as a top-level key after `cell_size_mm`. Existing tests that pin these maps' cell or grid are adjusted only as far as the tree needs to stay green; their expectations are the tester's.
4. Map tools: add `refine` to the manifest key list in `maps/tools/README.md`. Read how the editor's client builds the manifest it sends to `save_bundle` (`maps/tools/`, the editor page's script): if it rebuilds the manifest from known keys, add `refine` to the keys it carries through; if it sends back the loaded manifest object with its edits, nothing changes. Say which it was in the commit message.

Parallel: the multi-layer plan edits the same `bakeMap` block and must follow this one. Disjoint from the animation and mesh plans.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan. Not established: whether the editor's client keeps an unknown manifest key (step 4 settles it).
- [x] Geometric premises carry a probe result (`generated/probe/terrain-refine-1/`, BASE `f381436`, sanity passed, no fixes). The probe refined a loaded `.fpsmap` (after the bake's mirror and orientation, normals by plain central differences); the plan refines inside the bake, before regions and normals. Heights are the same function; region, carve and `ground_relative` behaviour on the refined grid is unprobed and covered by the test contract.
- [x] Playtest and issue IDs are free or exist; no scene script; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; no shared-header edit; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (map data only; `stepWorld` untouched).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
