# PLAN-kind-mask-out-of-authoring: no kind masks in manifests, bake, export and tools

Status: ready
Pair: normal
Backlog source: docs/backlog/MAJOR1-layer-extents.md ("Replace kind masks (holes) with extents"; developer's decision: removed from the format); third closing plan, part 1 of 2 (part 2: `PLAN-cell-kinds-out-of-map.md`)
Concept sources: none (no guidance CSV row covers the map source format; no deviation or under-playtest file touches it)
Owner of the plan: planner + developer. Coder, tester and reviewer read it; the orchestrator trims it as sections land.

Everything below is written for a coder who starts cold, never sees the planning conversation, and must not need to ask. Decide; do not list options.

## Goal

A map source can no longer carry a per-cell hole mask. The manifest key `kind_mask` is an error, the bake takes no masks and produces no hole, the export writes none, and `map_pack` and the map editor stop handling them.
A slab ends at a bounded pair's footprint or at a void region, which is how every shipped map already does it.

## Scope

- In:
  - `src/unbound/world/map_compile_lib.hpp/.cpp`: `LayerSource::kind_mask_path`, `loadKindMaskPng`, `writeKindMaskPng` and `bakeMap`'s `kind_masks` parameter deleted; `parseManifest` rejects the key; `exportMap` writes no mask.
  - Existing tests that call the changed API, so the tree builds (list under Sequencing).
  - `maps/tools/map_pack.py`: the key is a finding; mask file checks deleted.
  - `maps/tools/editor/model.js`, `editor.js`, `brushes.js`: no mask in the model, on open, on save, in resize and crop.
  - `maps/tools/README.md`: the "Limits" sentence about kind-mask painting.
- Out (non-goals and follow-ups):
  - `CellKind`, `MapLayer::kinds`, the kind bytes in `.fpsmap` and the renderer's kind reads: `PLAN-cell-kinds-out-of-map.md`, after this plan. Until then `MapLayer::kinds` exists and every baked layer leaves it empty.
  - The sim's and the renderer's tolerance of a non-finite height (`layerSurfaceAt`, `solidIntervals`, `terrainSquareWeights`, `jet_clearance`, `volume_contact`, the terrain mesh): stays; hand-built test maps use it. Removing it is a follow-up for the developer to decide.
  - The map editor's JavaScript has no automated test (issue 26-09-13-12); this plan does not add one.

## Current state

Read at `c6e5fb0`.

- No shipped manifest has a `kind_mask` key (`grep -rl kind_mask maps --include=*.json` is empty); `ter_to_source.py` writes none.
- `map_compile_lib.cpp`:
  - `parseManifest` reads the layer key with `optString(l, "kind_mask", "", "layer.kind_mask")` (line 2191). Unknown manifest keys are ignored, so deleting the read alone would make a stale key silent.
  - `compileMap` loads each mask with `loadKindMaskPng` and passes them to `bakeMap` (3003-3024).
  - `bakeMap(spec, images, kind_masks = {}, skybox_image = nullopt, warnings = cerr)`: builds a per-layer kind grid from the masks (2808-2825), fails on a hole in layer 0 and on a mask mismatch within a pair (2827-2842), decodes a hole to NaN (2859-2866), mirrors kinds into the final grid, skips hole neighbours in the first normal pass (`surface_at`, 2885-2890), stores `layer.kinds = final_kinds` and writes NaN and a +z normal for a hole (2910-2916).
  - The second normal pass for bounded pairs reads `layer.kinds` (2704, 2717); the flip and rotation helpers copy `kinds` when not empty (2479-2511). Both work on an empty `kinds`.
  - `exportMap` writes `<name>_layerN_kind.png` through `writeKindMaskPng` for a layer with a hole and sets `kind_mask_path` (3212-3225); `serializeManifest` emits `"kind_mask"` when the path is set (3112).
  - `quantizeLayer` maps a non-finite height to sample 0.
- `map_compile_lib.hpp`: `LayerSource` (46-56), `loadKindMaskPng` (305-309), `bakeMap`'s Doxygen (395-503), `quantizeLayer` (604-610), `exportMap` (654-660).
- `bakeMap` callers outside the library: `map_compile_test.cc` (98), `map_compile_normals_test.cc` (26), `map_compile_bounded_test.cc` (9), `box_cuts_test.cc` (8), `bounded_pair_mesh_smoke_test.cc`, `layer_pair_render_smoke_test.cc`, `structure_style_smoke_test.cc` (1 each). `map_compile_test.cc` has a section "bake: multi-layer hole masks" (from line 237) and an export round trip of holes (around 2700-2725).
- `maps/tools/map_pack.py` `check_bundle` validates every `kind_mask` entry (140-165); `map_pack_test.py` has `test_kind_mask_wrong_depth`.
- Editor: `model.js` reads `kind_mask` on open (452-474), writes it in the manifest (343) and the bundle (542-543); `editor.js` carries `kindMaskName`/`kindMask` in new layers (1323-1324, 1661-1662) and after resize (1349); `brushes.js` resize and crop return `{samples, kindMask}` (77-131). The editor cannot paint a mask; it only preserves one.

## Design

### Manifest

`parseManifest`: a layer entry with a member named `kind_mask` (any value) fails with `layer.kind_mask: not supported; a slab ends at a bounded pair's footprint or a void region`. `LayerSource` has no mask field; `serializeManifest` never writes the key.

### Bake

`bakeMap(spec, images, skybox_image = std::nullopt, warnings = std::cerr)`.
Every sample of every layer is a surface: heights are finite, `MapLayer::kinds` is left empty on every baked layer.
Deleted: the kind grid, the two hole validations and their messages (`layer 0 must be fully defined`, `hole mask mismatch`, `kind mask N sample count mismatch`), the NaN decode, the hole branch of the sample loop. `surface_at` returns the height for every sample on the grid.
`compileMap` loads no mask.
The second normal pass and the flip and rotation helpers are not edited here (they read an empty `kinds`).

### Export

`exportMap` writes the manifest and one heightmap per layer, nothing else. A non-finite height (possible only in a hand-built `GameMap`) exports as sample 0, as `quantizeLayer` already does. `writeKindMaskPng` and `loadKindMaskPng` are deleted.

### Tools

- `map_pack.py` `check_bundle`: a layer with a `kind_mask` member adds the finding `layer {i} kind_mask: not supported`; nothing else is checked about it (the entry may be absent from the bundle).
- Editor `model.js`: opening a bundle whose manifest has `kind_mask` on a layer throws `Error("layer " + i + " kind_mask: not supported")`, shown like the existing open errors. The layer model has no `kindMaskName` and no `kindMask`; the manifest writer and the bundle writer emit none. `brushes.js` resize and crop return `{samples}`; `editor.js` stops passing and storing the mask.
- `README.md`: delete the sentence "Kind-mask (hole) painting is not supported: an existing mask's bytes are preserved verbatim on save."

Numbers: none.

### Public API sketch

```cpp
/// \brief A layer's per-layer decode parameters + the file it comes from.
/// \detail The height of a pixel decodes as z_zero_mm + px * z_step_mm on every layer; no pixel
///   value has a special meaning, and a layer has a surface at every sample. A slab ends at a
///   bounded pair's footprint or at a void region.
struct LayerSource {
    std::string heightmap_path;  // resolved relative to the manifest's directory
    double z_zero_mm = 0.0;
    double z_step_mm = 1.0;
    bool bounded = false;
    LayerStyle style;
};

/// parseManifest, added to its Doxygen:
/// A layer entry with a member `kind_mask` (whatever its value) fails
/// `layer.kind_mask: not supported; a slab ends at a bounded pair's footprint or a void region`.
ManifestSpec parseManifest(std::string const& json_text);

/// \brief Bakes a parsed manifest + its decoded layer images into a GameMap: decodes heights
///   (finite at every sample of every layer), bakes normals, validates layer dimensions and
///   order, and copies the flat structure list (absolute z).
/// \detail `images[i]` pairs with `spec.layers[i]`. Every baked layer's `kinds` is empty.
///   ... (the rest of today's text, without the kind-mask sentences; in the Normals paragraph
///   "A neighbour is absent off the grid", and the sentences "Non-finite samples are skipped"
///   and "a hole sample's own normal is (0, 0, 1)" go)
GameMap bakeMap(ManifestSpec const& spec, std::vector<LayerImage> const& images,
                std::optional<SkyboxImage> const& skybox_image = std::nullopt,
                std::ostream& warnings = std::cerr);

/// \brief Quantize a baked layer's heights into 16-bit samples plus the affine parameters that
///   decode them, spanning the finite height range (the full [0, 65535] pixel range).
/// \detail A non-finite height quantizes to sample 0. Pure.
QuantizedLayer quantizeLayer(MapLayer const& layer);

/// exportMap, first paragraph:
/// \brief Export a baked GameMap to authorable source: one 16-bit PNG per layer plus a JSON
///   manifest, into out_dir as "<name>.json" + "<name>_layerN.png", and no other file per layer.
```

```python
def check_bundle(files):
    """... every layer's 'heightmap' entry exists, is a PNG, bit depth 16, color type 0, and has
    layer 0's dimensions; a layer with a 'kind_mask' member is the finding
    'layer {i} kind_mask: not supported'; a 'skybox.equirect' entry exists when named; ..."""
```

### Blast radius

| File | Target | Dependents (`rdeps(//..., t)`) | Edit |
|---|---|---|---|
| `world/map_compile_lib.hpp/.cpp` | `//src/unbound/world:map_compile_lib` | 126 | API removal, parse error |
| `maps/tools/map_pack.py` | `//maps/tools` test targets | few | check replaced |
| `maps/tools/editor/*.js`, `README.md` | none (not in Bazel) | 0 | mask handling removed |

7 production files, 2 modules (`world`, `maps/tools`), 7 test files touched to follow the API; about 90 coder turns. The 126 dependents are mostly map bakes: every shipped map rebakes once and must come out byte-identical (see Acceptance).

### Derived data

- Baked maps: unchanged bytes (the bake of a mask-free manifest does the same arithmetic; `kinds` is written by `saveMap` as all-surface either way).
- Kernel hashes, snapshot and replay versions, STATUS's version block: unchanged.
- `maps/tools/README.md` is the only knowledge doc naming masks; MAP and STATUS do not.

## Acceptance criteria

- `grep -rn -i "kind_mask\|KindMask\|kindMask" src maps/tools` finds only: the `parseManifest` rejection and its Doxygen, `map_pack.py`'s finding and docstring, the editor's open error, and tests of those three.
- `bakeMap` has four parameters; `LayerSource` has no mask member; `loadKindMaskPng` is not declared.
- Every shipped map bakes to the same bytes as before: the commit message states that `sha256sum bazel-bin/maps/*.fpsmap` before and after the change are equal (run `bazel build //maps:all` on both sides).
- A manifest with `"kind_mask"` on a layer fails `compileMap` with the message above; `map_pack` reports the finding for such a bundle.
- `exportMap` of any shipped map writes exactly one PNG per layer.
- `tools/run_tests.sh`, `scripts/dependency-graph.sh --check`, `python3 scripts/unused_deps.py --check` and `python3 scripts/check_docs_refs.py --check` pass.

## Test contract

`parseManifest`
- A layer with `kind_mask` as a string, as an empty string and as a non-string each fails with the documented message; a layer without it parses. The key on layer 0 and on a later layer.
- `serializeManifest` of any spec contains no `kind_mask`.

`bakeMap`
- Every baked layer has empty `kinds` and finite heights, for 1 and 3 layers, with and without mirror.
- The existing order, normal, bounded-pair and structure tests keep their intent with the shorter call.

`exportMap` / `quantizeLayer`
- Export of a 3-layer map writes the manifest and three heightmaps and no further file; re-baking the export gives the same heights within the quantisation step.
- A hand-built layer with one non-finite height quantizes that sample to 0 and takes its range from the finite ones; all non-finite gives `z_zero_mm` 0 and step 1.

`check_bundle` (`map_pack_test.py`)
- A layer with `kind_mask` gives the finding once per such layer, with and without the named entry in the bundle; a bundle without the key gives none.

Smoke: `compileMap` on a shipped source directory (the existing tutorial or testbed compile smoke) still returns a map equal to the checked bake.

Must not be tested: the editor's JavaScript (no harness), exact wording beyond the two documented messages, PNG bytes.

## Playtest steps

- P-MAP-48 Editor without masks (`./run_map_editor`):
  - Open `tutorial`, then `rabbit_hole`, then `skatepark`; Save each without editing: `git status --short maps` shows no change.
  - Open `testbed`, resize the grid by one row at the north edge, Save: the layer PNGs change, the manifest has no `kind_mask`; `git checkout maps/testbed_source` afterwards.
  - New map, Save: no mask entry in the saved bundle.
  - Wrong: an error banner on open or save, a missing layer, a `kind_mask` key written.

## Sequencing

Each step leaves the tree building and its tests compiling.

1. `map_compile_lib.hpp/.cpp` as designed, and in the same step the existing tests that no longer compile or pin a removed rule:
   - every `bakeMap` call that passes masks or a placeholder in the third position drops that argument (`map_compile_test.cc`, `map_compile_normals_test.cc`, `map_compile_bounded_test.cc`, `box_cuts_test.cc`, `bounded_pair_mesh_smoke_test.cc`, `layer_pair_render_smoke_test.cc`, `structure_style_smoke_test.cc`);
   - `map_compile_test.cc`: delete the tests of the section "bake: multi-layer hole masks" that bake with a mask or expect a hole, and the export round trip of holes; keep the tests of that section that bake without a mask (pixel value 0 is a plain surface).
   List the deleted tests in the hand-off.
2. `maps/tools/map_pack.py`; `map_pack_test.py`'s `test_kind_mask_wrong_depth` is deleted (the tester adds the finding's tests).
3. `maps/tools/editor/model.js`, `editor.js`, `brushes.js`, then `maps/tools/README.md`.

## Open questions

None.

## Ready checklist (planner)

- [x] Every function in the API sketch has `\brief`, and `\pre` where a precondition is real.
- [x] Every number has a source, and every criterion and Design sentence was recomputed from those numbers.
- [x] Every "Current state" claim and every relied-on library behaviour is cited from code read for this plan.
- [x] Geometric, manoeuvre or search premises carry a probe result: none in this plan (API removal; the byte-identity of the bakes is an acceptance check).
- [x] Playtest and issue IDs are free or exist; scene shot times are 10 ms multiples; no "with tests" in coder steps.
- [x] No new dependency edge violates MAP.md; no include cycle.
- [x] Blast radius filled in; shared-header edits are a step of their own; the plan fits the size limit.
- [x] Simulation invariants in GUIDELINES.md hold (pure `stepWorld`, fixed-point state, affine time).
- [x] Acceptance criteria and test contract cover every "In" scope line.
- [x] Open questions empty.
