# PLAN-layer-bounded-manifest: authoring a bounded layer pair (manifest, bake, export, editor)

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md (fifth of its parts: "Manifest: extent on a layer entry ..., the map editor shows it" and "validateLayerOrder ignores samples outside a pair's extent")
Concept sources: none (no guidance CSV row covers map authoring; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A map author can write a bounded layer pair: `"bounded": true` on a ceiling layer's manifest entry, with ordinary solid layer-gap regions on that layer as its footprints. The bake accepts such a map without the two layers having to be ordered, or meaningful, far from the footprints; export and the map editor keep the key.
This makes `MapLayer::pair_bounded` (PLAN-layer-pair-bounded) reachable from map sources, which the render plan and the tutorial and rabbit_hole ports need.

## Scope

- In:
  - Manifest key `"bounded"` (boolean, default false) on a layer entry: parsed, validated, serialised, exported.
  - `bakeMap` sets `MapLayer::pair_bounded`, rejects a bounded layer that is not a ceiling layer or has no footprint region, and checks layer order with bounded pairs left out away from their footprints.
  - The map editor loads and saves the key and offers a checkbox for it on ceiling layers.
  - `maps/tools/README.md` documents the key and the authoring rule.
- Out (non-goals and follow-ups):
  - No new region vocabulary: footprints are `regions` entries with `"sign": "solid"`, `"extent": "layer_gap"`, `"base_layer": N`; their shapes, mirror flag, colours and editor tools are unchanged. The developer chose this over a separate `extents` list.
  - No shipped map gets the key here. Until the render plan lands, a bounded pair is simulated correctly but both layers are still drawn everywhere.
  - `maps/tools/map_pack.py` needs no change (it checks files, not layer keys).
  - Raw-sample readers of a bounded pair's layers outside the footprints (`heightRangeMm`, the follow camera's `maxTerrainHeightMm`, the tutorial director, the overview) belong to the render plan and to issue 26-10-11-14.
  - The editor does not draw a bounded pair differently in its plan or slice views, and does not validate the flag; the bake does.
  - Later plans of the same draft: extents in render; tutorial and rabbit_hole ports with kind masks removed; top-exposed-surface query.

## Current state

- Requires PLAN-layer-pair-bounded merged: `MapLayer::pair_bounded` in `world/map_data.hpp`, saved in `.fpsmap`, read by layer parity, kept by `transformMapOrientation`. A pair's footprint regions are the regions with `sign == k_solid`, `extent == k_layer_gap`, `base_layer ==` the ceiling layer.
- `src/unbound/world/map_compile_lib.hpp` `LayerSource`: `heightmap_path`, `kind_mask_path`, `z_zero_mm`, `z_step_mm`, `style`.
- `src/unbound/world/map_compile_lib.cpp`:
  - `parseManifest`: per layer reads `heightmap`, `kind_mask`, `z_zero_mm`, `z_step_mm`, the style keys; other layer keys are ignored.
  - `bakeMap`: requires an odd total layer count; builds each `MapLayer`; calls `validateLayerOrder(map)` right after the layers, before `placeStructures`, `placeRegions` and `validateRegions`; `transformMapOrientation` at the end rebuilds the region index.
  - `validateLayerOrder`: for every sample and every consecutive layer pair, fails with `bake: layer N dips below layer N-1 at pixel (x, y): ...` when the upper is more than `k_layer_cross_slack_m` (1e-4 m) under the lower; non-finite samples are skipped.
  - `serializeManifest` writes the layer keys; `exportMap` builds a `LayerSource` per layer from the `GameMap`.
- `maps/tools/editor/model.js`: the loader builds a layer record from the manifest entry field by field; `layerRecordToManifest` writes `heightmap`, `kind_mask`, `z_zero_mm`, `z_step_mm` and non-default colours, so any other layer key is dropped on save. `maps/tools/editor/editor.js`: the properties panel shows the active layer's fields (`addNumberField`, `addColorField`, with `updateLayerField`); `addCheckboxField(labelText, value, onCommit)` exists; `addLayerAbove` clones the top layer with `Object.assign`; the new-map code builds a first layer record by hand. The editor's JavaScript has no automated test.
- `maps/tools/README.md` "Manifest keys" lists the layer keys.

## Design

One C++ module (world's build tool library) plus the editor and a README. No new file, no new dependency edge, no thread, config, wire or `.fpsmap` change.

C++: take the two hunks of probe 2's patch, then add Doxygen and drop nothing else:

```sh
git apply --include='src/unbound/world/map_compile_lib.hpp' --include='src/unbound/world/map_compile_lib.cpp' /ai/unbound/generated/probe/layer-extents-2/probe.patch
```

If the `.cpp` hunk no longer applies (the file moved since the probe's BASE), make the same six edits by hand; they are:

1. `LayerSource` gains `bool bounded = false;`.
2. `parseManifest`: `src.bounded = optBool(l, "bounded", false, "layer.bounded");`, and a bounded entry at an even index fails with `layer.bounded: only a ceiling layer (odd index) can be bounded`.
3. `bakeMap`, per layer: `layer.pair_bounded = src.bounded;`, and a bounded layer at an even index or without a layer above fails with `bake: layer N is bounded but is not a ceiling layer with a ground layer above it` (this covers a hand-built spec).
4. `bakeMap`, after `validateRegions`: a bounded layer N with no region of `sign k_solid`, `extent k_layer_gap`, `base_layer N` fails with `bake: layer N is bounded but no solid layer_gap region has base_layer N`. Then `buildRegionIndex(&map); validateLayerOrder(map);`. The old call before `placeStructures` is removed.
5. `validateLayerOrder`, new rule. At each sample, the present layers are layer 0, then for each odd layer its pair (or the trailing ceiling alone), except a bounded pair at a sample that does not matter to it. Consecutive present layers are compared as today, with the same slack and the same message naming the two layers compared. A sample matters to a bounded pair when one of the lattice vertices in its 3x3 neighbourhood lists a footprint region of the pair in the per-cell region index (`pairSampleMatters`).
6. `serializeManifest` writes `"bounded": true` after `z_step_mm` when set; `exportMap` copies `layer.pair_bounded` into `LayerSource::bounded`.

Why the 3x3 rule: heights are interpolated per cell, so a pair's samples carry meaning on every cell a footprint touches, and each sample's baked normal reads its four neighbours. The region index lists a region at every vertex whose surrounding square its shape reaches (a superset), so the neighbourhood covers every such cell. It can ask for one more ring than strictly needed; authors get one rule: fill in both layers of a bounded pair, correctly ordered against the layers around them, on every sample within two cells of a footprint.

Editor:
- `model.js`: the layer record gains `bounded: lj.bounded === true`; `layerRecordToManifest` adds `if (layer.bounded) out.bounded = true;` after `z_step_mm`.
- `editor.js`: in the properties panel, after the layer `z_step_mm` field and only when `state.model.editor.activeLayer` is odd, `addCheckboxField("bounded (pair exists only inside its solid layer_gap regions)", activeLayer.bounded === true, function (v) { updateLayerField("bounded", v); });`. `addLayerAbove` sets `bounded: false` on the new layer; the new-map layer record gets `bounded: false`.

README (`maps/tools/README.md`, "Manifest keys", the `layers` bullet): add that a ceiling layer (odd index) may carry `bounded: true`; the slab between it and the layer above then exists only inside the `regions` entries with `sign: solid`, `extent: layer_gap` and that `base_layer`, whose boundary is the slab's vertical border face; both layers must be filled in on every sample within two cells of such a region and may hold anything beyond; a bounded layer without such a region fails the bake.

Numbers: none new; `k_layer_cross_slack_m` is unchanged.

Probe `generated/probe/layer-extents-2/` (BASE `f78b4b429a29652ac6894fa330542edc8bb726c4` plus probe `layer-extents-1`'s patch; sanity passed: with the flag off the fixture fails today's check; no fix to supplied code). Fixture: 33 x 33 samples at 1 m, a square footprint, both layers of the pair authored out to a given number of cells from the centre and inverted beyond.
- Samples that must be authored, by half-width of the footprint: 5.3 m -> out to 6 cells; 5.6 m -> 7 cells; 5.0 m (on a lattice line) -> 6 cells. So never more than two cells beyond the border.
- A bounded layer without a footprint region, and `bounded` on layer 0 or layer 2, fail with the messages above.
- Five layers with pair 1-2 bounded: bakes when layers 3 and 4 are above layer 0 everywhere; one sample of layer 3 under layer 0 far outside the footprint fails with `layer 3 dips below layer 0`.
- `serializeManifest(parseManifest(json))` keeps the key. The baked map's columns: one interval outside the footprint, ground plus slab inside.
- With the check moved after region placement, `bazel build //maps:all_fpsmaps` rebakes every shipped map, and `//src/unbound/world:map_compile_test`, `:map_data_test`, `:cave_map_test`, `:testbed_map_test`, `:rabbit_hole_map_test`, `:skatepark_map_test`, `:classic_maps_test` and `//src/unbound/physics:kernel_identity_test` pass unchanged.

### Public API sketch

`src/unbound/world/map_compile_lib.hpp`:

```cpp
struct LayerSource {
    // ... existing members ...

    /// \brief The manifest's "bounded": this ceiling layer and the layer above it form a slab
    ///   that exists only inside the pair's footprint regions (MapLayer::pair_bounded).
    bool bounded = false;
};
```

`parseManifest`, add to `\detail`:

```cpp
/// A layer entry may carry `"bounded"` (boolean, default false; a non-boolean value fails like
/// every other boolean key). It is accepted only on an odd layer index, else
/// `layer.bounded: only a ceiling layer (odd index) can be bounded`.
```

`bakeMap`, add to `\detail`:

```cpp
/// Each layer's `pair_bounded` is its LayerSource::bounded. A bounded layer N must be a ceiling
/// layer with a layer above (`bake: layer N is bounded but is not a ceiling layer with a ground
/// layer above it`) and at least one region with sign k_solid, extent k_layer_gap and base_layer
/// N must exist after mirror expansion (`bake: layer N is bounded but no solid layer_gap region
/// has base_layer N`).
///
/// Layer order. At every grid sample the layers present are compared bottom to top, each with
/// the next present one; the upper may lie at most 1e-4 m under the lower, else
/// `bake: layer U dips below layer L at pixel (x, y): ...` with U and L the two compared.
/// Non-finite samples are skipped. Every layer is present at every sample, except the two layers
/// of a bounded pair at a sample farther than two grid cells (in x or in y) from every footprint
/// region of that pair, which are left out there; a sample within one cell of a footprint always
/// counts, one between one and two cells away may or may not. So a bounded pair's samples are
/// unconstrained far from its footprints, and the layers above and below it must be ordered
/// against each other there. The check runs after regions are placed and validated.
```

`serializeManifest`: "writes `\"bounded\": true` on a layer whose LayerSource::bounded is set, nothing otherwise". `exportMap`: "each layer's `pair_bounded` becomes its entry's `bounded`".

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/map_compile_lib.hpp` | `//src/unbound/world:map_compile_lib` | 114 of the tree (the bake tool, export, tests, and every map genrule through `map_compile`) | one member plus Doxygen |

Editing the bake library rebakes every map. Size: 2 C++ files, 2 editor files, 1 README; one module plus tools; about 40 coder turns.

### Derived data

- Baked maps: all rebake (the tool changed); none changes content, since no source carries the key and the moved check accepts every shipped map (probe).
- Kernel hash, snapshot and replay versions, `.fpsmap` layout: unchanged.
- `src/unbound/world/testdata/editor_saved_manifest.json` (a bake test's sample of editor output): unchanged, an unbounded map still saves without the key.
- STATUS for the orchestrator: "Maps, world, editor, tools" (the `bounded` layer key and the two-cell authoring rule).

## Acceptance criteria

- A manifest with `"bounded": true` on layer 1 and a solid layer-gap region on base layer 1 bakes to a map whose layer 1 has `pair_bounded` set and whose other layers do not; without the key no layer has it.
- `"bounded": true` on an even layer index fails `parseManifest`; a bounded layer without a footprint region fails `bakeMap`; both with the messages in the API sketch.
- A bounded pair whose samples are inverted or below layer 0 farther than two cells from every footprint bakes; the same samples within one cell of a footprint fail with the layer-order message.
- With a bounded pair between them, a layer above the pair that dips below the layer under the pair, anywhere, fails the bake.
- `parseManifest(serializeManifest(spec))` and `exportMap` followed by a bake keep the flag per layer.
- Every shipped map bakes unchanged (`bazel build //maps:all_fpsmaps`), and `k_kernel_identity_hash` is unchanged.
- `maps/tools/editor/model.js` reads and writes `bounded`; `editor.js` shows the checkbox only for an odd active layer; `addLayerAbove` and the new-map layer set `bounded: false`.
- `maps/tools/README.md` names the key, the footprint regions and the two-cell rule.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

Through `parseManifest`, `bakeMap`, `serializeManifest`, `exportMap` (specs from JSON text or built by hand, images in memory, as `map_compile_test.cc` does).

`parseManifest`
- `bounded` absent, false, true on an odd index (stored); true on index 0 and on an even index above 0 (fails, message); a non-boolean value (fails).

`bakeMap`
- Flag transfer: per layer, for 3 and 5 layers, with and without a mirror mode (the mirrored map keeps the flag and has mirrored footprints).
- Rejections: bounded layer without any footprint region; with only a `k_void` layer-gap region or a solid region on another base layer (still rejected); a hand-built spec with `bounded` on an even layer.
- Layer order, bounded pair, relative to a footprint whose border lies between two lattice lines and one whose border lies on a lattice line:
  - pair samples wrong (ceiling above ground, or pair below layer 0) only farther than two cells from the footprint: bakes;
  - wrong at a sample inside the footprint, on the first sample outside it, and anywhere within one cell of it: fails, message names the two layers;
  - do not pin the outcome for a wrong sample between one and two cells away.
- Layer order, others: with a bounded pair 1-2 under a total pair 3-4, layer 3 under layer 0 far from the footprint fails naming layers 3 and 0; an unbounded map behaves exactly as before (one inversion fails, touching layers pass, the slack boundary as the existing tests have it).
- Order of checks: a map that is invalid only in a region (bad `base_layer`) still reports the region error.

`serializeManifest` / `exportMap`
- The key is written only when set; a round trip through text and through `exportMap` + parse + bake keeps each layer's flag.

Smoke: a manifest with a bounded pair, through `compileMap`-style parse and bake, `saveMap`, `loadMap`: the loaded map has the flag and `solidIntervals` shows one interval outside the footprint and the slab inside.

Must not be tested: the 3x3 neighbourhood itself or how many rings a given border needs beyond "two cells is always enough, one cell is always checked", the region index contents, the editor's JavaScript, exact message text beyond the quoted prefixes and the layer numbers.

## Playtest steps

- P-MAP-39 Editor keeps a bounded layer (`./run_map_editor`, any three-layer map such as `testbed`):
  - Select layer 1: a "bounded" checkbox shows; on layers 0 and 2 it does not. Tick it, add a solid `layer_gap` region with base layer 1, save, and open the saved manifest: layer 1 has `"bounded": true`. Reload the bundle in the editor: the box is still ticked. Untick, save: the key is gone.
  - "Add layer above" twice on that map: neither new layer is bounded.
  - Wrong: the key missing after a save, the checkbox on an even layer, a new layer inheriting the flag.

## Sequencing

Start after PLAN-layer-pair-bounded has merged. Steps in order; each builds and leaves the tree green; steps 2 and 3 touch no C++.

1. Bake: the six edits in `map_compile_lib.hpp` / `.cpp` with their Doxygen.
2. Editor: `model.js` (load, save), `editor.js` (checkbox, `addLayerAbove`, new-map layer).
3. `maps/tools/README.md`.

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
