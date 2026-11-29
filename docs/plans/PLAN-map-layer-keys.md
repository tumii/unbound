# PLAN-map-layer-keys: the map names the layer spawns start from and the layer the overview shows

Status: ready
Pair: normal (a map-format change and the spawn surface the server uses; every rule is written down, but the format and bake steps touch shared headers)
Backlog source: none; ISSUE 26-11-29-07 (`docs/issues/low-26-11-29-07-spawn-and-overview-layer-metadata.md`), with the developer's decision in this session:
> the spawn/overview map layer shall be explicitly stated in the metadata (default to upmost ground floor)

Concept sources: none (map tooling; no CSV row touches it).
Prerequisite: `PLAN-stalactite-map` merged (`maps/ubd_stalactite_source/` on `main`; today it exists only on branch `worktree-agent-ac3d5576ad00dbffc`). The orchestrator starts this plan only after that merge.
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

## Goal

A map's manifest names two layers: `spawn_layer`, the ground layer spawns start from, and `overview_layer`, the ground layer the height-shade overview (minimap, 2D view, spawn screen) shows. A key the manifest leaves out defaults to the upmost ground layer.
This fixes `ubd_stalactite`, a closed cave whose roof layer today fills its whole overview as one flat 400 m surface. It also replaces the unwritten rule "spawns start on layer 0" with a value the map states.

## Scope

- In:
  - `GameMap::spawn_layer` and `GameMap::overview_layer` (optional layer indices) and `upmostGroundLayer`. Both fields round-trip through `.ubdmap`.
  - The top-level manifest keys `"spawn_layer"` and `"overview_layer"`. `parseManifest` parses them, `bakeMap` resolves the default and validates both, `serializeManifest` writes them, and `exportMap` exports them.
  - `overviewSurfaceHeight` (new leaf header). `buildOverviewTerrain` reads it instead of `topSurfaceHeight`.
  - `spawnSurfaceHeight` starts its ground candidate at the map's spawn layer.
  - Every shipped map with more than one layer names both keys in its generator and its JSON. The values keep today's behaviour, except `ubd_stalactite`, whose overview layer is 0.
  - Close ISSUE 26-11-29-07: delete the issue file and its link in `gen_stalactite.py`.
- Out (each is under "Follow-ups" below):
  - the 3D overview (death zoom-out, spectator top view, map select). It draws the real 3D scene, so the stalactite roof still covers it.
  - `ground_relative` structures and objectives. The bake places them on `topSurfaceHeight` and keeps doing so.
  - the map editor (`maps/tools/editor/index.html`), which may drop the new keys on save (not checked).
  - single-layer maps' manifests. They get no keys: their only layer is both the default and today's value.
  - any change to `topSurfaceHeight` or its header.

## Current state

Read for this plan:

- `src/unbound/world/top_surface.hpp/.cpp`: `topSurfaceHeight(map, x, y)` is the upper bound of the highest bounded interval of `solidIntervals`, else `sampleGround`'s height.
  - Production callers: `overview_terrain_build.cpp` and the bake (`map_compile_lib.cpp` lines 1650–1671 and 3738, `ground_relative` z).
- `src/unbound/world/overview_terrain_build.hpp/.cpp`: `buildOverviewTerrain(map, cols, rows)` samples `topSurfaceHeight` at cell centres and normalises to 0..255. A flat map gives all zeros.
  - Callers: `render/renderer2d_impl.cpp:94`, `app/main.cpp:656` and `:1297`, `session/host_session.cpp:195`, `session/dedicated_server.cpp:128`, `serve/config_server.cpp:977`, `tools/scene_viewer/scene_viewer.cpp:568`. All of them pass `k_overview_terrain_cells` (48, `overview_terrain.hpp:15`) or their own size.
  - The server sends the resulting shade bytes to clients (`net/messages`). Client and server load the same map file, so they agree.
- `src/unbound/world/spawn_surface.hpp/.cpp`: `spawnSurfaceHeight`'s ground candidate starts at `sampleGround` (layer 0, `spawn_surface.cpp:130`) and climbs out of a buried run.
  - Callers: `rules/spawn_state.cpp:49` (server spawn), `render/renderer3d_impl.cpp:1305` and `render/spawn_zone_mesh.cpp:39` (markers and drape), `app/model_shot.cpp:87`.
- `src/unbound/world/volume_sample.hpp`: `solidIntervals` (sorted, merged; a ceiling that meets its floor merges with it), `layerSurfaceAt(map, i, x, y)` (any layer, the two-triangle rule). `sampleGround` (`map_data.cpp:902`) is a separate implementation for layer 0, so the plan keeps `sampleGround` wherever layer 0 is read today.
- Layer parity (`solidIntervals` Doxygen): ground layers have even indices, ceilings odd. `bakeMap` rejects an even layer count (`map_compile_lib.cpp:3603`), so a baked map's upmost ground layer is `layers.size() - 1`.
- `src/unbound/world/map_data.hpp`: `GameMap` has no layer-role field.
  - `.ubdmap` is one unversioned dev format (`map_data.cpp:103`) written by `saveMap` and read by `loadMap`. It is the only reader in the repo (grep `UNBNDMAP`).
  - The `flag_modes` byte comes directly after the 8-byte magic.
- `MapLayer::pair_bounded` is used by no shipped manifest (grep `pair_bounded` in `maps/*_source/*.json`: none).
- Shipped maps with more than one layer, from their manifests:

| map | layers | spawns today | overview today |
|---|---|---|---|
| `ubd_cave` | 3 (floor, mountain underside, mountain top) | cave floor, layer 0 (`gen_cave.py` 160–175) | mountain top |
| `ubdev_cave_stress` | 3 | cave disk, layer 0 | top |
| `ubd_rabbit_hole` | 3 (ground, hill underside, hill top) | strips outside the hill, from layer 0 | top |
| `ubd_skatepark` | 5 | from layer 0 | top |
| `ubd_tutorial` | 3 | from layer 0, zones with `z_span_mm` | top |
| `ubdev_testbed` | 3 | from layer 0 | top |
| `ubd_stalactite` (prerequisite branch) | 3 (floor, ceiling, flat roof at 400 m) | from layer 0, zones `z_span_mm` [270 m, 285 m] | flat roof (the defect) |

- `ubd_stalactite` (`gen_stalactite.py` on the prerequisite branch): outside the cave outline the floor takes the ceiling's pixel, so floor and ceiling meet there. Its manifest has no `regions`. It carries `# ISSUE 26-11-29-07 ...` at the roof line (line 828).
- Generator check tests (`--check`, regenerate and compare) exist for `ubd_rabbit_hole` (`maps:rabbit_hole_gen_check_test`) and `ubd_stalactite` (`maps:stalactite_gen_check_test`, prerequisite branch). The other four multi-layer maps have none.
- STATUS: `docs/status/maps.md` ("Overview `world/top_surface.hpp`; spawn markers `spawnSurfaceHeight`"). The orchestrator updates it at merge.

## Design

Module: `src/unbound/world` only, plus map sources under `maps/`. New file pair: `world/overview_surface.hpp/.cpp`, target `//src/unbound/world:overview_surface`, deps `:map_data`, `:top_surface`, `:volume_sample`, `//unbound/common:units`.
`:overview_terrain_build` drops `:top_surface` and depends on `:overview_surface`. All edges stay inside `world`, so MAP.md's direction holds. The sim, wire and threads are untouched.

Rules (each one is in the API sketch's Doxygen):

- Ground layers are the even indices. The upmost ground layer is the highest even index below `layers.size()`.
- The `GameMap` fields are optional. Absent means today's behaviour, for hand-built maps and tests: spawns start from layer 0, and the overview reads the upmost ground layer. `bakeMap` always sets both: the manifest's value, or the upmost ground layer when the key is missing (the developer's default).
- Spawn layer `g`: the ground candidate starts at layer `g`'s height. That is `sampleGround` for `g == 0` (bit for bit today's) and `layerSurfaceAt(map, g, x, y)` otherwise. The climb, structure and `z_span` rules are unchanged.
- Overview layer `g`: when `g` is the upmost layer, the result is `topSurfaceHeight`, bit for bit.
  - Otherwise, take the cut height `c` = layer `g + 1`'s height (the ceiling over layer `g`). The result is the upper bound of the highest interval of `solidIntervals` whose upper bound exists and lies at or below `c`. Everything from the ceiling up is cut away.
  - If no interval qualifies (the ceiling meets the floor, so the column is one merged run), the result is layer `g`'s own height (`sampleGround` for `g == 0`).
  - On `ubd_stalactite` with `g = 0` this gives the floor everywhere: in cave columns the floor run lies under the ceiling, and in wall columns floor and ceiling merge, so the fallback is layer 0.
- Bounded pairs: a pair's raw samples outside its footprint are arbitrary (`MapLayer::pair_bounded`), so the bake rejects any key value that reads such samples:
  - a spawn layer `g > 0` whose ceiling `g - 1` is bounded;
  - an overview layer `g` below the top whose layer `g + 1` is bounded.
  - A missing key whose default trips this check fails the same way, with the same message. No shipped map is affected.
- File format: directly after the `flag_modes` byte, the spawn layer and then the overview layer, each as a `uint8` presence flag (0 or 1) followed, when it is 1, by a `uint32` index. `loadMap` checks each present index once the layers are read.
- Shipped maps: every map with more than one layer names both keys.
  - `spawn_layer` is 0 on all of them.
  - `overview_layer` is the upmost ground layer (2, or 4 on `ubd_skatepark`), except 0 on `ubd_stalactite`.
  - So, by the two bit-for-bit rules above, every map other than `ubd_stalactite` spawns and shades exactly as today.
  - In each generator the two keys go into the manifest dict directly after `"layers"`. In each JSON they go at the same place, formatted like the neighbouring keys. For the two maps with a check test, run the generator so its JSON matches byte for byte. For the others, edit the generator and the JSON by hand with the same keys; do not rerun those generators (their PNG outputs are not checked against them).

### Public API sketch

`src/unbound/world/map_data.hpp` (in `GameMap`, after `flag_modes`):

```cpp
    /// \brief The ground layer spawns start from (spawnSurfaceHeight).
    /// \detail Absent: layer 0. bakeMap always sets it (the manifest's "spawn_layer", else
    ///   upmostGroundLayer). When set it is even and below layers.size(); loadMap rejects a file
    ///   that breaks this. Round-trips through saveMap/loadMap, absent included.
    std::optional<std::uint32_t> spawn_layer;
    /// \brief The ground layer the height-shade overview reads (overviewSurfaceHeight).
    /// \detail Absent: upmostGroundLayer. bakeMap always sets it (the manifest's
    ///   "overview_layer", else upmostGroundLayer). Same validity and round-trip as spawn_layer.
    std::optional<std::uint32_t> overview_layer;
```

```cpp
/// \brief The highest even layer index below map.layers.size(): the upmost ground layer.
/// \detail 1 layer gives 0, 2 layers (a floor and a lone ceiling) give 0, 3 give 2, 5 give 4.
///   Pure.
/// \pre map.layers is non-empty (undefined otherwise).
[[nodiscard]] std::uint32_t upmostGroundLayer(GameMap const& map);
```

`loadMap` Doxygen gains:

```
///   Throws when a layer-key presence byte is neither 0 nor 1: message contains "bad layer key".
///   Throws when a present spawn_layer is odd or >= the layer count: "bad spawn layer"; the same
///   for overview_layer: "bad overview layer" (checked once the layers are read).
```

`saveMap` Doxygen gains: `spawn_layer` and `overview_layer` are written directly after the flag-modes byte, each as a uint8 presence flag and, when present, a uint32. Both round-trip, absent included. A value that loadMap would reject is written unchecked.

`src/unbound/world/map_compile_lib.hpp`:

```cpp
// in ManifestSpec
    std::optional<std::uint32_t> spawn_layer;     ///< "spawn_layer": absent = bakeMap's default
    std::optional<std::uint32_t> overview_layer;  ///< "overview_layer": absent = bakeMap's default
```

`parseManifest` Doxygen gains:

```
/// Optional top-level "spawn_layer" and "overview_layer": each a JSON integer in
/// [0, 4294967295], setting the matching ManifestSpec member; absent leaves it unset. Failures:
/// `manifest.spawn_layer must be an integer in [0, 4294967295]` (not an integer, negative, too
/// large, or a non-integral number); the same text with overview_layer.
```

`bakeMap` Doxygen gains:

```
/// After the layer-count check, with n = the layer count: map.spawn_layer =
/// spec.spawn_layer.value_or(n - 1) and map.overview_layer = spec.overview_layer.value_or(n - 1),
/// so a baked map always has both and a missing key means the upmost ground layer. Each
/// resolved value g, missing key or not, is validated:
/// - g odd or g >= n: `bake: spawn_layer <g> is not a ground layer (an even index below <n>)`,
///   and the same text with overview_layer;
/// - spawn layer g > 0 with layers[g - 1] pair_bounded: `bake: spawn_layer <g> tops a bounded pair`;
/// - overview layer g with g + 1 < n and layers[g + 1] pair_bounded: `bake: overview_layer <g>
///   lies under a bounded pair`.
/// The spawn layer is checked before the overview layer. Mirror, flip and rotate leave both
/// indices as they are.
```

`serializeManifest` Doxygen gains: it writes "spawn_layer" and "overview_layer" when the spec member is set, and nothing when it is unset. `parseManifest(serializeManifest(spec))` keeps both members equal.
`exportMap` Doxygen gains: the exported spec's `spawn_layer` and `overview_layer` are the map's fields, so re-baking the export of a baked map gives back equal fields.

New `src/unbound/world/overview_surface.hpp`:

```cpp
/// \brief The height the height-shade overview shows at world (x_mm, y_mm): the top of the map's
///   overview layer there, with everything from the ceiling above that layer cut away.
/// \detail g = map.overview_layer, or upmostGroundLayer(map) when absent.
///   - g + 1 >= layers.size() (g is the upmost layer): exactly topSurfaceHeight(map, x, y).
///   - Otherwise c = layerSurfaceAt(map, g + 1, x, y)'s height (the ceiling over layer g), and
///     the result is the upper bound of the highest interval of solidIntervals(map, x, y) whose
///     upper bound exists and lies at or below c. Solid regions and slabs that reach above c
///     are cut away with the rest.
///   - No such interval (the ceiling meets layer g's ground, so the column is one merged run up
///     to a higher top): layer g's own height, i.e. sampleGround's for g == 0 and
///     layerSurfaceAt(map, g, x, y)'s otherwise.
///   Structures are not part of it (as in topSurfaceHeight). Uses layer g + 1's raw samples
///   whatever its pair_bounded says (bakeMap refuses a map where that matters). Out-of-range
///   coordinates behave as in solidIntervals. Pure.
/// \pre map has at least one layer; buildRegionIndex has run since its regions changed; a set
///   overview_layer is even and below layers.size() (loadMap and bakeMap guarantee it;
///   undefined otherwise).
[[nodiscard]] MilliMeterF64 overviewSurfaceHeight(GameMap const& map, MilliMeterF64 x_mm,
                                                  MilliMeterF64 y_mm);
```

`overview_terrain_build.hpp`: in `buildOverviewTerrain`'s `\brief` and `\detail`, `topSurfaceHeight` becomes `overviewSurfaceHeight`. Nothing else changes.

`spawn_surface.hpp`: in `spawnSurfaceHeight`'s `\detail`, the first sentences become:

```
/// \detail g = map.spawn_layer, or 0 when absent. The ground candidate starts at layer g's
///   height: sampleGround for g == 0, layerSurfaceAt(map, g, x, y) otherwise. When that height
///   is buried ... [the climb rule, unchanged]. Where layer g is open (for g == 0 the usual case,
///   and every cave column) the ground candidate is layer g's height unchanged ...
```

`\pre` gains: a set `spawn_layer` is even and below `layers.size()`; undefined otherwise. The structure and `z_span` text stays as it is.

### Blast radius

| header | target | dependents | edit |
|---|---|---|---|
| `world/map_data.hpp` | `//src/unbound/world:map_data` | 801 | two fields and one function, step 1 alone |
| `world/map_compile_lib.hpp` | `:map_compile_lib` | 235 | spec members and Doxygen, step 2 |
| `world/spawn_surface.hpp` | `:spawn_surface` | 88 | Doxygen only, step 5 |
| `world/overview_terrain_build.hpp` | `:overview_terrain_build` | 30 | Doxygen only, step 4 |
| `world/overview_surface.hpp` | new leaf | 0 today (1 user) | new, step 4 |
| `world/top_surface.hpp` | `:top_surface` | 252 | not edited |

Size:
- Engine: 11 files (map_data .hpp/.cpp, map_compile_lib .hpp/.cpp, overview_surface .hpp/.cpp, overview_terrain_build .hpp/.cpp, spawn_surface .hpp/.cpp, `world/BUILD.bazel`).
- Map sources: 14 files (7 generators, 7 JSONs), each a two-key insertion.
- One issue file deleted.
- Modules: `world` plus map data. About 80–100 coder turns.

This is above the dozen-file guide, but it is not split. The 14 map files are mechanical two-line edits. A split would put the default and the maps that name it in different plans, so `main` would move `ubd_cave`'s spawns onto the mountain top between the two.

### Derived data

- Every `.ubdmap` changes bytes. The genrules in `maps/BUILD.bazel` rebuild them. Local copies in `maps/*.ubdmap` from `cp -f bazel-bin/maps/*.ubdmap maps/` go stale and fail `loadMap` (ISSUE 26-09-06-00) until copied again. The playtest setup copies them.
- Overview shade bytes change on `ubd_stalactite` only. They are computed at load and sent by the server, so nothing is stored.
- Not affected:
  - the snapshot version and wire format (the shade message type is unchanged);
  - the kernel hash and hold tables;
  - `topSurfaceHeight`'s shipped-map sweep in `top_surface_test.cc` (function unchanged).

## Acceptance criteria

- `upmostGroundLayer` gives 0, 0, 2, 4 for maps with 1, 2, 3 and 5 layers.
- `saveMap` followed by `loadMap` returns equal `spawn_layer` and `overview_layer` for each case: both absent, both set, and one set.
- A file with a present spawn layer that is odd or at least the layer count fails `loadMap` with "bad spawn layer". The overview layer fails the same way with "bad overview layer".
- `bakeMap` on a manifest without either key sets both fields to the layer count minus 1, on a 1-layer and on a 3-layer manifest. With keys, both fields equal the keys.
- Every bake failure in the `bakeMap` sketch is raised with its exact text.
- `parseManifest(serializeManifest(spec))` keeps both members. Re-baking `exportMap`'s output of a baked map gives back equal fields.
- On a hand-built 3-layer slab map (floor, ceiling, top) without fields, `overviewSurfaceHeight` equals `topSurfaceHeight` and `spawnSurfaceHeight` is today's layer-0 result.
- On the same map, `overview_layer = 0` gives the floor in an open column and layer 0's height where the ceiling meets the floor. `spawn_layer = 2` gives the top of the slab in a column without structures.
- On every shipped map whose baked `overview_layer` is its upmost ground layer (all but `ubd_stalactite`), `overviewSurfaceHeight` equals `topSurfaceHeight` exactly at every cell centre of a 48 × 48 overview grid.
- On `ubd_stalactite`:
  - `overviewSurfaceHeight` equals `sampleGround`'s height within 0.001 mm at every cell centre of a 48 × 48 overview grid;
  - `buildOverviewTerrain(map, 48, 48).shade` is not uniform (today it is all zeros: a flat roof).
- Every shipped manifest with more than one layer names `"spawn_layer": 0` and `"overview_layer"` equal to its upmost ground layer, except `ubd_stalactite` with `"overview_layer": 0` (reviewer reads the seven JSONs). Single-layer manifests name neither.
- `maps:rabbit_hole_gen_check_test` and `maps:stalactite_gen_check_test` pass.
- `docs/issues/low-26-11-29-07-spawn-and-overview-layer-metadata.md` is deleted, and `grep -rn 'ISSUE 26-11-29-07'` finds nothing outside `docs/plans/`.
- `tools/run_tests.sh`, `python3 scripts/unused_deps.py --check`, `scripts/dependency-graph.sh --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Tests go in the existing files beside each function (`map_data_test.cc`, `map_compile_test.cc` or the bake test that holds the layer-count check, `spawn_surface` tests, `overview_terrain_test.cc`). There is one new `overview_surface_test.cc` with its `cc_test`.

- `upmostGroundLayer`: layer counts 1, 2, 3, 4, 5. Zero layers is undefined: do not test it.
- `saveMap`/`loadMap`:
  - round trip of the four presence combinations, at index 0 and at the upmost index;
  - rejection of index = layer count and of an odd index below it, for each key;
  - a presence byte of 2 fails with "bad layer key". Find the byte at offset 9 (magic 8 bytes, flag-modes 1) of a saved file and patch it.
- `parseManifest`:
  - keys absent, 0, an even value, and 4294967295 all parse;
  - -1, 4294967296, 1.5, `"0"` and `null` each fail with the documented text, for each key.
- `bakeMap`:
  - missing keys on a 1-layer and a 3-layer manifest give the defaults;
  - explicit 0 and 2 on a 3-layer manifest are kept;
  - 1 and 3 on a 3-layer manifest fail "is not a ground layer", for each key;
  - a 3-layer manifest with layer 1 `bounded` fails with the spawn message when it has `spawn_layer: 2`, and with the spawn message when keys are missing (the spawn check comes first);
  - with `spawn_layer: 0` and `overview_layer: 0` on the same manifest it fails with the overview message;
  - with `spawn_layer: 0` and `overview_layer: 2` it bakes.
- `serializeManifest`/`exportMap`: the round trips above, with a key unset and with it set.
- `overviewSurfaceHeight` on hand-built maps:
  - 1 layer: equals `sampleGround`.
  - 3-layer slab, field absent: equals `topSurfaceHeight` in an open column, over a void region shaft through the slab, and over a solid region.
  - `overview_layer = 2`: the same.
  - `overview_layer = 0`, open column: the floor.
  - `overview_layer = 0`, a column where the ceiling equals the floor: layer 0's height.
  - `overview_layer = 0`, a solid region standing on the floor below the ceiling: the region's top.
  - `overview_layer = 0`, a solid region reaching above the ceiling: the floor.
  - 5 layers with `overview_layer = 2`: the cut at layer 3. The top slab is ignored and the middle slab's top is shown.
- `spawnSurfaceHeight`:
  - field absent and `spawn_layer = 0` give identical results on the same points;
  - `spawn_layer = 2` on the slab map: the slab top in a structure-free column; a box standing on the slab top gives the box top;
  - a `z_span` zone covering the floor height with `spawn_layer = 2`: the ground candidate is the slab top, so outside the span it falls back to the highest candidate.
- Smoke: load the baked `ubd_stalactite.ubdmap` from runfiles (as `top_surface_test.cc` loads shipped maps) and call `buildOverviewTerrain(map, k_overview_terrain_cells, k_overview_terrain_cells)`. The shade is not uniform, and every cell whose centre has a `sampleGround` height above 270 m (flag level and walls) is brighter than the cell holding the map centre (the pool on the plateau, about 102 m).
- Shipped-map sweep: the two exact relations in the acceptance criteria, over the shipped-map list `top_surface_test.cc` already uses.
- Do not test:
  - which shipped map names which value (data, read by the reviewer);
  - shade byte values;
  - the 48-cell constant;
  - the file offsets of anything after the layer keys.

## Playtest steps

The orchestrator adds this as P-MAP-110:

- Setup: `bazel build //...`, then `cp -f bazel-bin/maps/*.ubdmap maps/`, then `./play --host`, `bots 0`, 3D, 1280x720, `/force map ubd_stalactite`.
- Look at the minimap, then at the spawn screen after `/kill`.
- Correct: the shading shows the cave. Walls and the two flag levels are bright, the round plateau is middle grey with a darker pool dot at its centre, and the bowls between ridges are dark. Point symmetry is visible.
- Wrong: one flat grey field (the roof is shown). Or the walls are darker than the gangways (the fallback is wrong).
- Then `/force map ubd_cave`: the minimap looks as before (the mountain top with its shaft dots), and you spawn in the cavern, not on the mountain.

## Sequencing

Each step builds and passes `tools/run_tests.sh` on its own.

1. `world/map_data.hpp/.cpp`: the two `GameMap` fields, `upmostGroundLayer`, and `saveMap`/`loadMap` with the checks and Doxygen above. Nothing reads the fields yet. This is the 801-dependent edit; keep it to these two files.
2. `world/map_compile_lib.hpp/.cpp`: `ManifestSpec` members, `parseManifest`, the `bakeMap` resolve and validation, `serializeManifest`, `exportMap`. Baked maps now carry both fields, and readers still ignore them.
3. Map sources: add both keys to the six multi-layer generators on `main` (`gen_cave.py`, `gen_cave_stress.py`, `gen_rabbit_hole.py`, `gen_skatepark.py`, `gen_tutorial.py`, `gen_testbed.py`) and `gen_stalactite.py`, and to their seven JSONs. Run `gen_rabbit_hole.py` and `gen_stalactite.py` to regenerate their JSONs, and edit the other five JSONs by hand. Values are in Design.
4. `world/overview_surface.hpp/.cpp` and its `cc_library` in `world/BUILD.bazel`. `buildOverviewTerrain` calls it; in `:overview_terrain_build`, `:top_surface` is replaced by `:overview_surface`. Update `buildOverviewTerrain`'s Doxygen.
5. `world/spawn_surface.cpp`: the ground candidate starts at the spawn layer. Update the `spawn_surface.hpp` Doxygen.
6. Delete `docs/issues/low-26-11-29-07-spawn-and-overview-layer-metadata.md` and the `# ISSUE 26-11-29-07` line in `gen_stalactite.py`. Removing a comment leaves the check test's output unchanged.

Parallel work: this plan conflicts with any plan that edits `map_data.hpp/.cpp`, `map_compile_lib.*` or the seven map sources. It is disjoint from render, sim and net plans.

## Follow-ups (not in this plan)

- 3D overview on closed caves: the death zoom-out, spectator top view and map select draw the roof of `ubd_stalactite`. A cut-away above the overview layer would be a render feature.
- `ground_relative` structures and objectives stand on `topSurfaceHeight`. On a roofed map they land on the roof. `ubd_stalactite` avoids this with absolute z. Whether they should read the spawn layer is the developer's call.
- Map editor: check whether it keeps `spawn_layer`/`overview_layer` on save, as it drops `fade_color` today (`docs/status/maps.md`).

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim is cited from code read for this plan.
- [x] Geometric premise: the stalactite overview relation follows from the generator's wall rule (floor takes the ceiling's pixel outside the outline) and the `solidIntervals` merge contract. Not probed (see hand-over).
- [x] Playtest ID P-MAP-110 is the next free one; issue 26-11-29-07 exists; no "with tests" in coder steps.
- [x] No new dependency edge leaves `world`; no include cycle.
- [x] Blast radius filled in; the `map_data.hpp` edit is step 1 alone; the size overrun is justified above.
- [x] Simulation invariants hold: `spawnSurfaceHeight` stays spawn-time only and pure; `stepWorld` is untouched.
- [x] Acceptance criteria and test contract cover every "In" line.
- [x] Open questions empty.
